#include "battle_impl.hpp"
#include "core/model/DamageCalculator.h"
#include "core/model/Potion.h"
#include <algorithm>
#include <set>
#include <tuple>

namespace spire::battle {
namespace {
using detail::require;
using Action=ActionKind;
using Reason=RejectReason;
using State=ServiceStatus;
using Scope=::spire::ContentDatabase::Scope;
IntentResult result(Reason reason) { return {reason==Reason::None,reason}; }
bool needsTarget(TargetType t) { return t==TargetType::SingleEnemy || t==TargetType::SingleAlly; }

const EncounterDef& selectEncounter(const ContentRegistry& content, const BattleConfig& config, ScopedRng& rng) {
    if (config.encounter) return content.encounter(config.encounter);
    std::vector<const EncounterDef*> candidates;
    for (const auto& e : content.encounters)
        if (e.room==config.room && e.act==config.act) candidates.push_back(&e);
    require(!candidates.empty(),"No encounter matches act and room");
    return *rng.stream(RngChannel::Monster).pickOne(candidates);
}
}

BattleService::Impl::Impl(BattleSnapshot snapshot, BattleConfig config,
        const ContentRegistry& source, const EffectLibrary& effects)
    : content(source),catalog(detail::compileRegistry(source,effects)),
      initial(std::move(snapshot)),rng(config.seed) {
    Scope scope(catalog->database);
    require(!initial.party.empty() && initial.party.size()<=4,"Expected 1 to 4 players");
    std::set<EntityId> ids;
    std::vector<Player*> party;
    std::vector<std::vector<NativeCard>> decks;
    players.reserve(initial.party.size());
    for (const auto& row : initial.party) {
        require(row.id && ids.insert(row.id).second,"Invalid or duplicate player ID");
        require(row.hp>=0 && row.hp<=row.maxHp && row.maxHp>0 && row.maxEnergy>0,"Invalid player HP or energy");
        auto& p=players.emplace_back();
        p.uid=PlayerId(row.id);
        p.setName(row.characterId);
        p.initHp(row.hp,row.maxHp);
        p.gold=row.gold;
        p.maxEnergy=row.maxEnergy;
        p.characterClass=detail::heroClass(row.heroClass);
        party.push_back(&p);
        std::set<std::uint32_t> seen;
        auto& deck=decks.emplace_back();
        for (const auto& c : row.deck) {
            require(c.uid && c.uid<UINT32_MAX-1024 && seen.insert(c.uid).second,"Invalid or duplicate card uid");
            require(catalog->cards.count(c.defId),"Unknown deck card "+std::to_string(c.defId));
            require(validPickPair(c.minPick,c.maxPick),"Invalid minPick/maxPick for card uid "+std::to_string(c.uid));
            auto& instance=deck.emplace_back(::spire::CardInstance{CardInstanceId(c.uid),catalog->cards.at(c.defId),c.upgraded,c.costDelta});
            instance.minPick=c.minPick;
            instance.maxPick=c.maxPick;
        }
        for (const auto& r : row.relics) {
            require(catalog->relics.count(r.defId),"Unknown relic "+std::to_string(r.defId));
            p.relics.push_back({catalog->relics.at(r.defId),r.counter,false});
        }
        auto& viewSlots=slots[row.id];
        for (const auto& item : row.potions) {
            const auto& def=content.potion(item.defId);
            auto idx=static_cast<std::uint32_t>(p.potions.size());
            p.potions.push_back({item.consumed?"":catalog->potions.at(item.defId)});
            viewSlots.push_back({idx,item.defId,item.consumed,def.key});
        }
    }
    const auto& encounter=selectEncounter(content,config,rng);
    require(!encounter.enemies.empty(),"Encounter has no enemies");
    current.encounter=encounter.id;
    std::vector<Monster> monsters;
    EntityId next=1000;
    for (auto id : encounter.enemies) {
        const auto& def=content.enemy(id);
        while (ids.count(next)) ++next;
        auto& m=monsters.emplace_back();
        m.uid=MonsterInstanceId(next++);
        m.defId=catalog->enemies.at(id);
        m.setName(def.name);
        m.spriteKey=def.sprite;
        const auto* data=catalog->database.findMonster(m.defId);
        require(data!=nullptr,"Unknown monster "+m.defId);
        m.tier=data->tier;
        const int hp=rng.stream(RngChannel::Monster).nextInt(def.minHp,def.maxHp);
        m.initHp(hp,hp);
    }
    ownedEngine=std::make_unique<CombatEngine>(party,bus,rng);
    engine=ownedEngine.get();
    participants=party;
    engine->preservePotionSlots();
    connect();
    engine->startCoopCombat(decks,std::move(monsters),encounter.room==RoomType::Elite,encounter.room==RoomType::Boss);
    advance();
}

// Bind to the party already owned by RunState. Starting another CombatEngine
// here would reshuffle the deck and desynchronize the run's random streams.
BattleService::Impl::Impl(CombatEngine& live, const ContentRegistry& registry, bool network)
    : content(registry), catalog(registry.catalog), engine(&live), participants(live.party()) {
    require(catalog && !participants.empty(), "Missing campaign catalog or party");
    for (auto* p : participants) {
        auto& before = initial.party.emplace_back();
        before.id=p->uid.value();
        before.hp=p->hp();
        before.maxHp=p->maxHp();
        before.gold=p->gold;
        before.characterId=std::string(characterSpriteKey(p->characterClass)).substr(5);
        for (const auto& item : p->relics) {
            const auto* def=catalog->database.findRelic(item.defId);
            require(def!=nullptr, "Missing relic "+item.defId);
            before.relics.push_back({static_cast<RelicId>(def->apiId),item.counter});
        }
        auto& inventory=slots[before.id];
        for (const auto& item : p->potions) {
            const auto* def=catalog->database.findPotion(item.defId);
            require(def!=nullptr, "Missing potion "+item.defId);
            const auto id=static_cast<PotionId>(def->apiId);
            inventory.push_back({static_cast<unsigned>(inventory.size()),id,false,content.potion(id).key});
        }
    }
    if (!network) {
        engine->preservePotionSlots();
        connect();
    }
}

BattleService::BattleService(CombatEngine& live, const ContentRegistry& registry, bool network)
    : impl_(std::make_unique<Impl>(live,registry,network)) {}


// The authority owns simulation. Rebind after applying a snapshot because the
// snapshot may replace the engine and its player storage. Never flush it here.
void BattleService::syncNetwork(CombatEngine* live, EntityId actor,
                                std::function<bool(const GameCommand&)> sender, bool victory) {
    auto& data=*impl_;
    Scope scope(data.catalog->database);
    data.engine=live;
    data.local=actor;
    data.send=std::move(sender);
    auto old=std::move(data.prompt);
    data.prompt.reset();
    data.participants.clear();
    data.slots.clear();
    if (!live) {
        data.outcome.victory=victory;
        data.current.readyActors.clear();
        data.state=State::Finished;
        return;
    }
    data.participants=live->party();
    for (auto* p : data.participants) data.slots.try_emplace(p->uid.value());
    data.readPrompt();
    if (old && data.prompt) {
        auto& q=*data.prompt;
        if (old->actor==q.actor && old->minPick==q.minPick && old->maxPick==q.maxPick &&
            old->promptKey==q.promptKey && std::equal(old->options.begin(),old->options.end(),
                q.options.begin(),q.options.end(),[](const auto& a,const auto& b){return a.id==b.id;}))
            q.requestId=old->requestId;
    }
    data.state=data.prompt ? State::AwaitChoice : State::AwaitAction;
    data.refresh();
}

BattleCardView BattleService::Impl::cardView(const Player& p,const NativeCard& c,bool inHand) const {
    const auto* def=c.def();
    require(def!=nullptr,"Missing combat card "+c.defId);
    BattleCardView v;
    v.uid=c.uid.value();
    v.defId=static_cast<CardId>(def->apiId);
    const auto& row=content.card(v.defId);
    v.nameKey=row.key;
    v.type=row.type;
    v.upgraded=c.upgraded;
    v.target=inHand ? detail::publicTarget(engine->effectiveCardTargetFor(p,c)) : row.target;
    if (row.target==TargetType::RandomEnemy) v.target=row.target;
    v.cost=inHand ? engine->effectiveCardCostFor(p,c) :
        (c.upgraded && row.upgradedCost>=0 ? row.upgradedCost : row.cost)+c.combatCostDelta;
    v.starCost=c.starCost();
    v.xCost=c.isXCost();
    v.exhaust=c.isExhaust();
    v.ethereal=c.isEthereal();
    v.retain=c.isRetain();
    if (inHand) {
        if (c.baseBlock()>0) v.previewBlock=engine->previewBlockFor(p.uid,c);
        if (c.baseDamage()>0 && v.target!=TargetType::SingleEnemy)
            v.previewDamage=engine->previewDamageFor(p.uid,c,nullptr);
    }
    return v;
}

std::vector<BattleStatusView> BattleService::Impl::statuses(const Combatant& unit) const {
    std::vector<BattleStatusView> list;
    for (auto& entry : unit.powers().entries()) {
        if (!entry.second.amount) continue;
        auto id=StatusId(int(entry.first)+1);
        std::string key=powerIconKey(entry.first);
        for (const auto& def : content.statuses) if (def.id==id) { key=def.key; break; }
        list.push_back({id,entry.second.amount,key});
    }
    std::sort(list.begin(),list.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    return list;
}

void BattleService::Impl::refresh() {
    current.party.clear();
    current.readyActors.clear();
    current.enemies.clear();
    current.round=engine->turnNumber();
    for (std::size_t i=0;i<participants.size();++i) {
        const auto& p=*participants[i];
        const auto& s=*engine->slotFor(p.uid);
        auto& v=current.party.emplace_back();
        v.id=p.uid.value();
        v.characterId=local ? std::string(characterSpriteKey(p.characterClass)).substr(5) : initial.party[i].characterId;
        v.alive=p.isAlive();
        v.hp=p.hp();
        v.maxHp=p.maxHp();
        v.block=p.block();
        v.energy=p.energy;
        v.maxEnergy=p.maxEnergy;
        v.stars=p.stars;
        v.forgeBonus=p.forgeBonus;
        v.ostyHp=p.ostyHp;
        v.ostyMaxHp=p.ostyMaxHp;
        v.endedTurn=local ? engine->isPlayerTurnReady(p.uid) : s.turnEnded;
        v.statuses=statuses(p);
        if (state==State::AwaitAction && v.alive &&
            (local ? v.id==local && !engine->isPlayerTurnForcedEnded(p.uid) : !v.endedTurn))
            current.readyActors.push_back(v.id);
        for (auto& c : s.hand) v.hand.push_back(cardView(p,c,true));
        v.drawPileCount=static_cast<std::uint32_t>(s.drawPile.size());
        v.discardPileCount=static_cast<std::uint32_t>(s.discardPile.size());
        v.exhaustPileCount=static_cast<std::uint32_t>(s.exhaustPile.size());
        for (const auto& r : p.relics) v.relics.push_back(catalog->database.findRelic(r.defId)->apiId);
        auto& items=slots.at(v.id);
        for (std::size_t j=0;j<p.potions.size();++j) {
            const auto& id=p.potions[j].defId;
            if (id.empty()) continue;
            while (j>=items.size()) items.push_back({static_cast<unsigned>(items.size()),0,true,{}});
            const PotionId defId=catalog->database.findPotion(id)->apiId;
            if (items[j].consumed || items[j].defId!=defId) {
                items[j]={static_cast<unsigned>(j),defId,false,content.potion(defId).key};
                if (!local) delta(RunDelta::Kind::GainPotion,v.id,defId,static_cast<int>(j));
            }
        }
        v.potions=items;
    }
    for (const auto& m : engine->monsters()) {
        auto& v=current.enemies.emplace_back();
        v.id=monsterId(m.uid.value());
        auto def=catalog->database.findMonster(m.defId);
        require(def!=nullptr,"Missing enemy "+m.defId);
        v.defId=def->apiId;
        v.hp=m.hp();
        v.maxHp=m.maxHp();
        v.block=m.block();
        v.alive=m.isAlive();
        v.statuses=statuses(m);
        if (!v.alive || state==State::Finished) continue;
        v.intentMove=static_cast<MoveId>(m.intent.moveId);
        v.intentName=m.intent.moveName;
        v.intentHits=m.intent.baseDamage>0?m.intent.hitCount:0;
        v.intentBlock=m.intent.blockGain;
        if (m.intent.baseDamage>0 || m.intent.debuffAmount || m.intent.statusCount) {
            for (auto* member : participants) if (member->isAlive()) {
                const auto& p=*member;
                v.intentTargets.push_back(p.uid.value());
                if (v.intentTargets.size()==1 && v.intentHits)
                    v.intentValue=DamageCalculator::computeMonsterAttackDamage(m.intent.baseDamage,m,p);
            }
            if (v.intentTargets.size()==1) v.intentTarget=v.intentTargets.front();
        }
    }
}

void BattleService::Impl::readPrompt() {
    for (auto* member : participants) {
        const auto& p=*member;
        const auto& choice=engine->slotFor(p.uid)->pendingChoice;
        if (!choice.active || (local && p.uid.value()!=local)) continue;
        auto& q=prompt.emplace();
        q.requestId=++requestSequence;
        q.actor=p.uid.value();
        q.minPick=choice.minPick;
        q.maxPick=choice.maxPick;
        q.promptKey=choice.promptTitle;
        for (const auto& card : choice.candidates)
            q.options.push_back({card.uid.value(),content.card(card.def()->apiId).key});
        break;
    }
}

ServiceStatus BattleService::Impl::advance() {
    if (state==State::Finished || prompt) return state;
    engine->checkEndOfCombatConditions();
    engine->flushActions();
    if (engine->isCombatOver()) {
        state=State::Finished;
    } else if (engine->phase()==CombatPhase::WaitingForCardChoice) {
        state=State::AwaitChoice;
        readPrompt();
        require(prompt.has_value(),"Choice phase without prompt");
    } else {
        require(engine->actions().isIdle() && engine->phase()==CombatPhase::PlayerInput,
                "Action limit exceeded or invalid phase");
        state=State::AwaitAction;
    }
    refresh();
    if (state==State::Finished) finish();
    return state;
}

IntentResult BattleService::Impl::validate(const IntentRequest& req,bool withTarget) const {
    if (state==State::Finished) return result(Reason::BattleFinished);
    if (state!=State::AwaitAction) return result(Reason::WrongPhase);
    const auto actor=PlayerId(req.actor);
    auto slot=engine->slotFor(actor);
    if (!slot || (local && local!=req.actor)) return result(Reason::ActorNotFound);
    const auto& p=*slot->player;
    if (!p.isAlive()) return result(Reason::ActorDead);
    if (local && req.kind==Action::EndTurn && !engine->isPlayerTurnForcedEnded(actor))
        return result(Reason::None);
    if (slot->turnEnded || (local && engine->isPlayerTurnReady(actor))) return result(Reason::ActorEndedTurn);
    TargetType target=TargetType::None;
    if (req.kind==Action::EndTurn) return result(Reason::None);
    if (req.kind==Action::PlayCard) {
        const auto* card=engine->findCardInHand(actor,CardInstanceId(req.itemUid));
        if (!card) return result(Reason::ItemNotFound);
        if (!card->isPlayableType() || engine->isRestrictedByRinging(actor) ||
            (p.hasRelic("velvet_choker") && slot->cardsPlayedThisTurn>=6))
            return result(Reason::ForbiddenByRule);
        if (!card->isXCost() && p.energy<engine->effectiveCardCostFor(p,*card))
            return result(Reason::NotEnoughEnergy);
        if (card->starCost()>p.stars) return result(Reason::ForbiddenByRule);
        target=detail::publicTarget(engine->effectiveCardTargetFor(p,*card));
    } else if (req.kind==Action::UsePotion) {
        const auto& items=slots.at(req.actor);
        if (req.itemUid>=items.size()) return result(Reason::ItemNotFound);
        const auto& potion=items[req.itemUid];
        if (potion.consumed) return result(Reason::PotionConsumed);
        const auto& native=p.potions[req.itemUid];
        const auto* def=catalog->database.findPotion(native.defId);
        if (!def || (def->effect.empty()?def->id:def->effect)=="fairy_potion") return result(Reason::ForbiddenByRule);
        target=content.potion(potion.defId).target;
    } else return result(Reason::ForbiddenByRule);
    if (!withTarget) return result(Reason::None);
    if (target==TargetType::SingleEnemy) {
        auto enemy=engine->findMonster(MonsterInstanceId(monsterId(req.target)));
        if (!enemy || !enemy->isAlive()) return result(Reason::InvalidTarget);
    } else if (target==TargetType::SingleAlly) {
        auto ally=engine->findPlayer(PlayerId(req.target));
        if (!ally || !ally->isAlive()) return result(Reason::InvalidTarget);
    } else if (req.target) return result(Reason::InvalidTarget);
    return result(Reason::None);
}

BattleService::BattleService(BattleSnapshot s,BattleConfig c,const ContentRegistry& registry,const EffectLibrary& effects)
    :impl_(std::make_unique<Impl>(std::move(s),c,registry,effects)) {}
BattleService::~BattleService()=default;
std::unique_ptr<BattleService> BattleService::tryCreate(BattleSnapshot s,BattleConfig c,
        const ContentRegistry& registry,const EffectLibrary& effects,std::string* error) noexcept {
    if (error) error->clear();
    try { return std::make_unique<BattleService>(std::move(s),c,registry,effects); }
    catch (const std::exception& ex) { if (error) *error=ex.what(); return {}; }
}
ServiceStatus BattleService::run() {
    if (impl_->local) return status();
    Scope scope(impl_->catalog->database);
    return impl_->advance();
}
ServiceStatus BattleService::status() const {return impl_->state;}
const BattleView& BattleService::view() const {return impl_->current;}
bool BattleService::finished() const {return status()==State::Finished;}
const BattleOutcome& BattleService::outcome() const {return impl_->outcome;}
std::optional<ChoicePrompt> BattleService::pendingChoice() const {return impl_->prompt;}
std::vector<BattleEvent> BattleService::pollEvents() {
    std::vector<BattleEvent> batch;
    batch.swap(impl_->events);
    return batch;
}
std::optional<BattleCardView> BattleService::previewCard(EntityId actor,std::uint32_t uid,EntityId target) const {
    Scope scope(impl_->catalog->database);
    if (!impl_->validate({Action::PlayCard,actor,uid,target},true).accepted) return std::nullopt;
    auto& engine=*impl_->engine;
    const auto& p=*engine.findPlayer(PlayerId(actor));
    const auto& card=*engine.findCardInHand(p.uid,CardInstanceId(uid));
    auto preview=impl_->cardView(p,card,true);
    if (preview.target==TargetType::SingleEnemy && card.baseDamage()>0)
        preview.previewDamage=engine.previewDamageFor(p.uid,card,engine.findMonster(MonsterInstanceId(impl_->monsterId(target))));
    return preview;
}
std::vector<BattleCardView> BattleService::pile(EntityId actor,PileType type) const {
    if (!impl_->engine) return {};
    auto s=impl_->engine->slotFor(PlayerId(actor));
    if (!s || !actor) return {};
    Scope scope(impl_->catalog->database);
    const auto* cards=&s->drawPile;
    switch (type) {
        case PileType::Draw: break;
        case PileType::Discard: cards=&s->discardPile; break;
        case PileType::Exhaust: cards=&s->exhaustPile; break;
        default: return {};
    }
    std::vector<BattleCardView> out;
    out.reserve(cards->size());
    for (const auto& c : *cards) out.push_back(impl_->cardView(*s->player,c,false));
    if (type==PileType::Draw)
        std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){
            return std::tie(a.defId,a.upgraded,a.uid)<std::tie(b.defId,b.upgraded,b.uid);
        });
    return out;
}
IntentResult BattleService::check(const IntentRequest& req) const {
    Scope scope(impl_->catalog->database);
    return impl_->validate(req,true);
}
IntentResult BattleService::checkCard(EntityId actor,std::uint32_t uid) const {
    Scope scope(impl_->catalog->database);
    return impl_->validate({Action::PlayCard,actor,uid,0},false);
}
IntentResult BattleService::checkPotion(EntityId actor,std::uint32_t slot) const {
    Scope scope(impl_->catalog->database);
    return impl_->validate({Action::UsePotion,actor,slot,0},false);
}

