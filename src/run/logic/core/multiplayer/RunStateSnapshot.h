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
    /*
        serializeMapJson 单独编码地图结构，供地图变更时同步。
        -map   要发送的地图。
    */
    static std::string serializeMapJson(const SpireMap& map);
    /*
        deserializeMapJson 解析地图结构。
        -jsonText   待读取的 JSON 文本。
        -outMap     接收解析后的地图。
        返回 解析成功时为 true。
    */
    static bool deserializeMapJson(const std::string& jsonText, SpireMap& outMap);

    /*
        serializeStateJson 将联机单局状态编码为 JSON。
        -run   当前单局状态。
    */
    static std::string serializeStateJson(const RunState& run);
    /*
        applySnapshot 用主机快照更新本机状态。
        -run   当前单局状态。
        -env   主机发送的快照包。
        返回 应用成功时为 true。
    */
    static bool applySnapshot(RunState& run, const StateSnapshotEnvelope& env);
};

} // namespace spire
