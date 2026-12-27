#include "core/model/CombatEngine.h"
#include "core/model/CombatActions.h"
#include "core/model/ContentDatabase.h"
#include "core/model/DamageCalculator.h"
#include "core/model/DeveloperApi.h"
#include "core/model/MonsterAI.h"
#include "core/model/Potion.h"
#include "core/model/Relic.h"
#include "core/multiplayer/MultiplayerTypes.h"
#include <algorithm>

namespace spire {

namespace {

class FeedCheckAction final : public ActionBase<FeedCheckAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "FeedCheckAction"; }
    FeedCheckAction(MonsterInstanceId target, int bonusMaxHp, PlayerId actorId = PlayerId(1))
        : target_(target), bonusMaxHp_(bonusMaxHp), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override {
        const Monster* m = ctx.findMonster(target_);
        if (m && !m->isAlive() && !m->splitTriggered) {
            Player* p = ctx.findPlayer(actorId_);
            if (!p) p = &ctx.player();
            p->increaseMaxHp(bonusMaxHp_);
            ctx.bus().publish(HealedEvent{true, MonsterInstanceId::invalid(), bonusMaxHp_, p->uid});
        }
    }
private:
    MonsterInstanceId target_;
    int bonusMaxHp_;
    PlayerId actorId_;
};

} // namespace

CombatEngine::CombatEngine(Player& player, TypedEventBus& bus, ScopedRng& rng)
    : bus_(bus), rng_(rng), fsm_(*this, CombatPhase::Init) {
    PlayerCombatSlot s;
    s.player = &player;
    slots_.push_back(std::move(s));
    setupStateMachine();
}

CombatEngine::CombatEngine(std::vector<Player*> partyPlayers, TypedEventBus& bus, ScopedRng& rng)
    : bus_(bus), rng_(rng), fsm_(*this, CombatPhase::Init) {
    for (Player* p : partyPlayers) {
        if (!p) continue;
        PlayerCombatSlot s;
        s.player = p;
        slots_.push_back(std::move(s));
    }
    setupStateMachine();
}

void CombatEngine::setupStateMachine() {
    fsm_.registerLambdaState(CombatPhase::Init);
    fsm_.registerLambdaState(CombatPhase::PlayerTurnStart, [this](CombatEngine&) {
        beginPlayerTurn();
    });
    fsm_.registerLambdaState(CombatPhase::PlayerInput);
    fsm_.registerLambdaState(CombatPhase::ResolvingActions);
    fsm_.registerLambdaState(CombatPhase::WaitingForCardChoice);
    fsm_.registerLambdaState(CombatPhase::PlayerTurnEnd, [this](CombatEngine&) {
        finishPlayerTurn();
    });
    fsm_.registerLambdaState(CombatPhase::EnemyTurn, [this](CombatEngine&) {
        beginEnemyTurn();
    });
    fsm_.registerLambdaState(CombatPhase::Victory, [this](CombatEngine&) {
        actions_.clear();
        for (auto& s : slots_) {
            s.pendingChoice = PendingCardChoice{};
            if (s.inFlightCard) finishInFlightCardPlay(s.player->uid);
        }
        actions_.clear();
        RelicHooks::onVictory(*this);
        for (auto& s : slots_) {
            if (!s.player) continue;
            s.player->powers().clear();
            s.player->clearBlock();
            s.player->downedInCombat = false;
        }
        bus_.publish(CombatEndedEvent{true});
    });
    fsm_.registerLambdaState(CombatPhase::Defeat, [this](CombatEngine&) {
        actions_.clear();
        for (auto& s : slots_) {
            s.pendingChoice = PendingCardChoice{};
            if (s.inFlightCard) finishInFlightCardPlay(s.player->uid);
        }
        bus_.publish(CombatEndedEvent{false});
    });
}

void CombatEngine::startCombat(const std::vector<CardInstance>& masterDeck,
                               std::vector<Monster> encounterMonsters,
                               bool isElite,
                               bool isBoss) {
    startCoopCombat({masterDeck}, std::move(encounterMonsters), isElite, isBoss);
}

void CombatEngine::startCoopCombat(const std::vector<std::vector<CardInstance>>& masterDecks,
                                   std::vector<Monster> encounterMonsters,
                                   bool isElite,
                                   bool isBoss) {
    isElite_ = isElite;
    isBoss_ = isBoss;
    turnNumber_ = 0;
    totalDamageDealt_ = 0;
    monstersKilled_ = 0;
    visualWaitTimer_ = 0.0f;
    actions_.clear();

    std::uint32_t maxUid = 1;
    for (std::size_t idx = 0; idx < slots_.size(); ++idx) {
        auto& s = slots_[idx];
        Player& p = *s.player;
        p.clearBlock();
        p.powers().clear();
        p.downedInCombat = !p.isAlive();
        p.combatHpLossCount = 0;
        p.attacksPlayedThisCombat = 0;
        p.attacksPlayedThisTurn = 0;
        p.hpLostThisTurn = 0;
        p.starsGainedThisTurn = 0;
        p.stars = 0;
        p.forgeBonus = 0;
        p.ostyHp = 0;
        p.ostyMaxHp = 0;
        p.energy = p.maxEnergy;

        s.discardedThisTurn = false;
        s.turnEnded = false;
        s.turnForcedEnded = false;
        s.cardsPlayedThisTurn = 0;
        s.pendingChoice = PendingCardChoice{};
        s.inFlightCard.reset();
        s.inFlightIsAttack = false;
        s.inFlightIsPower = false;
        s.inFlightTarget = MonsterInstanceId::invalid();
        s.inFlightTargetAlly = PlayerId::invalid();
        s.drawPile.clear();
        s.hand.clear();
        s.discardPile.clear();
        s.exhaustPile.clear();

        if (idx < masterDecks.size()) {
            std::vector<CardInstance> innateCards;
            std::vector<CardInstance> normalCards;
            for (CardInstance c : masterDecks[idx]) {
                c.combatDamageBonus = 0;
                c.tempTurnCost = -1;
                if (!c.uid.isValid()) {
                    c.uid = CardInstanceId(maxUid++);
                } else if (c.uid.value() >= maxUid) {
                    maxUid = c.uid.value() + 1;
                }
                if (c.isInnate()) {
                    innateCards.push_back(std::move(c));
                } else {
                    normalCards.push_back(std::move(c));
                }
            }
            rng_.stream(RngChannel::Shuffle).shuffle(normalCards);
            rng_.stream(RngChannel::Shuffle).shuffle(innateCards);
            s.drawPile = std::move(normalCards);
            for (auto& ic : innateCards) {
                s.drawPile.push_back(std::move(ic));
            }
        }
    }
    cardIdGen_.reset(std::max<std::uint32_t>(1000, maxUid + 10));

    monsters_ = std::move(encounterMonsters);
    const int partyCount = static_cast<int>(slots_.size());
    std::uint32_t maxM = 1;
    for (int i = 0; i < static_cast<int>(monsters_.size()); ++i) {
        auto& m = monsters_[i];
        m.slotIndex = i;
        if (partyCount > 1) {
            const int scaledMax = CoopScaling::scaleEnemyHp(m.maxHp(), partyCount);
            const int scaledHp = CoopScaling::scaleEnemyHp(m.hp(), partyCount);
            m.initHp(scaledHp, scaledMax);
        }
        if (!m.uid.isValid()) {
            m.uid = MonsterInstanceId(maxM++);
        } else if (m.uid.value() >= maxM) {
            maxM = m.uid.value() + 1;
        }
        MonsterAIRegistry::initMonster(m, *this, rng_.stream(RngChannel::CombatAI));
        MonsterAIRegistry::rollIntent(m, player(), rng_.stream(RngChannel::CombatAI));
    }
    monsterIdGen_.reset(std::max<std::uint32_t>(100, maxM + 10));

    fsm_.start(CombatPhase::Init);
    bus_.publish(CombatStartedEvent{isElite_, isBoss_});
    RelicHooks::onCombatStart(*this);
    fsm_.transitionTo(CombatPhase::PlayerTurnStart);
}

void CombatEngine::beginPlayerTurn() {
    if (isCombatOver()) return;
    turnNumber_ += 1;

    for (auto& m : monsters_) {
        m.attacksReceivedByPlayerThisTurn.clear();
        if (m.powers().has(PowerId::Flanking)) {
            m.powers().remove(PowerId::Flanking);
            bus_.publish(PowerChangedEvent{false, m.uid, PowerId::Flanking, 0, -1});
        }
        m.flankingSource = PlayerId::invalid();
    }

    std::vector<PlayerId> livingIds;
    for (auto& s : slots_) {
        Player& p = *s.player;
        if (!p.isAlive()) {
            s.turnEnded = true;
            s.turnForcedEnded = false;
            continue;
        }
        if (!s.offline) livingIds.push_back(p.uid);
        s.discardedThisTurn = false;
        s.turnEnded = false;
        s.turnForcedEnded = false;
        s.cardsPlayedThisTurn = 0;
        p.attacksPlayedThisTurn = 0;
        p.hpLostThisTurn = 0;
        p.starsGainedThisTurn = 0;

        if (p.powers().has(PowerId::FlameBarrier)) {
            p.powers().remove(PowerId::FlameBarrier);
            bus_.publish(PowerChangedEvent{true, MonsterInstanceId::invalid(), PowerId::FlameBarrier, 0, -1, p.uid});
        }

        if (!p.powers().has(PowerId::Barricade)) {
            if (p.powers().has(PowerId::Blur)) {
                p.powers().apply(PowerId::Blur, -1, false);
                bus_.publish(PowerChangedEvent{true, MonsterInstanceId::invalid(), PowerId::Blur, p.powers().get(PowerId::Blur), -1, p.uid});
            } else {
                const int prevBlock = p.block();
                p.clearBlock();
                if (prevBlock > 0) {
                    bus_.publish(BlockClearedEvent{true, MonsterInstanceId::invalid(), prevBlock, p.uid});
                }
            }
        }
        p.energy = p.maxEnergy;
        if (p.powers().has(PowerId::NextTurnEnergy)) {
            p.energy += p.powers().get(PowerId::NextTurnEnergy);
            p.powers().remove(PowerId::NextTurnEnergy);
            bus_.publish(PowerChangedEvent{true, MonsterInstanceId::invalid(), PowerId::NextTurnEnergy, 0, -1, p.uid});
        }
        bus_.publish(EnergyChangedEvent{p.energy, p.maxEnergy, p.uid});
    }

    turnBarrier_.reset(livingIds);
    bus_.publish(TurnChangedEvent{turnNumber_, true});

    for (auto& s : slots_) {
        Player& p = *s.player;
        if (!p.isAlive()) continue;
        const PlayerId pid = p.uid;

        if (p.powers().has(PowerId::NextTurnBlock)) {
            const int ntb = p.powers().get(PowerId::NextTurnBlock);
            p.powers().remove(PowerId::NextTurnBlock);
            actions_.emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), ntb, pid);
        }
        if (p.powers().has(PowerId::DemonForm)) {
            actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Strength,
                                                     p.powers().get(PowerId::DemonForm), false, pid);
        }
        if (p.powers().has(PowerId::NoxiousFumes)) {
            const int fumes = p.powers().get(PowerId::NoxiousFumes);
            for (const auto& m : monsters_) {
                if (m.isAlive()) {
                    actions_.emplaceBottom<ApplyPoisonAction>(m.uid, fumes, false, pid);
                }
            }
        }
        if (p.powers().has(PowerId::InfiniteBlades)) {
            actions_.emplaceBottom<AddTempCardAction>("shiv", PileDestination::Hand, false,
                                                      p.powers().get(PowerId::InfiniteBlades), pid);
        }
        if (p.powers().has(PowerId::Reanimate)) {
            const int rAmt = p.powers().get(PowerId::Reanimate);
            actions_.emplaceBottom<SummonOstyAction>(rAmt, pid);
            actions_.emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), rAmt, pid);
        }
        if (p.powers().has(PowerId::NextTurnStars)) {
            const int nts = p.powers().get(PowerId::NextTurnStars);
            p.powers().remove(PowerId::NextTurnStars);
            bus_.publish(PowerChangedEvent{true, MonsterInstanceId::invalid(), PowerId::NextTurnStars, 0, -nts, pid});
            actions_.emplaceBottom<GainStarsAction>(nts, pid);
        }
        if (p.powers().has(PowerId::Furnace)) {
            actions_.emplaceBottom<ForgeAction>(p.powers().get(PowerId::Furnace), pid);
        }
        if (p.powers().has(PowerId::Genesis)) {
            actions_.emplaceBottom<GainStarsAction>(p.powers().get(PowerId::Genesis), pid);
        }
        if (p.powers().has(PowerId::LichForm)) {
            const int lf = p.powers().get(PowerId::LichForm);
            actions_.emplaceBottom<SummonOstyAction>(4, pid);
            for (const auto& m : monsters_) {
                if (m.isAlive()) {
                    actions_.emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Doom, lf, false, pid);
                }
            }
        }
        if (p.powers().has(PowerId::StarEmperor)) {
            const int se = p.powers().get(PowerId::StarEmperor);
            actions_.emplaceBottom<GainStarsAction>(1, pid);
            actions_.emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), se, pid);
            actions_.emplaceBottom<DrawCardsAction>(1, pid);
        }

        int drawCount = 5;
        if (turnNumber_ == 1 && p.hasRelic("big_mushroom")) {
            drawCount = std::max(1, drawCount - 2);
            bus_.publish(RelicTriggeredEvent{"big_mushroom", pid});
        }
        if (p.powers().has(PowerId::NextTurnDraw)) {
            drawCount += p.powers().get(PowerId::NextTurnDraw);
            p.powers().remove(PowerId::NextTurnDraw);
            bus_.publish(PowerChangedEvent{true, MonsterInstanceId::invalid(), PowerId::NextTurnDraw, 0, -1, pid});
        }
        actions_.emplaceBottom<DrawCardsAction>(drawCount, pid);
    }

    RelicHooks::onPlayerTurnStart(*this, turnNumber_);
    fsm_.transitionTo(CombatPhase::PlayerInput);
}

