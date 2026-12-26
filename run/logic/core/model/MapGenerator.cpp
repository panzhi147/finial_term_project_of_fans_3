#include "run/logic/core/model/MapGenerator.h"
#include <algorithm>
#include <array>
#include <set>

namespace spire {

/*
    findNode 根据节点 ID 查找地图节点。
    -id   节点 ID。
    返回 节点不存在时返回 nullptr。
*/
const MapNode* SpireMap::findNode(MapNodeId id) const {
    for (const auto& n : nodes) {
        if (n.id == id) return &n;
    }
    return nullptr;
}

/*
    findNode 根据节点 ID 查找地图节点。
    -id   节点 ID。
    返回 节点不存在时返回 nullptr。
*/
MapNode* SpireMap::findNode(MapNodeId id) {
    for (auto& n : nodes) {
        if (n.id == id) return &n;
    }
    return nullptr;
}

/*
    nodesOnFloor 列出指定楼层的地图节点。
    -floor   所在楼层。
*/
std::vector<const MapNode*> SpireMap::nodesOnFloor(int floor) const {
    std::vector<const MapNode*> out;
    for (const auto& n : nodes) {
        if (n.floor == floor) out.push_back(&n);
    }
    return out;
}

/*
    reachableNextNodes 查询从当前位置可以前往的节点。
    -currentNodeId   当前所在节点 ID。
    返回 可到达的节点 ID 列表。
*/
std::vector<MapNodeId> SpireMap::reachableNextNodes(MapNodeId currentNodeId) const {
    if (!currentNodeId.isValid()) {
        std::vector<MapNodeId> startNodes;
        for (const auto& n : nodes) {
            if (n.floor == 1) startNodes.push_back(n.id);
        }
        return startNodes;
    }
    const MapNode* cur = findNode(currentNodeId);
    if (!cur) return {};
    return cur->nextNodes;
}

namespace {

// Checks if adding edge (floor, colA) -> (floor+1, colB) crosses any existing edge on that floor.
bool wouldCross(const std::vector<std::vector<int>>& edges, int colA, int colB) {
    for (int c = 0; c < SpireMap::kColumns; ++c) {
        for (int target : edges[static_cast<std::size_t>(c)]) {
            if (c < colA && target > colB) return true;
            if (c > colA && target < colB) return true;
        }
    }
    return false;
}

} // namespace

/*
    generateAct1 生成第一幕地图。
    -rng   本次使用的随机数流。
*/
SpireMap MapGenerator::generateAct1(RngStream& rng) {
    return generateAct(1, rng);
}

/*
    generateAct 生成指定幕的地图和连线。
    -actNumber   要生成的幕数。
    -rng         本次使用的随机数流。
*/
SpireMap MapGenerator::generateAct(int actNumber, RngStream& rng) {
    SpireMap map;
    map.actNumber = std::clamp(actNumber, 1, 3);
    if (map.actNumber == 2) {
        const std::string bosses[3] = {"bronze_automaton", "the_champ", "the_collector"};
        map.actBossId = bosses[rng.nextInt(0, 2)];
    } else if (map.actNumber == 3) {
        const std::string bosses[3] = {"awakened_one", "time_eater", "donu_deca"};
        map.actBossId = bosses[rng.nextInt(0, 2)];
    } else {
        const std::string bosses[6] = {
            "slime_boss", "the_guardian", "hexaghost",
            "ceremonial_beast", "kin_priest", "waterfall_giant"
        };
        map.actBossId = bosses[rng.nextInt(0, 5)];
    }

    // Grid of active nodes [floor 0..14][col 0..6] -> edges to next floor columns
    constexpr int F = SpireMap::kNormalFloors;
    constexpr int C = SpireMap::kColumns;
    std::array<std::array<bool, C>, F> active{};
    std::vector<std::vector<std::vector<int>>> edges(F - 1, std::vector<std::vector<int>>(C));

    int firstStart = -1;
    for (int path = 0; path < 6; ++path) {
        int col = rng.nextInt(0, C - 1);
        if (path == 1 && col == firstStart) {
            col = (col + rng.nextInt(1, C - 1)) % C; // Guarantee >= 2 distinct Floor-1 nodes
        }
        if (path == 0) firstStart = col;

        active[0][col] = true;
        for (int fl = 0; fl < F - 1; ++fl) {
            std::vector<int> candidates;
            for (int dc = -1; dc <= 1; ++dc) {
                const int nc = col + dc;
                if (nc >= 0 && nc < C && !wouldCross(edges[static_cast<std::size_t>(fl)], col, nc)) {
                    candidates.push_back(nc);
                }
            }
            if (candidates.empty()) {
                candidates.push_back(col);
            }
            const int nextCol = candidates[static_cast<std::size_t>(rng.nextInt(0, static_cast<int>(candidates.size()) - 1))];
            auto& adj = edges[static_cast<std::size_t>(fl)][static_cast<std::size_t>(col)];
            if (std::find(adj.begin(), adj.end(), nextCol) == adj.end()) {
                adj.push_back(nextCol);
            }
            active[fl + 1][nextCol] = true;
            col = nextCol;
        }
    }

    // Assign node IDs
    std::array<std::array<MapNodeId, C>, F> idGrid{};
    IdGenerator<MapNodeTag> idGen(1);
    for (int fl = 0; fl < F; ++fl) {
        for (int col = 0; col < C; ++col) {
            if (!active[fl][col]) continue;
            MapNode node;
            node.id = idGen.next();
            node.floor = fl + 1;
            node.col = col;
            node.jitterX = rng.nextFloat(-18.0f, 18.0f);
            node.jitterY = rng.nextFloat(-10.0f, 10.0f);
            idGrid[fl][col] = node.id;
            map.nodes.push_back(std::move(node));
        }
    }

    // Boss node on Floor 16
    MapNode boss;
    boss.id = idGen.next();
    boss.floor = SpireMap::kBossFloor;
    boss.col = 3;
    boss.type = RoomType::Boss;
    const MapNodeId bossId = boss.id;
    map.nodes.push_back(std::move(boss));

    // Wire edges
    for (int fl = 0; fl < F; ++fl) {
        for (int col = 0; col < C; ++col) {
            if (!active[fl][col]) continue;
            MapNode* n = map.findNode(idGrid[fl][col]);
            if (!n) continue;
            if (fl == F - 1) {
                n->nextNodes.push_back(bossId);
            } else {
                const auto& adj = edges[static_cast<std::size_t>(fl)][static_cast<std::size_t>(col)];
                for (int nc : adj) {
                    n->nextNodes.push_back(idGrid[fl + 1][nc]);
                }
            }
        }
    }

    // Build reverse parent lookup for room-type constraints (no consecutive Elite/Shop/Rest)
    std::vector<std::vector<MapNodeId>> parents(idGen.peekNext());
    for (const auto& n : map.nodes) {
        for (MapNodeId nxt : n.nextNodes) {
            parents[nxt.value()].push_back(n.id);
        }
    }

    auto hasParentType = [&](const MapNode& node, RoomType t) {
        for (MapNodeId pid : parents[node.id.value()]) {
            const MapNode* p = map.findNode(pid);
            if (p && p->type == t) return true;
        }
        return false;
    };

    // Assign room types obeying Slay the Spire constraints
    for (auto& node : map.nodes) {
        if (node.floor == 16) {
            node.type = RoomType::Boss;
        } else if (node.floor == 1) {
            node.type = RoomType::Monster;
        } else if (node.floor == 9) {
            node.type = RoomType::Treasure;
        } else if (node.floor == 15) {
            node.type = RoomType::Rest;
        } else {
            for (int attempt = 0; attempt < 16; ++attempt) {
                const int roll = rng.nextInt(0, 99);
                RoomType candidate = RoomType::Monster;
                if (roll < 45) candidate = RoomType::Monster;
                else if (roll < 67) candidate = RoomType::Event;
                else if (roll < 83) candidate = RoomType::Elite;
                else if (roll < 93) candidate = RoomType::Rest;
                else candidate = RoomType::Shop;

                // Act 1 rules: no Elites/Rest on Floors 1..5, no Rest on Floor 14, no consecutive Elite/Shop/Rest
                if (node.floor <= 5 && (candidate == RoomType::Elite || candidate == RoomType::Rest)) {
                    candidate = (roll % 2 == 0) ? RoomType::Monster : RoomType::Event;
                }
                if (node.floor == 14 && candidate == RoomType::Rest) {
                    candidate = RoomType::Monster;
                }
                if ((candidate == RoomType::Elite || candidate == RoomType::Shop || candidate == RoomType::Rest) &&
                    hasParentType(node, candidate)) {
                    continue;
                }
                node.type = candidate;
                break;
            }
        }
    }

    // Assign pairwise-distinct encounterId per floor so the same floor never repeats encounters
    for (int fl = 1; fl <= SpireMap::kNormalFloors; ++fl) {
        std::vector<MapNode*> monsterNodes;
        std::vector<MapNode*> eliteNodes;
        for (auto& n : map.nodes) {
            if (n.floor != fl) continue;
            if (n.type == RoomType::Monster) monsterNodes.push_back(&n);
            else if (n.type == RoomType::Elite) eliteNodes.push_back(&n);
        }
        if (!monsterNodes.empty()) {
            int minId = 10, maxId = 25;
            if (map.actNumber == 1) {
                minId = (fl <= 3) ? 0 : 10;
                maxId = (fl <= 3) ? 9 : 25;
            } else if (map.actNumber == 2) {
                minId = (fl <= 2) ? 0 : 6;
                maxId = (fl <= 2) ? 5 : 11;
            } else {
                minId = (fl <= 2) ? 0 : 5;
                maxId = (fl <= 2) ? 4 : 9;
            }
            std::vector<int> pool;
            for (int eid = minId; eid <= maxId; ++eid) pool.push_back(eid);
            rng.shuffle(pool);
            for (std::size_t i = 0; i < monsterNodes.size(); ++i) {
                monsterNodes[i]->encounterId = pool[i % pool.size()];
            }
        }
        if (!eliteNodes.empty()) {
            const int maxEliteId = (map.actNumber == 1) ? 6 : 2;
            std::vector<int> ePool;
            for (int eid = 0; eid <= maxEliteId; ++eid) ePool.push_back(eid);
            rng.shuffle(ePool);
            for (std::size_t i = 0; i < eliteNodes.size(); ++i) {
                eliteNodes[i]->encounterId = ePool[i % ePool.size()];
            }
        }
    }

    return map;
}

} // namespace spire
