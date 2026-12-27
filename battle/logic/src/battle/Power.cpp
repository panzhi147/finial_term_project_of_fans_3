#include "core/model/Power.h"
#include <algorithm>

namespace spire {

int PowerCollection::get(PowerId id) const {
    auto it = map_.find(id);
    return it == map_.end() ? 0 : it->second.amount;
}

bool PowerCollection::has(PowerId id) const {
    auto it = map_.find(id);
    return it != map_.end() && it->second.amount != 0;
}

int PowerCollection::apply(PowerId id, int delta, bool markJustApplied) {
    if (delta == 0) return 0;

    // Artifact negates incoming debuffs (including Poison, LoseStrengthEot, or negative Strength/Dexterity).
    const bool isNegativeStat = (id == PowerId::Strength || id == PowerId::Dexterity) && delta < 0;
    const bool isDebuff = (id == PowerId::Vulnerable || id == PowerId::Weak || id == PowerId::Frail ||
                           id == PowerId::NoDraw || id == PowerId::Poison || id == PowerId::LoseStrengthEot ||
                           id == PowerId::Doom || id == PowerId::Ringing || id == PowerId::Hex || isNegativeStat);
    if (isDebuff) {
        auto artIt = map_.find(PowerId::Artifact);
        if (artIt != map_.end() && artIt->second.amount > 0) {
            artIt->second.amount -= 1;
            if (artIt->second.amount <= 0) {
                map_.erase(artIt);
            }
            return 0;
        }
    }

    auto& entry = map_[id];
    entry.id = id;
    entry.amount += delta;
    if (markJustApplied && delta > 0 && (id == PowerId::Vulnerable || id == PowerId::Weak || id == PowerId::Frail)) {
        entry.justApplied = true;
    }

    // Strength and Dexterity can go negative; turn-based statuses cannot drop below 0.
    if (id != PowerId::Strength && id != PowerId::Dexterity) {
        if (entry.amount <= 0) {
            map_.erase(id);
            return delta;
        }
    } else if (entry.amount == 0) {
        map_.erase(id);
    }
    return delta;
}

void PowerCollection::set(PowerId id, int amount) {
    setWithFlag(id, amount, false);
}

void PowerCollection::setWithFlag(PowerId id, int amount, bool justApplied) {
    if (amount == 0) {
        map_.erase(id);
        return;
    }
    auto& entry = map_[id];
    entry.id = id;
    entry.amount = amount;
    entry.justApplied = justApplied;
}

void PowerCollection::remove(PowerId id) {
    map_.erase(id);
}

void PowerCollection::clear() {
    map_.clear();
}

std::vector<PowerId> PowerCollection::tickEndOfRound() {
    std::vector<PowerId> changed;
    const PowerId turnDebuffs[] = {PowerId::Vulnerable, PowerId::Weak, PowerId::Frail};
    for (PowerId pid : turnDebuffs) {
        auto it = map_.find(pid);
        if (it == map_.end()) continue;
        if (it->second.justApplied) {
            it->second.justApplied = false;
            continue;
        }
        it->second.amount -= 1;
        changed.push_back(pid);
        if (it->second.amount <= 0) {
            map_.erase(it);
        }
    }
    if (map_.erase(PowerId::NoDraw) > 0) {
        changed.push_back(PowerId::NoDraw);
    }
    auto intIt = map_.find(PowerId::Intangible);
    if (intIt != map_.end()) {
        intIt->second.amount -= 1;
        changed.push_back(PowerId::Intangible);
        if (intIt->second.amount <= 0) {
            map_.erase(intIt);
        }
    }
    return changed;
}

} // namespace spire
