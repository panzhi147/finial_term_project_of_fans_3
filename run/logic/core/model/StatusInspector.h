#pragma once

#include "core/model/Combatant.h"
#include "core/model/Types.h"
#include <string>
#include <vector>

namespace spire {

struct StatusEntry {
    PowerId id = PowerId::Strength;
    std::string iconKey;
    std::string name;
    int amount = 0;
    bool isDebuff = false;
    bool showAmount = true;
    std::string description;
};

struct MonsterIntentSummary {
    std::string moveTitle;
    std::string detailText;
};

struct CombatantTooltipData {
    std::string headerTitle;
    std::string hpBlockLine;
    bool isMonster = false;
    MonsterIntentSummary intent;
    std::vector<StatusEntry> buffsAndPowers;
    std::vector<StatusEntry> debuffs;
};

/**
 * @brief Builds structured, live-computed Chinese status & intent breakdowns for Hero and Monsters.
 */
class StatusInspector {
public:
    static std::string describePower(PowerId id, int amount, bool ownerIsPlayer, const Player& player);
    static MonsterIntentSummary describeMonsterIntent(const Monster& monster, const Player& player);

    static CombatantTooltipData inspectPlayer(const Player& player);
    static CombatantTooltipData inspectMonster(const Monster& monster, const Player& player);
};

} // namespace spire