std::vector<ActionOption> BattleService::options(EntityId actor) const {
    Scope scope(impl_->catalog->database);
    if (!impl_->validate({Action::EndTurn,actor,0,0},true).accepted) return {};
    const auto& v=view();
    const auto& player=*std::find_if(v.party.begin(),v.party.end(),[actor](const auto& p){return p.id==actor;});
    std::vector<ActionOption> out;
    auto add=[&](Action kind,std::uint32_t uid,std::uint16_t id,TargetType target,
                 const std::string& label,int cost=0,int stars=0,bool x=false) {
        if (!impl_->validate({kind,actor,uid,0},false).accepted) return;
        ActionOption o;
        o.kind=kind;
        o.actor=actor;
        o.itemUid=uid;
        o.defId=id;
        o.cost=cost;
        o.starCost=stars;
        o.xCost=x;
        o.labelKey=label;
        o.needsTarget=needsTarget(target);
        if (target==TargetType::SingleEnemy) {
            for (const auto& e : v.enemies) if (e.alive) o.targets.push_back(e.id);
        } else if (target==TargetType::SingleAlly) {
            for (const auto& p : v.party) if (p.alive) o.targets.push_back(p.id);
        }
        if (!o.needsTarget || !o.targets.empty()) out.push_back(std::move(o));
    };
    for (auto& c : player.hand) add(Action::PlayCard,c.uid,c.defId,c.target,c.nameKey,c.cost,c.starCost,c.xCost);
    for (auto& p : player.potions)
        add(Action::UsePotion,p.slot,p.defId,impl_->content.potion(p.defId).target,p.nameKey);
    add(Action::EndTurn,0,0,TargetType::None,"action.end_turn");
    return out;
}

