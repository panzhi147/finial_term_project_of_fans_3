#pragma once

#include "cocos2d.h"
#include "core/model/Card.h"
#include <functional>

namespace spire {

class CardNode : public cocos2d::Node {
public:
    static constexpr float kCardWidth = 240.0f;
    static constexpr float kCardHeight = 330.0f;

    static CardNode* create(const CardInstance& card,
                            int previewDamage = -1,
                            int previewBlock = -1,
                            bool playable = false,
                            bool showUnplayableCost = false);

    bool init(const CardInstance& card, int previewDamage, int previewBlock, bool playable, bool showUnplayableCost = false);

    void refresh(const CardInstance& card,
                 int previewDamage,
                 int previewBlock,
                 bool playable,
                 bool showUnplayableCost = false,
                 int overrideCost = -1);
    void setHighlighted(bool highlighted);
    void setHoveredState(bool hovered);
    void setPlayableGlow(bool playable);
    void playSelectPulse();
    void playRejectAnimation();
    void playUpgradeEffect(float delay = 0.0f);

    CardInstanceId cardUid() const noexcept { return cardUid_; }
    const std::string& defId() const noexcept { return defId_; }
    bool isPlayable() const noexcept { return playable_; }
    TargetType targetType() const noexcept { return targetType_; }

    void setOnClicked(std::function<void(CardNode*)> cb) { onClicked_ = std::move(cb); }
    bool hitTestWorld(const cocos2d::Vec2& worldPos) const;

private:
    CardInstanceId cardUid_;
    std::string defId_;
    TargetType targetType_ = TargetType::SingleEnemy;
    bool playable_ = false;
    bool unplayableTint_ = false;
    std::function<void(CardNode*)> onClicked_;

    cocos2d::Node* visualRoot_ = nullptr;
    cocos2d::Sprite* glowSprite_ = nullptr;
    cocos2d::Sprite* frameSprite_ = nullptr;
    cocos2d::Sprite* rimSprite_ = nullptr;
    cocos2d::Sprite* artSprite_ = nullptr;
    cocos2d::Sprite* bannerSprite_ = nullptr;
    cocos2d::Sprite* costOrbSprite_ = nullptr;
    cocos2d::Label* costLabel_ = nullptr;
    cocos2d::Sprite* starCostBadge_ = nullptr;
    cocos2d::Label* starCostLabel_ = nullptr;
    cocos2d::Label* titleLabel_ = nullptr;
    cocos2d::Label* typeLabel_ = nullptr;
    cocos2d::Label* descLabel_ = nullptr;
};

} // namespace spire
