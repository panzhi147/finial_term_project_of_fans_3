#include "battle_impl.hpp"
#include "network_events.hpp"
#include "spire/battle/network_id.hpp"
#include "core/model/GameEvents.h"

namespace spire::battle {
std::vector<battle::BattleEvent> decodeNetworkEvents(const std::vector<NetVisualEvent>& events,
                                                const battle::ContentRegistry& catalog) {
    using N = NetVisualEventKind;
    using E = battle::BattleEventType;
    std::vector<battle::BattleEvent> out;
    for (const auto& n : events) {
        const auto player = n.playerId.value();
        const auto monster = battle::toggleNetworkMonsterId(n.targetMonster.value());
        battle::BattleEvent e;
        e.amount = n.intA;
        e.target = n.boolA ? player : monster;
        e.toPlayer = n.boolA;
        e.cardUid = n.cardUid.value();
        switch (n.kind) {
        case N::TurnChanged:
            e.type = n.boolA ? E::RoundStarted : E::PlayerTurnEnded;
            e.target = 0;
            break;
        case N::CardPlayed:
        case N::CardDrawn:
        case N::CardDiscarded:
            e.type = n.kind == N::CardPlayed ? E::CardPlayed :
                     n.kind == N::CardDrawn ? E::CardDrawn :
                     n.intA == static_cast<int>(CardZone::ExhaustPile) ? E::CardExhausted : E::CardDiscarded;
            e.source = player;
            e.target = monster ? monster : player;
            e.toPlayer = !monster;
            e.payload = catalog.cardId(n.strA);
            e.amount = 1;
            break;
        case N::DeckShuffled: e.type=E::DeckShuffled; e.target=player; e.toPlayer=true; break;
        case N::PotionUsed:
            e.type=E::PotionUsed;
            e.source=player;
            e.slot=n.intA;
            e.payload=catalog.potionId(n.strA);
            break;
        case N::MonsterAttackAnim: e.type=E::EnemyActed; e.source=monster; break;
        case N::DamageDealt:
            e.type=E::Damage;
            e.source=n.sourceMonster.isValid() ? battle::toggleNetworkMonsterId(n.sourceMonster.value()) : player;
            e.blocked=n.intB;
            break;
        case N::BlockGained: e.type=E::BlockGain; break;
        case N::BlockCleared: e.type=E::BlockCleared; break;
        case N::Healed: e.type=E::Heal; break;
        case N::PowerChanged: e.type=E::StatusApplied; e.payload=n.intA; e.amount=n.intC; break;
        case N::PlayerDowned: e.type=E::Death; e.target=player; e.toPlayer=true; break;
        case N::PlayerRevived: e.type=E::Heal; e.target=player; e.toPlayer=true; break;
        case N::MonsterDied: e.type=E::Death; break;
        case N::CombatEnded: e.type=E::BattleEnded; e.target=0; e.amount=n.boolA; break;
        default: continue; // Other changes (ready state, choices, etc.) are in the snapshot.
        }
        out.push_back(e);
    }
    return out;
}

void BattleService::appendNetworkEvents(const std::vector<NetVisualEvent>& batch) {
    if (!impl_->local || batch.empty()) return;
    auto& stats = impl_->outcome.stats;
    for (const auto& e : decodeNetworkEvents(batch, impl_->content)) {
        if (e.type == BattleEventType::RoundStarted && e.amount > 0)
            stats.rounds = static_cast<unsigned>(e.amount - 1);
        if (e.type == BattleEventType::CardPlayed) ++stats.cardsPlayed;
        if (e.type == BattleEventType::Damage)
            (e.toPlayer ? stats.damageTaken : stats.damageDealt) += e.amount;
        if (e.type == BattleEventType::BattleEnded) impl_->outcome.victory = e.amount != 0;
        impl_->events.push_back(e);
    }
}
}
