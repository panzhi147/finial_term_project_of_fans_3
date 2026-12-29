#include "shared/EventLog.h"
#include "global/rendering/ui/PauseMenuOverlay.h"
#include "core/model/DeveloperApi.h"
#include "core/model/Types.h"
#include "application/scenes/SceneNavigator.h"
#include "global/rendering/ui/UiTheme.h"

USING_NS_CC;

namespace spire {

PauseMenuOverlay* PauseMenuOverlay::create(bool inRunMode, std::function<void()> onClosed) {
    auto* ov = new (std::nothrow) PauseMenuOverlay();
    if (ov && ov->init(inRunMode, std::move(onClosed))) {
        ov->autorelease();
        return ov;
    }
    delete ov;
    return nullptr;
}

bool PauseMenuOverlay::init(bool inRunMode, std::function<void()> onClosed) {
    if (!Node::init()) return false;
    inRunMode_ = inRunMode;
    onClosed_ = std::move(onClosed);
    setName("pause_overlay");
    setContentSize(Size(theme::kDesignW, theme::kDesignH));

    // Dim full-screen modal backdrop that swallows all clicks/touches
    auto* blocker = LayerColor::create(Color4B(4, 6, 12, 208), theme::kDesignW, theme::kDesignH);
    addChild(blocker, 0);

    auto touchListener = EventListenerTouchOneByOne::create();
    touchListener->setSwallowTouches(true);
    touchListener->onTouchBegan = [](Touch*, Event*) { return true; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(touchListener, blocker);
    UiTheme::blockMouseWheelPropagation(blocker);

    const float panelH = inRunMode_ ? 610.0f : 490.0f;
    auto* panel = UiTheme::makePanel(Size(620.0f, panelH));
    panel->setPosition(Vec2(theme::kDesignW * 0.5f, theme::kDesignH * 0.5f));
    addChild(panel, 1);

    const float topY = theme::kDesignH * 0.5f + panelH * 0.5f;
    auto* title = UiTheme::makeLabel(inRunMode_ ? "游 戏 暂 停" : "游 戏 设 置", 34.0f, theme::kGoldText);
    title->setPosition(Vec2(theme::kDesignW * 0.5f, topY - 46.0f));
    addChild(title, 2);

    float rowY = topY - 104.0f;
    if (inRunMode_) {
        const auto& run = SceneNavigator::instance().run();
        const auto& lp = run.localPlayer();
        const std::string sub = (run.isMultiplayer() ? "[联机] " : "") +
                                std::string(characterNameCn(lp.characterClass)) +
                                "  ·  " + actNameCn(run.currentAct()) +
                                " 第 " + std::to_string(run.currentFloor()) +
                                " 层  ·  生命 " + std::to_string(lp.hp()) + "/" + std::to_string(lp.maxHp()) +
                                "  ·  种子 " + std::to_string(run.rng().masterSeed());
        auto* subLbl = UiTheme::makeLabel(sub, 15.5f, theme::kCreamText);
        subLbl->setDimensions(564.0f, 28.0f);
        subLbl->setHorizontalAlignment(TextHAlignment::CENTER);
        subLbl->setVerticalAlignment(TextVAlignment::CENTER);
        subLbl->setOverflow(Label::Overflow::SHRINK);
        subLbl->setPosition(Vec2(theme::kDesignW * 0.5f, topY - 82.0f));
        addChild(subLbl, 2);
        rowY = topY - 134.0f;
    }

    auto makeToggleRow = [&](const std::string& labelText, Label*& outValLbl, std::function<void()> onToggle) {
        auto* rowBg = DrawNode::create();
        rowBg->drawSolidRect(Vec2(390.0f, rowY - 22.0f), Vec2(890.0f, rowY + 22.0f), Color4F(0.08f, 0.09f, 0.14f, 0.78f));
        rowBg->drawRect(Vec2(390.0f, rowY - 22.0f), Vec2(890.0f, rowY + 22.0f), Color4F(0.45f, 0.38f, 0.25f, 0.48f));
        addChild(rowBg, 2);

        auto* lbl = UiTheme::makeLabel(labelText, 19.0f, theme::kCreamText);
        lbl->setAnchorPoint(Vec2(0.0f, 0.5f));
        lbl->setPosition(Vec2(414.0f, rowY));
        addChild(lbl, 3);

        auto* btn = UiTheme::makeButton("开启", Size(162.0f, 38.0f), [this, onToggle]() {
            onToggle();
            refreshToggles();
        }, false, 16.5f);
        btn->setPosition(Vec2(792.0f, rowY));
        addChild(btn, 3);
        outValLbl = dynamic_cast<Label*>(btn->getChildByName("btn_label"));
        rowY -= 56.0f;
    };

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) || (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
    makeToggleRow("显示模式", displayValLabel_, []() { switchWindowMode(); });
#endif

    makeToggleRow("快速模式 (战斗2倍速)", fastModeValLabel_, []() { toggleFastMode(); });

    makeToggleRow("受击屏幕震动", shakeValLabel_, []() { toggleShake(); });

    makeToggleRow("战斗状态提示窗", tooltipValLabel_, []() { toggleTooltips(); });

    rowY -= 12.0f;
    if (inRunMode_) {
        auto* resumeBtn = UiTheme::makeButton("继续游戏", Size(360.0f, 48.0f), [this]() {
            closeSelf();
        }, true, 21.0f);
        resumeBtn->setPosition(Vec2(theme::kDesignW * 0.5f, rowY));
        addChild(resumeBtn, 3);
        rowY -= 58.0f;

        const bool isCoop = SceneNavigator::instance().run().isMultiplayer();
        auto* saveQuitBtn = UiTheme::makeButton(isCoop ? "断开联机并返回主菜单" : "保存并暂离 (返回主菜单)", Size(360.0f, 46.0f), [this]() { logClose(); saveAndExit(); }, false, 18.5f);
        saveQuitBtn->setPosition(Vec2(theme::kDesignW * 0.5f, rowY));
        addChild(saveQuitBtn, 3);
        rowY -= 56.0f;

        if (!isCoop || SceneNavigator::instance().run().sessionMode() == SessionMode::CoopHost) {
            auto* abandonBtn = UiTheme::makeButton(isCoop ? "放弃全队冒险" : "放弃本次冒险", Size(360.0f, 42.0f), [this]() { confirmAbandon(); }, false, 17.5f);
            abandonBtn->setPosition(Vec2(theme::kDesignW * 0.5f, rowY));
            addChild(abandonBtn, 3);
            abandonLabel_ = dynamic_cast<Label*>(abandonBtn->getChildByName("btn_label"));
            rowY -= 54.0f;
        }
    } else {
        auto* closeBtn = UiTheme::makeButton("保存并关闭", Size(260.0f, 48.0f), [this]() {
            closeSelf();
        }, true, 20.0f);
        closeBtn->setPosition(Vec2(theme::kDesignW * 0.5f, rowY - 8.0f));
        addChild(closeBtn, 3);
        rowY -= 60.0f;
    }

#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    auto* reloadBtn = UiTheme::makeButton("开发者：热重载配置与 Mod", Size(360.0f, 38.0f), [this]() {
#else
    auto* reloadBtn = UiTheme::makeButton("开发者：热重载配置与 Mod (F5)", Size(360.0f, 38.0f), [this]() {
#endif
        std::string summary;
        const bool ok = SceneNavigator::instance().reloadContent(summary);
        journal::write((ok ? "【设置】" : "【操作失败】") + summary);
        if (auto* old = getChildByName("dev_reload_msg")) old->removeFromParent();
        auto* msg = UiTheme::makeLabel(summary, 15.0f, ok ? theme::kGreenText : theme::kRedText);
        msg->setDimensions(560.0f, 24.0f);
        msg->setHorizontalAlignment(TextHAlignment::CENTER);
        msg->setOverflow(Label::Overflow::SHRINK);
        msg->setName("dev_reload_msg");
        msg->setPosition(Vec2(theme::kDesignW * 0.5f, theme::kDesignH * 0.5f - (inRunMode_ ? 286.0f : 226.0f)));
        addChild(msg, 5);
    }, false, 15.5f);
    reloadBtn->setPosition(Vec2(theme::kDesignW * 0.5f, rowY - 2.0f));
    addChild(reloadBtn, 3);

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) || (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
    auto* resizeListener = EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED, [this](EventCustom*) {
        refreshToggles();
    });
    _eventDispatcher->addEventListenerWithSceneGraphPriority(resizeListener, this);
#endif

    refreshToggles();
    return true;
}

void PauseMenuOverlay::refreshToggles() {
    const auto& nav = SceneNavigator::instance();
    const auto& st = nav.settings();
    if (displayValLabel_) {
        displayValLabel_->setString(nav.isFullscreen() ? "全屏模式" : "窗口 1280×720");
        displayValLabel_->setColor(theme::kCreamText);
    }
    if (fastModeValLabel_) {
        fastModeValLabel_->setString(st.fastMode ? "开启 (2x)" : "关闭");
        fastModeValLabel_->setColor(st.fastMode ? theme::kGreenText : theme::kMutedText);
    }
    if (shakeValLabel_) {
        shakeValLabel_->setString(st.screenShake ? "开启" : "关闭");
        shakeValLabel_->setColor(st.screenShake ? theme::kGreenText : theme::kMutedText);
    }
    if (tooltipValLabel_) {
        tooltipValLabel_->setString(st.showHoverTooltip ? "开启" : "关闭");
        tooltipValLabel_->setColor(st.showHoverTooltip ? theme::kGreenText : theme::kMutedText);
    }
}

void PauseMenuOverlay::closeSelf() {
    logClose();
    auto cb = std::move(onClosed_);
    removeFromParent();
    if (cb) cb();
}

} // namespace spire
