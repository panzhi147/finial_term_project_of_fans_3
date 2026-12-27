#pragma once

#include "core/generic/Random.h"
#include "core/model/Card.h"
#include "core/model/Types.h"
#include <string>
#include <vector>

namespace spire {

class RunState;

struct ShopCardEntry {
    CardInstance card;
    int price = 50;
    bool onSale = false;
    bool sold = false;
};

struct ShopRelicEntry {
    std::string relicId;
    int price = 175;
    bool sold = false;
};

struct ShopPotionEntry {
    std::string potionId;
    int price = 50;
    bool sold = false;
};

struct ShopInventory {
    std::vector<ShopCardEntry> cards;     // 7 cards (one at 50% discount)
    std::vector<ShopRelicEntry> relics;   // 3 relics
    std::vector<ShopPotionEntry> potions; // 3 potions
    bool removalUsedThisShop = false;
};

class ShopModel {
public:
    /*
        generate 生成本次商店的商品和价格。
        -run   当前单局状态。
        -rng   本次使用的随机数流。
    */
    static ShopInventory generate(const RunState& run, RngStream& rng);
    /*
        generateForPlayer 生成本次商店的商品和价格。
        -run   当前单局状态。
        -pid   目标玩家 ID。
        -rng   本次使用的随机数流。
    */
    static ShopInventory generateForPlayer(const RunState& run, PlayerId pid, RngStream& rng);
    /*
        currentRemovalCost 计算本次商店删牌所需的金币。
        -run   当前单局状态。
    */
    static int currentRemovalCost(const RunState& run);

    /*
        buyCard 购买卡牌。
        -run     当前单局状态。
        -shop    当前商店库存。
        -index   商品下标。
        返回 交易成功时为 true。
    */
    static bool buyCard(RunState& run, ShopInventory& shop, int index);
    /*
        buyRelic 购买遗物。
        -run     当前单局状态。
        -shop    当前商店库存。
        -index   商品下标。
        返回 交易成功时为 true。
    */
    static bool buyRelic(RunState& run, ShopInventory& shop, int index);
    /*
        buyPotion 购买药水。
        -run     当前单局状态。
        -shop    当前商店库存。
        -index   商品下标。
        返回 交易成功时为 true。
    */
    static bool buyPotion(RunState& run, ShopInventory& shop, int index);
    /*
        removeCard 支付金币并从牌组移除指定卡牌。
        -run       当前单局状态。
        -shop      当前商店库存。
        -cardUid   要移除的卡牌实例 ID。
        返回 删牌成功时为 true。
    */
    static bool removeCard(RunState& run, ShopInventory& shop, CardInstanceId cardUid);

    /*
        buyCardForPlayer 购买卡牌。
        -run     当前单局状态。
        -pid     目标玩家 ID。
        -shop    当前商店库存。
        -index   商品下标。
        返回 交易成功时为 true。
    */
    static bool buyCardForPlayer(RunState& run, PlayerId pid, ShopInventory& shop, int index);
    /*
        buyRelicForPlayer 购买遗物。
        -run     当前单局状态。
        -pid     目标玩家 ID。
        -shop    当前商店库存。
        -index   商品下标。
        返回 交易成功时为 true。
    */
    static bool buyRelicForPlayer(RunState& run, PlayerId pid, ShopInventory& shop, int index);
    /*
        buyPotionForPlayer 购买药水。
        -run     当前单局状态。
        -pid     目标玩家 ID。
        -shop    当前商店库存。
        -index   商品下标。
        返回 交易成功时为 true。
    */
    static bool buyPotionForPlayer(RunState& run, PlayerId pid, ShopInventory& shop, int index);
    /*
        removeCardForPlayer 支付金币并从牌组移除指定卡牌。
        -run       当前单局状态。
        -pid       目标玩家 ID。
        -shop      当前商店库存。
        -cardUid   要移除的卡牌实例 ID。
        返回 删牌成功时为 true。
    */
    static bool removeCardForPlayer(RunState& run, PlayerId pid, ShopInventory& shop, CardInstanceId cardUid);
    /*
        currentRemovalCostForPlayer 计算本次商店删牌所需的金币。
        -run   当前单局状态。
        -pid   目标玩家 ID。
    */
    static int currentRemovalCostForPlayer(const RunState& run, PlayerId pid);
};

} // namespace spire
