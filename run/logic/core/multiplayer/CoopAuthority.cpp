#include "run/logic/core/multiplayer/CoopAuthority.h"
#include "core/model/CombatEngine.h"
#include "core/model/GameEvents.h"
#include "run/logic/core/model/RunState.h"
#include "core/multiplayer/CoopCoordinator.h"
#include "run/logic/core/multiplayer/RunStateSnapshot.h"

namespace spire {

/*
    VisualEventRecorder 订阅事件总线，收集主机处理指令时产生的表现事件。
    -bus   订阅战斗表现事件的事件总线。
*/
VisualEventRecorder::VisualEventRecorder(TypedEventBus& bus) {
    subs_.push_back(bus.subscribe<TurnChangedEvent>([this](const TurnChangedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::TurnChanged;
        n.intA = ev.turnNumber;
        n.boolA = ev.isPlayerTurn;
        n.delaySec = 0.26f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<CardPlayStartedEvent>([this](const CardPlayStartedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::CardPlayStarted;
        n.playerId = ev.playerId;
        n.cardUid = ev.cardUid;
        n.targetMonster = ev.targetMonster;
        n.strA = ev.cardId;
        n.intA = static_cast<int>(ev.cardType);
        n.boolA = ev.exhausted;
        n.boolB = ev.isAoe;
        n.delaySec = 0.14f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<CardPlayedEvent>([this](const CardPlayedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::CardPlayed;
        n.playerId = ev.playerId;
        n.cardUid = ev.cardUid;
        n.targetMonster = ev.targetMonster;
        n.strA = ev.cardId;
        n.intA = static_cast<int>(ev.cardType);
        n.boolA = ev.exhausted;
        n.boolB = ev.isAoe;
        n.delaySec = 0.02f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<CardDrawnEvent>([this](const CardDrawnEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::CardDrawn;
        n.playerId = ev.playerId;
        n.cardUid = ev.cardUid;
        n.strA = ev.cardId;
        n.intA = static_cast<int>(ev.sourceZone);
        n.intB = ev.batchIndex;
        n.intC = ev.batchTotal;
        n.boolA = ev.upgraded;
        n.boolB = ev.afterShuffle;
        n.delaySec = 0.03f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<CardDiscardedEvent>([this](const CardDiscardedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::CardDiscarded;
        n.playerId = ev.playerId;
        n.cardUid = ev.cardUid;
        n.strA = ev.cardId;
        n.intA = static_cast<int>(ev.targetZone);
        n.intB = ev.batchIndex;
        n.intC = ev.batchTotal;
        n.boolA = ev.upgraded;
        n.delaySec = 0.04f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<CardAddedToPileEvent>([this](const CardAddedToPileEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::CardAddedToPile;
        n.playerId = ev.playerId;
        n.cardUid = ev.cardUid;
        n.strA = ev.cardId;
        n.intA = static_cast<int>(ev.sourceZone);
        n.intB = static_cast<int>(ev.targetZone);
        n.boolA = ev.upgraded;
        n.delaySec = 0.05f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<DeckShuffledEvent>([this](const DeckShuffledEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::DeckShuffled;
        n.playerId = ev.playerId;
        n.intA = ev.cardCount;
        n.delaySec = 0.14f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<CardUpgradedInCombatEvent>([this](const CardUpgradedInCombatEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::CardUpgradedInCombat;
        n.playerId = ev.playerId;
        n.cardUid = ev.cardUid;
        n.strA = ev.cardId;
        n.intA = static_cast<int>(ev.zone);
        n.intB = ev.batchIndex;
        n.intC = ev.batchTotal;
        n.delaySec = 0.05f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<MonsterAttackAnimEvent>([this](const MonsterAttackAnimEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::MonsterAttackAnim;
        n.targetMonster = ev.monsterUid;
        n.intA = static_cast<int>(ev.intentType);
        n.intB = ev.hitCount;
        n.delaySec = 0.22f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<DamageDealtEvent>([this](const DamageDealtEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::DamageDealt;
        n.playerId = ev.playerId;
        n.targetMonster = ev.targetMonster;
        n.sourceMonster = ev.sourceMonster;
        n.intA = ev.amount;
        n.intB = ev.blocked;
        n.intC = static_cast<int>(ev.type);
        n.boolA = ev.targetIsPlayer;
        n.boolB = ev.killed;
        n.delaySec = 0.16f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<BlockGainedEvent>([this](const BlockGainedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::BlockGained;
        n.playerId = ev.playerId;
        n.targetMonster = ev.targetMonster;
        n.intA = ev.amount;
        n.intB = ev.totalBlock;
        n.boolA = ev.targetIsPlayer;
        n.delaySec = 0.09f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<BlockClearedEvent>([this](const BlockClearedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::BlockCleared;
        n.playerId = ev.playerId;
        n.targetMonster = ev.targetMonster;
        n.intA = ev.previousBlock;
        n.boolA = ev.targetIsPlayer;
        n.delaySec = 0.03f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<HealedEvent>([this](const HealedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::Healed;
        n.playerId = ev.playerId;
        n.targetMonster = ev.targetMonster;
        n.intA = ev.amount;
        n.boolA = ev.targetIsPlayer;
        n.delaySec = 0.10f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<PowerChangedEvent>([this](const PowerChangedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::PowerChanged;
        n.playerId = ev.playerId;
        n.targetMonster = ev.targetMonster;
        n.intA = static_cast<int>(ev.power);
        n.intB = ev.newAmount;
        n.intC = ev.delta;
        n.boolA = ev.targetIsPlayer;
        n.delaySec = 0.08f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<MonsterDiedEvent>([this](const MonsterDiedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::MonsterDied;
        n.targetMonster = ev.monsterUid;
        n.strA = ev.monsterId;
        n.delaySec = 0.24f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<MonsterSpawnedEvent>([this](const MonsterSpawnedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::MonsterSpawned;
        n.targetMonster = ev.monsterUid;
        n.delaySec = 0.16f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<PotionUsedEvent>([this](const PotionUsedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::PotionUsed;
        n.playerId = ev.playerId;
        n.intA = ev.slot;
        n.strA = ev.potionId;
        n.delaySec = 0.10f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<PlayerTurnReadyEvent>([this](const PlayerTurnReadyEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::PlayerTurnReady;
        n.playerId = ev.playerId;
        n.boolA = ev.ready;
        n.delaySec = 0.0f; // Instant status feedback
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<PlayerDownedEvent>([this](const PlayerDownedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::PlayerDowned;
        n.playerId = ev.playerId;
        n.delaySec = 0.18f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<PlayerRevivedEvent>([this](const PlayerRevivedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::PlayerRevived;
        n.playerId = ev.playerId;
        n.intA = ev.revivedHp;
        n.delaySec = 0.18f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<CardChoiceRequestedEvent>([this](const CardChoiceRequestedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::CardChoiceRequested;
        n.playerId = ev.playerId;
        n.intA = static_cast<int>(ev.purpose);
        n.intB = ev.minPick;
        n.strA = ev.promptTitle;
        n.delaySec = 0.02f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<CardChoiceResolvedEvent>([this](const CardChoiceResolvedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::CardChoiceResolved;
        n.playerId = ev.playerId;
        n.intA = static_cast<int>(ev.purpose);
        n.intB = ev.chosenCount;
        n.delaySec = 0.02f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<CombatEndedEvent>([this](const CombatEndedEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::CombatEnded;
        n.boolA = ev.victory;
        n.delaySec = 0.35f;
        events_.push_back(std::move(n));
    }));

    subs_.push_back(bus.subscribe<RelicTriggeredEvent>([this](const RelicTriggeredEvent& ev) {
        NetVisualEvent n;
        n.kind = NetVisualEventKind::RelicTriggered;
        n.playerId = ev.playerId;
        n.strA = ev.relicId;
        n.delaySec = 0.0f;
        events_.push_back(std::move(n));
    }));
}

/*
    takeEvents 取走已记录的表现事件。
*/
std::vector<NetVisualEvent> VisualEventRecorder::takeEvents() {
    std::vector<NetVisualEvent> out;
    out.swap(events_);
    return out;
}

/*
    captureSnapshot 打包主机状态和本次操作对应的表现事件。
    -run            当前单局状态。
    -includeMap     是否附带地图结构。
    -appliedReqId   对应的客户端请求编号。
    -appliedActor   发出请求的玩家。
    -events         随快照发送的表现事件。
    -events         随快照发送的表现事件。
*/
StateSnapshotEnvelope CoopAuthority::captureSnapshot(const RunState& run,
                                                     bool includeMap,
                                                     std::uint64_t appliedReqId,
                                                     PlayerId appliedActor,
                                                     std::vector<NetVisualEvent> events) {
    StateSnapshotEnvelope env;
    env.stateVersion = run.stateVersion();
    env.mapVersion = run.mapVersion();
    env.appliedReqId = appliedReqId;
    env.appliedActorId = appliedActor;
    env.stateJson = RunStateSnapshot::serializeStateJson(run);
    if (includeMap) {
        env.mapJson = RunStateSnapshot::serializeMapJson(run.map());
    }
    env.visualEvents = std::move(events);
    return env;
}

/*
    executeCommand 在主机执行指令并生成同步结果。
    -hostRun   主机维护的单局状态。
    -cmd       玩家提交的操作指令。
    返回 包含执行状态、拒绝原因和快照的结果。
*/
AuthoritativeCommandResult CoopAuthority::executeCommand(RunState& hostRun, const GameCommand& cmd) {
    AuthoritativeCommandResult result;
    const std::uint64_t prevMapVer = hostRun.mapVersion();

    VisualEventRecorder recorder(hostRun.bus());
    std::string rejectReason;
    if (!CommandDispatcher::apply(hostRun, cmd, &rejectReason)) {
        result.applied = false;
        result.rejectReason = rejectReason.empty() ? "操作无效" : rejectReason;
        return result;
    }

    if (CombatEngine* ce = hostRun.combat()) {
        if (!ce->actions().isIdle() && !ce->hasAnyPendingCardChoice() && !ce->isCombatOver()) {
            ce->flushActions();
        }
        if (hostRun.phase() == RunPhase::InCombat && ce->isCombatOver()) {
            hostRun.finishCombat(ce->isVictory());
        }
    }

    hostRun.bumpStateVersion();
    const bool includeMap = (hostRun.mapVersion() != prevMapVer || hostRun.stateVersion() <= 1);
    result.applied = true;
    result.snapshot = captureSnapshot(hostRun, includeMap, cmd.clientReqId, cmd.actorId, recorder.takeEvents());
    return result;
}

} // namespace spire
