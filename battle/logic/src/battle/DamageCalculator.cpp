#include "core/model/DamageCalculator.h"
#include <algorithm>
#include <cmath>

namespace spire {

namespace {

ModifierPipeline<float, DamageCalcContext> createAttackPipeline() {
    ModifierPipeline<float, DamageCalcContext> p;

    // 1. FlatAdd stage: Strength * strengthMultiplier + relic/card flat bonus
    p.add("Strength", ModifierStage::FlatAdd,
          [](float cur, const DamageCalcContext& ctx) {
              const int str = ctx.attacker ? ctx.attacker->powers().get(PowerId::Strength) : 0;
              return cur + static_cast<float>(str * ctx.strengthMultiplier);
          },
          nullptr, 10);

    p.add("FlatBonus", ModifierStage::FlatAdd,
          [](float cur, const DamageCalcContext& ctx) {
              return cur + static_cast<float>(ctx.flatCardBonus);
          },
          [](const DamageCalcContext& ctx) { return ctx.flatCardBonus != 0; }, 20);

    // 2. Multiply stage: Weak (0.75), Vulnerable (1.5 or 1.75 with Paper Phrog), Pen Nib (2.0)
    p.add("Weak", ModifierStage::Multiply,
          [](float cur, const DamageCalcContext& ctx) {
              return cur * (ctx.attackerWeakWithPaperKrane ? 0.60f : 0.75f);
          },
          [](const DamageCalcContext& ctx) {
              return ctx.attacker && ctx.attacker->powers().has(PowerId::Weak);
          }, 10);

    p.add("Vulnerable", ModifierStage::Multiply,
          [](float cur, const DamageCalcContext& ctx) {
              const float mult = ctx.defenderHasPaperPhrog ? 1.75f : 1.5f;
              return cur * mult;
          },
          [](const DamageCalcContext& ctx) {
              return ctx.defender && ctx.defender->powers().has(PowerId::Vulnerable);
          }, 20);

    p.add("PenNib", ModifierStage::Multiply,
          [](float cur, const DamageCalcContext&) { return cur * 2.0f; },
          [](const DamageCalcContext& ctx) { return ctx.penNibActive; }, 30);

    p.add("Flanking", ModifierStage::Multiply,
          [](float cur, const DamageCalcContext&) { return cur * 1.5f; },
          [](const DamageCalcContext& ctx) { return ctx.attackerFlankingBonus; }, 35);

    // 3. ClampOverride stage: Floor and clamp to >= 0
    p.add("FloorAndClamp", ModifierStage::ClampOverride,
          [](float cur, const DamageCalcContext&) {
              const float floored = std::floor(cur + 1e-4f);
              return floored < 0.0f ? 0.0f : floored;
          },
          nullptr, 100);

    return p;
}

ModifierPipeline<float, BlockCalcContext> createBlockPipeline() {
    ModifierPipeline<float, BlockCalcContext> p;

    p.add("Dexterity", ModifierStage::FlatAdd,
          [](float cur, const BlockCalcContext& ctx) {
              const int dex = ctx.target ? ctx.target->powers().get(PowerId::Dexterity) : 0;
              return cur + static_cast<float>(dex);
          },
          nullptr, 10);

    p.add("Frail", ModifierStage::Multiply,
          [](float cur, const BlockCalcContext&) { return cur * 0.75f; },
          [](const BlockCalcContext& ctx) {
              return ctx.target && ctx.target->powers().has(PowerId::Frail);
          }, 20);

    p.add("FloorAndClamp", ModifierStage::ClampOverride,
          [](float cur, const BlockCalcContext&) {
              const float floored = std::floor(cur + 1e-4f);
              return floored < 0.0f ? 0.0f : floored;
          },
          nullptr, 100);

    return p;
}

} // namespace

const ModifierPipeline<float, DamageCalcContext>& DamageCalculator::attackPipeline() {
    static const ModifierPipeline<float, DamageCalcContext> pipeline = createAttackPipeline();
    return pipeline;
}

const ModifierPipeline<float, BlockCalcContext>& DamageCalculator::blockPipeline() {
    static const ModifierPipeline<float, BlockCalcContext> pipeline = createBlockPipeline();
    return pipeline;
}

int DamageCalculator::computePlayerAttackDamage(
    int baseDamage,
    const Player& player,
    const Monster* target,
    int strengthMult,
    bool includeCombatRelics,
    int extraCardFlatBonus,
    std::vector<ModifierPipeline<float, DamageCalcContext>::TraceStep>* trace) {
    DamageCalcContext ctx;
    ctx.attacker = &player;
    ctx.defender = target;
    ctx.playerAttacker = &player;
    ctx.strengthMultiplier = strengthMult;
    ctx.flatCardBonus = extraCardFlatBonus;
    if (includeCombatRelics) {
        const auto* akabeko = player.findRelic("akabeko");
        if (akabeko && !akabeko->usedThisCombat && player.attacksPlayedThisCombat == 0) {
            ctx.flatCardBonus += 8;
        }
        const auto* pen = player.findRelic("pen_nib");
        if (pen && pen->counter == 9) {
            ctx.penNibActive = true;
        }
        ctx.defenderHasPaperPhrog = player.hasRelic("paper_phrog");
    } else {
        ctx.defenderHasPaperPhrog = player.hasRelic("paper_phrog");
    }
    if (target && target->powers().has(PowerId::Flanking) && target->flankingSource != player.uid) {
        ctx.attackerFlankingBonus = true;
    }
    return static_cast<int>(attackPipeline().evaluate(static_cast<float>(baseDamage), ctx, trace));
}

int DamageCalculator::computeMonsterAttackDamage(int baseDamage, const Monster& monster, const Player& player) {
    DamageCalcContext ctx;
    ctx.attacker = &monster;
    ctx.defender = &player;
    ctx.strengthMultiplier = 1;
    ctx.attackerWeakWithPaperKrane = player.hasRelic("paper_krane");
    return static_cast<int>(attackPipeline().evaluate(static_cast<float>(baseDamage), ctx));
}

int DamageCalculator::computePlayerBlock(int baseBlock, const Player& player) {
    if (baseBlock <= 0) return 0;
    BlockCalcContext ctx{&player};
    return static_cast<int>(blockPipeline().evaluate(static_cast<float>(baseBlock), ctx));
}

int DamageCalculator::previewCardDamage(const CardInstance& card,
                                        const Player& player,
                                        const Monster* target,
                                        const std::vector<CardInstance>& deckCards,
                                        int extraCardBonus) {
    int base = card.baseDamage();
    int strMult = 1;
    int extraFlat = extraCardBonus;
    if (card.defId == "body_slam") {
        base = player.block();
    } else if (card.defId == "heavy_blade") {
        strMult = std::max(1, card.magic());
    } else if (card.defId == "perfected_strike") {
        int strikeCount = 0;
        for (const auto& c : deckCards) {
            if (c.isStrikeCard()) ++strikeCount;
        }
        base += strikeCount * card.magic();
    } else if (card.defId == "shiv") {
        extraFlat += player.powers().get(PowerId::Accuracy);
    } else if (card.defId == "unleash" || card.defId == "rattle_strike") {
        extraFlat += player.ostyHp;
    } else if (card.defId == "sovereign_blade") {
        extraFlat += player.forgeBonus;
    } else if (card.defId == "eclipse_blade") {
        extraFlat += card.magic() * player.stars;
    } else if (card.defId == "gang_up" && target) {
        int otherHits = 0;
        for (const auto& kv : target->attacksReceivedByPlayerThisTurn) {
            if (kv.first != player.uid.value()) {
                otherHits += kv.second;
            }
        }
        extraFlat += card.magic() * otherHits;
    }

    const auto* d = card.def();
    int effCost = card.cost();
    if (card.defId == "sovereign_blade" && player.powers().has(PowerId::SeekingEdge) && effCost > 0) {
        effCost = std::max(0, effCost - 1);
    }
    if (d && d->type == CardType::Attack && effCost == 0 && !card.isXCost() && player.hasRelic("wrist_blade")) {
        extraFlat += 4;
    }

    if (base == 0 && card.defId != "body_slam" && card.defId != "mind_blast") {
        if (!d || (d->damage == 0 && d->upgradedDamage == 0)) return 0;
    }
    return computePlayerAttackDamage(base, player, target, strMult, true, extraFlat);
}

int DamageCalculator::previewCardBlock(const CardInstance& card, const Player& player) {
    const int base = card.baseBlock();
    if (base <= 0) return 0;
    return computePlayerBlock(base, player);
}

HitResolution DamageCalculator::resolveIncomingHit(Combatant& defender,
                                                   int incomingDamage,
                                                   DamageType type,
                                                   bool defenderIsPlayer,
                                                   bool playerHasTorii) {
    HitResolution res;
    if (incomingDamage <= 0 || !defender.isAlive()) {
        return res;
    }
    if (incomingDamage > 1 && defender.powers().has(PowerId::Intangible)) {
        incomingDamage = 1;
    }
    if (type == DamageType::HpLoss) {
        res.hpLost = defender.takeUnblockedHpLoss(incomingDamage);
        return res;
    }

    int remaining = incomingDamage;
    if (defender.block() > 0) {
        const int absorbed = std::min(defender.block(), remaining);
        defender.setBlock(defender.block() - absorbed);
        res.blocked = absorbed;
        remaining -= absorbed;
    }

    if (remaining > 0) {
        if (defenderIsPlayer && playerHasTorii && type == DamageType::Normal && remaining >= 2 && remaining <= 5) {
            remaining = 1;
            res.toriiTriggered = true;
        }
        res.hpLost = defender.takeUnblockedHpLoss(remaining);
    }
    return res;
}

} // namespace spire
