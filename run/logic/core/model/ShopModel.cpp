#include "run/logic/core/model/CardOffers.h"
#include "run/logic/core/model/ShopModel.h"
#include "core/model/ContentDatabase.h"
#include "core/model/Relic.h"
#include "run/logic/core/model/RunState.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace spire {

namespace {

int baseCardPrice(CardRarity r) {
    switch (r) {
        case CardRarity::Common:   return 50;
        case CardRarity::Uncommon: return 75;
        case CardRarity::Rare:     return 150;
        default:                   return 50;
    }
}

int baseRelicPrice(RelicTier t) {
    switch (t) {
        case RelicTier::Common:   return 175;
        case RelicTier::Uncommon: return 225;
        case RelicTier::Rare:     return 275;
        default:                  return 200;
    }
}

int basePotionPrice(PotionRarity r) {
    switch (r) {
        case PotionRarity::Common:   return 50;
        case PotionRarity::Uncommon: return 75;
        case PotionRarity::Rare:     return 100;
    }
    return 50;
}

} // namespace

/*
    generate 生成本次商店的商品和价格。
    -run   当前单局状态。
    -rng   本次使用的随机数流。
*/
ShopInventory ShopModel::generate(const RunState& run, RngStream& rng) {
    return generateForPlayer(run, run.localPlayerId(), rng);
}

/*
    generateForPlayer 生成本次商店的商品和价格。
    -run   当前单局状态。
    -pid   目标玩家 ID。
    -rng   本次使用的随机数流。
*/
ShopInventory ShopModel::generateForPlayer(const RunState& run, PlayerId pid, RngStream& rng) {
    ShopInventory shop;
    const auto& db = ContentDatabase::instance();

    const Player* target = run.findPlayerById(pid);
    if (!target) return {};
    const CharacterClass heroClass = target->characterClass;
    auto commons = db.cardsByRarity(CardRarity::Common, heroClass, true, run.isMultiplayer());
    auto uncommons = db.cardsByRarity(CardRarity::Uncommon, heroClass, true, run.isMultiplayer());
    auto rares = db.cardsByRarity(CardRarity::Rare, heroClass, true, run.isMultiplayer());
    auto colorlessUncommon = db.colorlessCardsByRarity(CardRarity::Uncommon, run.isMultiplayer());
    auto colorlessRare = db.colorlessCardsByRarity(CardRarity::Rare, run.isMultiplayer());

    std::set<std::string> usedIds;
    auto pickFrom = [&](const std::vector<const CardDef*>& pool) -> const CardDef* {
        return offers::pickUnique(pool, rng, usedIds, [&](const std::string& id) {
            return run.canReceiveOfferedCard(pid, id);
        });
    };

    // 5 colored cards + 2 colorless cards (slots 5=Uncommon Colorless, 6=Rare Colorless; fallback to colored)
    for (int i = 0; i < 7; ++i) {
        const int roll = rng.nextInt(0, 99);
        const CardDef* def = nullptr;
        if (i == 5) {
            def = !colorlessUncommon.empty() ? pickFrom(colorlessUncommon) : pickFrom(uncommons);
        } else if (i == 6) {
            def = !colorlessRare.empty() ? pickFrom(colorlessRare) : pickFrom(rares);
        } else if (roll < 54) {
            def = pickFrom(commons);
        } else if (roll < 90) {
            def = pickFrom(uncommons);
        } else {
            def = pickFrom(rares);
        }
        if (!def) continue;
        ShopCardEntry entry;
        entry.card.defId = def->id;
        const float variance = rng.nextFloat(0.95f, 1.05f);
        entry.price = std::max(10, static_cast<int>(std::round(baseCardPrice(def->rarity) * variance)));
        shop.cards.push_back(std::move(entry));
    }

    if (!shop.cards.empty()) {
        const int saleIdx = rng.nextInt(0, static_cast<int>(shop.cards.size()) - 1);
        shop.cards[static_cast<std::size_t>(saleIdx)].onSale = true;
        shop.cards[static_cast<std::size_t>(saleIdx)].price =
            std::max(5, shop.cards[static_cast<std::size_t>(saleIdx)].price / 2);
    }

    // 3 Relics not already owned
    const char* clsKey = characterClassKey(heroClass);
    std::vector<const RelicDef*> relicPool;
    for (const auto& r : db.allRelics()) {
        if (r.tier == RelicTier::Starter || r.tier == RelicTier::Special) continue;
        if (r.relicClass != "All" && r.relicClass != clsKey) continue;
        if (!target->hasRelic(r.id)) {
            relicPool.push_back(&r);
        }
    }
    rng.shuffle(relicPool);
    for (int i = 0; i < 3 && i < static_cast<int>(relicPool.size()); ++i) {
        const RelicDef* rd = relicPool[static_cast<std::size_t>(i)];
        const float variance = rng.nextFloat(0.85f, 1.15f);
        shop.relics.push_back(ShopRelicEntry{
            rd->id,
            std::max(50, static_cast<int>(std::round(baseRelicPrice(rd->tier) * variance))),
            false
        });
    }

    // 3 Potions
    const auto& allPots = db.allPotions();
    for (int i = 0; i < 3 && !allPots.empty(); ++i) {
        const auto& pd = allPots[static_cast<std::size_t>(rng.nextInt(0, static_cast<int>(allPots.size()) - 1))];
        const float variance = rng.nextFloat(0.95f, 1.05f);
        shop.potions.push_back(ShopPotionEntry{
            pd.id,
            std::max(20, static_cast<int>(std::round(basePotionPrice(pd.rarity) * variance))),
            false
        });
    }

    return shop;
}

