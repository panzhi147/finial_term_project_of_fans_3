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
    static ShopInventory generate(const RunState& run, RngStream& rng);
    static ShopInventory generateForPlayer(const RunState& run, PlayerId pid, RngStream& rng);
    static int currentRemovalCost(const RunState& run);

    static bool buyCard(RunState& run, ShopInventory& shop, int index);
    static bool buyRelic(RunState& run, ShopInventory& shop, int index);
    static bool buyPotion(RunState& run, ShopInventory& shop, int index);
    static bool removeCard(RunState& run, ShopInventory& shop, CardInstanceId cardUid);

    static bool buyCardForPlayer(RunState& run, PlayerId pid, ShopInventory& shop, int index);
    static bool buyRelicForPlayer(RunState& run, PlayerId pid, ShopInventory& shop, int index);
    static bool buyPotionForPlayer(RunState& run, PlayerId pid, ShopInventory& shop, int index);
    static bool removeCardForPlayer(RunState& run, PlayerId pid, ShopInventory& shop, CardInstanceId cardUid);
    static int currentRemovalCostForPlayer(const RunState& run, PlayerId pid);
};

} // namespace spire
