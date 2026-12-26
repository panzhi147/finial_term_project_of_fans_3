#pragma once
#include "run/logic/core/model/RunState.h"
#include "ui/CocosGUI.h"

#include "cocos2d.h"

namespace spire {
class TopHudBar;

class TreasureScene : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene();
    bool init() override;
    CREATE_FUNC(TreasureScene);

private:
    bool opened_ = false;

private:
    // Implemented in the interaction layer.
    static void takeGold(RunState& run);
    void openReward(RunState& run, TopHudBar* hud);
    void openChest(RunState& run, TopHudBar* hud, cocos2d::ui::Button* chestBtn, cocos2d::Label* hint, std::function<void()> openRewardModal);
};

} // namespace spire
