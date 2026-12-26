#pragma once

#include "cocos2d.h"
#include "run/logic/core/model/StatusInspector.h"

namespace spire {

/**
 * @brief Floating dark-gothic status & intent tooltip rendered on Hero/Monster hover in combat.
 */
class CombatTooltip : public cocos2d::Node {
public:
    static CombatTooltip* create();
    bool init() override;

    void showForHero(const Player& player, const cocos2d::Vec2& anchorPos);
    void showForMonster(const Monster& monster, const Player& player, const cocos2d::Vec2& anchorPos);
    void hide();
    bool isShowing() const noexcept { return isVisible(); }

private:
    void renderData(const CombatantTooltipData& data, const cocos2d::Vec2& anchorPos, bool placeRightOfAnchor);

    cocos2d::DrawNode* bg_ = nullptr;
    cocos2d::Node* content_ = nullptr;
};

} // namespace spire
