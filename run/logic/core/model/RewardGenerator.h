#pragma once

#include "core/generic/Random.h"
#include "core/model/Card.h"
#include "core/model/Types.h"
#include <string>
#include <vector>

namespace spire {

class RunState;

struct CombatRewards {
    int gold = 0;
    std::string potionId;      // Empty if no potion dropped
    std::string relicId;       // Empty unless Elite, Boss, or Treasure
    std::string extraRelicId;  // Black Star 2nd relic on Elite
    std::vector<CardInstance> cardChoices; // 3-choose-1
    bool goldClaimed = false;
    bool potionClaimed = false;
    bool relicClaimed = false;
    bool extraRelicClaimed = true;
    bool cardClaimed = false;
};

class RewardGenerator {
public:
    /*
        generateCombatRewards 根据战斗类型生成战后奖励。
        -run       当前单局状态。
        -isElite   是否为精英战。
        -isBoss    是否为首领战。
    */
    static CombatRewards generateCombatRewards(RunState& run, bool isElite, bool isBoss);
    /*
        generateCombatRewardsForPlayer 根据战斗类型生成战后奖励。
        -run       当前单局状态。
        -pid       目标玩家 ID。
        -isElite   是否为精英战。
        -isBoss    是否为首领战。
    */
    static CombatRewards generateCombatRewardsForPlayer(RunState& run, PlayerId pid, bool isElite, bool isBoss);
    /*
        generateTreasureRewards 生成宝箱奖励。
        -run   当前单局状态。
    */
    static CombatRewards generateTreasureRewards(RunState& run);
    /*
        rollCardRewardChoices 从卡池抽取奖励候选牌。
        -run             当前单局状态。
        -count           数量。
        -guaranteeRare   是否要求稀有牌。
    */
    static std::vector<CardInstance> rollCardRewardChoices(RunState& run, int count = 3, bool guaranteeRare = false);
    /*
        rollCardRewardChoicesForPlayer 从卡池抽取奖励候选牌。
        -run             当前单局状态。
        -pid             目标玩家 ID。
        -count           数量。
        -guaranteeRare   是否要求稀有牌。
    */
    static std::vector<CardInstance> rollCardRewardChoicesForPlayer(RunState& run, PlayerId pid, int count = 3, bool guaranteeRare = false);
};

} // namespace spire
