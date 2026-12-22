#pragma once

#include "core/model/Types.h"
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace spire {
class CoopScaling {
public:
    static float enemyHpMultiplier(int partySize) noexcept {
        switch (partySize) {
            case 2:  return 2.5f;
            case 3:  return 3.5f;
            case 4:  return 4.5f;
            default: return (partySize <= 1) ? 1.0f : (1.0f + static_cast<float>(partySize) * 0.9f);
        }
    }

    static int scaleEnemyHp(int baseHp, int partySize) noexcept {
        return std::max(1, static_cast<int>(static_cast<float>(baseHp) * enemyHpMultiplier(partySize) + 0.5f));
    }

    static int reviveHpAfterCombat(int maxHp) noexcept {
        return std::max(1, (maxHp * 20) / 100);
    }
};
} // namespace spire
