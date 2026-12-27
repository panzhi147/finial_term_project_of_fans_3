#include "application/scenes/SceneNavigator.h"
#include "global/rendering/ui/UiTheme.h"
USING_NS_CC;
namespace spire {
void SceneNavigator::showCoopDisconnectModal(const std::string& reason) {
    Scene* scene = Director::getInstance()->getRunningScene();
    if (!scene || scene->getChildByName("coop_disconnect_overlay")) return;

    auto* ov = Node::create();
    ov->setName("coop_disconnect_overlay");
    ov->setContentSize(Size(theme::kDesignW, theme::kDesignH));

    auto* bg = LayerColor::create(Color4B(4, 6, 12, 220), theme::kDesignW, theme::kDesignH);
    ov->addChild(bg, 0);

    auto* touch = EventListenerTouchOneByOne::create();
    touch->setSwallowTouches(true);
    touch->onTouchBegan = [](Touch*, Event*) { return true; };
    scene->getEventDispatcher()->addEventListenerWithSceneGraphPriority(touch, bg);

    auto* panel = UiTheme::makePanel(Size(480.0f, 240.0f));
    panel->setPosition(Vec2(640.0f, 360.0f));
    ov->addChild(panel, 1);

    auto* title = UiTheme::makeLabel("联机已断开", 28.0f, theme::kRedText);
    title->setPosition(Vec2(640.0f, 430.0f));
    ov->addChild(title, 2);

    auto* msg = UiTheme::makeLabel(reason, 18.0f, theme::kCreamText, TextHAlignment::CENTER, 420.0f);
    msg->setPosition(Vec2(640.0f, 368.0f));
    ov->addChild(msg, 2);

    auto* okBtn = UiTheme::makeButton("返回主菜单", Size(220.0f, 46.0f), [this]() {
        disconnectMultiplayer(true);
    }, true, 18.5f);
    okBtn->setPosition(Vec2(640.0f, 294.0f));
    ov->addChild(okBtn, 2);

    if (netTransport_ && netTransport_->canReconnect()) {
        okBtn->setPositionX(756);
        auto* retry = UiTheme::makeButton("重新连接", Size(200, 46), [this, ov, msg]() {
            std::string error;
            if (!netTransport_ || !netTransport_->reconnect(&error)) {
                msg->setString(error.empty() ? "无法重连，请返回主菜单" : error);
                return;
            }
            coopDisconnectHandled_ = false;
            clearCoopVisualEvents();
            ov->removeFromParent();
            pushLocalCoopNotice("连接已恢复，正在同步队伍状态");
        }, true, 18.5f);
        retry->setPosition(Vec2(530, 294));
        ov->addChild(retry, 2);
    }
    scene->addChild(ov, 120);
}

}
