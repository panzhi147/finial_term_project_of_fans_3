#include "core/model/Combatant.h"
#include <algorithm>

namespace spire {

void Combatant::initHp(int current, int maxVal) {
    maxHp_ = std::max(1, maxVal);
    hp_ = std::clamp(current, 0, maxHp_);
}

void Combatant::increaseMaxHp(int delta) {
    if (delta <= 0) return;
    maxHp_ += delta;
    hp_ += delta;
}

void Combatant::decreaseMaxHp(int delta) {
    if (delta <= 0) return;
    maxHp_ = std::max(1, maxHp_ - delta);
    if (hp_ > maxHp_) {
        hp_ = maxHp_;
    }
}

int Combatant::heal(int amount) {
    if (amount <= 0 || hp_ <= 0) return 0;
    const int prev = hp_;
    hp_ = std::min(maxHp_, hp_ + amount);
    return hp_ - prev;
}

int Combatant::gainBlock(int amount) {
    if (amount <= 0 || hp_ <= 0) return 0;
    block_ += amount;
    return amount;
}

int Combatant::takeUnblockedHpLoss(int amount) {
    if (amount <= 0 || hp_ <= 0) return 0;
    const int lost = std::min(hp_, amount);
    hp_ -= lost;
    return lost;
}

Player::Player() {
    name_ = "铁甲战士";
    initHp(80, 80);
}

bool Player::hasRelic(const std::string& id) const {
    return findRelic(id) != nullptr;
}

RelicInstance* Player::findRelic(const std::string& id) {
    for (auto& r : relics) {
        if (r.defId == id) return &r;
    }
    return nullptr;
}

const RelicInstance* Player::findRelic(const std::string& id) const {
    for (const auto& r : relics) {
        if (r.defId == id) return &r;
    }
    return nullptr;
}

bool Monster::lastMoves(int moveId, int consecutiveCount) const {
    if (static_cast<int>(moveHistory.size()) < consecutiveCount) return false;
    for (int i = 0; i < consecutiveCount; ++i) {
        if (moveHistory[moveHistory.size() - 1 - static_cast<std::size_t>(i)] != moveId) {
            return false;
        }
    }
    return true;
}

bool Monster::lastMove(int moveId) const {
    return !moveHistory.empty() && moveHistory.back() == moveId;
}

} // namespace spire
