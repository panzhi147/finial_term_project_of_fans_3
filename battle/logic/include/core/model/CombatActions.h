#pragma once

#include "core/generic/ActionPipeline.h"
#include "core/model/Types.h"
#include <string>

namespace spire {

class CombatEngine;

class DamageAction final : public ActionBase<DamageAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "DamageAction"; }

    DamageAction(MonsterInstanceId target,
                 int amount,
                 DamageType type = DamageType::Normal,
                 bool isPrecomputed = false,
                 bool targetIsPlayer = false,
                 MonsterInstanceId sourceMonster = MonsterInstanceId::invalid(),
                 PlayerId playerId = PlayerId(1),
                 bool fromTankRedirect = false,
                 int fatalMaxHpGain = 0,
                 int fatalGoldGain = 0)
        : target_(target),
          amount_(amount),
          type_(type),
          isPrecomputed_(isPrecomputed),
          targetIsPlayer_(targetIsPlayer),
          sourceMonster_(sourceMonster),
          playerId_(playerId),
          fromTankRedirect_(fromTankRedirect),
          fatalMaxHpGain_(fatalMaxHpGain),
          fatalGoldGain_(fatalGoldGain) {}

    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.14f; }

private:
    MonsterInstanceId target_;
    int amount_;
    DamageType type_;
    bool isPrecomputed_;
    bool targetIsPlayer_;
    MonsterInstanceId sourceMonster_;
    PlayerId playerId_;
    bool fromTankRedirect_;
    int fatalMaxHpGain_;
    int fatalGoldGain_;
};

class DamageAllEnemiesAction final : public ActionBase<DamageAllEnemiesAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "DamageAllEnemiesAction"; }

    DamageAllEnemiesAction(int baseDamage,
                           bool healFromUnblocked = false,
                           bool isPrecomputed = false,
                           DamageType damageType = DamageType::Normal,
                           PlayerId actorId = PlayerId(1),
                           int extraFlatBonus = 0)
        : baseDamage_(baseDamage),
          healFromUnblocked_(healFromUnblocked),
          isPrecomputed_(isPrecomputed),
          damageType_(damageType),
          actorId_(actorId),
          extraFlatBonus_(extraFlatBonus) {}

    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.16f; }

private:
    int baseDamage_;
    bool healFromUnblocked_;
    bool isPrecomputed_;
    DamageType damageType_;
    PlayerId actorId_;
    int extraFlatBonus_;
};

class RandomEnemyDamageAction final : public ActionBase<RandomEnemyDamageAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "RandomEnemyDamageAction"; }

    explicit RandomEnemyDamageAction(int baseDamage, PlayerId actorId = PlayerId(1), int extraFlatBonus = 0)
        : baseDamage_(baseDamage), actorId_(actorId), extraFlatBonus_(extraFlatBonus) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.11f; }

private:
    int baseDamage_;
    PlayerId actorId_;
    int extraFlatBonus_;
};

class GainBlockAction final : public ActionBase<GainBlockAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "GainBlockAction"; }

    GainBlockAction(bool targetIsPlayer,
                    MonsterInstanceId targetMonster,
                    int amount,
                    PlayerId playerId = PlayerId(1),
                    bool fromBeaconShare = false)
        : targetIsPlayer_(targetIsPlayer),
          targetMonster_(targetMonster),
          amount_(amount),
          playerId_(playerId),
          fromBeaconShare_(fromBeaconShare) {}

    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.08f; }

private:
    bool targetIsPlayer_;
    MonsterInstanceId targetMonster_;
    int amount_;
    PlayerId playerId_;
    bool fromBeaconShare_;
};

class ApplyPowerAction final : public ActionBase<ApplyPowerAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "ApplyPowerAction"; }

    ApplyPowerAction(bool targetIsPlayer,
                     MonsterInstanceId targetMonster,
                     PowerId power,
                     int amount,
                     bool markJustApplied = false,
                     PlayerId playerId = PlayerId(1))
        : targetIsPlayer_(targetIsPlayer),
          targetMonster_(targetMonster),
          power_(power),
          amount_(amount),
          markJustApplied_(markJustApplied),
          playerId_(playerId) {}

    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.08f; }

private:
    bool targetIsPlayer_;
    MonsterInstanceId targetMonster_;
    PowerId power_;
    int amount_;
    bool markJustApplied_;
    PlayerId playerId_;
};

