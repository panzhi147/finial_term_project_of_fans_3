#include "run/logic/core/model/CardOffers.h"
#include "run/logic/core/model/RunState.h"
#include "core/model/ContentDatabase.h"
#include "core/model/Relic.h"
#include <algorithm>
#include <cmath>

namespace spire {

namespace {

void populateStarterDeck(CharacterClass heroClass,
                         std::vector<CardInstance>& outDeck,
                         IdGenerator<CardTag>& idGen) {
    auto pushCard = [&](const char* defId) {
        CardInstance c;
        c.uid = idGen.next();
        c.defId = defId;
        outDeck.push_back(std::move(c));
    };
    if (heroClass == CharacterClass::Silent) {
        for (int i = 0; i < 5; ++i) pushCard("strike_g");
        for (int i = 0; i < 5; ++i) pushCard("defend_g");
        pushCard("neutralize");
        pushCard("survivor");
    } else if (heroClass == CharacterClass::Necrobinder) {
        for (int i = 0; i < 4; ++i) pushCard("strike_n");
        for (int i = 0; i < 4; ++i) pushCard("defend_n");
        pushCard("bodyguard");
        pushCard("unleash");
    } else if (heroClass == CharacterClass::Regent) {
        for (int i = 0; i < 4; ++i) pushCard("strike_reg");
        for (int i = 0; i < 4; ++i) pushCard("defend_reg");
        pushCard("venerate");
        pushCard("falling_star");
    } else {
        for (int i = 0; i < 5; ++i) pushCard("strike_r");
        for (int i = 0; i < 4; ++i) pushCard("defend_r");
        pushCard("bash");
    }
}

void initPlayerIdentity(Player& p, PlayerId uid, const std::string& name, CharacterClass heroClass) {
    p = Player();
    p.uid = uid;
    p.characterClass = heroClass;
    p.setName(name.empty() ? std::string(characterNameCn(heroClass)) : name);
    const int startHp = characterMaxHp(heroClass);
    p.initHp(startHp, startHp);
    p.gold = 99;
    p.maxEnergy = 3;
    p.energy = 3;
    p.relics.clear();
    p.potions.clear();

    RelicInstance starter;
    starter.defId = characterStarterRelic(heroClass);
    starter.counter = (starter.defId == "pen_nib") ? 0 : -1;
    p.relics.push_back(std::move(starter));
    RelicHooks::onRelicObtainedForPlayer(p, characterStarterRelic(heroClass));
}

} // namespace

/*
    RunState 初始化单局状态和阶段切换规则。
*/
RunState::RunState() : fsm_(*this, RunPhase::MainMenu) {
    setupStateMachine();
}

/*
    setupStateMachine 注册单局阶段和切换时发布的事件。
*/
void RunState::setupStateMachine() {
    auto publishPhase = [this](RunState&) {
        bus_.publish(RunStateChangedEvent{fsm_.currentState(), currentFloor_});
    };
    fsm_.registerLambdaState(RunPhase::MainMenu, publishPhase);
    fsm_.registerLambdaState(RunPhase::NeowBlessing, publishPhase);
    fsm_.registerLambdaState(RunPhase::MapScreen, publishPhase);
    fsm_.registerLambdaState(RunPhase::InCombat, publishPhase);
    fsm_.registerLambdaState(RunPhase::PostCombatReward, publishPhase);
    fsm_.registerLambdaState(RunPhase::RestSite, publishPhase);
    fsm_.registerLambdaState(RunPhase::ShopScreen, publishPhase);
    fsm_.registerLambdaState(RunPhase::TreasureRoom, publishPhase);
    fsm_.registerLambdaState(RunPhase::EventRoom, publishPhase);
    fsm_.registerLambdaState(RunPhase::Victory, publishPhase);
    fsm_.registerLambdaState(RunPhase::Defeat, publishPhase);
}

/*
    loadTeamCatalog 加载团队共用的战斗内容库。
    -directory   内容库目录。
    -error       接收失败原因。
    返回 加载成功时为 true。
*/
bool RunState::loadTeamCatalog(const std::string& directory, std::string& error) {
    battle::ContentRegistry next;
    decltype(presets_) heroes;
    if (!battle::ContentLoader::loadFromDirectory(directory, next, heroes, &error)) return false;
    for (auto hero : {CharacterClass::Ironclad, CharacterClass::Silent,
                      CharacterClass::Necrobinder, CharacterClass::Regent}) {
        const auto count = std::count_if(heroes.begin(), heroes.end(), [hero](const auto& p) {
            return p.second.heroClass == characterClassKey(hero);
        });
        if (count != 1) {
            error = std::string("Expected one character preset for ") + characterClassKey(hero);
            return false;
        }
    }
    battle::ContentLoader::installCampaignContent(next);
    content_ = std::move(next);
    presets_ = std::move(heroes);
    return true;
}

/*
    characterPreset 查询职业的初始配置。
    -hero   角色职业。
*/
const battle::CharacterPreset& RunState::characterPreset(CharacterClass hero) const {
    const auto it = std::find_if(presets_.begin(), presets_.end(), [hero](const auto& p) {
        return p.second.heroClass == characterClassKey(hero);
    });
    if (it == presets_.end()) throw std::logic_error("Character preset missing");
    return it->second;
}

/*
    initializeMember 按职业初始化玩家和起始牌组。
    -member   待初始化的玩家。
    -id       玩家 ID。
    -name     玩家名称。
    -hero     角色职业。
    -deck     接收初始牌组。
*/
void RunState::initializeMember(Player& member, PlayerId id, const std::string& name,
                                CharacterClass hero, std::vector<CardInstance>& deck) {
    deck.clear();
    if (!content_.catalog) {
        // Upstream headless callers can use RunState without the team catalog.
        initPlayerIdentity(member, id, name, hero);
        populateStarterDeck(hero, deck, deckIdGen_);
        return;
    }
    const auto& preset = characterPreset(hero);
    member = Player();
    member.uid = id;
    member.characterClass = hero;
    member.setName(name.empty() ? preset.name : name);
    member.initHp(preset.maxHp, preset.maxHp);
    member.energy = member.maxEnergy = preset.maxEnergy;
    member.gold = 99;
    for (auto relic : preset.startingRelics) {
        auto slug = content_.relic(relic).slug;
        member.relics.push_back({slug, slug == "pen_nib" ? 0 : -1});
        RelicHooks::onRelicObtainedForPlayer(member, slug);
    }
    for (auto potion : preset.startingPotions)
        member.potions.push_back({content_.potion(potion).slug});
    for (auto card : preset.startingDeck) {
        auto& instance = deck.emplace_back();
        instance.uid = deckIdGen_.next();
        instance.defId = content_.card(card).slug;
    }
}

/*
    startNewRun 按种子和职业开始单人冒险。
    -seed        本局随机种子。
    -heroClass   初始角色职业。
*/
void RunState::startNewRun(std::uint64_t seed, CharacterClass heroClass) {
    offlinePlayers_.clear();
    rng_.reseed(seed);
    sessionMode_ = SessionMode::SinglePlayer;
    localPlayerId_ = PlayerId(1);
    allies_.clear();
    allyDecks_.clear();
    mapVote_.clear();
    roomReadyPlayers_.clear();
    restActionTakenByPlayer_.clear();
    eventResolvedByPlayer_.clear();
    eventSummaryByPlayer_.clear();
    restSummaryByPlayer_.clear();
    rewardsByPlayer_.clear();
    shopsByPlayer_.clear();
    shopRemovalsByPlayer_.clear();
    cardRarityPityByPlayer_.clear();
    potionDropChanceByPlayer_.clear();
    clearPerPlayerRewards();
    transport_ = std::make_unique<LocalLoopbackTransport>(SessionMode::SinglePlayer, PlayerId(1));

    deckIdGen_.reset(1);
    initializeMember(player_, PlayerId(1), {}, heroClass, masterDeck_);

    map_ = MapGenerator::generateAct(1, rng_.stream(RngChannel::Map));
    stateVersion_ = 0;
    mapVersion_ += 1;
    currentAct_ = 1;
    pendingActTransition_ = false;
    currentNodeId_ = MapNodeId::invalid();
    currentFloor_ = 0;
    currentRoomType_ = RoomType::Event;
    stats_ = RunStats{};
    shopRemovalsUsed_ = 0;
    cardRarityPity_ = -5;
    potionDropChance_ = 40;
    normalFightCount_ = 0;
    eliteFightCount_ = 0;
    usedNormalEncounters_.clear();
    usedEliteEncounters_.clear();
    localBattle_.reset();
    combat_.reset();
    combatSnapshot_ = CombatEntrySnapshot{};
    pendingRewards_ = CombatRewards{};
    activeShop_ = ShopInventory{};
    restActionTaken_ = false;
    treasureOpened_ = false;
    eventResolved_ = false;
    eventSummary_.clear();
    activeEvent_ = ContentDatabase::instance().findEvent("neow");
    activeEventId_ = activeEvent_ ? activeEvent_->id : "neow";

    fsm_.start(RunPhase::NeowBlessing);
}

/*
    startNewCoopRun 根据房间成员初始化联机冒险。
    -seed      本局随机种子。
    -members   联机队伍的成员信息。
    -mode      本机的联机模式。
    -localId   本机玩家 ID。
*/
void RunState::startNewCoopRun(std::uint64_t seed,
                               const std::vector<CoopMemberSlot>& members,
                               SessionMode mode,
                               PlayerId localId) {
    const std::vector<CoopMemberSlot> effectiveMembers = members.empty()
        ? std::vector<CoopMemberSlot>{CoopMemberSlot{PlayerId(1), "玩家1", CharacterClass::Ironclad, true, true}}
        : members;

    const CharacterClass primaryClass = effectiveMembers.front().heroClass;
    startNewRun(seed, primaryClass);

    const std::size_t capped = std::min<std::size_t>(effectiveMembers.size(), static_cast<std::size_t>(kMaxCoopPlayers));
    player_.uid = effectiveMembers[0].playerId.isValid() ? effectiveMembers[0].playerId : PlayerId(1);
    if (!effectiveMembers[0].displayName.empty()) {
        player_.setName(effectiveMembers[0].displayName);
    }

    allies_.clear();
    allyDecks_.clear();
    for (std::size_t i = 1; i < capped; ++i) {
        Player ally;
        const PlayerId aid = effectiveMembers[i].playerId.isValid()
                                 ? effectiveMembers[i].playerId
                                 : PlayerId(static_cast<std::uint32_t>(i + 1));
        std::vector<CardInstance> aDeck;
        initializeMember(ally, aid, effectiveMembers[i].displayName, effectiveMembers[i].heroClass, aDeck);
        allies_.push_back(std::move(ally));
        allyDecks_.push_back(std::move(aDeck));
    }

    sessionMode_ = (capped > 1 || mode != SessionMode::SinglePlayer) ? mode : SessionMode::SinglePlayer;
    offlinePlayers_.clear();
    localPlayerId_ = localId.isValid() ? localId : PlayerId(1);
    mapVote_.clear();
    roomReadyPlayers_.clear();
    restActionTakenByPlayer_.clear();
    eventResolvedByPlayer_.clear();
    eventSummaryByPlayer_.clear();
    restSummaryByPlayer_.clear();
    rewardsByPlayer_.clear();
    shopsByPlayer_.clear();
    shopRemovalsByPlayer_.clear();
    cardRarityPityByPlayer_.clear();
    potionDropChanceByPlayer_.clear();
    clearPerPlayerRewards();
    transport_ = std::make_unique<LocalLoopbackTransport>(sessionMode_, localId, effectiveMembers);
}

/*
    completeNeowAndOpenMap 结束开局祝福阶段并打开地图。
*/
void RunState::completeNeowAndOpenMap() {
    activeEvent_ = nullptr;
    activeEventId_.clear();
    eventResolved_ = false;
    eventSummary_.clear();
    roomReadyPlayers_.clear();
    restActionTakenByPlayer_.clear();
    eventResolvedByPlayer_.clear();
    eventSummaryByPlayer_.clear();
    restSummaryByPlayer_.clear();
    fsm_.transitionTo(RunPhase::MapScreen);
}

/*
    advanceToNextAct 推进到下一幕并准备新地图。
*/
void RunState::advanceToNextAct() {
    if (currentAct_ >= kMaxActs) return;
    currentAct_ += 1;
    pendingActTransition_ = false;
    currentNodeId_ = MapNodeId::invalid();
    currentFloor_ = 0;
    currentRoomType_ = RoomType::Event;
    normalFightCount_ = 0;
    eliteFightCount_ = 0;
    usedNormalEncounters_.clear();
    usedEliteEncounters_.clear();
    restActionTaken_ = false;
    treasureOpened_ = false;
    eventResolved_ = false;
    eventSummary_.clear();
    activeEvent_ = nullptr;
    activeEventId_.clear();
    mapVote_.clear();
    roomReadyPlayers_.clear();
    restActionTakenByPlayer_.clear();
    eventResolvedByPlayer_.clear();
    eventSummaryByPlayer_.clear();
    restSummaryByPlayer_.clear();
    rewardsByPlayer_.clear();
    shopsByPlayer_.clear();
    clearPerPlayerRewards();

    for (Player* p : partyPlayers()) {
        if (p) {
            p->initHp(p->maxHp(), p->maxHp());
            p->downedInCombat = false;
        }
    }
    map_ = MapGenerator::generateAct(currentAct_, rng_.stream(RngChannel::Map));
    mapVersion_ += 1;
}

/*
    completeNonCombatRoomAndOpenMap 结束非战斗房间并返回地图。
*/
void RunState::completeNonCombatRoomAndOpenMap() {
    bool anyAlive = false;
    for (const Player* p : partyPlayers()) {
        if (p && p->isAlive()) {
            anyAlive = true;
            break;
        }
    }
    if (!anyAlive) {
        fsm_.transitionTo(RunPhase::Defeat);
        return;
    }
    if (pendingActTransition_) {
        advanceToNextAct();
        fsm_.transitionTo(RunPhase::MapScreen);
        return;
    }
    activeEvent_ = nullptr;
    activeEventId_.clear();
    restActionTaken_ = false;
    treasureOpened_ = false;
    eventResolved_ = false;
    eventSummary_.clear();
    eventSummaryByPlayer_.clear();
    restSummaryByPlayer_.clear();
    rewardsByPlayer_.clear();
    shopsByPlayer_.clear();
    roomReadyPlayers_.clear();
    restActionTakenByPlayer_.clear();
    eventResolvedByPlayer_.clear();
    clearPerPlayerRewards();
    fsm_.transitionTo(RunPhase::MapScreen);
}

/*
    enterMapNode 校验路线并进入目标房间。
    -nodeId   要前往的地图节点 ID。
    返回 节点不存在或不可达时返回 false。
*/
bool RunState::enterMapNode(MapNodeId nodeId) {
    const auto reachable = map_.reachableNextNodes(currentNodeId_);
    if (std::find(reachable.begin(), reachable.end(), nodeId) == reachable.end()) {
        return false;
    }
    MapNode* node = map_.findNode(nodeId);
    if (!node) return false;

    node->visited = true;
    mapVersion_ += 1;
    currentNodeId_ = nodeId;
    currentFloor_ = node->floor;
    currentRoomType_ = node->type;
    restActionTaken_ = false;
    treasureOpened_ = false;
    eventResolved_ = false;
    eventSummary_.clear();
    activeEvent_ = nullptr;
    activeEventId_.clear();
    mapVote_.clear();
    roomReadyPlayers_.clear();
    restActionTakenByPlayer_.clear();
    eventResolvedByPlayer_.clear();
    eventSummaryByPlayer_.clear();
    restSummaryByPlayer_.clear();
    rewardsByPlayer_.clear();
    shopsByPlayer_.clear();
    clearPerPlayerRewards();

    switch (node->type) {
        case RoomType::Monster:
        case RoomType::Elite:
        case RoomType::Boss: {
            auto monsters = buildEncounter(node->type, node->floor, node->encounterId);
            startCustomCombat(std::move(monsters), node->type == RoomType::Elite, node->type == RoomType::Boss);
            break;
        }
        case RoomType::Rest:
            fsm_.transitionTo(RunPhase::RestSite);
            break;
        case RoomType::Shop:
            shopsByPlayer_.clear();
            if (isMultiplayer()) {
                for (Player* p : partyPlayers()) {
                    if (!p) continue;
                    shopsByPlayer_[p->uid.value()] = ShopModel::generateForPlayer(*this, p->uid, rng_.stream(RngChannel::Shop));
                }
                activeShop_ = shopForPlayer(localPlayerId_);
            } else {
                activeShop_ = ShopModel::generate(*this, rng_.stream(RngChannel::Shop));
            }
            fsm_.transitionTo(RunPhase::ShopScreen);
            break;
        case RoomType::Treasure:
            rewardsByPlayer_.clear();
            if (isMultiplayer()) {
                std::vector<PlayerId> pids;
                for (Player* p : partyPlayers()) {
                    if (p) pids.push_back(p->uid);
                }
                const std::size_t poolSize = static_cast<std::size_t>(std::clamp(static_cast<int>(pids.size()) + 1, 3, 5));
                const auto& db = ContentDatabase::instance();
                std::vector<std::string> candidates;
                std::vector<std::string> fallbackCandidates;
                auto ownedByAny = [&](const std::string& rid) {
                    for (Player* p : partyPlayers()) {
                        if (p && p->hasRelic(rid)) return true;
                    }
                    return false;
                };
                for (const auto& r : db.allRelics()) {
                    if (r.tier == RelicTier::Starter || r.tier == RelicTier::Special || r.tier == RelicTier::Boss) continue;
                    if (r.relicClass != "All") continue;
                    if (!ownedByAny(r.id)) {
                        candidates.push_back(r.id);
                    } else {
                        fallbackCandidates.push_back(r.id);
                    }
                }
                auto& relicRng = rng_.stream(RngChannel::Relic);
                relicRng.shuffle(candidates);
                relicRng.shuffle(fallbackCandidates);
                std::vector<std::string> offered;
                for (const auto& id : candidates) {
                    if (offered.size() >= poolSize) break;
                    if (std::find(offered.begin(), offered.end(), id) == offered.end()) {
                        offered.push_back(id);
                    }
                }
                for (const auto& id : fallbackCandidates) {
                    if (offered.size() >= poolSize) break;
                    if (std::find(offered.begin(), offered.end(), id) == offered.end()) {
                        offered.push_back(id);
                    }
                }
                treasureDraft_.begin(pids, std::move(offered));

                // Independent chest gold for each player (relics come exclusively from shared treasureDraft_)
                for (PlayerId pid : pids) {
                    CombatRewards prw;
                    prw.gold = relicRng.nextInt(24, 55);
                    prw.relicId.clear();
                    prw.extraRelicId.clear();
                    prw.goldClaimed = false;
                    prw.relicClaimed = true;
                    prw.extraRelicClaimed = true;
                    prw.potionClaimed = true;
                    prw.cardClaimed = true;
                    rewardsByPlayer_[pid.value()] = std::move(prw);
                }
                pendingRewards_ = pendingRewardsForPlayer(localPlayerId_);
            } else {
                pendingRewards_ = RewardGenerator::generateTreasureRewards(*this);
            }
            fsm_.transitionTo(RunPhase::TreasureRoom);
            break;
        case RoomType::Event: {
            std::vector<const EventDef*> pool;
            for (const auto& ev : ContentDatabase::instance().allEvents()) {
                if (ev.id != "neow" && (ev.act == 0 || ev.act == currentAct_)) {
                    pool.push_back(&ev);
                }
            }
            if (pool.empty()) {
                for (const auto& ev : ContentDatabase::instance().allEvents()) {
                    if (ev.id != "neow") pool.push_back(&ev);
                }
            }
            if (!pool.empty()) {
                const int idx = rng_.stream(RngChannel::Event).nextInt(0, static_cast<int>(pool.size()) - 1);
                activeEvent_ = pool[static_cast<std::size_t>(idx)];
                activeEventId_ = activeEvent_ ? activeEvent_->id : std::string();
            }
            fsm_.transitionTo(RunPhase::EventRoom);
            break;
        }
    }
    return true;
}

/*
    startCustomCombat 使用指定的怪物阵容开启战斗。
    -monsters   参战的怪物列表。
    -isElite    是否为精英战。
    -isBoss     是否为首领战。
*/
void RunState::startCustomCombat(std::vector<Monster> monsters, bool isElite, bool isBoss) {
    localBattle_.reset();
    combatSnapshot_.valid = true;
    combatSnapshot_.hp = player_.hp();
    combatSnapshot_.maxHp = player_.maxHp();
    combatSnapshot_.gold = player_.gold;
    combatSnapshot_.relics = player_.relics;
    combatSnapshot_.potions = player_.potions;
    combatSnapshot_.isElite = isElite;
    combatSnapshot_.isBoss = isBoss;
    combatSnapshot_.monsters.clear();
    for (const auto& m : monsters) {
        combatSnapshot_.monsters.push_back(SavedMonsterSpec{m.defId, m.maxHp()});
    }

    if (isMultiplayer()) {
        std::vector<std::vector<CardInstance>> decks;
        decks.push_back(masterDeck_);
        for (const auto& ad : allyDecks_) {
            decks.push_back(ad);
        }
        combat_ = std::make_unique<CombatEngine>(partyPlayers(), bus_, rng_);
        combat_->startCoopCombat(decks, std::move(monsters), isElite, isBoss);
        std::vector<PlayerId> absent;
        for (auto* p : partyPlayers()) if (offline(p->uid)) absent.push_back(p->uid);
        if (!absent.empty()) combat_->updateParticipation(absent);
    } else {
        combat_ = std::make_unique<CombatEngine>(player_, bus_, rng_);
        if (content_.catalog) {
            // Native monster and player IDs occupy different domains. The UI
            // needs a single unambiguous ID when submitting a target.
            unsigned id = 1000;
            for (auto& m : monsters) m.uid=MonsterInstanceId(id++);
            localBattle_.reset(new battle::BattleService(*combat_,content_));
        }
        combat_->startCombat(masterDeck_, std::move(monsters), isElite, isBoss);
        if (localBattle_) localBattle_->run();
    }
    fsm_.transitionTo(RunPhase::InCombat);
}

/*
    appendNetworkEvents 追加联机同步收到的表现事件。
    -batch   收到的表现事件列表。
*/
void RunState::appendNetworkEvents(const std::vector<NetVisualEvent>& batch) {
    if (isMultiplayer() && localBattle_) localBattle_->appendNetworkEvents(batch);
}

/*
    syncNetworkBattle 根据当前战斗状态同步联机战斗服务。
    -sender   向主机提交战斗指令的回调。
*/
void RunState::syncNetworkBattle(std::function<bool(const GameCommand&)> sender) {
    if (!isMultiplayer() || !content_.catalog) return;
    auto* live = phase() == RunPhase::InCombat ? combat_.get() : nullptr;
    if (live && !localBattle_) localBattle_.reset(new battle::BattleService(*live,content_,true));
    if (localBattle_) localBattle_->syncNetwork(live, localPlayerId_.value(), std::move(sender),
        phase() == RunPhase::PostCombatReward || phase() == RunPhase::Victory);
}

/*
    finishCombat 汇总战斗统计，根据胜负和存活情况进入奖励或结局阶段。
    -victory   本场战斗是否获胜。
*/
void RunState::finishCombat(bool victory) {
    if (localBattle_ && isMultiplayer()) {
        localBattle_->syncNetwork(nullptr, localPlayerId_.value(), {}, victory);
    } else if (localBattle_) {
        localBattle_.reset();
        auto& items = player_.potions;
        items.erase(std::remove_if(items.begin(), items.end(),
            [](const auto& p){ return p.defId.empty(); }), items.end());
    }
    combatSnapshot_.valid = false;
    if (combat_) {
        stats_.totalDamageDealt += combat_->totalDamageDealt();
        stats_.monstersSlain += combat_->monstersKilled();
        if (victory && combat_->isElite()) {
            stats_.elitesSlain += 1;
        }
    }
    bool anyAlive = false;
    for (Player* p : partyPlayers()) {
        if (p && p->isAlive()) {
            anyAlive = true;
            break;
        }
    }
    if (!victory || !anyAlive) {
        combat_.reset();
        fsm_.transitionTo(RunPhase::Defeat);
        return;
    }
    // STS2 Co-op Rule: Winning an encounter revives any knocked-out party members!
    for (Player* p : partyPlayers()) {
        if (p && !p->isAlive()) {
            const int revHp = CoopScaling::reviveHpAfterCombat(p->maxHp());
            p->initHp(revHp, p->maxHp());
            p->downedInCombat = false;
            bus_.publish(PlayerRevivedEvent{p->uid, revHp});
        }
    }
    if (currentRoomType_ == RoomType::Boss) {
        combat_.reset();
        if (currentAct_ < kMaxActs) {
            pendingActTransition_ = true;
            rewardsByPlayer_.clear();
            clearPerPlayerRewards();
            if (isMultiplayer()) {
                for (Player* p : partyPlayers()) {
                    if (!p) continue;
                    rewardsByPlayer_[p->uid.value()] = RewardGenerator::generateCombatRewardsForPlayer(*this, p->uid, false, true);
                }
                pendingRewards_ = pendingRewardsForPlayer(localPlayerId_);
            } else {
                pendingRewards_ = RewardGenerator::generateCombatRewards(*this, false, true);
            }
            fsm_.transitionTo(RunPhase::PostCombatReward);
        } else {
            pendingActTransition_ = false;
            fsm_.transitionTo(RunPhase::Victory);
        }
        return;
    }
    const bool isElite = (currentRoomType_ == RoomType::Elite);
    combat_.reset();
    rewardsByPlayer_.clear();
    clearPerPlayerRewards();
    if (isMultiplayer()) {
        for (Player* p : partyPlayers()) {
            if (!p) continue;
            rewardsByPlayer_[p->uid.value()] = RewardGenerator::generateCombatRewardsForPlayer(*this, p->uid, isElite, false);
        }
        pendingRewards_ = pendingRewardsForPlayer(localPlayerId_);
    } else {
        pendingRewards_ = RewardGenerator::generateCombatRewards(*this, isElite, false);
    }
    fsm_.transitionTo(RunPhase::PostCombatReward);
}

/*
    prepareLoadedRoom 读档后恢复当前房间，战斗房按入场快照重建。
    返回 房间准备成功时为 true。
*/
bool RunState::prepareLoadedRoom() {
    switch (phase()) {
        case RunPhase::InCombat: {
            if (combatSnapshot_.valid && !combatSnapshot_.monsters.empty()) {
                player_.initHp(combatSnapshot_.hp, combatSnapshot_.maxHp);
                player_.gold = combatSnapshot_.gold;
                player_.relics = combatSnapshot_.relics;
                player_.potions = combatSnapshot_.potions;

                std::vector<Monster> rebuilt;
                rebuilt.reserve(combatSnapshot_.monsters.size());
                std::uint32_t uid = 1;
                for (const auto& spec : combatSnapshot_.monsters) {
                    Monster m = makeMonster(spec.defId, uid++);
                    const int exactHp = std::max(1, spec.maxHp);
                    m.initHp(exactHp, exactHp);
                    rebuilt.push_back(std::move(m));
                }
                startCustomCombat(std::move(rebuilt), combatSnapshot_.isElite, combatSnapshot_.isBoss);
            } else {
                auto monsters = buildEncounter(currentRoomType_, currentFloor_);
                startCustomCombat(std::move(monsters),
                                  currentRoomType_ == RoomType::Elite,
                                  currentRoomType_ == RoomType::Boss);
            }
            break;
        }
        case RunPhase::NeowBlessing: {
            activeEvent_ = ContentDatabase::instance().findEvent("neow");
            activeEventId_ = activeEvent_ ? activeEvent_->id : "neow";
            break;
        }
        case RunPhase::EventRoom: {
            activeEvent_ = !activeEventId_.empty()
                               ? ContentDatabase::instance().findEvent(activeEventId_)
                               : nullptr;
            if (!activeEvent_) {
                for (const auto& ev : ContentDatabase::instance().allEvents()) {
                    if (ev.id != "neow") {
                        activeEvent_ = &ev;
                        activeEventId_ = ev.id;
                        break;
                    }
                }
            }
            break;
        }
        case RunPhase::ShopScreen: {
            if (activeShop_.cards.empty() && activeShop_.relics.empty() && activeShop_.potions.empty()) {
                activeShop_ = ShopModel::generate(*this, rng_.stream(RngChannel::Shop));
            }
            break;
        }
        case RunPhase::TreasureRoom: {
            if (pendingRewards_.relicId.empty() && pendingRewards_.gold == 0 && !treasureOpened_) {
                pendingRewards_ = RewardGenerator::generateTreasureRewards(*this);
            }
            break;
        }
        default:
            break;
    }
    return true;
}

/*
    makeMonster 按定义创建怪物实例。
    -defId    内容库中的定义 ID。
    -uidVal   新怪物的实例编号。
*/
Monster RunState::makeMonster(const std::string& defId, std::uint32_t uidVal) {
    Monster m;
    m.uid = MonsterInstanceId(uidVal);
    m.defId = defId;
    const auto* def = ContentDatabase::instance().findMonster(defId);
    if (def) {
        m.setName(def->name);
        m.spriteKey = def->sprite;
        m.spriteScale = def->scale;
        m.tintR = def->tint[0];
        m.tintG = def->tint[1];
        m.tintB = def->tint[2];
        m.tier = def->tier;
        const int hp = rng_.stream(RngChannel::Monster).nextInt(def->minHp, def->maxHp);
        m.initHp(hp, hp);
    } else {
        m.setName(defId);
        m.spriteKey = "enemy_jawworm";
        m.initHp(30, 30);
    }
    return m;
}

/*
    buildEncounter 按房间和楼层生成敌方阵容。
    -type                   房间类型。
    -floor                  所在楼层。
    -preferredEncounterId   优先使用的遭遇 ID，默认值为 -1。
    返回 本场参战的怪物列表。
*/
std::vector<Monster> RunState::buildEncounter(RoomType type, int floor, int preferredEncounterId) {
    std::vector<Monster> out;
    auto& mrng = rng_.stream(RngChannel::Monster);

    if (type == RoomType::Boss) {
        if (map_.actBossId == "kin_priest") {
            out.push_back(makeMonster("kin_follower", 1));
            out.push_back(makeMonster("kin_priest", 2));
            out.push_back(makeMonster("kin_follower", 3));
        } else if (map_.actBossId == "bronze_automaton") {
            out.push_back(makeMonster("bronze_orb", 1));
            out.push_back(makeMonster("bronze_automaton", 2));
            out.push_back(makeMonster("bronze_orb", 3));
        } else if (map_.actBossId == "the_collector") {
            out.push_back(makeMonster("torch_head", 1));
            out.push_back(makeMonster("the_collector", 2));
            out.push_back(makeMonster("torch_head", 3));
        } else if (map_.actBossId == "awakened_one") {
            out.push_back(makeMonster("cultist", 1));
            out.push_back(makeMonster("awakened_one", 2));
            out.push_back(makeMonster("cultist", 3));
        } else if (map_.actBossId == "donu_deca") {
            out.push_back(makeMonster("donu", 1));
            out.push_back(makeMonster("deca", 2));
        } else {
            out.push_back(makeMonster(map_.actBossId, 1));
        }
        return out;
    }

    auto pickUniqueId = [&](int minId, int maxId, std::vector<int>& usedHistory) -> int {
        if (preferredEncounterId >= minId && preferredEncounterId <= maxId &&
            std::find(usedHistory.begin(), usedHistory.end(), preferredEncounterId) == usedHistory.end()) {
            usedHistory.push_back(preferredEncounterId);
            return preferredEncounterId;
        }
        std::vector<int> avail;
        for (int id = minId; id <= maxId; ++id) {
            if (std::find(usedHistory.begin(), usedHistory.end(), id) == usedHistory.end()) {
                avail.push_back(id);
            }
        }
        if (avail.empty()) {
            const int lastUsed = usedHistory.empty() ? -1 : usedHistory.back();
            usedHistory.clear();
            for (int id = minId; id <= maxId; ++id) {
                if (id != lastUsed || minId == maxId) avail.push_back(id);
            }
        }
        const int chosen = avail[static_cast<std::size_t>(mrng.nextInt(0, static_cast<int>(avail.size()) - 1))];
        usedHistory.push_back(chosen);
        return chosen;
    };

    if (currentAct_ == 2) {
        if (type == RoomType::Elite) {
            eliteFightCount_ += 1;
            const int pick = pickUniqueId(0, 2, usedEliteEncounters_);
            switch (pick) {
                case 0:
                    out.push_back(makeMonster("gremlin_leader", 1));
                    out.push_back(makeMonster("mad_gremlin", 2));
                    out.push_back(makeMonster("sneaky_gremlin", 3));
                    break;
                case 1: out.push_back(makeMonster("book_of_stabbing", 1)); break;
                default:
                    out.push_back(makeMonster("blue_slaver", 1));
                    out.push_back(makeMonster("taskmaster", 2));
                    out.push_back(makeMonster("red_slaver", 3));
                    break;
            }
            return out;
        }

        const int fightIdx = normalFightCount_++;
        const bool useEasyPool = (fightIdx < 2) && (floor <= 2);
        const int minId = useEasyPool ? 0 : 6;
        const int maxId = useEasyPool ? 5 : 11;
        const int pick = pickUniqueId(minId, maxId, usedNormalEncounters_);
        switch (pick) {
            case 0:
                out.push_back(makeMonster("byrd", 1));
                out.push_back(makeMonster("byrd", 2));
                break;
            case 1: out.push_back(makeMonster("chosen", 1)); break;
            case 2: out.push_back(makeMonster("shelled_parasite", 1)); break;
            case 3: out.push_back(makeMonster("spheric_guardian", 1)); break;
            case 4:
                out.push_back(makeMonster("looter", 1));
                out.push_back(makeMonster("fungi_beast", 2));
                break;
            case 5: out.push_back(makeMonster("snake_plant", 1)); break;
            case 6:
                out.push_back(makeMonster("chosen", 1));
                out.push_back(makeMonster("byrd", 2));
                break;
            case 7:
                out.push_back(makeMonster("centurion", 1));
                out.push_back(makeMonster("mystic", 2));
                break;
            case 8: out.push_back(makeMonster("snecko", 1)); break;
            case 9:
                out.push_back(makeMonster("shelled_parasite", 1));
                out.push_back(makeMonster("fungi_beast", 2));
                break;
            case 10: out.push_back(makeMonster("snake_plant", 1)); break;
            default:
                out.push_back(makeMonster("spheric_guardian", 1));
                out.push_back(makeMonster("looter", 2));
                break;
        }
        return out;
    }

    if (currentAct_ == 3) {
        if (type == RoomType::Elite) {
            eliteFightCount_ += 1;
            const int pick = pickUniqueId(0, 2, usedEliteEncounters_);
            switch (pick) {
                case 0: out.push_back(makeMonster("giant_head", 1)); break;
                case 1: out.push_back(makeMonster("nemesis", 1)); break;
                default:
                    out.push_back(makeMonster("reptomancer", 1));
                    out.push_back(makeMonster("dagger_minion", 2));
                    out.push_back(makeMonster("dagger_minion", 3));
                    break;
            }
            return out;
        }

        const int fightIdx = normalFightCount_++;
        const bool useEasyPool = (fightIdx < 2) && (floor <= 2);
        const int minId = useEasyPool ? 0 : 5;
        const int maxId = useEasyPool ? 4 : 9;
        const int pick = pickUniqueId(minId, maxId, usedNormalEncounters_);
        switch (pick) {
            case 0: out.push_back(makeMonster("orb_walker", 1)); break;
            case 1:
                out.push_back(makeMonster("darkling", 1));
                out.push_back(makeMonster("darkling", 2));
                break;
            case 2:
                out.push_back(makeMonster("repulsor", 1));
                out.push_back(makeMonster("spiker", 2));
                break;
            case 3:
                out.push_back(makeMonster("exploder", 1));
                out.push_back(makeMonster("repulsor", 2));
                break;
            case 4: out.push_back(makeMonster("writhing_mass", 1)); break;
            case 5: out.push_back(makeMonster("transient", 1)); break;
            case 6:
                out.push_back(makeMonster("spiker", 1));
                out.push_back(makeMonster("exploder", 2));
                out.push_back(makeMonster("repulsor", 3));
                break;
            case 7:
                out.push_back(makeMonster("darkling", 1));
                out.push_back(makeMonster("darkling", 2));
                out.push_back(makeMonster("darkling", 3));
                break;
            case 8:
                out.push_back(makeMonster("orb_walker", 1));
                out.push_back(makeMonster("spiker", 2));
                break;
            default: out.push_back(makeMonster("writhing_mass", 1)); break;
        }
        return out;
    }

    if (type == RoomType::Elite) {
        eliteFightCount_ += 1;
        const int pick = pickUniqueId(0, 6, usedEliteEncounters_);
        switch (pick) {
            case 0: out.push_back(makeMonster("gremlin_nob", 1)); break;
            case 1: out.push_back(makeMonster("lagavulin", 1)); break;
            case 2:
                out.push_back(makeMonster("sentry", 1));
                out.push_back(makeMonster("sentry", 2));
                out.push_back(makeMonster("sentry", 3));
                break;
            case 3: out.push_back(makeMonster("byrdonis", 1)); break;
            case 4: out.push_back(makeMonster("coral_swarm", 1)); break;
            case 5: out.push_back(makeMonster("bygone_effigy", 1)); break;
            default: out.push_back(makeMonster("terror_eel", 1)); break;
        }
        return out;
    }

    const int fightIdx = normalFightCount_++;
    const bool useEasyPool = (fightIdx < 3) && (floor <= 3);
    const int minId = useEasyPool ? 0 : 10;
    const int maxId = useEasyPool ? 9 : 25;
    const int pick = pickUniqueId(minId, maxId, usedNormalEncounters_);

    switch (pick) {
        case 0: out.push_back(makeMonster("jaw_worm", 1)); break;
        case 1: out.push_back(makeMonster("cultist", 1)); break;
        case 2:
            out.push_back(makeMonster("red_louse", 1));
            out.push_back(makeMonster("green_louse", 2));
            break;
        case 3:
            out.push_back(makeMonster("acid_slime_m", 1));
            out.push_back(makeMonster("spike_slime_m", 2));
            break;
        case 4: out.push_back(makeMonster("vine_shambler", 1)); break;
        case 5: out.push_back(makeMonster("crab_spider", 1)); break;
        case 6: out.push_back(makeMonster("blue_slaver", 1)); break;
        case 7: out.push_back(makeMonster("snapping_jaxfruit", 1)); break;
        case 8: out.push_back(makeMonster("shrinker_beetle", 1)); break;
        case 9: out.push_back(makeMonster("fossil_stalker", 1)); break;
        case 10: out.push_back(makeMonster("looter", 1)); break;
        case 11:
            out.push_back(makeMonster("fungi_beast", 1));
            out.push_back(makeMonster("fungi_beast", 2));
            break;
        case 12: out.push_back(makeMonster("acid_slime_l", 1)); break;
        case 13: out.push_back(makeMonster("spike_slime_l", 1)); break;
        case 14:
            out.push_back(makeMonster("cultist", 1));
            out.push_back(makeMonster("red_louse", 2));
            break;
        case 15:
            out.push_back(makeMonster("fogmog", 1));
            out.push_back(makeMonster("vine_shambler", 2));
            break;
        case 16: out.push_back(makeMonster("mawler", 1)); break;
        case 17:
            out.push_back(makeMonster("seapunk", 1));
            out.push_back(makeMonster("crab_spider", 2));
            break;
        case 18: out.push_back(makeMonster("red_slaver", 1)); break;
        case 19:
            out.push_back(makeMonster("blue_slaver", 1));
            out.push_back(makeMonster("green_louse", 2));
            break;
        case 20:
            out.push_back(makeMonster("mad_gremlin", 1));
            out.push_back(makeMonster("sneaky_gremlin", 2));
            out.push_back(makeMonster("shield_gremlin", 3));
            out.push_back(makeMonster("gremlin_wizard", 4));
            break;
        case 21: out.push_back(makeMonster("cubex_construct", 1)); break;
        case 22:
            out.push_back(makeMonster("snapping_jaxfruit", 1));
            out.push_back(makeMonster("shrinker_beetle", 2));
            break;
        case 23:
            out.push_back(makeMonster("fossil_stalker", 1));
            out.push_back(makeMonster("fogmog", 2));
            break;
        case 24:
            out.push_back(makeMonster("cubex_construct", 1));
            out.push_back(makeMonster("red_louse", 2));
            break;
        default:
            out.push_back(makeMonster("seapunk", 1));
            out.push_back(makeMonster("mad_gremlin", 2));
            out.push_back(makeMonster("sneaky_gremlin", 3));
            break;
    }
    return out;
}

/*
    addCardToMasterDeck 向主牌组添加卡牌。
    -defId      内容库中的定义 ID。
    -upgraded   是否使用升级版卡牌。
    返回 新卡牌的实例 ID。
*/
CardInstanceId RunState::addCardToMasterDeck(const std::string& defId, bool upgraded) {
    CardInstance c;
    c.uid = deckIdGen_.next();
    c.defId = defId;
    c.upgraded = upgraded;
    const CardInstanceId uid = c.uid;
    masterDeck_.push_back(std::move(c));
    return uid;
}

/*
    removeCardFromMasterDeck 从主牌组移除一张牌。
    -uid   卡牌实例 ID。
    返回 成功移除时为 true。
*/
bool RunState::removeCardFromMasterDeck(CardInstanceId uid) {
    auto it = std::find_if(masterDeck_.begin(), masterDeck_.end(),
                           [uid](const CardInstance& c) { return c.uid == uid; });
    if (it == masterDeck_.end()) return false;
    masterDeck_.erase(it);
    return true;
}

/*
    upgradeCardInMasterDeck 升级主牌组中的一张牌。
    -uid   卡牌实例 ID。
    返回 成功升级时为 true。
*/
bool RunState::upgradeCardInMasterDeck(CardInstanceId uid) {
    for (auto& c : masterDeck_) {
        if (c.uid == uid && c.canUpgrade()) {
            c.upgrade();
            return true;
        }
    }
    return false;
}

/*
    transformCardInMasterDeck 替换主牌组中的一张牌。
    -uid              卡牌实例 ID。
    -outNewCardName   可选输出，接收转换后的牌名。
    返回 成功转换时为 true。
*/
bool RunState::transformCardInMasterDeck(CardInstanceId uid, std::string* outNewCardName) {
    for (auto& c : masterDeck_) {
        if (c.uid != uid) continue;
        const auto* oldDef = c.def();
        CardRarity targetRarity = oldDef ? oldDef->rarity : CardRarity::Common;
        if (targetRarity == CardRarity::Basic || targetRarity == CardRarity::Special || targetRarity == CardRarity::Curse) {
            targetRarity = CardRarity::Common;
        }
        auto pool = ContentDatabase::instance().cardsByRarity(targetRarity, player_.characterClass);
        if (pool.empty()) return false;
        const CardDef* picked = pool[static_cast<std::size_t>(
            rng_.stream(RngChannel::Card).nextInt(0, static_cast<int>(pool.size()) - 1))];
        c.defId = picked->id;
        c.upgraded = false;
        if (outNewCardName) *outNewCardName = c.displayName();
        return true;
    }
    return false;
}

/*
    findMasterDeckCard 在主牌组中查找卡牌实例。
    -uid   卡牌实例 ID。
    返回 未找到时返回 nullptr。
*/
const CardInstance* RunState::findMasterDeckCard(CardInstanceId uid) const {
    for (const auto& c : masterDeck_) {
        if (c.uid == uid) return &c;
    }
    return nullptr;
}

/*
    upgradeRandomCards 随机升级牌组中可升级的牌。
    -count             数量。
    -outUpgradedUids   可选输出，接收已升级卡牌的实例 ID。
    返回 实际升级数量。
*/
int RunState::upgradeRandomCards(int count, std::vector<CardInstanceId>* outUpgradedUids) {
    if (outUpgradedUids) outUpgradedUids->clear();
    std::vector<CardInstance*> candidates;
    for (auto& c : masterDeck_) {
        if (c.canUpgrade()) candidates.push_back(&c);
    }
    rng_.stream(RngChannel::Card).shuffle(candidates);
    int done = 0;
    for (int i = 0; i < count && i < static_cast<int>(candidates.size()); ++i) {
        CardInstance* picked = candidates[static_cast<std::size_t>(i)];
        picked->upgrade();
        if (outUpgradedUids) outUpgradedUids->push_back(picked->uid);
        ++done;
    }
    return done;
}

/*
    grantRelic 将遗物交给玩家并处理获取效果。
    -relicId   遗物定义 ID。
*/
void RunState::grantRelic(const std::string& relicId) {
    if (relicId.empty() || player_.hasRelic(relicId)) return;
    RelicInstance r;
    r.defId = relicId;
    r.counter = (relicId == "pen_nib") ? 0 : -1;
    player_.relics.push_back(std::move(r));
    RelicHooks::onRelicObtained(*this, relicId);
}

/*
    pickUnownedRelicId 从尚未持有的遗物中抽取候选项。
    -preferredTier   优先抽取的遗物等级。
    返回 选中的遗物 ID。
*/
std::string RunState::pickUnownedRelicId(RelicTier preferredTier) {
    const auto& db = ContentDatabase::instance();
    const char* clsKey = characterClassKey(player_.characterClass);
    std::vector<std::string> candidates;
    for (const auto* r : db.relicsByTier(preferredTier, player_.characterClass)) {
        if (r && !player_.hasRelic(r->id)) candidates.push_back(r->id);
    }
    if (candidates.empty()) {
        for (const auto& r : db.allRelics()) {
            if (r.tier == RelicTier::Starter || r.tier == RelicTier::Special) continue;
            if (r.relicClass != "All" && r.relicClass != clsKey) continue;
            if (!player_.hasRelic(r.id)) {
                candidates.push_back(r.id);
            }
        }
    }
    if (candidates.empty()) return "";
    return candidates[static_cast<std::size_t>(
        rng_.stream(RngChannel::Relic).nextInt(0, static_cast<int>(candidates.size()) - 1))];
}

/*
    grantRandomRelic 抽取并发放一件遗物。
    -preferredTier   优先抽取的遗物等级。
    返回 发放的遗物 ID。
*/
std::string RunState::grantRandomRelic(RelicTier preferredTier) {
    const std::string id = pickUnownedRelicId(preferredTier);
    if (!id.empty()) {
        grantRelic(id);
    }
    return id;
}

/*
    grantPotion 发放药水。
    -potionId   药水定义 ID。
    返回 成功放入药水槽时为 true。
*/
bool RunState::grantPotion(const std::string& potionId) {
    if (potionId.empty()) return false;
    if (static_cast<int>(player_.potions.size()) >= player_.maxPotionSlots) return false;
    player_.potions.push_back(PotionInstance{potionId});
    return true;
}

/*
    discardPotion 丢弃指定槽位的药水。
    -slot   药水槽下标。
    返回 成功移除时为 true。
*/
bool RunState::discardPotion(int slot) {
    if (slot < 0 || slot >= static_cast<int>(player_.potions.size())) return false;
    player_.potions.erase(player_.potions.begin() + slot);
    return true;
}

/*
    restHealAmount 计算营火休息的恢复量。
    返回 可恢复的生命值。
*/
int RunState::restHealAmount() const {
    return std::max(1, static_cast<int>(std::floor(player_.maxHp() * 0.30f)));
}

/*
    applyRestMend 在营火为队友治疗。
    -healerId       执行治疗的玩家 ID。
    -targetAllyId   接受治疗的队友 ID。
    返回 已行动、目标无效、目标为自己或目标已倒下时返回 false。
*/
bool RunState::applyRestMend(PlayerId healerId, PlayerId targetAllyId) {
    if (restActionTaken_) return false;
    Player* target = findPlayerById(targetAllyId);
    if (!target || target->uid == healerId || !target->isAlive()) return false;
    const int healAmt = std::max(1, static_cast<int>(std::floor(target->maxHp() * 0.30f)));
    target->heal(healAmt);
    restActionTaken_ = true;
    return true;
}

/*
    partyPlayers 列出队伍中的玩家。
    返回 玩家指针列表。
*/
std::vector<Player*> RunState::partyPlayers() {
    std::vector<Player*> out;
    out.push_back(&player_);
    for (auto& a : allies_) out.push_back(&a);
    return out;
}

/*
    partyPlayers 列出队伍中的玩家。
    返回 玩家指针列表。
*/
std::vector<const Player*> RunState::partyPlayers() const {
    std::vector<const Player*> out;
    out.push_back(&player_);
    for (const auto& a : allies_) out.push_back(&a);
    return out;
}

/*
    findPlayerById 查找队伍成员。
    -id   玩家 ID。
    返回 对应的玩家指针，未找到时返回 nullptr。
*/
Player* RunState::findPlayerById(PlayerId id) {
    if (player_.uid == id) return &player_;
    for (auto& a : allies_) {
        if (a.uid == id) return &a;
    }
    return nullptr;
}

/*
    findPlayerById 查找队伍成员。
    -id   玩家 ID。
    返回 对应的玩家指针，未找到时返回 nullptr。
*/
const Player* RunState::findPlayerById(PlayerId id) const {
    if (player_.uid == id) return &player_;
    for (const auto& a : allies_) {
        if (a.uid == id) return &a;
    }
    return nullptr;
}

/*
    addMemberDeckCard 向队员牌组添加一张卡牌。
    -pid        目标玩家 ID。
    -defId      内容库中的定义 ID。
    -upgraded   是否使用升级版卡牌。
*/
void RunState::addMemberDeckCard(PlayerId pid, const std::string& defId, bool upgraded) {
    if (pid == player_.uid) {
        addCardToMasterDeck(defId, upgraded);
        return;
    }
    for (std::size_t i = 0; i < allies_.size() && i < allyDecks_.size(); ++i) {
        if (allies_[i].uid == pid) {
            CardInstance c;
            c.uid = deckIdGen_.next();
            c.defId = defId;
            c.upgraded = upgraded;
            allyDecks_[i].push_back(std::move(c));
            return;
        }
    }
}

/*
    grantPotionForPlayer 发放药水。
    -pid        目标玩家 ID。
    -potionId   药水定义 ID。
    返回 成功放入药水槽时为 true。
*/
bool RunState::grantPotionForPlayer(PlayerId pid, const std::string& potionId) {
    Player* p = findPlayerById(pid);
    if (!p || potionId.empty()) return false;
    if (static_cast<int>(p->potions.size()) >= p->maxPotionSlots) return false;
    p->potions.push_back(PotionInstance{potionId});
    return true;
}

/*
    discardPotionForPlayer 丢弃指定槽位的药水。
    -pid    目标玩家 ID。
    -slot   药水槽下标。
    返回 成功移除时为 true。
*/
bool RunState::discardPotionForPlayer(PlayerId pid, int slot) {
    Player* p = findPlayerById(pid);
    if (!p || slot < 0 || slot >= static_cast<int>(p->potions.size())) return false;
    p->potions.erase(p->potions.begin() + slot);
    return true;
}

/*
    applyRestHeal 执行营火休息。
    返回 休息成功时为 true。
*/
bool RunState::applyRestHeal() {
    player_.heal(restHealAmount());
    return true;
}

/*
    localPlayer 获取本机控制的角色。
    返回 角色引用。
*/
Player& RunState::localPlayer() {
    if (Player* p = findPlayerById(localPlayerId_)) return *p;
    return player_;
}

/*
    localPlayer 获取本机控制的角色。
    返回 角色引用。
*/
const Player& RunState::localPlayer() const {
    if (const Player* p = findPlayerById(localPlayerId_)) return *p;
    return player_;
}

/*
    deckForPlayer 获取指定玩家的牌组。
    -pid   目标玩家 ID。
    返回 牌组引用。
*/
std::vector<CardInstance>& RunState::deckForPlayer(PlayerId pid) {
    if (pid == player_.uid) return masterDeck_;
    for (std::size_t i = 0; i < allies_.size() && i < allyDecks_.size(); ++i) {
        if (allies_[i].uid == pid) return allyDecks_[i];
    }
    return masterDeck_;
}

/*
    deckForPlayer 获取指定玩家的牌组。
    -pid   目标玩家 ID。
    返回 牌组引用。
*/
const std::vector<CardInstance>& RunState::deckForPlayer(PlayerId pid) const {
    if (pid == player_.uid) return masterDeck_;
    for (std::size_t i = 0; i < allies_.size() && i < allyDecks_.size(); ++i) {
        if (allies_[i].uid == pid) return allyDecks_[i];
    }
    return masterDeck_;
}

/*
    addCardToPlayerDeck 向指定玩家的牌组添加卡牌。
    -pid        目标玩家 ID。
    -defId      内容库中的定义 ID。
    -upgraded   是否使用升级版卡牌。
    返回 新卡牌的实例 ID。
*/
CardInstanceId RunState::addCardToPlayerDeck(PlayerId pid, const std::string& defId, bool upgraded) {
    CardInstance c;
    c.uid = deckIdGen_.next();
    c.defId = defId;
    c.upgraded = upgraded;
    const CardInstanceId id = c.uid;
    deckForPlayer(pid).push_back(std::move(c));
    return id;
}

/*
    removeCardFromPlayerDeck 从指定玩家的牌组删牌。
    -pid   目标玩家 ID。
    -uid   卡牌实例 ID。
    返回 成功移除时为 true。
*/
bool RunState::removeCardFromPlayerDeck(PlayerId pid, CardInstanceId uid) {
    auto& deck = deckForPlayer(pid);
    auto it = std::find_if(deck.begin(), deck.end(), [uid](const CardInstance& c) { return c.uid == uid; });
    if (it == deck.end()) return false;
    deck.erase(it);
    return true;
}

/*
    upgradeCardInPlayerDeck 升级指定玩家的一张牌。
    -pid   目标玩家 ID。
    -uid   卡牌实例 ID。
    返回 成功升级时为 true。
*/
bool RunState::upgradeCardInPlayerDeck(PlayerId pid, CardInstanceId uid) {
    auto& deck = deckForPlayer(pid);
    for (auto& c : deck) {
        if (c.uid == uid) {
            if (!c.canUpgrade()) return false;
            c.upgrade();
            return true;
        }
    }
    return false;
}

/*
    transformCardInPlayerDeck 转换指定玩家的一张牌。
    -pid              目标玩家 ID。
    -uid              卡牌实例 ID。
    -outNewCardName   可选输出，接收转换后的牌名。
    返回 成功替换时为 true。
*/
bool RunState::transformCardInPlayerDeck(PlayerId pid, CardInstanceId uid, std::string* outNewCardName) {
    Player* p = findPlayerById(pid);
    const CharacterClass cls = p ? p->characterClass : player_.characterClass;
    auto& deck = deckForPlayer(pid);
    for (auto& c : deck) {
        if (c.uid != uid) continue;
        const auto* oldDef = c.def();
        CardRarity targetRarity = oldDef ? oldDef->rarity : CardRarity::Common;
        if (targetRarity == CardRarity::Basic || targetRarity == CardRarity::Special || targetRarity == CardRarity::Curse) {
            targetRarity = CardRarity::Common;
        }
        auto pool = ContentDatabase::instance().cardsByRarity(targetRarity, cls, true, isMultiplayer());
        if (pool.empty()) return false;
        const CardDef* picked = pool[static_cast<std::size_t>(
            rng_.stream(RngChannel::Card).nextInt(0, static_cast<int>(pool.size()) - 1))];
        c.defId = picked->id;
        c.upgraded = false;
        if (outNewCardName) *outNewCardName = c.displayName();
        return true;
    }
    return false;
}

/*
    upgradeRandomCardsForPlayer 随机升级牌组中可升级的牌。
    -pid               目标玩家 ID。
    -count             数量。
    -outUpgradedUids   可选输出，接收已升级卡牌的实例 ID。
    返回 实际升级数量。
*/
int RunState::upgradeRandomCardsForPlayer(PlayerId pid, int count, std::vector<CardInstanceId>* outUpgradedUids) {
    if (outUpgradedUids) outUpgradedUids->clear();
    auto& deck = deckForPlayer(pid);
    std::vector<CardInstance*> candidates;
    for (auto& c : deck) {
        if (c.canUpgrade()) candidates.push_back(&c);
    }
    rng_.stream(RngChannel::Card).shuffle(candidates);
    int done = 0;
    for (int i = 0; i < count && i < static_cast<int>(candidates.size()); ++i) {
        CardInstance* picked = candidates[static_cast<std::size_t>(i)];
        picked->upgrade();
        if (outUpgradedUids) outUpgradedUids->push_back(picked->uid);
        ++done;
    }
    return done;
}

/*
    findPlayerDeckCard 按实例 ID 查找玩家的牌。
    -pid   目标玩家 ID。
    -uid   卡牌实例 ID。
    返回 未找到时返回 nullptr。
*/
const CardInstance* RunState::findPlayerDeckCard(PlayerId pid, CardInstanceId uid) const {
    const auto& deck = deckForPlayer(pid);
    for (const auto& c : deck) {
        if (c.uid == uid) return &c;
    }
    return nullptr;
}

/*
    grantRelicForPlayer 将遗物交给玩家并处理获取效果。
    -pid       目标玩家 ID。
    -relicId   遗物定义 ID。
*/
void RunState::grantRelicForPlayer(PlayerId pid, const std::string& relicId) {
    Player* p = findPlayerById(pid);
    if (!p || relicId.empty() || p->hasRelic(relicId)) return;
    RelicInstance r;
    r.defId = relicId;
    r.counter = (relicId == "pen_nib") ? 0 : -1;
    p->relics.push_back(std::move(r));
    if (relicId == "tiny_house") {
        upgradeRandomCardsForPlayer(pid, 1);
    }
    RelicHooks::onRelicObtainedForPlayer(*p, relicId);
}

/*
    pickUnownedRelicIdForPlayer 从尚未持有的遗物中抽取候选项。
    -pid             目标玩家 ID。
    -preferredTier   优先抽取的遗物等级。
    返回 选中的遗物 ID。
*/
std::string RunState::pickUnownedRelicIdForPlayer(PlayerId pid, RelicTier preferredTier) {
    const Player* p = findPlayerById(pid);
    if (!p) p = &player_;
    const auto& db = ContentDatabase::instance();
    const char* clsKey = characterClassKey(p->characterClass);
    std::vector<std::string> candidates;
    for (const auto* r : db.relicsByTier(preferredTier, p->characterClass, isMultiplayer())) {
        if (r && !p->hasRelic(r->id)) candidates.push_back(r->id);
    }
    if (candidates.empty()) {
        for (const auto& r : db.allRelics()) {
            if (r.tier == RelicTier::Starter || r.tier == RelicTier::Special) continue;
            if (r.relicClass != "All" && r.relicClass != clsKey) continue;
            if (!p->hasRelic(r.id)) candidates.push_back(r.id);
        }
    }
    if (candidates.empty()) return "";
    return candidates[static_cast<std::size_t>(
        rng_.stream(RngChannel::Relic).nextInt(0, static_cast<int>(candidates.size()) - 1))];
}

/*
    grantRandomRelicForPlayer 抽取并发放一件遗物。
    -pid             目标玩家 ID。
    -preferredTier   优先抽取的遗物等级。
    返回 发放的遗物 ID。
*/
std::string RunState::grantRandomRelicForPlayer(PlayerId pid, RelicTier preferredTier) {
    const std::string id = pickUnownedRelicIdForPlayer(pid, preferredTier);
    if (!id.empty()) grantRelicForPlayer(pid, id);
    return id;
}

/*
    restHealAmountForPlayer 计算营火休息的恢复量。
    -pid   目标玩家 ID。
    返回 可恢复的生命值。
*/
int RunState::restHealAmountForPlayer(PlayerId pid) const {
    const Player* p = findPlayerById(pid);
    if (!p) p = &player_;
    return std::max(1, static_cast<int>(std::floor(p->maxHp() * 0.30f)));
}

/*
    applyRestHealForPlayer 执行营火休息。
    -pid   目标玩家 ID。
    返回 休息成功时为 true。
*/
bool RunState::applyRestHealForPlayer(PlayerId pid) {
    Player* p = findPlayerById(pid);
    if (!p) return false;
    if (hasPlayerTakenRestAction(pid)) return false;
    p->heal(restHealAmountForPlayer(pid));
    markPlayerRestAction(pid);
    return true;
}

/*
    hasPlayerTakenRestAction 判断玩家是否已在本次营火行动。
    -pid   目标玩家 ID。
*/
bool RunState::hasPlayerTakenRestAction(PlayerId pid) const {
    if (!isMultiplayer()) return restActionTaken_;
    return restActionTakenByPlayer_.count(pid.value()) > 0;
}

/*
    markPlayerRestAction 记录玩家已完成营火行动。
    -pid   目标玩家 ID。
*/
void RunState::markPlayerRestAction(PlayerId pid) {
    restActionTakenByPlayer_.insert(pid.value());
    if (!isMultiplayer() || pid == localPlayerId_) {
        restActionTaken_ = true;
    }
}

/*
    hasPlayerResolvedEvent 判断玩家是否已处理当前事件。
    -pid   目标玩家 ID。
*/
bool RunState::hasPlayerResolvedEvent(PlayerId pid) const {
    if (!isMultiplayer()) return eventResolved_;
    return eventResolvedByPlayer_.count(pid.value()) > 0;
}

/*
    markPlayerResolvedEvent 标记玩家已处理当前事件。
    -pid   目标玩家 ID。
*/
void RunState::markPlayerResolvedEvent(PlayerId pid) {
    eventResolvedByPlayer_.insert(pid.value());
    if (!isMultiplayer() || pid == localPlayerId_) {
        eventResolved_ = true;
    }
}

void RunState::checkMapVotes() {
    if (phase() != RunPhase::MapScreen) return;
    std::vector<PlayerId> required;
    for (const auto* p : partyPlayers())
        if (!offline(p->uid)) required.push_back(p->uid);
    MapNodeId chosen;
    if (mapVote_.hasUnanimousChoice(required, map().reachableNextNodes(currentNodeId()), chosen))
        enterMapNode(chosen);
}

void RunState::checkRoomReady() {
    if (!allPlayersRoomReady()) return;
    switch (phase()) {
        case RunPhase::NeowBlessing: completeNeowAndOpenMap(); break;
        case RunPhase::ShopScreen: case RunPhase::TreasureRoom: case RunPhase::RestSite:
        case RunPhase::EventRoom: case RunPhase::PostCombatReward:
            completeNonCombatRoomAndOpenMap(); break;
        default: break;
    }
}

bool RunState::reconcileMembers(const std::vector<CoopMemberSlot>& members) {
    if (sessionMode_ != SessionMode::CoopHost || members.empty()) return false;
    std::vector<PlayerId> absent;
    bool changed = false;
    for (const auto* player : partyPlayers()) {
        const auto id = player->uid;
        if (id == localPlayerId_) continue;
        const bool missing = std::none_of(members.begin(), members.end(), [id](const auto& member) {
            return member.playerId == id && member.connected;
        });
        if (missing) absent.push_back(id);
        if (missing == offline(id)) continue;
        changed = true;
        if (missing) {
            offlinePlayers_.insert(id.value());
            mapVote_.clearVote(id);
            setPlayerRoomReady(id, false);
        } else offlinePlayers_.erase(id.value());
    }
    if (!changed) return false;
    if (phase() == RunPhase::InCombat && combat_) {
        combat_->updateParticipation(absent);
        if (combat_->isCombatOver()) finishCombat(combat_->isVictory());
    } else if (phase() == RunPhase::MapScreen) checkMapVotes();
    else checkRoomReady();
    return true;
}

/*
    clearRoomReady 清空当前房间的准备记录。
*/
void RunState::clearRoomReady() {
    roomReadyPlayers_.clear();
}

/*
    setPlayerRoomReady 更新玩家的准备状态。
    -pid     目标玩家 ID。
    -ready   是否已准备好。
*/
void RunState::setPlayerRoomReady(PlayerId pid, bool ready) {
    if (ready && !offline(pid)) roomReadyPlayers_.insert(pid.value());
    else roomReadyPlayers_.erase(pid.value());
}

/*
    isPlayerRoomReady 判断玩家在本房间是否已准备。
    -pid   目标玩家 ID。
*/
bool RunState::isPlayerRoomReady(PlayerId pid) const {
    return roomReadyPlayers_.count(pid.value()) > 0;
}

/*
    requiredRoomReadyCount 统计当前房间需要准备的玩家人数。
*/
int RunState::requiredRoomReadyCount() const {
    int c = 0;
    for (const Player* p : partyPlayers()) {
        if (p && !offline(p->uid)) ++c;
    }
    return std::max(1, c);
}

/*
    roomReadyCount 统计已准备的玩家人数。
*/
int RunState::roomReadyCount() const {
    return static_cast<int>(roomReadyPlayers_.size());
}

/*
    allPlayersRoomReady 判断需要参与的玩家是否都已准备。
*/
bool RunState::allPlayersRoomReady() const {
    for (const Player* p : partyPlayers()) {
        if (p && !offline(p->uid) && roomReadyPlayers_.count(p->uid.value()) == 0) return false;
    }
    return true;
}

/*
    clearPerPlayerRewards 清理各玩家的房间奖励记录。
*/
void RunState::clearPerPlayerRewards() {
    rewardGoldClaimed_.clear();
    rewardRelicClaimed_.clear();
    rewardExtraRelicClaimed_.clear();
    rewardPotionClaimed_.clear();
    rewardCardClaimed_.clear();
}

/*
    hasClaimedReward 检查玩家是否已领取该类奖励。
    -pid    目标玩家 ID。
    -kind   奖励类别，依次为金币、遗物、额外遗物、药水和卡牌。
*/
bool RunState::hasClaimedReward(PlayerId pid, int kind) const {
    if (!isMultiplayer()) {
        switch (kind) {
            case 0: return pendingRewards_.goldClaimed;
            case 1: return pendingRewards_.relicClaimed;
            case 2: return pendingRewards_.extraRelicClaimed;
            case 3: return pendingRewards_.potionClaimed;
            case 4: return pendingRewards_.cardClaimed;
            default: return false;
        }
    }
    const std::uint32_t v = pid.value();
    switch (kind) {
        case 0: return rewardGoldClaimed_.count(v) > 0;
        case 1: return rewardRelicClaimed_.count(v) > 0;
        case 2: return rewardExtraRelicClaimed_.count(v) > 0;
        case 3: return rewardPotionClaimed_.count(v) > 0;
        case 4: return rewardCardClaimed_.count(v) > 0;
        default: return false;
    }
}

/*
    markClaimedReward 记录玩家已领取该类奖励。
    -pid    目标玩家 ID。
    -kind   奖励类别，依次为金币、遗物、额外遗物、药水和卡牌。
*/
void RunState::markClaimedReward(PlayerId pid, int kind) {
    const std::uint32_t v = pid.value();
    auto it = rewardsByPlayer_.find(v);
    CombatRewards* perPlayer = (it != rewardsByPlayer_.end()) ? &it->second : nullptr;
    switch (kind) {
        case 0:
            rewardGoldClaimed_.insert(v);
            if (perPlayer) perPlayer->goldClaimed = true;
            if (!isMultiplayer() || pid == localPlayerId_) pendingRewards_.goldClaimed = true;
            break;
        case 1:
            rewardRelicClaimed_.insert(v);
            if (perPlayer) perPlayer->relicClaimed = true;
            if (!isMultiplayer() || pid == localPlayerId_) pendingRewards_.relicClaimed = true;
            break;
        case 2:
            rewardExtraRelicClaimed_.insert(v);
            if (perPlayer) perPlayer->extraRelicClaimed = true;
            if (!isMultiplayer() || pid == localPlayerId_) pendingRewards_.extraRelicClaimed = true;
            break;
        case 3:
            rewardPotionClaimed_.insert(v);
            if (perPlayer) perPlayer->potionClaimed = true;
            if (!isMultiplayer() || pid == localPlayerId_) pendingRewards_.potionClaimed = true;
            break;
        case 4:
            rewardCardClaimed_.insert(v);
            if (perPlayer) perPlayer->cardClaimed = true;
            if (!isMultiplayer() || pid == localPlayerId_) pendingRewards_.cardClaimed = true;
            break;
        default: break;
    }
}

/*
    eventSummaryForPlayer 获取玩家的事件结果说明。
    -pid   目标玩家 ID。
*/
const std::string& RunState::eventSummaryForPlayer(PlayerId pid) const {
    if (!isMultiplayer()) return eventSummary_;
    auto it = eventSummaryByPlayer_.find(pid.value());
    return (it != eventSummaryByPlayer_.end()) ? it->second : eventSummary_;
}

/*
    setPlayerEventSummary 保存玩家的事件结果说明。
    -pid       目标玩家 ID。
    -summary   供房间页面显示的结果说明。
*/
void RunState::setPlayerEventSummary(PlayerId pid, const std::string& summary) {
    eventSummaryByPlayer_[pid.value()] = summary;
    if (!isMultiplayer() || pid == localPlayerId_) {
        eventSummary_ = summary;
    }
}

/*
    restSummaryForPlayer 获取玩家的营火行动说明。
    -pid   目标玩家 ID。
*/
const std::string& RunState::restSummaryForPlayer(PlayerId pid) const {
    static const std::string kEmpty;
    auto it = restSummaryByPlayer_.find(pid.value());
    return (it != restSummaryByPlayer_.end()) ? it->second : kEmpty;
}

/*
    setPlayerRestSummary 保存玩家的营火行动说明。
    -pid       目标玩家 ID。
    -summary   供房间页面显示的结果说明。
*/
void RunState::setPlayerRestSummary(PlayerId pid, const std::string& summary) {
    restSummaryByPlayer_[pid.value()] = summary;
}

/*
    canReceiveOfferedCard 检查角色能否获得候选卡牌。
    -pid     目标玩家 ID。
    -defId   内容库中的定义 ID。
*/
bool RunState::canReceiveOfferedCard(PlayerId pid, const std::string& defId) const {
    const auto* owner = findPlayerById(pid);
    const auto* card = ContentDatabase::instance().findCard(defId);
    return owner && card && offers::eligible(*card, characterClassKey(owner->characterClass), isMultiplayer());
}

/*
    claimCardReward 领取指定位置的卡牌奖励。
    -pid     目标玩家 ID。
    -index   选项下标。
    返回 成功领取时为 true。
*/
bool RunState::claimCardReward(PlayerId pid, int index) {
    if (phase() != RunPhase::PostCombatReward || index < 0 || !findPlayerById(pid) ||
        hasClaimedReward(pid, 4)) return false;
    const auto& choices = static_cast<const RunState&>(*this).pendingRewardsForPlayer(pid).cardChoices;
    if (static_cast<std::size_t>(index) >= choices.size()) return false;
    const auto& card = choices[static_cast<std::size_t>(index)];
    if (!canReceiveOfferedCard(pid, card.defId)) return false;
    addCardToPlayerDeck(pid, card.defId, card.upgraded);
    markClaimedReward(pid, 4);
    return true;
}

// Missing per-player data must never borrow the local player's inventory.
/*
    pendingRewardsForPlayer 获取玩家本次待领取的奖励。
    -pid   目标玩家 ID。
*/
CombatRewards& RunState::pendingRewardsForPlayer(PlayerId pid) {
    return isMultiplayer() ? rewardsByPlayer_[pid.value()] : pendingRewards_;
}

/*
    pendingRewardsForPlayer 获取玩家本次待领取的奖励。
    -pid   目标玩家 ID。
*/
const CombatRewards& RunState::pendingRewardsForPlayer(PlayerId pid) const {
    if (!isMultiplayer()) return pendingRewards_;
    const auto it = rewardsByPlayer_.find(pid.value());
    static const CombatRewards empty;
    return it == rewardsByPlayer_.end() ? empty : it->second;
}

/*
    shopForPlayer 获取玩家在当前商店的库存。
    -pid   目标玩家 ID。
*/
ShopInventory& RunState::shopForPlayer(PlayerId pid) {
    return isMultiplayer() ? shopsByPlayer_[pid.value()] : activeShop_;
}

/*
    shopForPlayer 获取玩家在当前商店的库存。
    -pid   目标玩家 ID。
*/
const ShopInventory& RunState::shopForPlayer(PlayerId pid) const {
    if (!isMultiplayer()) return activeShop_;
    const auto it = shopsByPlayer_.find(pid.value());
    static const ShopInventory empty;
    return it == shopsByPlayer_.end() ? empty : it->second;
}

/*
    shopRemovalsUsedForPlayer 查询玩家累计在商店删牌的次数。
    -pid   目标玩家 ID。
*/
int RunState::shopRemovalsUsedForPlayer(PlayerId pid) const {
    if (!isMultiplayer()) return shopRemovalsUsed_;
    auto it = shopRemovalsByPlayer_.find(pid.value());
    return (it != shopRemovalsByPlayer_.end()) ? it->second : 0;
}

/*
    incrementShopRemovalsForPlayer 累加一次商店删牌记录。
    -pid   目标玩家 ID。
*/
void RunState::incrementShopRemovalsForPlayer(PlayerId pid) {
    if (!isMultiplayer()) {
        ++shopRemovalsUsed_;
        return;
    }
    shopRemovalsByPlayer_[pid.value()] += 1;
    if (pid == localPlayerId_) {
        shopRemovalsUsed_ = shopRemovalsByPlayer_[pid.value()];
    }
}

/*
    cardRarityPityForPlayer 查询稀有卡牌的概率修正值。
    -pid   目标玩家 ID。
*/
int RunState::cardRarityPityForPlayer(PlayerId pid) const {
    if (!isMultiplayer()) return cardRarityPity_;
    auto it = cardRarityPityByPlayer_.find(pid.value());
    return (it != cardRarityPityByPlayer_.end()) ? it->second : -5;
}

/*
    bumpCardRarityPityForPlayer 调整稀有卡牌的概率修正值。
    -pid     目标玩家 ID。
    -delta   调整量。
*/
void RunState::bumpCardRarityPityForPlayer(PlayerId pid, int delta) {
    if (!isMultiplayer()) {
        cardRarityPity_ += delta;
        return;
    }
    auto it = cardRarityPityByPlayer_.find(pid.value());
    const int cur = (it != cardRarityPityByPlayer_.end()) ? it->second : -5;
    cardRarityPityByPlayer_[pid.value()] = cur + delta;
    if (pid == localPlayerId_) {
        cardRarityPity_ = cur + delta;
    }
}

/*
    resetCardRarityPityForPlayer 重置稀有卡牌的概率修正值。
    -pid   目标玩家 ID。
*/
void RunState::resetCardRarityPityForPlayer(PlayerId pid) {
    if (!isMultiplayer()) {
        cardRarityPity_ = -5;
        return;
    }
    cardRarityPityByPlayer_[pid.value()] = -5;
    if (pid == localPlayerId_) {
        cardRarityPity_ = -5;
    }
}

/*
    potionDropChanceForPlayer 查询玩家当前的药水掉落概率。
    -pid   目标玩家 ID。
*/
int RunState::potionDropChanceForPlayer(PlayerId pid) const {
    if (!isMultiplayer()) return potionDropChance_;
    auto it = potionDropChanceByPlayer_.find(pid.value());
    return (it != potionDropChanceByPlayer_.end()) ? it->second : 40;
}

/*
    adjustPotionDropChanceForPlayer 调整玩家的药水掉落概率。
    -pid     目标玩家 ID。
    -delta   调整量。
*/
void RunState::adjustPotionDropChanceForPlayer(PlayerId pid, int delta) {
    if (!isMultiplayer()) {
        potionDropChance_ += delta;
        return;
    }
    auto it = potionDropChanceByPlayer_.find(pid.value());
    const int cur = (it != potionDropChanceByPlayer_.end()) ? it->second : 40;
    potionDropChanceByPlayer_[pid.value()] = cur + delta;
    if (pid == localPlayerId_) {
        potionDropChance_ = cur + delta;
    }
}

} // namespace spire
