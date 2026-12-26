#pragma once

#include "core/model/Types.h"
#include <unordered_map>
#include <vector>

namespace spire {

struct PowerInstance {
    PowerId id = PowerId::Strength;
    int amount = 0;
    bool justApplied = false; // Prevents decrement on the exact turn a debuff was applied to an acting combatant
};

class PowerCollection {
public:
    int get(PowerId id) const;
    bool has(PowerId id) const;

    // Returns actual applied delta (0 if blocked by Artifact).
    int apply(PowerId id, int delta, bool markJustApplied = false);
    void set(PowerId id, int amount);
    void setWithFlag(PowerId id, int amount, bool justApplied);
    void remove(PowerId id);
    void clear();

    // Decrements turn-based debuffs (Vulnerable, Weak, Frail) at end of combatant's round.
    std::vector<PowerId> tickEndOfRound();

    const std::unordered_map<PowerId, PowerInstance>& entries() const noexcept { return map_; }

private:
    std::unordered_map<PowerId, PowerInstance> map_;
};

} // namespace spire