class DrawCardsAction final : public ActionBase<DrawCardsAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "DrawCardsAction"; }
    explicit DrawCardsAction(int count, PlayerId actorId = PlayerId(1))
        : count_(count), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.07f; }
private:
    int count_;
    PlayerId actorId_;
};

class HealAction final : public ActionBase<HealAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "HealAction"; }
    HealAction(bool targetIsPlayer, MonsterInstanceId targetMonster, int amount, PlayerId playerId = PlayerId(1))
        : targetIsPlayer_(targetIsPlayer), targetMonster_(targetMonster), amount_(amount), playerId_(playerId) {}
    void execute(CombatEngine& ctx) override;
private:
    bool targetIsPlayer_;
    MonsterInstanceId targetMonster_;
    int amount_;
    PlayerId playerId_;
};

class GainEnergyAction final : public ActionBase<GainEnergyAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "GainEnergyAction"; }
    explicit GainEnergyAction(int amount, PlayerId actorId = PlayerId(1))
        : amount_(amount), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
private:
    int amount_;
    PlayerId actorId_;
};

enum class PileDestination {
    DrawTop = 0,
    DrawRandom,
    Hand,
    Discard
};

class AddTempCardAction final : public ActionBase<AddTempCardAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "AddTempCardAction"; }
    AddTempCardAction(std::string cardId, PileDestination dest, bool upgraded = false, int count = 1, PlayerId actorId = PlayerId(1))
        : cardId_(std::move(cardId)), dest_(dest), upgraded_(upgraded), count_(count), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
private:
    std::string cardId_;
    PileDestination dest_;
    bool upgraded_;
    int count_;
    PlayerId actorId_;
};

class ExhaustRandomHandAction final : public ActionBase<ExhaustRandomHandAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "ExhaustRandomHandAction"; }
    explicit ExhaustRandomHandAction(int count = 1, PlayerId actorId = PlayerId(1))
        : count_(count), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
private:
    int count_;
    PlayerId actorId_;
};

class DiscardRandomHandAction final : public ActionBase<DiscardRandomHandAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "DiscardRandomHandAction"; }
    explicit DiscardRandomHandAction(int count = 1, PlayerId actorId = PlayerId(1))
        : count_(count), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
private:
    int count_;
    PlayerId actorId_;
};

class ApplyPoisonAction final : public ActionBase<ApplyPoisonAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "ApplyPoisonAction"; }
    ApplyPoisonAction(MonsterInstanceId target, int amount, bool randomEnemy = false, PlayerId actorId = PlayerId(1))
        : target_(target), amount_(amount), randomEnemy_(randomEnemy), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.08f; }
private:
    MonsterInstanceId target_;
    int amount_;
    bool randomEnemy_;
    PlayerId actorId_;
};

class PiercingWailAction final : public ActionBase<PiercingWailAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "PiercingWailAction"; }
    explicit PiercingWailAction(int amount, PlayerId actorId = PlayerId(1))
        : amount_(amount), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
private:
    int amount_;
    PlayerId actorId_;
};

class UpgradeHandAction final : public ActionBase<UpgradeHandAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "UpgradeHandAction"; }
    explicit UpgradeHandAction(bool allCards, PlayerId actorId = PlayerId(1))
        : allCards_(allCards), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
private:
    bool allCards_;
    PlayerId actorId_;
};

class RequestCardChoiceAction final : public ActionBase<RequestCardChoiceAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "RequestCardChoiceAction"; }
    RequestCardChoiceAction(CardChoicePurpose purpose, PickRange range, std::string promptTitle, PlayerId actorId = PlayerId(1))
        : purpose_(purpose), range_(range), promptTitle_(std::move(promptTitle)), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.02f; }
private:
    CardChoicePurpose purpose_;
    PickRange range_;
    std::string promptTitle_;
    PlayerId actorId_;
};

class FinishCardPlayAction final : public ActionBase<FinishCardPlayAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "FinishCardPlayAction"; }
    explicit FinishCardPlayAction(PlayerId actorId = PlayerId(1)) : actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.04f; }
private:
    PlayerId actorId_;
};

class BaneSecondHitAction final : public ActionBase<BaneSecondHitAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "BaneSecondHitAction"; }
    BaneSecondHitAction(MonsterInstanceId target, int baseDamage, PlayerId actorId = PlayerId(1), int extraFlatBonus = 0)
        : target_(target), baseDamage_(baseDamage), actorId_(actorId), extraFlatBonus_(extraFlatBonus) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.04f; }