int CombatEngine::effectiveCardCost(const CardInstance& card) const {
    return effectiveCardCostFor(player(), card);
}

int CombatEngine::effectiveCardCostFor(const Player& p, const CardInstance& card) const {
    int c = card.cost();
    if (card.defId == "sovereign_blade" && p.powers().has(PowerId::SeekingEdge) && c > 0) {
        c = std::max(0, c - 1);
    }
    return c;
}

TargetType CombatEngine::effectiveCardTarget(const CardInstance& card) const {
    return effectiveCardTargetFor(player(), card);
}

TargetType CombatEngine::effectiveCardTargetFor(const Player& p, const CardInstance& card) const {
    const auto* d = card.def();
    if (!d) return TargetType::None;
    if (card.defId == "sovereign_blade" && p.powers().has(PowerId::SeekingEdge)) {
        return TargetType::AllEnemies;
    }
    return d->target;
}

bool CombatEngine::isRestrictedByRinging(PlayerId actorId) const noexcept {
    const PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->player) return false;
    return s->player->powers().has(PowerId::Ringing) && s->cardsPlayedThisTurn >= 1;
}

bool CombatEngine::isRestrictedByVelvetChoker(PlayerId actorId) const noexcept {
    const PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->player) return false;
    return s->player->hasRelic("velvet_choker") && s->cardsPlayedThisTurn >= 6;
}

int CombatEngine::cardsPlayedThisTurn(PlayerId actorId) const noexcept {
    const PlayerCombatSlot* s = slotFor(actorId);
    return s ? s->cardsPlayedThisTurn : 0;
}

bool CombatEngine::canPlayCard(CardInstanceId cardUid, MonsterInstanceId target, std::string* outReason) const {
    return canPlayCardAs(slots_[0].player->uid, cardUid, target, PlayerId::invalid(), outReason);
}

bool CombatEngine::canSelectCardAs(PlayerId actorId,
                                   CardInstanceId cardUid,
                                   std::string* outReason) const {
    if (isCombatOver()) {
        if (outReason) *outReason = "战斗已结束";
        return false;
    }
    const PlayerCombatSlot* slot = slotFor(actorId);
    if (!slot || !slot->player || !slot->player->isAlive()) {
        if (outReason) *outReason = "该玩家已倒地，无法行动";
        return false;
    }
    if (slot->pendingChoice.active) {
        if (outReason) *outReason = "请先完成当前卡牌选择！";
        return false;
    }
    if (hasAnyPendingCardChoice()) {
        const Player* waiter = findPlayer(pendingCardChoicePlayer());
        if (outReason) *outReason = "等待队友 [" + (waiter ? waiter->name() : std::string("队友")) + "] 选择卡牌中...";
        return false;
    }
    if (slot->turnForcedEnded) {
        if (outReason) *outReason = "时间扭曲触发：本回合已强制结束，无法继续出牌！";
        return false;
    }
    if (slot->turnEnded) {
        if (outReason) *outReason = "你已结束回合，点击「取消结束」后可继续出牌！";
        return false;
    }
    if (fsm_.currentState() != CombatPhase::PlayerInput && fsm_.currentState() != CombatPhase::ResolvingActions) {
        if (outReason) *outReason = "当前不是玩家回合！";
        return false;
    }
    if (isRestrictedByRinging(actorId)) {
        if (outReason) *outReason = "耳鸣状态：本回合最多只能打出 1 张牌！";
        return false;
    }
    if (isRestrictedByVelvetChoker(actorId)) {
        if (outReason) *outReason = "天鹅绒颈圈：每回合最多只能打出 6 张牌！";
        return false;
    }
    const CardInstance* card = findCardInHand(actorId, cardUid);
    if (!card) {
        if (outReason) *outReason = "手牌中未找到该卡牌";
        return false;
    }
    if (!card->isPlayableType()) {
        if (outReason) *outReason = "状态/诅咒牌无法打出！";
        return false;
    }
    const Player& p = *slot->player;
    const int c = effectiveCardCostFor(p, *card);
    if (!card->isXCost() && p.energy < c) {
        if (outReason) *outReason = "能量不足！（需要 " + std::to_string(c) + " 点）";
        return false;
    }
    const int sCost = card->starCost();
    if (sCost > 0 && p.stars < sCost) {
        if (outReason) *outReason = "星辰不足！（需要 " + std::to_string(sCost) + " 颗）";
        return false;
    }
    return true;
}

bool CombatEngine::canPlayCardAs(PlayerId actorId,
                                 CardInstanceId cardUid,
                                 MonsterInstanceId target,
                                 PlayerId,
                                 std::string* outReason) const {
    if (isCombatOver()) {
        if (outReason) *outReason = "战斗已结束";
        return false;
    }
    const PlayerCombatSlot* slot = slotFor(actorId);
    if (!slot || !slot->player || !slot->player->isAlive()) {
        if (outReason) *outReason = "该玩家无法行动";
        return false;
    }
    if (slot->pendingChoice.active) {
        if (outReason) *outReason = "请先完成当前卡牌选择";
        return false;
    }
    if (slot->turnEnded) {
        if (outReason) *outReason = "你已结束本回合操作";
        return false;
    }
    if (fsm_.currentState() != CombatPhase::PlayerInput && fsm_.currentState() != CombatPhase::ResolvingActions) {
        if (outReason) *outReason = "当前不是玩家回合";
        return false;
    }
    if (!actions_.isIdle()) {
        if (outReason) *outReason = "动作正在结算中";
        return false;
    }
    if (isRestrictedByRinging(actorId)) {
        if (outReason) *outReason = "耳鸣状态：本回合最多只能打出 1 张牌";
        return false;
    }
    if (slot->player->hasRelic("velvet_choker") && slot->cardsPlayedThisTurn >= 6) {
        if (outReason) *outReason = "天鹅绒颈圈：每回合最多只能打出 6 张牌";
        return false;
    }
    const CardInstance* card = findCardInHand(actorId, cardUid);
    if (!card) {
        if (outReason) *outReason = "手牌中未找到该卡牌";
        return false;
    }
    if (!card->isPlayableType()) {
        if (outReason) *outReason = "此牌无法打出";
        return false;
    }
    const Player& p = *slot->player;
    const int c = effectiveCardCostFor(p, *card);
    if (!card->isXCost() && p.energy < c) {
        if (outReason) *outReason = "能量不足！（需要 " + std::to_string(c) + " 点）";
        return false;
    }
    const int sCost = card->starCost();
    if (sCost > 0 && p.stars < sCost) {
        if (outReason) *outReason = "星辰不足！（需要 " + std::to_string(sCost) + " 颗）";
        return false;
    }
    if (effectiveCardTargetFor(p, *card) == TargetType::SingleEnemy) {
        const Monster* m = findMonster(target);
        if (!m || !m->isAlive()) {
            if (outReason) *outReason = "请选择有效目标敌人";
            return false;
        }
    }
    return true;
}

bool CombatEngine::playCard(CardInstanceId cardUid, MonsterInstanceId target) {
    return playCardAs(slots_[0].player->uid, cardUid, target, PlayerId::invalid());
}

bool CombatEngine::playCardAs(PlayerId actorId,
                              CardInstanceId cardUid,
                              MonsterInstanceId target,
                              PlayerId targetAlly) {
    if (!canPlayCardAs(actorId, cardUid, target, targetAlly)) {
        return false;
    }
    PlayerCombatSlot* slotPtr = slotFor(actorId);
    if (!slotPtr) return false;
    PlayerCombatSlot& slot = *slotPtr;
    Player& p = *slot.player;

    auto it = std::find_if(slot.hand.begin(), slot.hand.end(),
                           [cardUid](const CardInstance& c) { return c.uid == cardUid; });
    if (it == slot.hand.end()) return false;

    slot.inFlightCard = std::move(*it);
    slot.hand.erase(it);
    CardInstance& card = *slot.inFlightCard;

    const auto* def = card.def();
    if (!def) {
        slot.inFlightCard.reset();
        return false;
    }

    int xValue = 0;
    if (card.isXCost()) {
        xValue = p.energy;
        p.energy = 0;
    } else {
        p.energy = std::max(0, p.energy - effectiveCardCostFor(p, card));
    }
    bus_.publish(EnergyChangedEvent{p.energy, p.maxEnergy, p.uid});

    const int spentStars = card.starCost();
    if (spentStars > 0) {
        p.stars = std::max(0, p.stars - spentStars);
        bus_.publish(StarChangedEvent{p.stars, p.uid});
        if (p.powers().has(PowerId::ChildOfStars)) {
            const int cosBlk = spentStars * p.powers().get(PowerId::ChildOfStars);
            actions_.emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), cosBlk, p.uid);
        }
    }

    slot.cardsPlayedThisTurn += 1;
    slot.inFlightIsAttack = (def->type == CardType::Attack);
    if (slot.inFlightIsAttack) {
        p.attacksPlayedThisTurn += 1;
    }
    slot.inFlightIsPower = (def->type == CardType::Power);
    slot.inFlightTarget = target;
    slot.inFlightTargetAlly = targetAlly;
    bus_.publish(CardPlayedEvent{card.uid, card.defId, target, card.isExhaust(), def->type,
                                def->target == TargetType::AllEnemies, p.uid});

    // Gremlin Nob Enrage triggers whenever a Skill is played!
    if (def->type == CardType::Skill) {
        for (const auto& m : monsters_) {
            if (m.isAlive() && m.powers().has(PowerId::Enrage)) {
                const int enrageAmt = m.powers().get(PowerId::Enrage);
                actions_.emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Strength, enrageAmt, false);
            }
        }
    }

    // Awakened One Curiosity triggers whenever a Power card is played!
    if (def->type == CardType::Power) {
        for (const auto& m : monsters_) {
            if (m.isAlive() && m.powers().has(PowerId::Curiosity)) {
                const int curAmt = m.powers().get(PowerId::Curiosity);
                actions_.emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Strength, curAmt, false);
            }
        }
    }

    // Chosen Hex shuffles Dazed when playing non-Attack cards!
    if (def->type != CardType::Attack && p.powers().has(PowerId::Hex)) {
        actions_.emplaceBottom<AddTempCardAction>("dazed", PileDestination::DrawRandom, false, p.powers().get(PowerId::Hex), p.uid);
    }

    // After Image triggers before card effect (e.g. helps Body Slam)
    if (p.powers().has(PowerId::AfterImage)) {
        actions_.emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), p.powers().get(PowerId::AfterImage), p.uid);
    }

    // Resolve card-specific effects
    const int blk = previewBlockFor(p.uid, card);
    if (blk > 0 && def->customEffects.empty() && !(card.upgraded && !def->upgradedEffects.empty())) {
        actions_.emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), blk, p.uid);
    }

    dispatchCardEffects(slot, card, target, targetAlly, xValue);

    // Thousand Cuts triggers on every played card (Thorns damage after card's own effects)
    if (p.powers().has(PowerId::ThousandCuts)) {
        actions_.emplaceBottom<DamageAllEnemiesAction>(p.powers().get(PowerId::ThousandCuts), false, true,
                                                       DamageType::Thorns, p.uid);
    }

    // Time Eater Time Warp countdown (12 -> 0 triggers +2 Strength and forces turn end)
    for (auto& m : monsters_) {
        if (!m.isAlive() || !m.powers().has(PowerId::TimeWarp)) continue;
        const int left = m.powers().get(PowerId::TimeWarp) - 1;
        if (left <= 0) {
            m.powers().set(PowerId::TimeWarp, 12);
            bus_.publish(PowerChangedEvent{false, m.uid, PowerId::TimeWarp, 12, 11});
            actions_.emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Strength, 2, false);
            slot.turnEnded = true;
            slot.turnForcedEnded = true;
            turnBarrier_.setPlayerReady(p.uid, true);
            bus_.publish(PlayerTurnReadyEvent{p.uid, true});
        } else {
            m.powers().set(PowerId::TimeWarp, left);
            bus_.publish(PowerChangedEvent{false, m.uid, PowerId::TimeWarp, left, -1});
        }
    }

    // Move played card to destination & consume attack-tracking relics AFTER effects/choices resolve
    actions_.emplaceBottom<FinishCardPlayAction>(p.uid);

    const bool startExhausted = card.isExhaust();
    const CardType startType = def->type;
    const bool startAoe = (def->target == TargetType::AllEnemies);
    bus_.publish(CardPlayStartedEvent{card.uid, card.defId, target, startExhausted, startType, startAoe, p.uid});
    bus_.publish(HandChangedEvent{slot.hand.size(), p.uid});
    publishPileCounts(slot);
    return true;
}

