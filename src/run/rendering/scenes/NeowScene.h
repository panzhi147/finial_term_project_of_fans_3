#pragma once
#include "run/logic/core/model/RunState.h"

#include "cocos2d.h"

namespace spire {
class TopHudBar;

class NeowScene : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene();
    bool init() override;
    CREATE_FUNC(NeowScene);

private:
    // Implemented in the interaction layer.
    void chooseBlessing(RunState& run, TopHudBar* hud, const EventChoiceDef& ch, std::function<void()> refreshCoop);
};

} // namespace spire