private:
    MonsterInstanceId target_;
    int baseDamage_;
    PlayerId actorId_;
    int extraFlatBonus_;
};

class BodySlamAction final : public ActionBase<BodySlamAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "BodySlamAction"; }
    BodySlamAction(MonsterInstanceId target, bool isZeroCost, PlayerId actorId = PlayerId(1))
        : target_(target), isZeroCost_(isZeroCost), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.04f; }
private:
    MonsterInstanceId target_;
    bool isZeroCost_;
    PlayerId actorId_;
};

class EntrenchAction final : public ActionBase<EntrenchAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "EntrenchAction"; }
    explicit EntrenchAction(PlayerId actorId = PlayerId(1)) : actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.04f; }
private:
    PlayerId actorId_;
};

class EnemyExecuteIntentAction final : public ActionBase<EnemyExecuteIntentAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "EnemyExecuteIntentAction"; }
    explicit EnemyExecuteIntentAction(MonsterInstanceId monsterUid) : monsterUid_(monsterUid) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.25f; }
private:
    MonsterInstanceId monsterUid_;
};

class FinishEnemyTurnAction final : public ActionBase<FinishEnemyTurnAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "FinishEnemyTurnAction"; }
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.1f; }
};

class SummonOstyAction final : public ActionBase<SummonOstyAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "SummonOstyAction"; }
    explicit SummonOstyAction(int amount, PlayerId actorId = PlayerId(1))
        : amount_(amount), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.08f; }
private:
    int amount_;
    PlayerId actorId_;
};

class GainStarsAction final : public ActionBase<GainStarsAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "GainStarsAction"; }
    explicit GainStarsAction(int amount, PlayerId actorId = PlayerId(1))
        : amount_(amount), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.06f; }
private:
    int amount_;
    PlayerId actorId_;
};

class ForgeAction final : public ActionBase<ForgeAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "ForgeAction"; }
    explicit ForgeAction(int amount, PlayerId actorId = PlayerId(1))
        : amount_(amount), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.08f; }
private:
    int amount_;
    PlayerId actorId_;
};

class DoubleForgeAction final : public ActionBase<DoubleForgeAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "DoubleForgeAction"; }
    explicit DoubleForgeAction(PlayerId actorId = PlayerId(1)) : actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.06f; }
private:
    PlayerId actorId_;
};

class SummonForthAction final : public ActionBase<SummonForthAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "SummonForthAction"; }
    explicit SummonForthAction(PlayerId actorId = PlayerId(1)) : actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.06f; }
private:
    PlayerId actorId_;
};

class BuffAllMonstersAction final : public ActionBase<BuffAllMonstersAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "BuffAllMonstersAction"; }
    BuffAllMonstersAction(PowerId power, int amount) : power_(power), amount_(amount) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.08f; }
private:
    PowerId power_;
    int amount_;
};

class DoomCheckAction final : public ActionBase<DoomCheckAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "DoomCheckAction"; }
    explicit DoomCheckAction(MonsterInstanceId monsterUid) : monsterUid_(monsterUid) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.08f; }
private:
    MonsterInstanceId monsterUid_;
};

class UpgradeAllCombatCardsAction final : public ActionBase<UpgradeAllCombatCardsAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "UpgradeAllCombatCardsAction"; }
    explicit UpgradeAllCombatCardsAction(PlayerId actorId = PlayerId(1)) : actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.08f; }
private:
    PlayerId actorId_;
};

class HandOfGreedCheckAction final : public ActionBase<HandOfGreedCheckAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "HandOfGreedCheckAction"; }
    HandOfGreedCheckAction(MonsterInstanceId target, int goldGain, PlayerId actorId = PlayerId(1))
        : target_(target), goldGain_(goldGain), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.04f; }
private:
    MonsterInstanceId target_;
    int goldGain_;
    PlayerId actorId_;
};

class TempStrengthDownAction final : public ActionBase<TempStrengthDownAction, CombatEngine> {
public:
    static const char* StaticTypeName() noexcept { return "TempStrengthDownAction"; }
    TempStrengthDownAction(MonsterInstanceId target, int amount, PlayerId actorId = PlayerId(1))
        : target_(target), amount_(amount), actorId_(actorId) {}
    void execute(CombatEngine& ctx) override;
    float visualDelay() const noexcept override { return 0.06f; }
private:
    MonsterInstanceId target_;
    int amount_;
    PlayerId actorId_;
};

} // namespace spire