bool CombatEngine::dispatchCardEffects(PlayerCombatSlot& slot,
                                       const CardInstance& card,
                                       MonsterInstanceId target,
                                       PlayerId targetAlly,
                                       int xValue) {
    Player& player = *slot.player;
    const PlayerId pid = player.uid;
    const auto* def = card.def();
    const std::string& id = card.defId;
    if (auto customFn = CardEffectRegistry::findEffect(id)) {
        customFn(*this, card, pid, target, targetAlly, xValue);
        return true;
    }
    if (def && (!def->customEffects.empty() || (card.upgraded && !def->upgradedEffects.empty()))) {
        return DeveloperApi::executeDeclarativeCardEffects(*this, card, pid, target, targetAlly, xValue);
    }
    const int blk = previewBlockFor(pid, card);
    const int wristBonus = (def && def->type == CardType::Attack && !card.isXCost() &&
                            effectiveCardCostFor(player, card) == 0 && player.hasRelic("wrist_blade"))
                               ? 4
                               : 0;
    CardInstance& mutableCard = *slot.inFlightCard;
    if (id == "strike_r" || id == "strike_g" || id == "shiv" || id == "slice" || id == "backstab" ||
        id == "carnage" || id == "bludgeon" || id == "dash" || id == "blood_for_blood" ||
        id == "iron_wave") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
    } else if (id == "neutralize" || id == "sucker_punch") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Weak, card.magic(), false, pid);
    } else if (id == "survivor") {
        actions_.emplaceBottom<RequestCardChoiceAction>(CardChoicePurpose::DiscardFromHand, card.choiceRange(1),
                                                          "生存者：选择 {count} 张手牌丢弃", pid);
    } else if (id == "backflip") {
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
    } else if (id == "acrobatics") {
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
        actions_.emplaceBottom<RequestCardChoiceAction>(CardChoicePurpose::DiscardFromHand, card.choiceRange(1),
                                                          "杂技：选择 {count} 张手牌丢弃", pid);
    } else if (id == "bane") {
        const Monster* m = findMonster(target);
        const int dmg = previewDamageFor(pid, card, m);
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<BaneSecondHitAction>(target, card.baseDamage(), pid, wristBonus);
    } else if (id == "blade_dance" || id == "cloak_and_dagger") {
        actions_.emplaceBottom<AddTempCardAction>("shiv", PileDestination::Hand, false, card.magic(), pid);
    } else if (id == "dagger_spray") {
        actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), false, false, DamageType::Normal, pid, wristBonus);
        actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), false, false, DamageType::Normal, pid, wristBonus);
    } else if (id == "dagger_throw") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<DrawCardsAction>(1, pid);
        actions_.emplaceBottom<RequestCardChoiceAction>(CardChoicePurpose::DiscardFromHand, card.choiceRange(1),
                                                          "投掷匕首：选择 {count} 张手牌丢弃", pid);
    } else if (id == "deadly_poison") {
        actions_.emplaceBottom<ApplyPoisonAction>(target, card.magic(), false, pid);
    } else if (id == "dodge_and_roll") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::NextTurnBlock, blk, false, pid);
    } else if (id == "flying_knee") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::NextTurnEnergy, card.magic(), false, pid);
    } else if (id == "piercing_wail") {
        actions_.emplaceBottom<PiercingWailAction>(card.magic(), pid);
    } else if (id == "poisoned_stab") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<ApplyPoisonAction>(target, card.magic(), false, pid);
    } else if (id == "prepared") {
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
        actions_.emplaceBottom<RequestCardChoiceAction>(
            CardChoicePurpose::DiscardFromHand, card.choiceRange(card.magic()),
            card.displayName() + "：选择 {count} 张手牌丢弃", pid);
    } else if (id == "quick_slash") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
    } else if (id == "accuracy") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Accuracy, card.magic(), false, pid);
    } else if (id == "blur") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Blur, card.magic(), false, pid);
    } else if (id == "bouncing_flask") {
        for (int i = 0; i < card.magic(); ++i) {
            actions_.emplaceBottom<ApplyPoisonAction>(MonsterInstanceId::invalid(), 3, true, pid);
        }
    } else if (id == "catalyst") {
        const Monster* m = findMonster(target);
        if (m && m->powers().has(PowerId::Poison)) {
            const int curPoison = m->powers().get(PowerId::Poison);
            const int addAmt = curPoison * std::max(1, card.magic() - 1);
            actions_.emplaceBottom<ApplyPoisonAction>(target, addAmt, false, pid);
        }
    } else if (id == "footwork") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Dexterity, card.magic(), false, pid);
    } else if (id == "infinite_blades") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::InfiniteBlades, card.magic(), false, pid);
    } else if (id == "leg_sweep") {
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Weak, card.magic(), false, pid);
    } else if (id == "noxious_fumes") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::NoxiousFumes, card.magic(), false, pid);
    } else if (id == "predator") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::NextTurnDraw, card.magic(), false, pid);
    } else if (id == "skewer") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        for (int i = 0; i < xValue; ++i) {
            actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        }
    } else if (id == "sneaky_strike") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        if (slot.discardedThisTurn) {
            actions_.emplaceBottom<GainEnergyAction>(card.magic(), pid);
        }
    } else if (id == "adrenaline") {
        actions_.emplaceBottom<GainEnergyAction>(card.magic(), pid);
        actions_.emplaceBottom<DrawCardsAction>(2, pid);
    } else if (id == "after_image") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::AfterImage, card.magic(), false, pid);
    } else if (id == "die_die_die") {
        actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), false, false, DamageType::Normal, pid, wristBonus);
    } else if (id == "envenom") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Envenom, card.magic(), false, pid);
    } else if (id == "glass_knife") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        const int rawBase = card.upgraded ? def->upgradedDamage : def->damage;
        mutableCard.combatDamageBonus = std::max(-rawBase, mutableCard.combatDamageBonus - card.magic());
    } else if (id == "alchemize") {
        const auto& pots = ContentDatabase::instance().allPotions();
        auto freeSlot = std::find_if(player.potions.begin(), player.potions.end(), [](const auto& potion) { return potion.defId.empty(); });
        if (!pots.empty() && (freeSlot != player.potions.end() || static_cast<int>(player.potions.size()) < player.maxPotionSlots)) {
            const int pidx = rng_.stream(RngChannel::Potion).nextInt(0, static_cast<int>(pots.size()) - 1);
            const std::string& potId = pots[static_cast<std::size_t>(pidx)].id;
            if (freeSlot == player.potions.end()) player.potions.push_back(PotionInstance{potId});
            else freeSlot->defId = potId;
        }
    } else if (id == "terror") {
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Vulnerable, card.magic(), false, pid);
    } else if (id == "caltrops") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Thorns, card.magic(), false, pid);
    } else if (id == "malaise") {
        const int xAmt = xValue + card.magic();
        if (xAmt > 0) {
            actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Weak, xAmt, false, pid);
            actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Strength, -xAmt, false, pid);
        }
    } else if (id == "thousand_cuts") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::ThousandCuts, card.magic(), false, pid);
    }
    // --- Ironclad ---
    if (id == "bash") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Vulnerable, card.magic(), false, pid);
    } else if (id == "anger") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<AddTempCardAction>("anger", PileDestination::Discard, card.upgraded, 1, pid);
    } else if (id == "cleave") {
        actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), false, false, DamageType::Normal, pid, wristBonus);
    } else if (id == "clothesline") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Weak, card.magic(), false, pid);
    } else if (id == "headbutt") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<RequestCardChoiceAction>(CardChoicePurpose::PutDiscardOnDrawTop, card.choiceRange(1),
                                                          "头槌：选择弃牌堆中 {count} 张牌放到抽牌堆顶", pid);
    } else if (id == "heavy_blade") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
    } else if (id == "perfected_strike") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
    } else if (id == "pommel_strike") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
    } else if (id == "sword_boomerang") {
        for (int i = 0; i < card.magic(); ++i) {
            actions_.emplaceBottom<RandomEnemyDamageAction>(card.baseDamage(), pid, wristBonus);
        }
    } else if (id == "twin_strike") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
    } else if (id == "wild_strike") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<AddTempCardAction>("wound", PileDestination::DrawRandom, false, 1, pid);
    } else if (id == "body_slam") {
        actions_.emplaceBottom<BodySlamAction>(target, effectiveCardCostFor(player, card) == 0, pid);
    } else if (id == "armaments") {
        if (card.upgraded) {
            actions_.emplaceBottom<UpgradeHandAction>(true, pid);
        } else {
            actions_.emplaceBottom<RequestCardChoiceAction>(CardChoicePurpose::UpgradeInHand, card.choiceRange(1),
                                                              "武装：选择 {count} 张手牌升级", pid);
        }
    } else if (id == "flex") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Strength, card.magic(), false, pid);
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::LoseStrengthEot, card.magic(), false, pid);
    } else if (id == "shrug_it_off") {
        actions_.emplaceBottom<DrawCardsAction>(1, pid);
    } else if (id == "true_grit") {
        if (card.upgraded) {
            actions_.emplaceBottom<RequestCardChoiceAction>(CardChoicePurpose::ExhaustFromHand, card.choiceRange(1),
                                                              "坚毅+：选择 {count} 张手牌消耗", pid);
        } else {
            actions_.emplaceBottom<ExhaustRandomHandAction>(1, pid);
        }
    } else if (id == "warcry") {
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
        actions_.emplaceBottom<RequestCardChoiceAction>(CardChoicePurpose::PutHandOnDrawTop, card.choiceRange(1),
                                                          "战吼：选择 {count} 张手牌放到抽牌堆顶", pid);
    } else if (id == "hemokinesis") {
        actions_.emplaceBottom<DamageAction>(MonsterInstanceId::invalid(), card.magic(), DamageType::HpLoss, true, true, MonsterInstanceId::invalid(), pid);
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
    } else if (id == "rampage") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        mutableCard.combatDamageBonus += card.magic();
    } else if (id == "uppercut") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Weak, card.magic(), false, pid);
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Vulnerable, card.magic(), false, pid);
    } else if (id == "whirlwind") {
        for (int i = 0; i < xValue; ++i) {
            actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), false, false, DamageType::Normal, pid);
        }
    } else if (id == "battle_trance") {
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::NoDraw, 1, false, pid);
    } else if (id == "disarm") {
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Strength, -card.magic(), false, pid);
    } else if (id == "entrench") {
        actions_.emplaceBottom<EntrenchAction>(pid);
    } else if (id == "flame_barrier") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::FlameBarrier, card.magic(), false, pid);
    } else if (id == "power_through") {
        actions_.emplaceBottom<AddTempCardAction>("wound", PileDestination::Hand, false, 2, pid);
    } else if (id == "seeing_red") {
        actions_.emplaceBottom<GainEnergyAction>(2, pid);
    } else if (id == "shockwave") {
        for (const auto& m : monsters_) {
            if (m.isAlive()) {
                actions_.emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Weak, card.magic(), false, pid);
                actions_.emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Vulnerable, card.magic(), false, pid);
            }
        }
    } else if (id == "spot_weakness") {
        const Monster* m = findMonster(target);
        if (m && m->isAlive() && m->intent.baseDamage > 0) {
            actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Strength, card.magic(), false, pid);
        }
    } else if (id == "combust") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Combust, card.magic(), false, pid);
    } else if (id == "dark_embrace") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::DarkEmbrace, card.magic(), false, pid);
    } else if (id == "feel_no_pain") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::FeelNoPain, card.magic(), false, pid);
    } else if (id == "inflame") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Strength, card.magic(), false, pid);
    } else if (id == "metallicize") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Metallicize, card.magic(), false, pid);
    } else if (id == "feed") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<FeedCheckAction>(target, card.magic(), pid);
    } else if (id == "reaper") {
        actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), true, false, DamageType::Normal, pid, wristBonus);
    } else if (id == "limit_break") {
        const int curStr = player.powers().get(PowerId::Strength);
        if (curStr > 0) {
            actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Strength, curStr, false, pid);
        }
    } else if (id == "offering") {
        actions_.emplaceBottom<DamageAction>(MonsterInstanceId::invalid(), 6, DamageType::HpLoss, true, true, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<GainEnergyAction>(2, pid);
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
    } else if (id == "barricade") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Barricade, 1, false, pid);
    } else if (id == "demon_form") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::DemonForm, card.magic(), false, pid);
    }
    // --- Necrobinder ---
    if (id == "strike_n" || id == "defile") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
    } else if (id == "defend_n") {
        // Block handled above
    } else if (id == "bodyguard" || id == "pull_aggro") {
        actions_.emplaceBottom<SummonOstyAction>(card.magic(), pid);
    } else if (id == "legion_of_bone") {
        for (Player* ally : livingPlayers()) {
            actions_.emplaceBottom<SummonOstyAction>(card.magic(), ally->uid);
        }
    } else if (id == "unleash") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        if (player.hasRelic("bone_flute")) {
            actions_.emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), 3, pid);
            bus_.publish(RelicTriggeredEvent{"bone_flute", pid});
        }
    } else if (id == "soul") {
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
        if (player.powers().has(PowerId::Haunt)) {
            actions_.emplaceBottom<DamageAllEnemiesAction>(player.powers().get(PowerId::Haunt), false, true, DamageType::Thorns, pid);
        }
    } else if (id == "scourge") {
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Doom, card.magic(), false, pid);
        actions_.emplaceBottom<DrawCardsAction>(1, pid);
    } else if (id == "siphon_soul") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<AddTempCardAction>("soul", PileDestination::Hand, false, card.magic(), pid);
    } else if (id == "bone_wall" || id == "osty_guard") {
        actions_.emplaceBottom<SummonOstyAction>(card.magic(), pid);
    } else if (id == "hex_bolt") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Doom, card.magic(), false, pid);
    } else if (id == "grave_dig") {
        actions_.emplaceBottom<AddTempCardAction>("soul", PileDestination::DrawTop, false, card.magic(), pid);
    } else if (id == "rattle_strike") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        for (int i = 0; i < card.magic(); ++i) {
            actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        }
        if (player.hasRelic("bone_flute")) {
            actions_.emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), 3, pid);
            bus_.publish(RelicTriggeredEvent{"bone_flute", pid});
        }
    } else if (id == "severance") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<AddTempCardAction>("soul", PileDestination::DrawRandom, false, card.magic(), pid);
    } else if (id == "dirge") {
        for (int i = 0; i < xValue; ++i) {
            actions_.emplaceBottom<SummonOstyAction>(card.magic(), pid);
            actions_.emplaceBottom<AddTempCardAction>("soul", PileDestination::DrawRandom, false, 1, pid);
        }
    } else if (id == "death_knell") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Doom, card.magic(), false, pid);
    } else if (id == "dread_aura") {
        for (const auto& m : monsters_) {
            if (m.isAlive()) {
                actions_.emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Weak, card.magic(), false, pid);
                actions_.emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Doom, 5, false, pid);
            }
        }
    } else if (id == "bone_armor") {
        if (player.ostyHp > 0) {
            actions_.emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), player.ostyHp, pid);
        }
        actions_.emplaceBottom<SummonOstyAction>(card.magic(), pid);
    } else if (id == "soul_harvest") {
        actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), false, false, DamageType::Normal, pid, wristBonus);
        actions_.emplaceBottom<AddTempCardAction>("soul", PileDestination::Discard, false, card.magic(), pid);
    } else if (id == "wither_curse") {
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Weak, card.magic(), false, pid);
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Vulnerable, card.magic(), false, pid);
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Doom, 8, false, pid);
    } else if (id == "crypt_pact") {
        actions_.emplaceBottom<DamageAction>(MonsterInstanceId::invalid(), 4, DamageType::HpLoss, true, true, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<GainEnergyAction>(2, pid);
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
    } else if (id == "seance") {
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
        actions_.emplaceBottom<AddTempCardAction>("soul", PileDestination::Hand, false, 2, pid);
    } else if (id == "haunt") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Haunt, card.magic(), false, pid);
    } else if (id == "eradicate") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        for (int i = 0; i < xValue; ++i) {
            actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
            actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Doom, card.magic(), false, pid);
        }
    } else if (id == "lich_form") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::LichForm, card.magic(), false, pid);
    } else if (id == "judgment_day") {
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Doom, card.magic(), false, pid);
        actions_.emplaceBottom<DoomCheckAction>(target);
    } else if (id == "blight_strike" || id == "reap_doom") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Doom, card.magic(), false, pid);
    } else if (id == "grave_ward") {
        actions_.emplaceBottom<AddTempCardAction>("soul", PileDestination::Discard, false, card.magic(), pid);
    } else if (id == "bone_shards") {
        actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), false, false, DamageType::Normal, pid, wristBonus);
        actions_.emplaceBottom<SummonOstyAction>(card.magic(), pid);
    } else if (id == "glimpse_beyond") {
        actions_.emplaceBottom<AddTempCardAction>("soul", PileDestination::DrawRandom, false, card.magic(), pid);
    } else if (id == "no_escape") {
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Doom, card.magic(), false, pid);
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Weak, 1, false, pid);
    } else if (id == "banshee_cry") {
        for (const auto& m : monsters_) {
            if (m.isAlive()) {
                actions_.emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Weak, card.upgraded ? 3 : 2, false, pid);
                actions_.emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Doom, card.magic(), false, pid);
            }
        }
    } else if (id == "end_of_days") {
        for (const auto& m : monsters_) {
            if (m.isAlive()) {
                actions_.emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Doom, card.magic(), false, pid);
            }
        }
    } else if (id == "reanimate") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Reanimate, card.magic(), false, pid);
    } else if (id == "soul_storm") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
    }
    // --- Regent ---
    if (id == "strike_reg") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
    } else if (id == "defend_reg") {
        // Block handled above
    } else if (id == "venerate" || id == "gather_light") {
        actions_.emplaceBottom<GainStarsAction>(card.magic(), pid);
    } else if (id == "glow") {
        actions_.emplaceBottom<GainStarsAction>(2, pid);
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
    } else if (id == "falling_star") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Weak, card.magic(), false, pid);
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Vulnerable, card.magic(), false, pid);
    } else if (id == "sovereign_blade") {
        if (player.powers().has(PowerId::SeekingEdge)) {
            actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage() + player.forgeBonus, false, false, DamageType::Normal, pid, wristBonus);
        } else {
            const int dmg = previewDamageFor(pid, card, findMonster(target));
            actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        }
    } else if (id == "solar_strike") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<GainStarsAction>(card.magic(), pid);
    } else if (id == "star_forge") {
        actions_.emplaceBottom<ForgeAction>(card.magic(), pid);
    } else if (id == "astral_pulse") {
        actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), false, false, DamageType::Normal, pid, wristBonus);
    } else if (id == "reflect") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Thorns, card.magic(), false, pid);
    } else if (id == "summon_forth") {
        actions_.emplaceBottom<ForgeAction>(card.magic(), pid);
        actions_.emplaceBottom<SummonForthAction>(pid);
    } else if (id == "comet") {
        actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), false, false, DamageType::Normal, pid, wristBonus);
        for (const auto& m : monsters_) {
            if (m.isAlive()) {
                actions_.emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Vulnerable, card.magic(), false, pid);
            }
        }
    } else if (id == "royal_gamble") {
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
        actions_.emplaceBottom<GainStarsAction>(card.magic(), pid);
    } else if (id == "child_of_stars") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::ChildOfStars, card.magic(), false, pid);
    } else if (id == "seeking_edge") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::SeekingEdge, 1, false, pid);
        actions_.emplaceBottom<ForgeAction>(card.magic(), pid);
    } else if (id == "conqueror") {
        actions_.emplaceBottom<ForgeAction>(card.magic(), pid);
        actions_.emplaceBottom<DoubleForgeAction>(pid);
    } else if (id == "big_bang") {
        actions_.emplaceBottom<GainEnergyAction>(1, pid);
        actions_.emplaceBottom<GainStarsAction>(card.upgraded ? 2 : 1, pid);
        actions_.emplaceBottom<ForgeAction>(card.upgraded ? 8 : 5, pid);
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
    } else if (id == "hidden_cache") {
        actions_.emplaceBottom<GainStarsAction>(1, pid);
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::NextTurnStars, card.magic(), false, pid);
    } else if (id == "starlight_slash") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
    } else if (id == "royal_guard") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::NextTurnStars, card.magic(), false, pid);
    } else if (id == "cosmic_lance") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<ForgeAction>(card.magic(), pid);
    } else if (id == "gleam") {
        actions_.emplaceBottom<GainStarsAction>(card.magic(), pid);
    } else if (id == "polish_blade") {
        actions_.emplaceBottom<ForgeAction>(card.magic(), pid);
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::NextTurnStars, 1, false, pid);
    } else if (id == "stardust_dart") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<GainStarsAction>(card.magic(), pid);
    } else if (id == "furnace") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Furnace, card.magic(), false, pid);
    } else if (id == "radiate") {
        const int hits = std::max(0, player.starsGainedThisTurn);
        for (int i = 0; i < hits; ++i) {
            actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), false, false, DamageType::Normal, pid, wristBonus);
        }
    } else if (id == "monologue") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Strength, card.magic(), false, pid);
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::LoseStrengthEot, card.magic(), false, pid);
        actions_.emplaceBottom<GainStarsAction>(1, pid);
    } else if (id == "astral_aegis") {
        actions_.emplaceBottom<ForgeAction>(card.magic(), pid);
        actions_.emplaceBottom<GainStarsAction>(2, pid);
    } else if (id == "nebula_surge") {
        actions_.emplaceBottom<GainEnergyAction>(2, pid);
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
    } else if (id == "meteor_shower") {
        actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), false, false, DamageType::Normal, pid, wristBonus);
        for (const auto& m : monsters_) {
            if (m.isAlive()) {
                actions_.emplaceBottom<ApplyPowerAction>(false, m.uid, PowerId::Weak, card.magic(), false, pid);
            }
        }
    } else if (id == "crown_decree") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::NextTurnDraw, card.magic(), false, pid);
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::NextTurnStars, 1, false, pid);
    } else if (id == "orbit_strike") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        for (int i = 0; i < card.magic(); ++i) {
            actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        }
    } else if (id == "genesis") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Genesis, card.magic(), false, pid);
    } else if (id == "supernova") {
        actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), false, false, DamageType::Normal, pid, wristBonus);
    } else if (id == "celestial_anvil") {
        actions_.emplaceBottom<ForgeAction>(card.magic(), pid);
        actions_.emplaceBottom<SummonForthAction>(pid);
    } else if (id == "star_emperor") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::StarEmperor, card.magic(), false, pid);
    } else if (id == "eclipse_blade") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
    }
    // --- Colorless (16 cards) ---
    if (id == "flash_of_steel") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
    } else if (id == "finesse") {
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
    } else if (id == "good_instincts" || id == "defend_c") {
        // Block handled above
    } else if (id == "swift_strike" || id == "mind_blast") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
    } else if (id == "blind") {
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Weak, card.magic(), false, pid);
    } else if (id == "trip") {
        actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Vulnerable, card.magic(), false, pid);
    } else if (id == "dramatic_entrance") {
        actions_.emplaceBottom<DamageAllEnemiesAction>(card.baseDamage(), false, false, DamageType::Normal, pid, wristBonus);
    } else if (id == "dark_shackles") {
        actions_.emplaceBottom<TempStrengthDownAction>(target, card.magic(), pid);
    } else if (id == "panacea") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Artifact, card.magic(), false, pid);
    } else if (id == "bandage_up") {
        actions_.emplaceBottom<HealAction>(true, MonsterInstanceId::invalid(), card.magic(), pid);
    } else if (id == "apotheosis") {
        actions_.emplaceBottom<UpgradeAllCombatCardsAction>(pid);
    } else if (id == "master_of_strategy") {
        actions_.emplaceBottom<DrawCardsAction>(card.magic(), pid);
    } else if (id == "hand_of_greed") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
        actions_.emplaceBottom<HandOfGreedCheckAction>(target, card.magic(), pid);
    } else if (id == "sadistic_nature") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::SadisticNature, card.magic(), false, pid);
    } else if (id == "discovery") {
        for (int i = 0; i < card.magic(); ++i) {
            addDiscoveryCard(true, pid);
        }
    }
    // --- STS2 Co-op Multiplayer Cards ---
    if (id == "gang_up") {
        const int dmg = previewDamageFor(pid, card, findMonster(target));
        actions_.emplaceBottom<DamageAction>(target, dmg, DamageType::Normal, true, false, MonsterInstanceId::invalid(), pid);
    } else if (id == "beacon_of_hope") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::BeaconOfHope, card.magic(), false, pid);
    } else if (id == "coop_tank") {
        actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Tank, card.magic(), false, pid);
    } else if (id == "coop_flanking") {
        if (Monster* fm = findMonster(target)) {
            fm->flankingSource = pid;
            actions_.emplaceBottom<ApplyPowerAction>(false, target, PowerId::Flanking, card.magic(), false, pid);
        }
    }

    return true;
}

