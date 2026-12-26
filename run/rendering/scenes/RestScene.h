#pragma once
#include "run/logic/core/model/RunState.h"

#include "cocos2d.h"
#include "ui/CocosGUI.h"
#include <string>

namespace spire {

class TopHudBar;

class RestScene : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene();
    bool init() override;
    CREATE_FUNC(RestScene);

private:
    void markDoneUi(const std::string& msg);

    bool actionTaken_ = false;
    TopHudBar* hud_ = nullptr;
    cocos2d::Label* statusLbl_ = nullptr;
    cocos2d::ui::Button* restBtn_ = nullptr;
    cocos2d::ui::Button* smithBtn_ = nullptr;
    cocos2d::ui::Button* proceedBtn_ = nullptr;

private:
    // Implemented in the interaction layer.
    void rest(int healAmt, bool isCoop);
    void smith(bool isCoop);
    void healAlly(std::shared_ptr<PlayerId> targetAllyId);
    static void recordRest();
};

} // namespace spire
