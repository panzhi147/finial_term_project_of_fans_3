#pragma once

#include "run/logic/core/model/MapGenerator.h"
#include "core/multiplayer/MultiplayerTypes.h"
#include <string>

namespace spire {

class RunState;

/**
 * @brief Full authoritative state serializer/deserializer for Host-Authoritative multiplayer.
 *
 * Static map topology is serialized separately via serializeMapJson() so regular combat/room
 * snapshots stay compact (typically 2-6 KB).
 */
class RunStateSnapshot {
public:
    static std::string serializeMapJson(const SpireMap& map);
    static bool deserializeMapJson(const std::string& jsonText, SpireMap& outMap);

    static std::string serializeStateJson(const RunState& run);
    static bool applySnapshot(RunState& run, const StateSnapshotEnvelope& env);
};

} // namespace spire