bool CombatEngine::usePotion(int slotIndex, MonsterInstanceId target) {
    return usePotionAs(slots_[0].player->uid, slotIndex, target, PlayerId::invalid());
}

bool CombatEngine::usePotionAs(PlayerId actorId,
                               int slotIndex,
                               MonsterInstanceId target,
                               PlayerId targetAlly) {
    if (isCombatOver() || hasPendingCardChoice(actorId) || isPlayerTurnReady(actorId) ||
        fsm_.currentState() != CombatPhase::PlayerInput) {
        return false;
    }
    Player* actor = findPlayer(actorId);
    if (!actor || !actor->isAlive()) return false;
    if (slotIndex < 0 || slotIndex >= static_cast<int>(actor->potions.size())) return false;
    const std::string pid = actor->potions[static_cast<std::size_t>(slotIndex)].defId;
    const PlayerId resolvedAlly = targetAlly.isValid() ? targetAlly : actorId;
    if (!PotionExecutor::useInCombat(*this, pid, target, actorId, resolvedAlly)) {
        return false;
    }
    if (stablePotionSlots_) actor->potions[slotIndex].defId.clear();
    else actor->potions.erase(actor->potions.begin() + slotIndex);
    bus_.publish(PotionUsedEvent{slotIndex, pid, actorId});
    return true;
}

