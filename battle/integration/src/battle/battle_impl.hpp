#pragma once
#include "catalog.hpp"
#include "spire/battle/battle_service_api.hpp"
#include "core/model/CombatEngine.h"

namespace spire::battle {
struct BattleService::Impl {
    using Bus = ::spire::TypedEventBus;
    using NativeCard = ::spire::CardInstance;
    using Status = ServiceStatus;
    using Event = BattleEventType;

    // The engine borrows its players, RNG and event bus. Destruction order matters.
    ContentRegistry content;
    std::shared_ptr<const detail::Catalog> catalog;
    BattleSnapshot initial;
    ScopedRng rng;
    Bus bus;
    std::vector<Player> players;
    std::unique_ptr<CombatEngine> engine;
    std::vector<Bus::ScopedSubscription> handlers;
    std::vector<BattleEvent> events;
    BattleView current;
    BattleOutcome outcome;
    Status state{Status::AwaitAction};
    std::optional<ChoicePrompt> prompt;
    std::uint32_t requestSequence{};
    std::unordered_map<EntityId,std::vector<BattlePotionView>> slots;

    Impl(BattleSnapshot, BattleConfig, const ContentRegistry&, const EffectLibrary&);
    void connect();
    void finish();
    void refresh();
    Status advance();
    BattleCardView cardView(const Player&,const NativeCard&,bool inHand) const;
    std::vector<BattleStatusView> statuses(const Combatant&) const;
    IntentResult validate(const IntentRequest&,bool withTarget) const;
    template<class T, class Handler>
    void on(Handler handler) { handlers.push_back(bus.subscribe<T>(std::move(handler))); }
    BattleEvent& emit(Event type, EntityId from=0, EntityId to=0, int amount=0,
                      std::uint16_t payload=0, bool player=false) {
        events.push_back({type,from,to,amount,payload,player});
        return events.back();
    }
    void delta(RunDelta::Kind kind, EntityId owner, int a, int b=0) {
        outcome.deltas.push_back({kind,owner,a,b,{}});
    }
};
} // namespace spire::battle
