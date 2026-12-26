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

    const MapNode* findNode(MapNodeId id) const;
    MapNode* findNode(MapNodeId id);
    std::vector<const MapNode*> nodesOnFloor(int floor) const;
    std::vector<MapNodeId> reachableNextNodes(MapNodeId currentNodeId) const;
};

/**
 * @brief Authentic Slay the Spire 7x15 + Boss procedural Spire map generator.
 */
class MapGenerator {
public:
    static SpireMap generateAct(int actNumber, RngStream& rng);
    static SpireMap generateAct1(RngStream& rng);
};

} // namespace spire
