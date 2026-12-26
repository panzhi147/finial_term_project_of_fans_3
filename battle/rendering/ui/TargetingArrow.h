#pragma once

#include "cocos2d.h"
#include <vector>

namespace spire {

/**
 * @brief Quadratic Bezier targeting arrow with segmented dots and rotating arrowhead.
 */
class TargetingArrow : public cocos2d::Node {
public:
    static TargetingArrow* create();
    bool init() override;

    void show(const cocos2d::Vec2& startPos, const cocos2d::Vec2& endPos, bool lockedOnTarget);
    void hide();

private:
    static constexpr int kSegmentCount = 16;
    std::vector<cocos2d::Sprite*> segments_;
    cocos2d::Sprite* head_ = nullptr;
};

} // namespace spire
