#pragma once

#include "core/generic/Registry.h"
#include "core/model/Types.h"
#include <memory>
#include <string>

namespace spire {

class CombatEngine;
class RunState;

class IPotionEffect {
public:
    virtual ~IPotionEffect() = default;
    virtual bool canUseOutsideCombat() const noexcept { return false; }
    virtual bool supportsAllyThrow() const noexcept { return false; }
    virtual bool executeInCombat(CombatEngine& engine,
                                 MonsterInstanceId target,
                                 int value,
                                 PlayerId actorId = PlayerId(1),
                                 PlayerId targetAlly = PlayerId(1)) const = 0;
};

/**
 * @brief Registry-driven potion execution for all Act 1 potions (with co-op ally throw & out-of-combat support).
 */
class PotionExecutor {
public:
    static const GenericRegistry<std::string, IPotionEffect>& registry();
    static bool canUseOutsideCombat(const std::string& potionId);
    static bool supportsAllyThrow(const std::string& potionId);
    static bool useInCombat(CombatEngine& engine,
                            const std::string& potionId,
                            MonsterInstanceId target,
                            PlayerId actorId = PlayerId(1),
                            PlayerId targetAlly = PlayerId(1));
    static bool useOutsideCombat(RunState& run, int slotIndex, PlayerId targetAlly = PlayerId(1));
    static bool useOutsideCombatForPlayer(RunState& run,
                                          PlayerId actorId,
                                          int slotIndex,
                                          PlayerId targetAlly = PlayerId::invalid());
};

} // namespace spire
