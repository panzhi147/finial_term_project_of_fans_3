#pragma once

#include "core/model/Power.h"
#include "core/model/Types.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace spire {

class Combatant {
public:
    virtual ~Combatant() = default;

    const std::string& name() const noexcept { return name_; }
    int hp() const noexcept { return hp_; }
    int maxHp() const noexcept { return maxHp_; }
    int block() const noexcept { return block_; }
    bool isAlive() const noexcept { return hp_ > 0; }

    PowerCollection& powers() noexcept { return powers_; }
    const PowerCollection& powers() const noexcept { return powers_; }

    void setName(std::string n) { name_ = std::move(n); }
    void initHp(int current, int maxVal);
    void increaseMaxHp(int delta);
    void decreaseMaxHp(int delta);

    int heal(int amount);
    int gainBlock(int amount);
    void clearBlock() noexcept { block_ = 0; }
    // Subtracts block and HP, returning actual HP lost.
    int takeUnblockedHpLoss(int amount);
    void setBlock(int b) noexcept { block_ = b < 0 ? 0 : b; }

protected:
    std::string name_;
    int hp_ = 80;
    int maxHp_ = 80;
    int block_ = 0;
    PowerCollection powers_;
};

struct RelicInstance {
    std::string defId;
    int counter = -1;
    bool usedThisCombat = false;
};

struct PotionInstance {
    std::string defId;
};

class Player : public Combatant {
public:
    Player();

    PlayerId uid = PlayerId(1);
    bool downedInCombat = false;
    CharacterClass characterClass = CharacterClass::Ironclad;
    int energy = 3;
    int maxEnergy = 3;
    int gold = 99;
    int maxPotionSlots = 3;
    int combatHpLossCount = 0;
    int attacksPlayedThisCombat = 0;
    int stars = 0;
    int starsGainedThisTurn = 0;
    int forgeBonus = 0;
    int ostyHp = 0;
    int ostyMaxHp = 0;
    int hpLostThisTurn = 0;
    int attacksPlayedThisTurn = 0;

    std::vector<RelicInstance> relics;
    std::vector<PotionInstance> potions; // Empty slots omitted or represented cleanly

    bool hasRelic(const std::string& id) const;
    RelicInstance* findRelic(const std::string& id);
    const RelicInstance* findRelic(const std::string& id) const;
};

struct MonsterIntent {
    IntentType type = IntentType::Unknown;
    int moveId = 0;
    std::string moveName;
    int baseDamage = 0;
    int hitCount = 1;
    int blockGain = 0;
    PowerId debuffPower = PowerId::Weak;
    int debuffAmount = 0;
    PowerId buffPower = PowerId::Strength;
    int buffAmount = 0;
    std::string statusCardId;
    int statusCount = 0;
    int healAllies = 0;
    bool buffAllMonsters = false;
    bool blockAllMonsters = false;
};

class Monster : public Combatant {
public:
    MonsterInstanceId uid;
    std::string defId;
    std::string spriteKey;
    float spriteScale = 1.0f;
    int tintR = 255;
    int tintG = 255;
    int tintB = 255;
    MonsterTier tier = MonsterTier::Normal;

    MonsterIntent intent;
    std::vector<int> moveHistory;
    int turnCount = 0;
    int aiPhase = 0;
    bool asleep = false;
    bool splitTriggered = false;
    int modeShiftBase = 30;
    int modeShiftRemaining = 0;
    bool defensiveMode = false;
    int slotIndex = 0; // Useful for Sentry staggered patterns
    std::unordered_map<std::uint32_t, int> attacksReceivedByPlayerThisTurn;
    PlayerId flankingSource;

    bool lastMoves(int moveId, int consecutiveCount) const;
    bool lastMove(int moveId) const;
};

} // namespace spire
