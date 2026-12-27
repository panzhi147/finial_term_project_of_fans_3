#pragma once

#include "core/generic/Random.h"
#include "core/generic/Registry.h"
#include "core/model/Combatant.h"
#include <functional>
#include <memory>
#include <string>

namespace spire {

class CombatEngine;

class IMonsterAI {
public:
    virtual ~IMonsterAI() = default;
    virtual void onCombatStart(Monster&, CombatEngine&, RngStream&) const {}
    virtual MonsterIntent rollNextMove(Monster& self, const Player& player, RngStream& rng) const = 0;
};

/**
 * @brief Registry-driven AI system for all Act 1/2/3 Normal, Elite, Boss, and Creator Custom enemies.
 */
class MonsterAIRegistry {
public:
    static const GenericRegistry<std::string, IMonsterAI>& registry();
    static void registerCustomAI(const std::string& monsterId,
                                 std::function<std::unique_ptr<IMonsterAI>()> factory);
    static void unregisterCustomAI(const std::string& monsterId);
    static void clearCustomAIs();
    static void initMonster(Monster& monster, CombatEngine& engine, RngStream& rng);
    static void rollIntent(Monster& monster, const Player& player, RngStream& rng);
};

} // namespace spire
