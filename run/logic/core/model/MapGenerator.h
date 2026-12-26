#pragma once

#include "core/generic/Random.h"
#include "core/model/Types.h"
#include <vector>

namespace spire {

struct MapNode {
    MapNodeId id;
    int floor = 1; // 1..15, Boss = 16
    int col = 0;   // 0..6 (Boss = 3)
    float jitterX = 0.0f;
    float jitterY = 0.0f;
    RoomType type = RoomType::Monster;
    bool visited = false;
    int encounterId = -1;
    std::vector<MapNodeId> nextNodes;
};

struct SpireMap {
    static constexpr int kColumns = 7;
    static constexpr int kNormalFloors = 15;
    static constexpr int kBossFloor = 16;

    std::vector<MapNode> nodes;
    std::string actBossId = "slime_boss";
    int actNumber = 1;

    /*
        findNode 根据节点 ID 查找地图节点。
        -id   节点 ID。
        返回 节点不存在时返回 nullptr。
    */
    const MapNode* findNode(MapNodeId id) const;
    /*
        findNode 根据节点 ID 查找地图节点。
        -id   节点 ID。
        返回 节点不存在时返回 nullptr。
    */
    MapNode* findNode(MapNodeId id);
    /*
        nodesOnFloor 列出指定楼层的地图节点。
        -floor   所在楼层。
    */
    std::vector<const MapNode*> nodesOnFloor(int floor) const;
    /*
        reachableNextNodes 查询从当前位置可以前往的节点。
        -currentNodeId   当前所在节点 ID。
        返回 可到达的节点 ID 列表。
    */
    std::vector<MapNodeId> reachableNextNodes(MapNodeId currentNodeId) const;
};

/**
 * @brief Authentic Slay the Spire 7x15 + Boss procedural Spire map generator.
 */
class MapGenerator {
public:
    /*
        generateAct 生成指定幕的地图和连线。
        -actNumber   要生成的幕数。
        -rng         本次使用的随机数流。
    */
    static SpireMap generateAct(int actNumber, RngStream& rng);
    /*
        generateAct1 生成第一幕地图。
        -rng   本次使用的随机数流。
    */
    static SpireMap generateAct1(RngStream& rng);
};

} // namespace spire
