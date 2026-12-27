#pragma once

#include "core/generic/EventBus.h"
#include "core/multiplayer/MultiplayerTypes.h"
#include <cstdint>
#include <string>
#include <vector>

namespace spire {

class RunState;

/**
 * @brief RAII EventBus listener that captures lightweight visual FX events emitted while
 *        the Host atomically executes a single authoritative multiplayer command.
 */
class VisualEventRecorder {
public:
    /*
        VisualEventRecorder 订阅事件总线，收集主机处理指令时产生的表现事件。
        -bus   订阅战斗表现事件的事件总线。
    */
    explicit VisualEventRecorder(TypedEventBus& bus);
    ~VisualEventRecorder() = default;

    VisualEventRecorder(const VisualEventRecorder&) = delete;
    VisualEventRecorder& operator=(const VisualEventRecorder&) = delete;

    /*
        takeEvents 取走已记录的表现事件。
    */
    std::vector<NetVisualEvent> takeEvents();
    const std::vector<NetVisualEvent>& events() const noexcept { return events_; }

private:
    std::vector<NetVisualEvent> events_;
    std::vector<TypedEventBus::ScopedSubscription> subs_;
};

struct AuthoritativeCommandResult {
    bool applied = false;
    std::string rejectReason;
    StateSnapshotEnvelope snapshot;
};

/**
 * @brief Host-Authoritative multiplayer execution engine.
 *        Runs game logic, flushes actions, settles combat end, bumps stateVersion, and captures snapshots.
 */
class CoopAuthority {
public:
    /*
        captureSnapshot 打包主机状态和本次操作对应的表现事件。
        -run            当前单局状态。
        -includeMap     是否附带地图结构。
        -appliedReqId   对应的客户端请求编号。
        -appliedActor   发出请求的玩家。
        -events         随快照发送的表现事件。
    */
    static StateSnapshotEnvelope captureSnapshot(const RunState& run,
                                                 bool includeMap,
                                                 std::uint64_t appliedReqId = 0,
                                                 PlayerId appliedActor = PlayerId::invalid(),
                                                 std::vector<NetVisualEvent> events = {});

    /*
        executeCommand 在主机执行指令并生成同步结果。
        -hostRun   主机维护的单局状态。
        -cmd       玩家提交的操作指令。
        返回 包含执行状态、拒绝原因和快照的结果。
    */
    static AuthoritativeCommandResult executeCommand(RunState& hostRun, const GameCommand& cmd);
};

} // namespace spire
