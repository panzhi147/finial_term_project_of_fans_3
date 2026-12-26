#pragma once

#include "cocos2d.h"
#include "core/model/Combatant.h"
#include <string>

namespace spire {

class CombatantNode : public cocos2d::Node {
public:
    enum class AnimArchetype {
        Hero = 0,
        Slime,
        Floating,
        Beast,
        Caster,
        Titan
    };

    static CombatantNode* createHero(const Player& player);
    static CombatantNode* createMonster(const Monster& monster);

    void syncHero(const Player& player);
    void syncMonster(const Monster& monster, const Player& player);
    void update(float dt) override;

    void playAttackLunge(bool toRight);
    void playAttackAction(bool toRight, bool heavy = false, int hitCount = 1);
    void playCastAction(bool isPower = false, bool isDebuff = false);
    void playSlashVfx();
    void playHitEffect(int hpLost, int blocked, bool blockBroken = false, const std::string& vfxKey = "");
    void playBlockGainEffect(int amount);
    void playBlockBreakEffect(bool shattered);
    void playPowerPulse(bool isDebuff, const std::string& labelText);
    void playDeathEffect();
    void spawnFloatingText(const std::string& text, const cocos2d::Color3B& color, float fontSize = 24.0f, float yOffset = 0.0f);
    void setTargetedHighlight(bool targeted);

    bool isMonster() const noexcept { return isMonster_; }
    MonsterInstanceId monsterUid() const noexcept { return monsterUid_; }
    bool hitTestWorld(const cocos2d::Vec2& worldPos) const;

private:
    bool initCommon(const std::string& spriteKey, float scale, const std::string& name, bool isMonster, MonsterInstanceId uid,
                    cocos2d::Color3B baseTint = cocos2d::Color3B::WHITE);
    void refreshHpAndPowers(int hp, int maxHp, int block, const PowerCollection& powers);
    void redrawHpBars(int block);
    void startIdleAnim();
    void spawnAfterimage(const cocos2d::Color3B& tint, const cocos2d::Vec2& offset);
    void spawnImpactSparks(const cocos2d::Color4F& col, int count, float speedRadius);

    bool isMonster_ = false;
    bool dying_ = false;
    bool downed_ = false;
    bool hasSpriteSheet_ = false;
    std::string spriteKey_;
    float baseScale_ = 1.0f;
    float idleTime_ = 0.0f;
    AnimArchetype archetype_ = AnimArchetype::Hero;
    MonsterInstanceId monsterUid_;
    cocos2d::Color3B baseTint_ = cocos2d::Color3B::WHITE;
    cocos2d::Size bodySize_{200.0f, 230.0f};
    float hpRatio_ = 1.0f;
    float ghostRatio_ = 1.0f;
    bool hpInitialized_ = false;
    int lastBlock_ = 0;
    bool lastHasBlock_ = false;

    cocos2d::DrawNode* shadowNode_ = nullptr;
    cocos2d::Node* animRoot_ = nullptr;
    cocos2d::Sprite* sprite_ = nullptr;
    cocos2d::Sprite* targetRing_ = nullptr;
    cocos2d::Label* nameLabel_ = nullptr;
    cocos2d::Label* ostyBadgeLabel_ = nullptr;
    cocos2d::Sprite* hpBgSprite_ = nullptr;
    cocos2d::ProgressTimer* hpGhostBar_ = nullptr;
    cocos2d::ProgressTimer* hpFillBar_ = nullptr;
    cocos2d::Sprite* hpFrameSprite_ = nullptr;
    cocos2d::Label* hpLabel_ = nullptr;
    cocos2d::Sprite* blockBadge_ = nullptr;
    cocos2d::Label* blockLabel_ = nullptr;
    cocos2d::Node* powerRow_ = nullptr;

    cocos2d::Node* intentBox_ = nullptr;
    cocos2d::Sprite* intentIcon_ = nullptr;
    cocos2d::Label* intentLabel_ = nullptr;
};

} // namespace spire