IntentResult BattleService::submit(const IntentRequest& req) {
    Scope scope(impl_->catalog->database);
    const auto valid=impl_->validate(req,true);
    if (!valid.accepted) return valid;
    auto& engine=*impl_->engine;
    const auto actor=PlayerId(req.actor);
    const bool ally=engine.findPlayer(PlayerId(req.target))!=nullptr;
    const auto enemy=MonsterInstanceId(ally?0:impl_->monsterId(req.target));
    const auto friendId=PlayerId(ally?req.target:0);
    if (impl_->local) {
        GameCommand cmd;
        cmd.actorId=actor;
        cmd.targetMonster=enemy;
        cmd.targetAlly=friendId;
        switch (req.kind) {
            case Action::EndTurn:
                cmd.type=CoopCommandType::SetTurnReady;
                cmd.readyFlag=!engine.isPlayerTurnReady(actor);
                break;
            case Action::PlayCard:
                cmd.type=CoopCommandType::PlayCard;
                cmd.cardUid=CardInstanceId(req.itemUid);
                break;
            case Action::UsePotion:
                cmd.type=CoopCommandType::UsePotion;
                cmd.slotIndex=static_cast<int>(req.itemUid);
                break;
        }
        return result(impl_->send && impl_->send(cmd) ? Reason::None : Reason::ForbiddenByRule);
    }
    bool accepted=false;
    switch (req.kind) {
        case Action::EndTurn: accepted=engine.endPlayerTurnAs(actor); break;
        case Action::PlayCard: accepted=engine.playCardAs(actor,CardInstanceId(req.itemUid),enemy,friendId); break;
        case Action::UsePotion: accepted=engine.usePotionAs(actor,static_cast<int>(req.itemUid),enemy,friendId); break;
    }
    if (!accepted) return result(Reason::ForbiddenByRule);
    impl_->advance();
    return result(Reason::None);
}