/*
    currentRemovalCost 计算本次商店删牌所需的金币。
    -run   当前单局状态。
*/
int ShopModel::currentRemovalCost(const RunState& run) {
    if (run.player().hasRelic("smiling_mask")) {
        return 50;
    }
    return 75 + 25 * run.shopRemovalsUsed();
}

/*
    buyCard 购买卡牌。
    -run     当前单局状态。
    -shop    当前商店库存。
    -index   商品下标。
    返回 交易成功时为 true。
*/
bool ShopModel::buyCard(RunState& run, ShopInventory& shop, int index) {
    return buyCardForPlayer(run, run.localPlayerId(), shop, index);
}

/*
    buyRelic 购买遗物。
    -run     当前单局状态。
    -shop    当前商店库存。
    -index   商品下标。
    返回 交易成功时为 true。
*/
bool ShopModel::buyRelic(RunState& run, ShopInventory& shop, int index) {
    if (index < 0 || index >= static_cast<int>(shop.relics.size())) return false;
    auto& entry = shop.relics[static_cast<std::size_t>(index)];
    if (entry.sold || run.player().gold < entry.price) return false;
    run.player().gold -= entry.price;
    run.grantRelic(entry.relicId);
    entry.sold = true;
    return true;
}

/*
    buyPotion 购买药水。
    -run     当前单局状态。
    -shop    当前商店库存。
    -index   商品下标。
    返回 交易成功时为 true。
*/
bool ShopModel::buyPotion(RunState& run, ShopInventory& shop, int index) {
    if (index < 0 || index >= static_cast<int>(shop.potions.size())) return false;
    auto& entry = shop.potions[static_cast<std::size_t>(index)];
    if (entry.sold || run.player().gold < entry.price) return false;
    if (static_cast<int>(run.player().potions.size()) >= run.player().maxPotionSlots) return false;
    run.player().gold -= entry.price;
    run.grantPotion(entry.potionId);
    entry.sold = true;
    return true;
}

/*
    removeCard 支付金币并从牌组移除指定卡牌。
    -run       当前单局状态。
    -shop      当前商店库存。
    -cardUid   要移除的卡牌实例 ID。
    返回 删牌成功时为 true。
*/
bool ShopModel::removeCard(RunState& run, ShopInventory& shop, CardInstanceId cardUid) {
    if (shop.removalUsedThisShop) return false;
    const int price = currentRemovalCost(run);
    if (run.player().gold < price) return false;
    if (!run.removeCardFromMasterDeck(cardUid)) return false;
    run.player().gold -= price;
    run.incrementShopRemovals();
    shop.removalUsedThisShop = true;
    return true;
}