bool CombatEngine::endPlayerTurn() {
    return endPlayerTurnAs(slots_[0].player->uid);
}

bool CombatEngine::endPlayerTurnAs(PlayerId actorId) {
    return setPlayerTurnReady(actorId, true);
}

bool CombatEngine::setPlayerTurnReady(PlayerId actorId, bool ready) {
    if (isCombatOver()) return false;
    const CombatPhase curPhase = fsm_.currentState();
    if (curPhase != CombatPhase::PlayerInput && curPhase != CombatPhase::WaitingForCardChoice) {
        return false;
    }
    PlayerCombatSlot* slot = slotFor(actorId);
    if (!slot || !slot->player || !slot->player->isAlive() || slot->pendingChoice.active) {
        return false;
    }
    if (!ready && slot->turnForcedEnded) {
        return false;
    }
    slot->turnEnded = ready;
    turnBarrier_.setPlayerReady(actorId, ready);
    bus_.publish(PlayerTurnReadyEvent{actorId, ready});
    if (turnBarrier_.allLivingReady() && !hasAnyPendingCardChoice() && actions_.isIdle()) {
        fsm_.transitionTo(CombatPhase::PlayerTurnEnd);
    }
    return true;
}

bool CombatEngine::hasPendingCardChoice(PlayerId actorId) const {
    const PlayerCombatSlot* s = slotFor(actorId);
    return s && s->pendingChoice.active;
}

bool CombatEngine::hasAnyPendingCardChoice() const noexcept {
    for (const auto& s : slots_) {
        if (s.pendingChoice.active) return true;
    }
    return false;
}

PlayerId CombatEngine::pendingCardChoicePlayer() const noexcept {
    for (const auto& s : slots_) {
        if (s.pendingChoice.active && s.player) return s.player->uid;
    }
    return PlayerId::invalid();
}

bool CombatEngine::isPlayerTurnForcedEnded(PlayerId actorId) const {
    const PlayerCombatSlot* s = slotFor(actorId);
    return s && s->turnForcedEnded;
}

const std::vector<CardInstance>& CombatEngine::handOf(PlayerId actorId) const {
    static const std::vector<CardInstance> kEmpty;
    const PlayerCombatSlot* s = slotFor(actorId);
    return s ? s->hand : kEmpty;
}

const std::vector<CardInstance>& CombatEngine::drawPileOf(PlayerId actorId) const {
    static const std::vector<CardInstance> kEmpty;
    const PlayerCombatSlot* s = slotFor(actorId);
    return s ? s->drawPile : kEmpty;
}

const std::vector<CardInstance>& CombatEngine::discardPileOf(PlayerId actorId) const {
    static const std::vector<CardInstance> kEmpty;
    const PlayerCombatSlot* s = slotFor(actorId);
    return s ? s->discardPile : kEmpty;
}

const std::vector<CardInstance>& CombatEngine::exhaustPileOf(PlayerId actorId) const {
    static const std::vector<CardInstance> kEmpty;
    const PlayerCombatSlot* s = slotFor(actorId);
    return s ? s->exhaustPile : kEmpty;
}

const PendingCardChoice& CombatEngine::pendingCardChoiceOf(PlayerId actorId) const {
    static const PendingCardChoice kEmpty;
    const PlayerCombatSlot* s = slotFor(actorId);
    return s ? s->pendingChoice : kEmpty;
}

bool CombatEngine::isPlayerTurnReady(PlayerId actorId) const {
    const PlayerCombatSlot* s = slotFor(actorId);
    return s && s->turnEnded;
}

int CombatEngine::livingPlayerCount() const {
    int c = 0;
    for (const auto& s : slots_) {
        if (s.player && s.player->isAlive()) ++c;
    }
    return c;
}

int CombatEngine::livingReadyCount() const {
    int c = 0;
    for (const auto& s : slots_) {
        if (s.player && s.player->isAlive() && s.turnEnded) ++c;
    }
    return c;
}

std::vector<Player*> CombatEngine::party() const {
    std::vector<Player*> out;
    out.reserve(slots_.size());
    for (const auto& s : slots_) {
        if (s.player) out.push_back(s.player);
    }
    return out;
}

std::vector<Player*> CombatEngine::livingPlayers() const {
    std::vector<Player*> out;
    for (const auto& s : slots_) {
        if (s.player && s.player->isAlive()) out.push_back(s.player);
    }
    return out;
}

Player* CombatEngine::findPlayer(PlayerId id) {
    for (auto& s : slots_) {
        if (s.player && s.player->uid == id) return s.player;
    }
    return nullptr;
}

const Player* CombatEngine::findPlayer(PlayerId id) const {
    for (const auto& s : slots_) {
        if (s.player && s.player->uid == id) return s.player;
    }
    return nullptr;
}

PlayerCombatSlot* CombatEngine::slotFor(PlayerId id) {
    for (auto& s : slots_) {
        if (s.player && s.player->uid == id) return &s;
    }
    return nullptr;
}

const PlayerCombatSlot* CombatEngine::slotFor(PlayerId id) const {
    for (const auto& s : slots_) {
        if (s.player && s.player->uid == id) return &s;
    }
    return nullptr;
}

void CombatEngine::finishPlayerTurn() {
    if (isCombatOver()) return;

    for (auto& s : slots_) {
        Player& p = *s.player;
        if (!p.isAlive()) continue;
        if (p.powers().has(PowerId::Metallicize)) {
            actions_.emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(),
                                                     p.powers().get(PowerId::Metallicize), p.uid);
        }
    }

    RelicHooks::onPlayerTurnEnd(*this);

    for (auto& s : slots_) {
        Player& p = *s.player;
        if (!p.isAlive()) continue;
        const PlayerId pid = p.uid;

        if (p.powers().has(PowerId::Combust)) {
            const int dmg = p.powers().get(PowerId::Combust);
            actions_.emplaceBottom<DamageAction>(MonsterInstanceId::invalid(), 1, DamageType::HpLoss, true, true, MonsterInstanceId::invalid(), pid);
            actions_.emplaceBottom<DamageAllEnemiesAction>(dmg, false, true, DamageType::Thorns, pid);
        }

        if (p.powers().has(PowerId::LoseStrengthEot)) {
            const int loss = p.powers().get(PowerId::LoseStrengthEot);
            p.powers().remove(PowerId::LoseStrengthEot);
            actions_.emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Strength, -loss, false, pid);
        }

        struct EndMoveRec {
            CardInstanceId uid;
            std::string cardId;
            bool upgraded = false;
            CardZone target = CardZone::DiscardPile;
        };
        std::vector<EndMoveRec> endMoves;
        std::vector<CardInstance> retained;
        for (auto& c : s.hand) {
            if (c.defId == "burn") {
                const int burnDmg = c.upgraded ? 4 : 2;
                actions_.emplaceBottom<DamageAction>(MonsterInstanceId::invalid(), burnDmg, DamageType::Thorns, true, true, MonsterInstanceId::invalid(), pid);
            }
            if (c.isRetain() && !c.isEthereal()) {
                retained.push_back(std::move(c));
            } else if (c.isEthereal()) {
                endMoves.push_back(EndMoveRec{c.uid, c.defId, c.upgraded, CardZone::ExhaustPile});
                exhaustCard(std::move(c), pid);
            } else {
                endMoves.push_back(EndMoveRec{c.uid, c.defId, c.upgraded, CardZone::DiscardPile});
                s.discardPile.push_back(std::move(c));
            }
        }
        s.hand = std::move(retained);
        for (auto& c : s.hand) c.tempTurnCost = -1;
        for (auto& c : s.drawPile) c.tempTurnCost = -1;
        for (auto& c : s.discardPile) c.tempTurnCost = -1;
        const int moveTotal = static_cast<int>(endMoves.size());
        for (int mi = 0; mi < moveTotal; ++mi) {
            const auto& rec = endMoves[static_cast<std::size_t>(mi)];
            bus_.publish(CardDiscardedEvent{rec.uid, rec.cardId, rec.upgraded, mi, moveTotal, rec.target, pid});
        }
        bus_.publish(HandChangedEvent{s.hand.size(), pid});
        publishPileCounts(s);

        if (p.powers().has(PowerId::NoDraw)) {
            p.powers().remove(PowerId::NoDraw);
            bus_.publish(PowerChangedEvent{true, MonsterInstanceId::invalid(), PowerId::NoDraw, 0, -1, pid});
        }
        if (p.powers().has(PowerId::Ringing)) {
            p.powers().remove(PowerId::Ringing);
            bus_.publish(PowerChangedEvent{true, MonsterInstanceId::invalid(), PowerId::Ringing, 0, -1, pid});
        }
    }

    fsm_.transitionTo(CombatPhase::EnemyTurn);
}

void CombatEngine::beginEnemyTurn() {
    if (isCombatOver()) return;
    bus_.publish(TurnChangedEvent{turnNumber_, false});

    for (auto& m : monsters_) {
        if (!m.isAlive()) continue;
        actions_.emplaceBottom<EnemyExecuteIntentAction>(m.uid);
    }
    actions_.emplaceBottom<FinishEnemyTurnAction>();
}

void CombatEngine::onAllEnemiesFinishedTurn() {
    if (isCombatOver()) return;
    checkEndOfCombatConditions();
    if (isCombatOver()) return;

    for (auto& s : slots_) {
        Player& p = *s.player;
        if (!p.isAlive()) continue;
        for (PowerId changed : p.powers().tickEndOfRound()) {
            bus_.publish(PowerChangedEvent{true, MonsterInstanceId::invalid(), changed, p.powers().get(changed), -1, p.uid});
        }
    }

    for (auto& m : monsters_) {
        if (m.isAlive()) {
            MonsterAIRegistry::rollIntent(m, player(), rng_.stream(RngChannel::CombatAI));
            bus_.publish(MonsterIntentChangedEvent{m.uid});
        }
    }
    fsm_.transitionTo(CombatPhase::PlayerTurnStart);
}

// Keep disconnected heroes in combat, but never wait for their input.
void CombatEngine::updateParticipation(const std::vector<PlayerId>& offline) {
    std::vector<PlayerId> required;
    for (auto& slot : slots_) {
        const auto id = slot.player->uid;
        slot.offline = std::find(offline.begin(), offline.end(), id) != offline.end();
        if (!slot.offline && slot.player->isAlive()) required.push_back(id);
    }
    turnBarrier_.reset(required);
    for (const auto& slot : slots_)
        if (slot.turnEnded) turnBarrier_.setPlayerReady(slot.player->uid, true);

    for (auto id : offline) {
        if (!hasPendingCardChoice(id)) continue;
        const auto& choice = pendingCardChoiceOf(id);
        std::vector<CardInstanceId> picks;
        for (int i = 0; i < choice.minPick; ++i) picks.push_back(choice.candidates.at(i).uid);
        resolvePendingCardChoiceAs(id, picks);
    }
    flushActions();
    if (phase() == CombatPhase::PlayerInput && !hasAnyPendingCardChoice() &&
        actions_.isIdle() && turnBarrier_.allLivingReady()) {
        fsm_.transitionTo(CombatPhase::PlayerTurnEnd);
        flushActions();
    }
}

