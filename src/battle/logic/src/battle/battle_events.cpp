#include "battle_impl.hpp"
#include <algorithm>

namespace spire::battle {
namespace {
template<class T> EntityId target(const T& e) {
    return e.targetIsPlayer ? e.playerId.value() : e.targetMonster.value();
}
}
void BattleService::Impl::connect() {
    on<CombatStartedEvent>([this](const auto&) { emit(Event::BattleStarted); });
    on<TurnChangedEvent>([this](const auto& e) {
        if (e.isPlayerTurn) {
            outcome.stats.rounds=static_cast<unsigned>(e.turnNumber-1);
            emit(Event::RoundStarted,0,0,e.turnNumber);
        } else emit(Event::PlayerTurnEnded);
    });
    on<CardPlayedEvent>([this](const auto& e) {
        const auto* def=catalog->database.findCard(e.cardId);
        detail::require(def!=nullptr,"Unknown card event "+e.cardId);
        auto id=static_cast<CardId>(def->apiId);
        emit(Event::CardPlayed,e.playerId.value(),e.targetMonster.value(),0,id).cardUid=e.cardUid.value();
        ++outcome.stats.cardsPlayed;
    });
    on<CardDrawnEvent>([this](const auto& e) {
        const auto* def=catalog->database.findCard(e.cardId);
        detail::require(def!=nullptr,"Unknown card event "+e.cardId);
        auto id=static_cast<CardId>(def->apiId);
        emit(Event::CardDrawn,0,e.playerId.value(),1,id,true).cardUid=e.cardUid.value();
    });
    on<CardDiscardedEvent>([this](const auto& e) {
        auto type=e.targetZone==CardZone::ExhaustPile ? Event::CardExhausted : Event::CardDiscarded;
        const auto* card=catalog->database.findCard(e.cardId);
        emit(type,0,e.playerId.value(),1,card?card->apiId:0,true).cardUid=e.cardUid.value();
    });
    on<DeckShuffledEvent>([this](const auto& e) {
        emit(Event::DeckShuffled,0,e.playerId.value(),e.cardCount,0,true);
    });
    on<PotionUsedEvent>([this](const auto& e) {
        const auto id=e.playerId.value();
        const auto* def=catalog->database.findPotion(e.potionId);
        if (!def || e.slot<0) return;
        auto& items=slots.at(id);
        items.at(e.slot).consumed=true;
        emit(Event::PotionUsed,id,0,0,def->apiId).slot=e.slot;
        delta(RunDelta::Kind::ConsumePotion,id,def->apiId,e.slot);
    });
    on<DamageDealtEvent>([this](const auto& e) {
        const auto from=e.targetIsPlayer ? e.sourceMonster.value() : e.playerId.value();
        const auto to=e.targetIsPlayer ? e.playerId.value() : e.targetMonster.value();
        emit(Event::Damage,from,to,e.amount,0,e.targetIsPlayer).blocked=e.blocked;
        if (e.targetIsPlayer) outcome.stats.damageTaken+=e.amount;
        else outcome.stats.damageDealt+=e.amount;
    });
    on<PowerChangedEvent>([this](const auto& e) {
        emit(Event::StatusApplied,0,target(e),e.delta,StatusId(int(e.power)+1),e.targetIsPlayer);
    });
    on<BlockGainedEvent>([this](const auto& e) { emit(Event::BlockGain,0,target(e),e.amount,0,e.targetIsPlayer); });
    on<BlockClearedEvent>([this](const auto& e) { emit(Event::BlockCleared,0,target(e),e.previousBlock,0,e.targetIsPlayer); });
    on<HealedEvent>([this](const auto& e) { emit(Event::Heal,0,target(e),e.amount,0,e.targetIsPlayer); });
    on<MonsterDiedEvent>([this](const auto& e) { emit(Event::Death,0,e.monsterUid.value()); });
    on<PlayerDownedEvent>([this](const auto& e) { emit(Event::Death,0,e.playerId.value(),0,0,true); });
    on<EnemyActedEvent>([this](const auto& e) { emit(Event::EnemyActed,e.uid.value(),0,0,MoveId(e.moveId)); });
    on<CombatEndedEvent>([this](const auto& e) { emit(Event::BattleEnded,0,0,e.victory?1:0); });
}

void BattleService::Impl::finish() {
    outcome.victory=engine->isVictory();
    for (std::size_t i=0; i<participants.size(); ++i) {
        const auto& p=*participants[i];
        const auto& original=initial.party[i];
        if (p.maxHp()!=original.maxHp) delta(RunDelta::Kind::MaxHp,original.id,p.maxHp());
        if (p.hp()!=original.hp) delta(RunDelta::Kind::Hp,original.id,p.hp());
        if (p.gold!=original.gold) delta(RunDelta::Kind::Gold,original.id,p.gold-original.gold);
        for (std::size_t j=0;j<original.relics.size();++j)
            if (p.relics[j].counter!=original.relics[j].counter)
                delta(RunDelta::Kind::RelicCounter,original.id,original.relics[j].defId,p.relics[j].counter);
    }
    // Log a deterministic summary of all streams without consuming a random number.
    auto fingerprint=engine->rng().masterSeed();
    for (int i=0; i<int(RngChannel::Count); ++i) {
        auto& stream=engine->rng().stream(static_cast<RngChannel>(i));
        for (auto n : stream.rawState()) fingerprint=(fingerprint^n)*1099511628211ULL;
        fingerprint+=stream.callCount();
    }
    outcome.finalSeed=fingerprint;
}
} // namespace spire::battle