/*
    currentRemovalCostForPlayer 计算本次商店删牌所需的金币。
    -run   当前单局状态。
    -pid   目标玩家 ID。
*/
int ShopModel::currentRemovalCostForPlayer(const RunState& run, PlayerId pid) {
    const Player* p = run.findPlayerById(pid);
    if (!p) p = &run.player();
    if (p->hasRelic("smiling_mask")) return 50;
    return 75 + 25 * run.shopRemovalsUsedForPlayer(pid);
}

/*
    buyCardForPlayer 购买卡牌。
    -run     当前单局状态。
    -pid     目标玩家 ID。
    -shop    当前商店库存。
    -index   商品下标。
    返回 交易成功时为 true。
*/
bool ShopModel::buyCardForPlayer(RunState& run, PlayerId pid, ShopInventory& shop, int index) {
    Player* p = run.findPlayerById(pid);
    if (!p || index < 0 || index >= static_cast<int>(shop.cards.size())) return false;
    auto& entry = shop.cards[static_cast<std::size_t>(index)];
    if (!run.canReceiveOfferedCard(pid, entry.card.defId)) return false;
    if (entry.sold || p->gold < entry.price) return false;
    p->gold -= entry.price;
    run.addCardToPlayerDeck(pid, entry.card.defId, entry.card.upgraded);
    entry.sold = true;
    return true;
}

/*
    buyRelicForPlayer 购买遗物。
    -run     当前单局状态。
    -pid     目标玩家 ID。
    -shop    当前商店库存。
    -index   商品下标。
    返回 交易成功时为 true。
*/
bool ShopModel::buyRelicForPlayer(RunState& run, PlayerId pid, ShopInventory& shop, int index) {
    Player* p = run.findPlayerById(pid);
    if (!p || index < 0 || index >= static_cast<int>(shop.relics.size())) return false;
    auto& entry = shop.relics[static_cast<std::size_t>(index)];
    if (entry.sold || p->gold < entry.price) return false;
    p->gold -= entry.price;
    run.grantRelicForPlayer(pid, entry.relicId);
    entry.sold = true;
    return true;
}

/*
    buyPotionForPlayer 购买药水。
    -run     当前单局状态。
    -pid     目标玩家 ID。
    -shop    当前商店库存。
    -index   商品下标。
    返回 交易成功时为 true。
*/
bool ShopModel::buyPotionForPlayer(RunState& run, PlayerId pid, ShopInventory& shop, int index) {
    Player* p = run.findPlayerById(pid);
    if (!p || index < 0 || index >= static_cast<int>(shop.potions.size())) return false;
    auto& entry = shop.potions[static_cast<std::size_t>(index)];
    if (entry.sold || p->gold < entry.price) return false;
    if (static_cast<int>(p->potions.size()) >= p->maxPotionSlots) return false;
    p->gold -= entry.price;
    run.grantPotionForPlayer(pid, entry.potionId);
    entry.sold = true;
    return true;
}

/*
    removeCardForPlayer 支付金币并从牌组移除指定卡牌。
    -run       当前单局状态。
    -pid       目标玩家 ID。
    -shop      当前商店库存。
    -cardUid   要移除的卡牌实例 ID。
    返回 删牌成功时为 true。
*/
bool ShopModel::removeCardForPlayer(RunState& run, PlayerId pid, ShopInventory& shop, CardInstanceId cardUid) {
    Player* p = run.findPlayerById(pid);
    if (!p || shop.removalUsedThisShop) return false;
    const int price = currentRemovalCostForPlayer(run, pid);
    if (p->gold < price) return false;
    if (!run.removeCardFromPlayerDeck(pid, cardUid)) return false;
    p->gold -= price;
    run.incrementShopRemovalsForPlayer(pid);
    shop.removalUsedThisShop = true;
    return true;
}

} // namespace spire