void CombatEngine::flushActions() {
    std::size_t steps = 0;
    while (!actions_.isIdle() && phase() != CombatPhase::WaitingForCardChoice && !isCombatOver() && steps < 4096) {
        actions_.stepOne(*this);
        ++steps;
    }
}

bool CombatEngine::stepVisual(float dt) {
    if (hasAnyPendingCardChoice()) {
        return false;
    }
    if (visualWaitTimer_ > 0.0f) {
        visualWaitTimer_ -= dt;
        if (visualWaitTimer_ > 0.0f) {
            return true;
        }
        visualWaitTimer_ = 0.0f;
    }
    if (!actions_.isIdle()) {
        float delay = 0.0f;
        actions_.stepOne(*this, &delay);
        visualWaitTimer_ = delay;
        return true;
    }
    return false;
}

Monster* CombatEngine::findMonster(MonsterInstanceId uid) {
    for (auto& m : monsters_) {
        if (m.uid == uid) return &m;
    }
    return nullptr;
}

const Monster* CombatEngine::findMonster(MonsterInstanceId uid) const {
    for (const auto& m : monsters_) {
        if (m.uid == uid) return &m;
    }
    return nullptr;
}

Monster* CombatEngine::pickRandomLivingMonster() {
    std::vector<Monster*> alive;
    for (auto& m : monsters_) {
        if (m.isAlive()) alive.push_back(&m);
    }
    if (alive.empty()) return nullptr;
    const int idx = rng_.stream(RngChannel::CombatAI).nextInt(0, static_cast<int>(alive.size()) - 1);
    return alive[static_cast<std::size_t>(idx)];
}

std::vector<CardInstance> CombatEngine::allCombatCards() const {
    return allCombatCards(slots_[0].player->uid);
}

std::vector<CardInstance> CombatEngine::allCombatCards(PlayerId actorId) const {
    const PlayerCombatSlot* s = slotFor(actorId);
    if (!s) return {};
    std::vector<CardInstance> all;
    all.reserve(s->drawPile.size() + s->hand.size() + s->discardPile.size() + (s->inFlightCard.has_value() ? 1 : 0));
    all.insert(all.end(), s->drawPile.begin(), s->drawPile.end());
    all.insert(all.end(), s->hand.begin(), s->hand.end());
    all.insert(all.end(), s->discardPile.begin(), s->discardPile.end());
    if (s->inFlightCard.has_value()) {
        all.push_back(*s->inFlightCard);
    }
    return all;
}

const CardInstance* CombatEngine::findCardInHand(CardInstanceId uid) const {
    return findCardInHand(slots_[0].player->uid, uid);
}

const CardInstance* CombatEngine::findCardInHand(PlayerId actorId, CardInstanceId uid) const {
    const PlayerCombatSlot* s = slotFor(actorId);
    if (!s) return nullptr;
    for (const auto& c : s->hand) {
        if (c.uid == uid) return &c;
    }
    return nullptr;
}

int CombatEngine::previewDamage(const CardInstance& card, const Monster* target) const {
    return previewDamageFor(slots_[0].player->uid, card, target);
}

int CombatEngine::previewDamageFor(PlayerId actorId, const CardInstance& card, const Monster* target) const {
    const PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->player) return 0;
    int extra = 0;
    if (card.defId == "soul_storm") {
        int souls = 0;
        auto countSouls = [&](const std::vector<CardInstance>& pile) {
            for (const auto& c : pile) {
                if (c.defId == "soul") ++souls;
            }
        };
        countSouls(s->drawPile);
        countSouls(s->hand);
        countSouls(s->discardPile);
        countSouls(s->exhaustPile);
        extra = souls * card.magic();
    } else if (card.defId == "mind_blast") {
        extra = static_cast<int>(s->drawPile.size());
    } else if (card.defId == "death_knell" && target && target->powers().has(PowerId::Doom)) {
        extra = card.baseDamage();
    }
    return DamageCalculator::previewCardDamage(card, *s->player, target, allCombatCards(actorId), extra);
}

int CombatEngine::previewBlock(const CardInstance& card) const {
    return previewBlockFor(slots_[0].player->uid, card);
}

int CombatEngine::previewBlockFor(PlayerId actorId, const CardInstance& card) const {
    const Player* p = findPlayer(actorId);
    return DamageCalculator::previewCardBlock(card, p ? *p : player());
}

void CombatEngine::drawCardsImmediate(int count, PlayerId actorId) {
    PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->player || count <= 0 || s->player->powers().has(PowerId::NoDraw)) return;
    struct DrawnRec {
        CardInstanceId uid;
        std::string cardId;
        bool upgraded = false;
        bool afterShuffle = false;
    };
    std::vector<DrawnRec> drawnCards;
    bool shuffledDuringDraw = false;
    int drawn = 0;
    while (drawn < count && s->hand.size() < kMaxHandSize) {
        if (s->drawPile.empty()) {
            if (s->discardPile.empty()) break;
            reshuffleDiscardIntoDraw(*s);
            shuffledDuringDraw = true;
        }
        if (s->drawPile.empty()) break;
        CardInstance card = std::move(s->drawPile.back());
        s->drawPile.pop_back();
        drawnCards.push_back(DrawnRec{card.uid, card.defId, card.upgraded, shuffledDuringDraw});
        s->hand.push_back(std::move(card));
        ++drawn;
    }
    if (drawn > 0) {
        const PlayerId pid = s->player->uid;
        for (int i = 0; i < drawn; ++i) {
            const auto& rec = drawnCards[static_cast<std::size_t>(i)];
            bus_.publish(CardDrawnEvent{rec.uid, rec.cardId, rec.upgraded, i, drawn,
                                        CardZone::DrawPile, rec.afterShuffle, pid});
        }
        bus_.publish(HandChangedEvent{s->hand.size(), pid});
        publishPileCounts(*s);
    }
}

void CombatEngine::reshuffleDiscardIntoDraw(PlayerCombatSlot& slot) {
    if (slot.discardPile.empty()) return;
    const int moved = static_cast<int>(slot.discardPile.size());
    slot.drawPile = std::move(slot.discardPile);
    slot.discardPile.clear();
    rng_.stream(RngChannel::Shuffle).shuffle(slot.drawPile);
    bus_.publish(DeckShuffledEvent{moved, slot.player ? slot.player->uid : PlayerId(1)});
    publishPileCounts(slot);
}

bool CombatEngine::hasCardInCombatPiles(const std::string& defId, PlayerId actorId) const {
    const PlayerCombatSlot* s = slotFor(actorId);
    if (!s) return false;
    auto inVec = [&](const std::vector<CardInstance>& v) {
        return std::any_of(v.begin(), v.end(), [&](const CardInstance& c) { return c.defId == defId; });
    };
    return inVec(s->hand) || inVec(s->drawPile) || inVec(s->discardPile);
}

bool CombatEngine::retrieveCardToHand(const std::string& defId, PlayerId actorId) {
    PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->player || s->hand.size() >= kMaxHandSize) return false;
    const PlayerId pid = s->player->uid;
    auto pullFrom = [&](std::vector<CardInstance>& pile, CardZone srcZone) -> bool {
        auto it = std::find_if(pile.begin(), pile.end(), [&](const CardInstance& c) { return c.defId == defId; });
        if (it == pile.end()) return false;
        CardInstance moved = std::move(*it);
        pile.erase(it);
        const CardInstanceId uid = moved.uid;
        const std::string cardId = moved.defId;
        const bool upg = moved.upgraded;
        s->hand.push_back(std::move(moved));
        bus_.publish(CardDrawnEvent{uid, cardId, upg, 0, 1, srcZone, false, pid});
        bus_.publish(HandChangedEvent{s->hand.size(), pid});
        publishPileCounts(*s);
        return true;
    };
    return pullFrom(s->discardPile, CardZone::DiscardPile) || pullFrom(s->drawPile, CardZone::DrawPile);
}

void CombatEngine::refreshHandDisplay(PlayerId actorId) {
    const PlayerCombatSlot* s = slotFor(actorId);
    if (!s) return;
    bus_.publish(HandChangedEvent{s->hand.size(), s->player->uid});
}

void CombatEngine::addTempCard(const std::string& cardId, int pileDestInt, bool upgraded, PlayerId actorId) {
    addTempCard(cardId, static_cast<PileDestination>(pileDestInt), upgraded, actorId);
}

void CombatEngine::addTempCard(const std::string& cardId, PileDestination dest, bool upgraded, PlayerId actorId) {
    if (!ContentDatabase::instance().findCard(cardId)) return;
    PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->player) return;
    const PlayerId pid = s->player->uid;
    CardInstance c;
    c.uid = cardIdGen_.next();
    c.defId = cardId;
    c.upgraded = upgraded;
    const CardInstanceId addedUid = c.uid;
    const std::string addedId = c.defId;
    const bool addedUpg = c.upgraded;

    switch (dest) {
        case PileDestination::DrawTop:
            s->drawPile.push_back(std::move(c));
            bus_.publish(CardAddedToPileEvent{addedUid, addedId, addedUpg, CardZone::Generated, CardZone::DrawPile, pid});
            break;
        case PileDestination::DrawRandom: {
            const std::size_t pos = s->drawPile.empty()
                                        ? 0
                                        : static_cast<std::size_t>(
                                              rng_.stream(RngChannel::Shuffle).nextInt(0, static_cast<int>(s->drawPile.size())));
            s->drawPile.insert(s->drawPile.begin() + static_cast<std::ptrdiff_t>(pos), std::move(c));
            bus_.publish(CardAddedToPileEvent{addedUid, addedId, addedUpg, CardZone::Generated, CardZone::DrawPile, pid});
            break;
        }
        case PileDestination::Hand:
            if (s->hand.size() < kMaxHandSize) {
                s->hand.push_back(std::move(c));
                bus_.publish(CardDrawnEvent{addedUid, addedId, addedUpg, 0, 1, CardZone::Generated, false, pid});
                bus_.publish(HandChangedEvent{s->hand.size(), pid});
            } else {
                s->discardPile.push_back(std::move(c));
                bus_.publish(CardAddedToPileEvent{addedUid, addedId, addedUpg, CardZone::Generated, CardZone::DiscardPile, pid});
            }
            break;
        case PileDestination::Discard:
            s->discardPile.push_back(std::move(c));
            bus_.publish(CardAddedToPileEvent{addedUid, addedId, addedUpg, CardZone::Generated, CardZone::DiscardPile, pid});
            break;
    }
    publishPileCounts(*s);
}

void CombatEngine::exhaustCard(CardInstance card, PlayerId actorId) {
    PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->player) return;
    const PlayerId pid = s->player->uid;
    s->exhaustPile.push_back(std::move(card));
    if (s->player->powers().has(PowerId::FeelNoPain)) {
        actions_.emplaceTop<GainBlockAction>(true, MonsterInstanceId::invalid(),
                                             s->player->powers().get(PowerId::FeelNoPain), pid);
    }
    if (s->player->powers().has(PowerId::DarkEmbrace)) {
        actions_.emplaceTop<DrawCardsAction>(s->player->powers().get(PowerId::DarkEmbrace), pid);
    }
    publishPileCounts(*s);
}

void CombatEngine::exhaustRandomCardFromHand(PlayerId actorId) {
    PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->player || s->hand.empty()) return;
    const PlayerId pid = s->player->uid;
    const int idx = rng_.stream(RngChannel::CombatAI).nextInt(0, static_cast<int>(s->hand.size()) - 1);
    CardInstance c = std::move(s->hand[static_cast<std::size_t>(idx)]);
    const CardInstanceId uid = c.uid;
    const std::string cardId = c.defId;
    const bool upg = c.upgraded;
    s->hand.erase(s->hand.begin() + idx);
    bus_.publish(CardDiscardedEvent{uid, cardId, upg, 0, 1, CardZone::ExhaustPile, pid});
    exhaustCard(std::move(c), actorId);
    bus_.publish(HandChangedEvent{s->hand.size(), pid});
}

void CombatEngine::discardRandomCardsFromHand(int count, PlayerId actorId) {
    PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->player) return;
    const PlayerId pid = s->player->uid;
    struct DiscRec {
        CardInstanceId uid;
        std::string cardId;
        bool upgraded = false;
    };
    std::vector<DiscRec> moved;
    for (int i = 0; i < count && !s->hand.empty(); ++i) {
        const int idx = rng_.stream(RngChannel::CombatAI).nextInt(0, static_cast<int>(s->hand.size()) - 1);
        CardInstance c = std::move(s->hand[static_cast<std::size_t>(idx)]);
        moved.push_back(DiscRec{c.uid, c.defId, c.upgraded});
        s->discardPile.push_back(std::move(c));
        s->hand.erase(s->hand.begin() + idx);
        s->discardedThisTurn = true;
    }
    if (!moved.empty()) {
        const int total = static_cast<int>(moved.size());
        for (int i = 0; i < total; ++i) {
            const auto& r = moved[static_cast<std::size_t>(i)];
            bus_.publish(CardDiscardedEvent{r.uid, r.cardId, r.upgraded, i, total, CardZone::DiscardPile, pid});
        }
        bus_.publish(HandChangedEvent{s->hand.size(), pid});
        publishPileCounts(*s);
    }
}

