#pragma once
#include "run/logic/core/model/RunState.h"
#include "ui/CocosGUI.h"

#include "cocos2d.h"

namespace spire {
class TopHudBar;

class EventScene : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene();
    bool init() override;
    CREATE_FUNC(EventScene);

private:
    // Implemented in the interaction layer.
    static void finishEvent(RunState& run, TopHudBar* hud, cocos2d::Label* body, cocos2d::Node* choiceContainer, cocos2d::ui::Button* continueBtn, const std::string& summary);
    void chooseEvent(RunState& run, const EventChoiceDef& ch, std::function<void(const std::string&)> showFinished);
};

} // namespace spire
