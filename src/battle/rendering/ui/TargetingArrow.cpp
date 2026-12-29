#include "battle/rendering/ui/TargetingArrow.h"
#include "global/rendering/ui/UiTheme.h"
#include <cmath>

USING_NS_CC;

namespace spire {

TargetingArrow* TargetingArrow::create() {
    auto* node = new (std::nothrow) TargetingArrow();
    if (node && node->init()) {
        node->autorelease();
        return node;
    }
    delete node;
    return nullptr;
}

bool TargetingArrow::init() {
    if (!Node::init()) return false;
    setVisible(false);

    for (int i = 0; i < kSegmentCount; ++i) {
        auto* dot = UiTheme::makeSpriteOrFallback("images/ui/arrow_segment.png", Size(18, 18), Color4B::WHITE);
        const float t = static_cast<float>(i + 1) / static_cast<float>(kSegmentCount + 1);
        dot->setScale(0.55f + 0.45f * t);
        addChild(dot, 1);
        segments_.push_back(dot);
    }

    head_ = UiTheme::makeSpriteOrFallback("images/ui/arrow_head.png", Size(48, 48), Color4B::WHITE);
    addChild(head_, 2);
    return true;
}

void TargetingArrow::show(const Vec2& startPos, const Vec2& endPos, bool lockedOnTarget) {
    setVisible(true);
    const Color3B tint = lockedOnTarget ? Color3B(255, 76, 76) : Color3B(245, 224, 156);

    // Quadratic Bezier control point arched upward like classic Slay the Spire
    const Vec2 control((startPos.x + endPos.x) * 0.5f,
                       std::max(startPos.y, endPos.y) + 140.0f);

    auto evalBezier = [&](float t) -> Vec2 {
        const float u = 1.0f - t;
        return startPos * (u * u) + control * (2.0f * u * t) + endPos * (t * t);
    };

    for (int i = 0; i < kSegmentCount; ++i) {
        const float t = static_cast<float>(i + 1) / static_cast<float>(kSegmentCount + 1);
        segments_[static_cast<std::size_t>(i)]->setPosition(evalBezier(t));
        segments_[static_cast<std::size_t>(i)]->setColor(tint);
    }

    const Vec2 preEnd = evalBezier(0.92f);
    const Vec2 dir = endPos - preEnd;
    const float angleDeg = CC_RADIANS_TO_DEGREES(std::atan2(dir.x, dir.y));
    head_->setPosition(endPos);
    head_->setRotation(angleDeg);
    head_->setColor(tint);
}

void TargetingArrow::hide() {
    setVisible(false);
}

} // namespace spire
