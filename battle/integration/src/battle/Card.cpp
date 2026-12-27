#include "core/model/Card.h"
#include <algorithm>

namespace spire {

namespace {
void replaceAll(std::string& str, const std::string& from, const std::string& to) {
    if (from.empty()) return;
    std::size_t pos = 0;
    while ((pos = str.find(from, pos)) != std::string::npos) {
        str.replace(pos, from.size(), to);
        pos += to.size();
    }
}
} // namespace

const CardDef* CardInstance::def() const {
    return ContentDatabase::instance().findCard(defId);
}

PickRange CardInstance::choiceRange(int legacyCount, const CardEffectOp* effect) const {
    // Read the current upgrade state at play time, including in-combat upgrades.
    if (minPick && maxPick) return {*minPick, *maxPick};
    if (effect) {
        if (upgraded && effect->upgradedMinPick && effect->upgradedMaxPick)
            return {*effect->upgradedMinPick, *effect->upgradedMaxPick};
        if (effect->minPick && effect->maxPick) return {*effect->minPick, *effect->maxPick};
    }
    if (const auto* d = def()) {
        if (upgraded && d->upgradedMinPick && d->upgradedMaxPick)
            return {*d->upgradedMinPick, *d->upgradedMaxPick};
        if (d->minPick && d->maxPick) return {*d->minPick, *d->maxPick};
    }
    return {legacyCount, legacyCount};
}

std::string CardInstance::displayName() const {
    const auto* d = def();
    if (!d) return defId;
    return upgraded ? (d->name + "+") : d->name;
}

int CardInstance::cost() const {
    const auto* d = def();
    if (!d) return 0;
    const int raw = upgraded && d->upgradedCost >= 0 ? d->upgradedCost : d->cost;
    if (raw < 0 || d->xCost) return raw;
    if (tempTurnCost >= 0) return tempTurnCost;
    return std::max(0, raw + combatCostDelta);
}

int CardInstance::starCost() const {
    const auto* d = def();
    if (!d) return 0;
    return std::max(0, upgraded ? d->upgradedStarCost : d->starCost);
}

int CardInstance::baseDamage() const {
    const auto* d = def();
    if (!d) return 0;
    const int base = upgraded ? d->upgradedDamage : d->damage;
    return std::max(0, base + combatDamageBonus);
}

int CardInstance::baseBlock() const {
    const auto* d = def();
    if (!d) return 0;
    return upgraded ? d->upgradedBlock : d->block;
}

int CardInstance::magic() const {
    const auto* d = def();
    if (!d) return 0;
    return upgraded ? d->upgradedMagic : d->magic;
}

bool CardInstance::isExhaust() const {
    const auto* d = def();
    if (!d) return false;
    return upgraded ? d->upgradedExhaust : d->exhaust;
}

bool CardInstance::isEthereal() const {
    const auto* d = def();
    return d ? d->ethereal : false;
}

bool CardInstance::isXCost() const {
    const auto* d = def();
    return d ? d->xCost : false;
}

bool CardInstance::isInnate() const {
    if (upgraded && (defId == "infinite_blades" || defId == "after_image")) {
        return true;
    }
    const auto* d = def();
    return d ? d->innate : false;
}

bool CardInstance::isRetain() const {
    const auto* d = def();
    return d ? d->retain : false;
}

bool CardInstance::isPlayableType() const {
    const auto* d = def();
    if (!d) return false;
    if (d->xCost) return true;
    return cost() >= 0;
}

bool CardInstance::isStrikeCard() const {
    if (defId == "strike_r" || defId == "strike_g" || defId == "strike_n" || defId == "strike_reg" ||
        defId == "pommel_strike" || defId == "twin_strike" || defId == "wild_strike" ||
        defId == "perfected_strike" || defId == "sneaky_strike" ||
        defId == "blight_strike" || defId == "solar_strike") {
        return true;
    }
    const auto* d = def();
    return d && d->name.find("打击") != std::string::npos;
}

bool CardInstance::canUpgrade() const {
    const auto* d = def();
    if (!d || upgraded) return false;
    return d->type != CardType::Status && d->type != CardType::Curse;
}

void CardInstance::upgrade() {
    if (canUpgrade()) {
        upgraded = true;
    }
}

std::string CardInstance::formatDescription(int previewDamage, int previewBlock) const {
    const auto* d = def();
    if (!d) return "";
    std::string out = (upgraded && !d->upgradedDesc.empty()) ? d->upgradedDesc : d->desc;
    const int dmgVal = (previewDamage >= 0) ? previewDamage : baseDamage();
    const int blkVal = (previewBlock >= 0) ? previewBlock : baseBlock();
    replaceAll(out, "{D}", std::to_string(dmgVal));
    replaceAll(out, "{B}", std::to_string(blkVal));
    replaceAll(out, "{M}", std::to_string(magic()));
    replaceAll(out, "{S}", std::to_string(starCost()));
    return out;
}

} // namespace spire
