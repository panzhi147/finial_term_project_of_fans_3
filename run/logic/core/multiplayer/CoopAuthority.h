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
    explicit VisualEventRecorder(TypedEventBus& bus);
    ~VisualEventRecorder() = default;

    VisualEventRecorder(const VisualEventRecorder&) = delete;
    VisualEventRecorder& operator=(const VisualEventRecorder&) = delete;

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
    static StateSnapshotEnvelope captureSnapshot(const RunState& run,
                                                 bool includeMap,
                                                 std::uint64_t appliedReqId = 0,
                                                 PlayerId appliedActor = PlayerId::invalid(),
                                                 std::vector<NetVisualEvent> events = {});

    static AuthoritativeCommandResult executeCommand(RunState& hostRun, const GameCommand& cmd);
};

} // namespace spire
