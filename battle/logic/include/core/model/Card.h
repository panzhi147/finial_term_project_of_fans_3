#pragma once

#include "core/model/ContentDatabase.h"
#include "core/model/Types.h"
#include <string>

namespace spire {

/**
 * @brief Runtime instance of a card inside deck, draw, hand, discard, or exhaust pile.
 */
struct CardInstance {
    CardInstanceId uid;
    std::string defId;
    bool upgraded = false;
    int combatCostDelta = 0;   // E.g. Blood for Blood cost reduction in current combat
    int combatDamageBonus = 0; // E.g. Rampage scaling in current combat
    int tempTurnCost = -1;     // -1 = not overridden this turn
    std::optional<int> minPick{}, maxPick{};

    const CardDef* def() const;

    std::string displayName() const;
    int cost() const;
    int starCost() const;
    int baseDamage() const;
    int baseBlock() const;
    int magic() const;
    PickRange choiceRange(int legacyCount, const CardEffectOp* effect = nullptr) const;
    bool isExhaust() const;
    bool isEthereal() const;
    bool isXCost() const;
    bool isInnate() const;
    bool isRetain() const;
    bool isPlayableType() const;
    bool isStrikeCard() const;
    bool canUpgrade() const;
    void upgrade();

    std::string formatDescription(int previewDamage = -1, int previewBlock = -1) const;
};

} // namespace spire
