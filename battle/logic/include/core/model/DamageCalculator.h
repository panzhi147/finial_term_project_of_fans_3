#pragma once

#include "core/generic/ModifierPipeline.h"
#include "core/model/Card.h"
#include "core/model/Combatant.h"
#include <vector>

namespace spire {

struct DamageCalcContext {
    const Combatant* attacker = nullptr;
    const Combatant* defender = nullptr;
    const Player* playerAttacker = nullptr;
    int strengthMultiplier = 1;
    int flatCardBonus = 0; // E.g. Akabeko (+8 on first attack)
    bool penNibActive = false;
    bool defenderHasPaperPhrog = false;       // If player is attacking with Paper Phrog
    bool attackerWeakWithPaperKrane = false;  // If player has Paper Krane against a Weak monster
    bool attackerFlankingBonus = false;       // If monster has Flanking from an ally
};

struct BlockCalcContext {
    const Combatant* target = nullptr;
};

struct HitResolution {
    int blocked = 0;
    int hpLost = 0;
    bool toriiTriggered = false;
};

/**
 * @brief Implements exact Slay the Spire Damage and Block math via ModifierPipeline<float, Ctx>.
 */
class DamageCalculator {
public:
    static const ModifierPipeline<float, DamageCalcContext>& attackPipeline();
    static const ModifierPipeline<float, BlockCalcContext>& blockPipeline();

    static int computePlayerAttackDamage(int baseDamage,
                                         const Player& player,
                                         const Monster* target,
                                         int strengthMult = 1,
                                         bool includeCombatRelics = true,
                                         int extraCardFlatBonus = 0,
                                         std::vector<ModifierPipeline<float, DamageCalcContext>::TraceStep>* trace = nullptr);

    static int computeMonsterAttackDamage(int baseDamage,
                                          const Monster& monster,
                                          const Player& player);

    static int computePlayerBlock(int baseBlock, const Player& player);

    // Live card preview numbers (handles Body Slam, Perfected Strike, Heavy Blade, Unleash, Sovereign Blade, etc.)
    static int previewCardDamage(const CardInstance& card,
                                 const Player& player,
                                 const Monster* target,
                                 const std::vector<CardInstance>& masterOrAllDeckCards,
                                 int extraCardBonus = 0);

    static int previewCardBlock(const CardInstance& card, const Player& player);

    static HitResolution resolveIncomingHit(Combatant& defender,
                                            int incomingDamage,
                                            DamageType type,
                                            bool defenderIsPlayer,
                                            bool playerHasTorii);
};

} // namespace spire