void CombatEngine::upgradeCardsInHand(bool allCards, PlayerId actorId) {
    PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->player) return;
    const PlayerId pid = s->player->uid;
    std::vector<std::pair<CardInstanceId, std::string>> upgradedList;
    for (auto& c : s->hand) {
        if (c.canUpgrade()) {
            c.upgrade();
            upgradedList.emplace_back(c.uid, c.defId);
            if (!allCards) break;
        }
    }
    if (!upgradedList.empty()) {
        bus_.publish(HandChangedEvent{s->hand.size(), pid});
        const int total = static_cast<int>(upgradedList.size());
        for (int i = 0; i < total; ++i) {
            bus_.publish(CardUpgradedInCombatEvent{
                upgradedList[static_cast<std::size_t>(i)].first,
                upgradedList[static_cast<std::size_t>(i)].second,
                CardZone::Hand, i, total, pid});
        }
    }
}

void CombatEngine::upgradeAllCombatCards(PlayerId actorId) {
    PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->player) return;
    const PlayerId pid = s->player->uid;
    struct UpgRec {
        CardInstanceId uid;
        std::string cardId;
        CardZone zone;
    };
    std::vector<UpgRec> upgradedList;
    auto upgVec = [&](std::vector<CardInstance>& v, CardZone zone) {
        for (auto& c : v) {
            if (c.canUpgrade()) {
                c.upgrade();
                upgradedList.push_back(UpgRec{c.uid, c.defId, zone});
            }
        }
    };
    upgVec(s->hand, CardZone::Hand);
    upgVec(s->drawPile, CardZone::DrawPile);
    upgVec(s->discardPile, CardZone::DiscardPile);
    bus_.publish(HandChangedEvent{s->hand.size(), pid});
    const int total = static_cast<int>(upgradedList.size());
    for (int i = 0; i < total; ++i) {
        const auto& u = upgradedList[static_cast<std::size_t>(i)];
        bus_.publish(CardUpgradedInCombatEvent{u.uid, u.cardId, u.zone, i, total, pid});
    }
}

void CombatEngine::addDiscoveryCard(bool zeroCostThisTurn, PlayerId actorId) {
    PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->player) return;
    const PlayerId pid = s->player->uid;
    const auto& db = ContentDatabase::instance();
    std::vector<const CardDef*> pool;
    for (CardRarity r : {CardRarity::Common, CardRarity::Uncommon, CardRarity::Rare}) {
        auto part = db.cardsByRarity(r, s->player->characterClass, true, isMultiplayer());
        pool.insert(pool.end(), part.begin(), part.end());
    }
    if (pool.empty()) return;
    const CardDef* picked = pool[static_cast<std::size_t>(
        rng_.stream(RngChannel::Card).nextInt(0, static_cast<int>(pool.size()) - 1))];
    CardInstance c;
    c.uid = cardIdGen_.next();
    c.defId = picked->id;
    if (zeroCostThisTurn && !picked->xCost) {
        c.tempTurnCost = 0;
    }
    const CardInstanceId addedUid = c.uid;
    const std::string addedId = c.defId;
    const bool addedUpg = c.upgraded;
    if (s->hand.size() < kMaxHandSize) {
        s->hand.push_back(std::move(c));
        bus_.publish(CardDrawnEvent{addedUid, addedId, addedUpg, 0, 1, CardZone::Generated, false, pid});
        bus_.publish(HandChangedEvent{s->hand.size(), pid});
    } else {
        s->discardPile.push_back(std::move(c));
        bus_.publish(CardAddedToPileEvent{addedUid, addedId, addedUpg, CardZone::Generated, CardZone::DiscardPile, pid});
    }
    publishPileCounts(*s);
}

void CombatEngine::beginCardChoice(CardChoicePurpose purpose, PickRange range, const std::string& promptTitle, PlayerId actorId) {
    PlayerCombatSlot* s = slotFor(actorId);
    if (!s || isCombatOver() || !range.valid() || range.maxPick == 0) return;

    std::vector<CardInstance> candidates;
    if (purpose == CardChoicePurpose::PutDiscardOnDrawTop) {
        candidates = s->discardPile;
    } else if (purpose == CardChoicePurpose::UpgradeInHand) {
        for (const auto& c : s->hand) {
            if (c.canUpgrade()) candidates.push_back(c);
        }
    } else {
        candidates = s->hand;
    }

    if (candidates.empty()) return;

    const int available = static_cast<int>(candidates.size());
    // Preserve the forced-all rule only when the lower bound consumes every candidate.
    // With [0, N] even a single candidate must still be optional.
    if (available <= range.minPick || s->offline) {
        if (s->offline && available > range.minPick) candidates.resize(range.minPick);
        std::vector<CardInstanceId> autoIds;
        autoIds.reserve(candidates.size());
        for (const auto& c : candidates) autoIds.push_back(c.uid);
        applyChoiceToCards(*s, purpose, autoIds);
        return;
    }

    s->pendingChoice.active = true;
    s->pendingChoice.purpose = purpose;
    s->pendingChoice.minPick = range.minPick;
    s->pendingChoice.maxPick = std::min(range.maxPick, available);
    s->pendingChoice.promptTitle = promptTitle;
    auto& title = s->pendingChoice.promptTitle;
    const auto pos = title.find("{count}");
    if (pos != std::string::npos) {
        std::string count = std::to_string(range.minPick);
        if (range.minPick != s->pendingChoice.maxPick) count += "～" + std::to_string(s->pendingChoice.maxPick);
        title.replace(pos, 7, count);
    }
    s->pendingChoice.candidates = std::move(candidates);
    fsm_.transitionTo(CombatPhase::WaitingForCardChoice);
    bus_.publish(CardChoiceRequestedEvent{purpose, s->pendingChoice.minPick, s->pendingChoice.maxPick, title, actorId});
}

bool CombatEngine::resolvePendingCardChoice(const std::vector<CardInstanceId>& chosenUids) {
    return resolvePendingCardChoiceAs(slots_[0].player->uid, chosenUids);
}

bool CombatEngine::resolvePendingCardChoiceAs(PlayerId actorId, const std::vector<CardInstanceId>& chosenUids) {
    PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->pendingChoice.active) return false;
    const PickRange range{s->pendingChoice.minPick, s->pendingChoice.maxPick};
    if (!range.accepts(chosenUids.size())) return false;

    for (std::size_t i = 0; i < chosenUids.size(); ++i) {
        if (!chosenUids[i].isValid()) return false;
        const bool inCandidates = std::any_of(s->pendingChoice.candidates.begin(), s->pendingChoice.candidates.end(),
                                              [uid = chosenUids[i]](const CardInstance& c) { return c.uid == uid; });
        if (!inCandidates) return false;
        for (std::size_t j = i + 1; j < chosenUids.size(); ++j) {
            if (chosenUids[i] == chosenUids[j]) return false;
        }
    }

    const CardChoicePurpose purpose = s->pendingChoice.purpose;
    const int chosenCount = static_cast<int>(chosenUids.size());
    s->pendingChoice = PendingCardChoice{};

    applyChoiceToCards(*s, purpose, chosenUids);
    if (!isCombatOver() && !hasAnyPendingCardChoice()) {
        fsm_.transitionTo(CombatPhase::PlayerInput);
        if (turnBarrier_.allLivingReady() && actions_.isIdle()) {
            fsm_.transitionTo(CombatPhase::PlayerTurnEnd);
        }
    }
    bus_.publish(CardChoiceResolvedEvent{purpose, chosenCount, actorId});
    return true;
}

void CombatEngine::applyChoiceToCards(PlayerCombatSlot& slot, CardChoicePurpose purpose, const std::vector<CardInstanceId>& chosenUids) {
    bool handChanged = false;
    bool pilesChanged = false;
    const PlayerId pid = slot.player->uid;
    struct HandMoveRec {
        CardInstanceId uid;
        std::string cardId;
        bool upgraded = false;
        CardZone target = CardZone::DiscardPile;
    };
    std::vector<HandMoveRec> handMoves;
    std::vector<std::pair<CardInstanceId, std::string>> handUpgrades;

    for (CardInstanceId uid : chosenUids) {
        if (purpose == CardChoicePurpose::PutDiscardOnDrawTop) {
            auto it = std::find_if(slot.discardPile.begin(), slot.discardPile.end(),
                                   [uid](const CardInstance& c) { return c.uid == uid; });
            if (it != slot.discardPile.end()) {
                CardInstance moved = std::move(*it);
                slot.discardPile.erase(it);
                const CardInstanceId mUid = moved.uid;
                const std::string mId = moved.defId;
                const bool mUpg = moved.upgraded;
                slot.drawPile.push_back(std::move(moved));
                pilesChanged = true;
                bus_.publish(CardAddedToPileEvent{mUid, mId, mUpg, CardZone::DiscardPile, CardZone::DrawPile, pid});
            }
            continue;
        }

        auto it = std::find_if(slot.hand.begin(), slot.hand.end(),
                               [uid](const CardInstance& c) { return c.uid == uid; });
        if (it == slot.hand.end()) continue;

        if (purpose == CardChoicePurpose::DiscardFromHand) {
            handMoves.push_back(HandMoveRec{it->uid, it->defId, it->upgraded, CardZone::DiscardPile});
            slot.discardPile.push_back(std::move(*it));
            slot.hand.erase(it);
            slot.discardedThisTurn = true;
            handChanged = true;
            pilesChanged = true;
        } else if (purpose == CardChoicePurpose::ExhaustFromHand) {
            handMoves.push_back(HandMoveRec{it->uid, it->defId, it->upgraded, CardZone::ExhaustPile});
            CardInstance removed = std::move(*it);
            slot.hand.erase(it);
            exhaustCard(std::move(removed), pid);
            handChanged = true;
            pilesChanged = true;
        } else if (purpose == CardChoicePurpose::UpgradeInHand) {
            if (it->canUpgrade()) {
                it->upgrade();
                handUpgrades.emplace_back(it->uid, it->defId);
            }
            handChanged = true;
        } else if (purpose == CardChoicePurpose::PutHandOnDrawTop) {
            handMoves.push_back(HandMoveRec{it->uid, it->defId, it->upgraded, CardZone::DrawPile});
            slot.drawPile.push_back(std::move(*it));
            slot.hand.erase(it);
            handChanged = true;
            pilesChanged = true;
        }
    }

    if (!handMoves.empty()) {
        const int total = static_cast<int>(handMoves.size());
        for (int i = 0; i < total; ++i) {
            const auto& rec = handMoves[static_cast<std::size_t>(i)];
            bus_.publish(CardDiscardedEvent{rec.uid, rec.cardId, rec.upgraded, i, total, rec.target, pid});
        }
    }
    if (handChanged) {
        bus_.publish(HandChangedEvent{slot.hand.size(), pid});
    }
    if (!handUpgrades.empty()) {
        const int total = static_cast<int>(handUpgrades.size());
        for (int i = 0; i < total; ++i) {
            bus_.publish(CardUpgradedInCombatEvent{
                handUpgrades[static_cast<std::size_t>(i)].first,
                handUpgrades[static_cast<std::size_t>(i)].second,
                CardZone::Hand, i, total, pid});
        }
    }
    if (pilesChanged) {
        publishPileCounts(slot);
    }
}

void CombatEngine::finishInFlightCardPlay(PlayerId actorId) {
    PlayerCombatSlot* s = slotFor(actorId);
    if (!s || !s->inFlightCard.has_value() || !s->player) return;

    Player& p = *s->player;
    CardInstance card = std::move(*s->inFlightCard);
    s->inFlightCard.reset();
    const bool isAttack = s->inFlightIsAttack;
    const bool isPower = s->inFlightIsPower;
    s->inFlightIsAttack = false;
    s->inFlightIsPower = false;
    s->inFlightTarget = MonsterInstanceId::invalid();
    s->inFlightTargetAlly = PlayerId::invalid();

    if (isAttack) {
        if (auto* aka = p.findRelic("akabeko")) {
            if (!aka->usedThisCombat && p.attacksPlayedThisCombat == 0) {
                aka->usedThisCombat = true;
                bus_.publish(RelicTriggeredEvent{"akabeko", p.uid});
            }
        }
        p.attacksPlayedThisCombat += 1;
        if (auto* pen = p.findRelic("pen_nib")) {
            if (pen->counter == 9) {
                pen->counter = 0;
                bus_.publish(RelicTriggeredEvent{"pen_nib", p.uid});
            } else {
                pen->counter += 1;
            }
        }
    }

    const bool exhausted = card.isExhaust();
    if (exhausted) {
        bus_.publish(CardDiscardedEvent{card.uid,card.defId,card.upgraded,0,1,CardZone::ExhaustPile,p.uid});
        exhaustCard(std::move(card), p.uid);
    } else if (!isPower) {
        s->discardPile.push_back(std::move(card));
        publishPileCounts(*s);
    }
    checkEndOfCombatConditions();
    if (!isCombatOver() && !s->pendingChoice.active && turnBarrier_.allLivingReady() &&
        fsm_.currentState() == CombatPhase::PlayerInput) {
        fsm_.transitionTo(CombatPhase::PlayerTurnEnd);
    }
}

