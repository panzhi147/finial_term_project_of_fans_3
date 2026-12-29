#pragma once
#include "run/logic/core/model/RunState.h"

#include "cocos2d.h"

namespace spire {

class GameOverScene : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene(bool victory);
    bool initWithResult(bool victory);

private:
    bool victory_ = false;

private:
    // Implemented in the interaction layer.
    static void playAgain(const RunState& run);
    static void returnToMenu();
};

} // namespace spire
