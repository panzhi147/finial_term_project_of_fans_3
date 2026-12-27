#include "run/logic/core/model/CardOffers.h"
#include "run/logic/core/model/RewardGenerator.h"
#include "core/model/ContentDatabase.h"
#include "run/logic/core/model/RunState.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace spire {

/*
    rollCardRewardChoices 从卡池抽取奖励候选牌。
    -run             当前单局状态。
    -count           数量。
    -guaranteeRare   是否要求稀有牌。
*/
std::vector<CardInstance> RewardGenerator::rollCardRewardChoices(RunState& run, int count, bool guaranteeRare) {
    return rollCardRewardChoicesForPlayer(run, run.localPlayerId(), count, guaranteeRare);
}

/*
    rollCardRewardChoicesForPlayer 从卡池抽取奖励候选牌。
    -run             当前单局状态。
    -pid             目标玩家 ID。
    -count           数量。
    -guaranteeRare   是否要求稀有牌。
*/
std::vector<CardInstance> RewardGenerator::rollCardRewardChoicesForPlayer(RunState& run, PlayerId pid, int count, bool guaranteeRare) {
    const auto& db = ContentDatabase::instance();
    auto& rng = run.rng().stream(RngChannel::Card);

    const Player* target = run.findPlayerById(pid);
    if (!target) return {};
    const CharacterClass heroClass = target->characterClass;
    auto commons = db.cardsByRarity(CardRarity::Common, heroClass, true, run.isMultiplayer());
    auto uncommons = db.cardsByRarity(CardRarity::Uncommon, heroClass, true, run.isMultiplayer());
    auto rares = db.cardsByRarity(CardRarity::Rare, heroClass, true, run.isMultiplayer());

    // Boss rewards may also offer rare colorless cards. Keep the original
    // ordinary/elite class pools and per-player rarity pity intact.
    if (guaranteeRare) {
        const auto neutral = db.colorlessCardsByRarity(CardRarity::Rare, run.isMultiplayer());
        rares.insert(rares.end(), neutral.begin(), neutral.end());
    }

    std::vector<CardInstance> out;
    std::set<std::string> picked;

    for (int i = 0; i < count; ++i) {
        CardRarity tier = CardRarity::Common;
        if (guaranteeRare) {
            tier = CardRarity::Rare;
        } else {
            // Slay the Spire rarity pity offset (per player)
            const int rareChance = std::clamp(3 + run.cardRarityPityForPlayer(pid), 0, 40);
            const int uncommonChance = 37;
            const int roll = rng.nextInt(0, 99);
            if (roll < rareChance) {
                tier = CardRarity::Rare;
                run.resetCardRarityPityForPlayer(pid);
            } else if (roll < rareChance + uncommonChance) {
                tier = CardRarity::Uncommon;
            } else {
                tier = CardRarity::Common;
                run.bumpCardRarityPityForPlayer(pid, 1);
            }
        }

        const auto& pool = (tier == CardRarity::Rare) ? rares
                         : (tier == CardRarity::Uncommon) ? uncommons
                         : commons;
        const auto* chosen = offers::pickUnique(pool, rng, picked, [&](const std::string& id) {
            return run.canReceiveOfferedCard(pid, id);
        });
        if (!chosen) continue;

        CardInstance ci;
        ci.defId = chosen->id;
        if (!guaranteeRare && tier != CardRarity::Rare && run.currentAct() >= 2 && chosen->type != CardType::Curse) {
            const int upgPct = (run.currentAct() >= 3) ? 50 : 25;
            if (rng.nextInt(0, 99) < upgPct) {
                ci.upgraded = true;
            }
        }
        out.push_back(std::move(ci));
    }
    return out;
}

/*
    generateCombatRewards 根据战斗类型生成战后奖励。
    -run       当前单局状态。
    -isElite   是否为精英战。
    -isBoss    是否为首领战。
*/
CombatRewards RewardGenerator::generateCombatRewards(RunState& run, bool isElite, bool isBoss) {
    return generateCombatRewardsForPlayer(run, run.localPlayerId(), isElite, isBoss);
}

/*
    generateCombatRewardsForPlayer 根据战斗类型生成战后奖励。
    -run       当前单局状态。
    -pid       目标玩家 ID。
    -isElite   是否为精英战。
    -isBoss    是否为首领战。
*/
CombatRewards RewardGenerator::generateCombatRewardsForPlayer(RunState& run, PlayerId pid, bool isElite, bool isBoss) {
    CombatRewards rw;
    auto& rng = run.rng().stream(RngChannel::Relic);
    const Player* target = run.findPlayerById(pid);
    if (!target) return {};

    const int actGoldBonus = (run.currentAct() - 1) * 8;
    int baseGold = isBoss ? (100 + (run.currentAct() - 1) * 25)
                          : (isElite ? rng.nextInt(25 + actGoldBonus, 35 + actGoldBonus)
                                     : rng.nextInt(10 + actGoldBonus, 20 + actGoldBonus));
    if (target->hasRelic("amethyst_aubergine")) {
        baseGold += 15;
    }
    if (target->hasRelic("golden_idol")) {
        baseGold = static_cast<int>(std::round(baseGold * 1.25f));
    }
    rw.gold = baseGold;

    if (isBoss && run.currentAct() < RunState::kMaxActs) {
        rw.relicId = run.pickUnownedRelicIdForPlayer(pid, RelicTier::Boss);
        if (rw.relicId.empty()) rw.relicId = run.pickUnownedRelicIdForPlayer(pid, RelicTier::Rare);
    } else if (isElite) {
        rw.relicId = run.pickUnownedRelicIdForPlayer(pid, RelicTier::Common);
        if (target->hasRelic("black_star")) {
            const std::string second = run.pickUnownedRelicIdForPlayer(pid, RelicTier::Uncommon);
            if (!second.empty() && second != rw.relicId) {
                rw.extraRelicId = second;
                rw.extraRelicClaimed = false;
            }
        }
    }

    // Potion drop chance with Slay the Spire +/-10% pity counter starting at 40% (per player)
    if (!isBoss) {
        auto& potRng = run.rng().stream(RngChannel::Potion);
        const int chance = std::clamp(run.potionDropChanceForPlayer(pid), 10, 90);
        if (potRng.nextInt(0, 99) < chance) {
            const auto& pots = ContentDatabase::instance().allPotions();
            if (!pots.empty()) {
                rw.potionId = pots[static_cast<std::size_t>(potRng.nextInt(0, static_cast<int>(pots.size()) - 1))].id;
            }
            run.adjustPotionDropChanceForPlayer(pid, -10);
        } else {
            run.adjustPotionDropChanceForPlayer(pid, +10);
        }
    }

    rw.cardChoices = rollCardRewardChoicesForPlayer(run, pid, 3, isBoss);
    return rw;
}

/*
    generateTreasureRewards 生成宝箱奖励。
    -run   当前单局状态。
*/
CombatRewards RewardGenerator::generateTreasureRewards(RunState& run) {
    CombatRewards rw;
    rw.gold = run.rng().stream(RngChannel::Relic).nextInt(24, 55);
    rw.relicId = run.pickUnownedRelicId(RelicTier::Uncommon);
    rw.goldClaimed = false;
    rw.potionClaimed = true;
    rw.cardClaimed = true;
    return rw;
}

} // namespace spire