void CombatEngine::onPlayerLostHp(int amount, PlayerId playerId) {
    PlayerCombatSlot* s = slotFor(playerId);
    if (!s || !s->player || amount <= 0) return;
    Player& p = *s->player;
    p.combatHpLossCount += 1;

    if (auto* puzzle = p.findRelic("centennial_puzzle")) {
        if (!puzzle->usedThisCombat) {
            puzzle->usedThisCombat = true;
            actions_.emplaceBottom<DrawCardsAction>(3, p.uid);
            bus_.publish(RelicTriggeredEvent{"centennial_puzzle", p.uid});
        }
    }
    if (p.hasRelic("runic_cube")) {
        actions_.emplaceBottom<DrawCardsAction>(1, p.uid);
        bus_.publish(RelicTriggeredEvent{"runic_cube", p.uid});
    }

    auto reduceBfb = [](std::vector<CardInstance>& pile) {
        for (auto& c : pile) {
            if (c.defId == "blood_for_blood") {
                c.combatCostDelta -= 1;
            }
        }
    };
    reduceBfb(s->hand);
    reduceBfb(s->drawPile);
    reduceBfb(s->discardPile);

    if (!p.isAlive()) {
        for (auto it = p.potions.begin(); it != p.potions.end(); ++it) {
            if (it->defId == "fairy_potion") {
                const int slot = static_cast<int>(it - p.potions.begin());
                if (stablePotionSlots_) it->defId.clear();
                else p.potions.erase(it);
                bus_.publish(PotionUsedEvent{slot, "fairy_potion", p.uid});
                const int reviveHp = std::max(1, (p.maxHp() * 30) / 100);
                p.initHp(reviveHp, p.maxHp());
                bus_.publish(HealedEvent{true, MonsterInstanceId::invalid(), reviveHp, p.uid});
                return;
            }
        }
        p.downedInCombat = true;
        s->turnEnded = true;
        turnBarrier_.onPlayerDowned(p.uid);
        bus_.publish(PlayerDownedEvent{p.uid});
    }
}

void CombatEngine::onMonsterTookUnblockedDamage(Monster& m, int dmg, DamageType type, PlayerId attackerId) {
    Player* attacker = findPlayer(attackerId);
    if (!attacker) attacker = &player();

    if (type == DamageType::Normal) {
        if (attacker->powers().has(PowerId::Envenom) && m.isAlive()) {
            actions_.emplaceTop<ApplyPoisonAction>(m.uid, attacker->powers().get(PowerId::Envenom), false, attacker->uid);
        }

        if (m.powers().has(PowerId::CurlUp) && m.isAlive()) {
            const int amt = m.powers().get(PowerId::CurlUp);
            m.powers().remove(PowerId::CurlUp);
            actions_.emplaceTop<GainBlockAction>(false, m.uid, amt);
        }

        if (m.powers().has(PowerId::PlatedArmor) && m.isAlive()) {
            const int rem = m.powers().get(PowerId::PlatedArmor) - 1;
            if (rem <= 0) {
                m.powers().remove(PowerId::PlatedArmor);
                bus_.publish(PowerChangedEvent{false, m.uid, PowerId::PlatedArmor, 0, -1});
            } else {
                m.powers().set(PowerId::PlatedArmor, rem);
                bus_.publish(PowerChangedEvent{false, m.uid, PowerId::PlatedArmor, rem, -1});
            }
        }
    }

    if (type != DamageType::HpLoss && m.defId == "lagavulin" && m.asleep && m.isAlive()) {
        m.asleep = false;
        m.powers().remove(PowerId::Sleeping);
        m.aiPhase = 0;
        MonsterAIRegistry::rollIntent(m, player(), rng_.stream(RngChannel::CombatAI));
        bus_.publish(MonsterIntentChangedEvent{m.uid});
    }

    if (type != DamageType::HpLoss && m.defId == "the_guardian" && !m.defensiveMode && m.isAlive()) {
        m.modeShiftRemaining -= dmg;
        if (m.modeShiftRemaining <= 0) {
            m.modeShiftRemaining = 0;
            m.powers().remove(PowerId::ModeShift);
            m.defensiveMode = true;
            m.aiPhase = 0;
            m.gainBlock(20);
            m.powers().set(PowerId::SharpHide, 3);
            MonsterAIRegistry::rollIntent(m, player(), rng_.stream(RngChannel::CombatAI));
            bus_.publish(MonsterIntentChangedEvent{m.uid});
        } else {
            m.powers().set(PowerId::ModeShift, m.modeShiftRemaining);
        }
    }

    if (type == DamageType::Normal && m.powers().has(PowerId::SharpHide) && m.isAlive()) {
        const int thorns = m.powers().get(PowerId::SharpHide);
        actions_.emplaceTop<DamageAction>(MonsterInstanceId::invalid(), thorns, DamageType::Thorns, true, true, m.uid, attacker->uid);
    }

    if (type != DamageType::HpLoss && m.defId == "ceremonial_beast" &&
        m.powers().has(PowerId::Plow) && m.isAlive() && m.hp() <= 150) {
        m.powers().remove(PowerId::Plow);
        bus_.publish(PowerChangedEvent{false, m.uid, PowerId::Plow, 0, -1});
        if (m.powers().get(PowerId::Strength) > 0) {
            const int prevStr = m.powers().get(PowerId::Strength);
            m.powers().remove(PowerId::Strength);
            bus_.publish(PowerChangedEvent{false, m.uid, PowerId::Strength, 0, -prevStr});
        }
        m.aiPhase = 100;
        m.intent = MonsterIntent{};
        m.intent.moveId = 99;
        m.intent.moveName = "破防眩晕";
        m.intent.type = IntentType::Sleep;
        bus_.publish(MonsterIntentChangedEvent{m.uid});
    }

    if ((m.defId == "slime_boss" || m.defId == "acid_slime_l" || m.defId == "spike_slime_l") &&
        !m.splitTriggered && m.isAlive() && m.hp() * 2 <= m.maxHp()) {
        m.splitTriggered = true;
        spawnSplitSlimes(m.uid);
    }
}

void CombatEngine::spawnSplitSlimes(MonsterInstanceId parentUid) {
    Monster* parent = findMonster(parentUid);
    if (!parent) return;

    const int childHp = std::max(1, parent->hp());
    const std::string parentDefId = parent->defId;
    std::string childA = "acid_slime_m";
    std::string childB = "acid_slime_m";
    if (parentDefId == "slime_boss") {
        childA = "acid_slime_l";
        childB = "spike_slime_l";
    } else if (parentDefId == "spike_slime_l") {
        childA = "spike_slime_m";
        childB = "spike_slime_m";
    }

    parent->initHp(0, parent->maxHp());
    parent->clearBlock();
    bus_.publish(MonsterDiedEvent{parentUid, parentDefId});

    const std::string children[2] = {childA, childB};
    for (int i = 0; i < 2; ++i) {
        const auto* def = ContentDatabase::instance().findMonster(children[i]);
        if (!def) continue;
        Monster child;
        do { child.uid = monsterIdGen_.next(); }
        while (findPlayer(PlayerId(child.uid.value())) || findMonster(child.uid));
        child.defId = def->id;
        child.setName(def->name);
        child.spriteKey = def->sprite;
        child.spriteScale = def->scale;
        child.tintR = def->tint[0];
        child.tintG = def->tint[1];
        child.tintB = def->tint[2];
        child.tier = def->tier;
        child.initHp(childHp, childHp);
        const MonsterInstanceId newUid = child.uid;
        monsters_.push_back(std::move(child));
        if (Monster* stored = findMonster(newUid)) {
            MonsterAIRegistry::initMonster(*stored, *this, rng_.stream(RngChannel::CombatAI));
            MonsterAIRegistry::rollIntent(*stored, player(), rng_.stream(RngChannel::CombatAI));
        }
        bus_.publish(MonsterSpawnedEvent{newUid});
    }
}

void CombatEngine::onMonsterDied(Monster& m) {
    if (m.powers().has(PowerId::Unawakened)) {
        m.powers().remove(PowerId::Unawakened);
        m.powers().remove(PowerId::Curiosity);
        m.powers().remove(PowerId::Vulnerable);
        m.powers().remove(PowerId::Weak);
        m.powers().remove(PowerId::Poison);
        m.powers().remove(PowerId::Doom);
        m.clearBlock();
        m.initHp(m.maxHp(), m.maxHp());
        m.aiPhase = 1;
        m.turnCount = 0;
        MonsterAIRegistry::rollIntent(m, player(), rng_.stream(RngChannel::CombatAI));
        bus_.publish(HealedEvent{false, m.uid, m.maxHp(), PlayerId(1)});
        bus_.publish(PowerChangedEvent{false, m.uid, PowerId::Unawakened, 0, -1});
        bus_.publish(MonsterIntentChangedEvent{m.uid});
        return;
    }
    monstersKilled_ += 1;
    if (m.powers().has(PowerId::SporeCloud)) {
        const int vuln = m.powers().get(PowerId::SporeCloud);
        for (Player* p : livingPlayers()) {
            actions_.emplaceTop<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Vulnerable, vuln, true, p->uid);
        }
    }
    if (m.defId == "kin_priest") {
        for (auto& other : monsters_) {
            if (other.uid != m.uid && other.defId == "kin_follower" && other.isAlive()) {
                other.initHp(0, other.maxHp());
                other.clearBlock();
                bus_.publish(MonsterDiedEvent{other.uid, other.defId});
            }
        }
    }
    if (m.defId == "waterfall_giant" && m.powers().has(PowerId::SteamEruption)) {
        const int steamBase = m.powers().get(PowerId::SteamEruption);
        m.powers().remove(PowerId::SteamEruption);
        if (steamBase > 0) {
            for (Player* p : livingPlayers()) {
                int steam = steamBase;
                int absorbed = 0;
                if (p->block() > 0) {
                    absorbed = std::min(p->block(), steam);
                    p->setBlock(p->block() - absorbed);
                    steam -= absorbed;
                }
                if (steam > 0 && p->hasRelic("beating_remnant")) {
                    const int allowed = std::max(0, 20 - p->hpLostThisTurn);
                    if (steam > allowed) {
                        steam = allowed;
                        bus_.publish(RelicTriggeredEvent{"beating_remnant", p->uid});
                    }
                }
                const int hpLost = (steam > 0) ? p->takeUnblockedHpLoss(steam) : 0;
                if (hpLost > 0) {
                    p->hpLostThisTurn += hpLost;
                    onPlayerLostHp(hpLost, p->uid);
                }
                bus_.publish(DamageDealtEvent{true, MonsterInstanceId::invalid(), m.uid, hpLost, absorbed, DamageType::Thorns, !p->isAlive(), p->uid});
            }
        }
    }
    bus_.publish(MonsterDiedEvent{m.uid, m.defId});
}

void CombatEngine::checkEndOfCombatConditions() {
    if (isCombatOver()) return;
    bool anyPlayerAlive = false;
    for (const auto& s : slots_) {
        if (s.player && s.player->isAlive()) {
            anyPlayerAlive = true;
            break;
        }
    }
    if (!anyPlayerAlive) {
        fsm_.transitionTo(CombatPhase::Defeat);
        return;
    }
    bool anyMonsterAlive = false;
    for (const auto& m : monsters_) {
        if (m.isAlive()) {
            anyMonsterAlive = true;
            break;
        }
    }
    if (!anyMonsterAlive) {
        // Killing blows may have queued bonuses (Feed, Hand of Greed). Let the
        // current card finish before Victory clears the remaining action queue.
        for (const auto& slot : slots_) if (slot.inFlightCard) return;
        fsm_.transitionTo(CombatPhase::Victory);
    }
}

void CombatEngine::publishPileCounts(const PlayerCombatSlot& slot) {
    bus_.publish(PilesChangedEvent{slot.drawPile.size(), slot.discardPile.size(), slot.exhaustPile.size(), slot.player->uid});
}

} // namespace spire
