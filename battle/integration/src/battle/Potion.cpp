#include "core/model/Potion.h"
#include "core/model/CombatActions.h"
#include "core/model/CombatEngine.h"
#include "core/model/ContentDatabase.h"

namespace spire {

namespace {

PlayerId resolveAllyTarget(CombatEngine& engine, PlayerId actorId, PlayerId targetAlly) {
    if (targetAlly.isValid() && engine.findPlayer(targetAlly)) return targetAlly;
    return actorId.isValid() ? actorId : engine.player().uid;
}

class FirePotion final : public IPotionEffect {
public:
    bool executeInCombat(CombatEngine& engine, MonsterInstanceId target, int value, PlayerId actorId, PlayerId) const override {
        if (!engine.findMonster(target)) return false;
        engine.actions().emplaceBottom<DamageAction>(target, value, DamageType::Thorns, true, false, MonsterInstanceId::invalid(), actorId);
        return true;
    }
};

class BlockPotion final : public IPotionEffect {
public:
    bool supportsAllyThrow() const noexcept override { return true; }
    bool executeInCombat(CombatEngine& engine, MonsterInstanceId, int value, PlayerId actorId, PlayerId targetAlly) const override {
        const PlayerId dest = resolveAllyTarget(engine, actorId, targetAlly);
        engine.actions().emplaceBottom<GainBlockAction>(true, MonsterInstanceId::invalid(), value, dest);
        return true;
    }
};

class StrengthPotion final : public IPotionEffect {
public:
    bool supportsAllyThrow() const noexcept override { return true; }
    bool executeInCombat(CombatEngine& engine, MonsterInstanceId, int value, PlayerId actorId, PlayerId targetAlly) const override {
        const PlayerId dest = resolveAllyTarget(engine, actorId, targetAlly);
        engine.actions().emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Strength, value, false, dest);
        return true;
    }
};

class DexterityPotion final : public IPotionEffect {
public:
    bool supportsAllyThrow() const noexcept override { return true; }
    bool executeInCombat(CombatEngine& engine, MonsterInstanceId, int value, PlayerId actorId, PlayerId targetAlly) const override {
        const PlayerId dest = resolveAllyTarget(engine, actorId, targetAlly);
        engine.actions().emplaceBottom<ApplyPowerAction>(true, MonsterInstanceId::invalid(), PowerId::Dexterity, value, false, dest);
        return true;
    }
};

class WeakPotion final : public IPotionEffect {
public:
    bool executeInCombat(CombatEngine& engine, MonsterInstanceId target, int value, PlayerId actorId, PlayerId) const override {
        if (!engine.findMonster(target)) return false;
        engine.actions().emplaceBottom<ApplyPowerAction>(false, target, PowerId::Weak, value, false, actorId);
        return true;
    }
};

class FearPotion final : public IPotionEffect {
public:
    bool executeInCombat(CombatEngine& engine, MonsterInstanceId target, int value, PlayerId actorId, PlayerId) const override {
        if (!engine.findMonster(target)) return false;
        engine.actions().emplaceBottom<ApplyPowerAction>(false, target, PowerId::Vulnerable, value, false, actorId);
        return true;
    }
};

class EnergyPotion final : public IPotionEffect {
public:
    bool supportsAllyThrow() const noexcept override { return true; }
    bool executeInCombat(CombatEngine& engine, MonsterInstanceId, int value, PlayerId actorId, PlayerId targetAlly) const override {
        const PlayerId dest = resolveAllyTarget(engine, actorId, targetAlly);
        engine.actions().emplaceBottom<GainEnergyAction>(value, dest);
        return true;
    }
};

class SwiftPotion final : public IPotionEffect {
public:
    bool supportsAllyThrow() const noexcept override { return true; }
    bool executeInCombat(CombatEngine& engine, MonsterInstanceId, int value, PlayerId actorId, PlayerId targetAlly) const override {
        const PlayerId dest = resolveAllyTarget(engine, actorId, targetAlly);
        engine.actions().emplaceBottom<DrawCardsAction>(value, dest);
        return true;
    }
};

class BloodPotion final : public IPotionEffect {
public:
    bool canUseOutsideCombat() const noexcept override { return true; }
    bool supportsAllyThrow() const noexcept override { return true; }
    bool executeInCombat(CombatEngine& engine, MonsterInstanceId, int value, PlayerId actorId, PlayerId targetAlly) const override {
        const PlayerId dest = resolveAllyTarget(engine, actorId, targetAlly);
        const Player* tp = engine.findPlayer(dest);
        const int maxHp = tp ? tp->maxHp() : engine.player().maxHp();
        const int amount = std::max(1, (maxHp * value) / 100);
        engine.actions().emplaceBottom<HealAction>(true, MonsterInstanceId::invalid(), amount, dest);
        return true;
    }
};

class FairyPotion final : public IPotionEffect {
public:
    // Passive potion triggered automatically on fatal damage.
    bool executeInCombat(CombatEngine&, MonsterInstanceId, int, PlayerId, PlayerId) const override {
        return false;
    }
};

GenericRegistry<std::string, IPotionEffect> buildPotionRegistry() {
    GenericRegistry<std::string, IPotionEffect> reg;
    reg.registerType<FirePotion>("fire_potion");
    reg.registerType<BlockPotion>("block_potion");
    reg.registerType<StrengthPotion>("strength_potion");
    reg.registerType<DexterityPotion>("dexterity_potion");
    reg.registerType<WeakPotion>("weak_potion");
    reg.registerType<FearPotion>("fear_potion");
    reg.registerType<EnergyPotion>("energy_potion");
    reg.registerType<SwiftPotion>("swift_potion");
    reg.registerType<BloodPotion>("blood_potion");
    reg.registerType<FairyPotion>("fairy_potion");
    return reg;
}

} // namespace

const GenericRegistry<std::string, IPotionEffect>& PotionExecutor::registry() {
    static const GenericRegistry<std::string, IPotionEffect> reg = buildPotionRegistry();
    return reg;
}

bool PotionExecutor::canUseOutsideCombat(const std::string& potionId) {
    auto effect = registry().create(potionId);
    return effect && effect->canUseOutsideCombat();
}

bool PotionExecutor::supportsAllyThrow(const std::string& potionId) {
    auto effect = registry().create(potionId);
    return effect && effect->supportsAllyThrow();
}

bool PotionExecutor::useInCombat(CombatEngine& engine,
                                 const std::string& potionId,
                                 MonsterInstanceId target,
                                 PlayerId actorId,
                                 PlayerId targetAlly) {
    const auto* def = ContentDatabase::instance().findPotion(potionId);
    if (!def) return false;
    auto effect = registry().create(def->effect.empty() ? potionId : def->effect);
    if (!effect) return false;
    return effect->executeInCombat(engine, target, def->value, actorId, targetAlly);
}


} // namespace spire