IntentResult BattleService::submitChoice(std::uint32_t request,EntityId actor,const std::vector<EntityId>& picks) {
    Scope scope(impl_->catalog->database);
    if (finished()) return result(Reason::BattleFinished);
    const auto& q=impl_->prompt;
    if (!q) return result(Reason::WrongPhase);
    if (q->actor!=actor || q->requestId!=request || !PickRange{q->minPick,q->maxPick}.accepts(picks.size()))
        return result(Reason::ChoiceMismatch);
    std::vector<CardInstanceId> cards;
    for (auto uid : picks) cards.emplace_back(uid);
    if (impl_->local) {
        std::set<EntityId> allowed;
        for (const auto& opt:q->options) allowed.insert(opt.id);
        for (auto id:picks) if (!allowed.erase(id)) return result(Reason::ChoiceMismatch);
        GameCommand cmd;
        cmd.actorId=PlayerId(actor);
        cmd.type=CoopCommandType::ResolveCardChoice;
        cmd.chosenCardUids=std::move(cards);
        if (!impl_->send || !impl_->send(cmd)) return result(Reason::ForbiddenByRule);
        impl_->prompt.reset();
        impl_->state=State::AwaitAction;
        impl_->current.readyActors.clear();
        return result(Reason::None);
    }
    if (!impl_->engine->resolvePendingCardChoiceAs(PlayerId(actor),cards)) return result(Reason::ChoiceMismatch);
    impl_->prompt.reset();
    impl_->advance();
    return result(Reason::None);
}
} // namespace spire::battle
