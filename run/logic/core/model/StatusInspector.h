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
    /*
        describePower 生成状态效果的文字说明。
        -id              状态效果 ID。
        -amount          状态层数。
        -ownerIsPlayer   状态持有者是否为玩家。
        -player          用于计算或展示的玩家数据。
    */
    static std::string describePower(PowerId id, int amount, bool ownerIsPlayer, const Player& player);
    /*
        describeMonsterIntent 计算怪物意图并生成展示信息。
        -monster   要查看的怪物。
        -player    用于计算或展示的玩家数据。
    */
    static MonsterIntentSummary describeMonsterIntent(const Monster& monster, const Player& player);

    /*
        inspectPlayer 汇总玩家的状态提示信息。
        -player   用于计算或展示的玩家数据。
    */
    static CombatantTooltipData inspectPlayer(const Player& player);
    /*
        inspectMonster 汇总怪物的状态提示信息。
        -monster   要查看的怪物。
        -player    用于计算或展示的玩家数据。
    */
    static CombatantTooltipData inspectMonster(const Monster& monster, const Player& player);
};

} // namespace spire
