#include "global/rendering/ui/UiTheme.h"
#include <algorithm>
#include <memory>

USING_NS_CC;

namespace spire {

void UiTheme::shake(Node* layer, float intensity) {
    layer->stopAllActions();
    layer->setPosition(Vec2::ZERO);
    layer->runAction(Sequence::create(
        MoveTo::create(0.03f, Vec2(intensity, -intensity * 0.5f)),
        MoveTo::create(0.03f, Vec2(-intensity, intensity * 0.5f)),
        MoveTo::create(0.03f, Vec2(intensity * 0.5f, 0.0f)),
        MoveTo::create(0.03f, Vec2::ZERO),
        nullptr));
}

Label* UiTheme::makeLabel(const std::string& text,
                          float fontSize,
                          const Color3B& color,
                          TextHAlignment align,
                          float maxWidth) {
    TTFConfig cfg(theme::kFontPath, fontSize);
    auto* lbl = Label::createWithTTF(cfg, text, align, static_cast<int>(maxWidth));
    if (!lbl) {
        lbl = Label::createWithSystemFont(text, "Microsoft YaHei", fontSize, Size(maxWidth, 0), align);
    }
    lbl->setColor(color);
    lbl->enableOutline(Color4B(10, 10, 14, 220), 2);
    return lbl;
}

Sprite* UiTheme::makeSpriteOrFallback(const std::string& path,
                                      const Size& fallbackSize,
                                      const Color4B& fallbackColor) {
    auto* sp = Sprite::create(path);
    if (sp) return sp;

    auto* fallback = Sprite::create();
    fallback->setTextureRect(Rect(0, 0, fallbackSize.width, fallbackSize.height));
    fallback->setColor(Color3B(fallbackColor.r, fallbackColor.g, fallbackColor.b));
    fallback->setOpacity(fallbackColor.a);
    return fallback;
}

ui::Scale9Sprite* UiTheme::makePanel(const Size& size) {
    auto* panel = ui::Scale9Sprite::create("images/ui/panel_dark.png", Rect(0, 0, 160, 160), Rect(24, 24, 112, 112));
    if (!panel) {
        panel = ui::Scale9Sprite::create();
        panel->setColor(Color3B(24, 26, 34));
    }
    panel->setContentSize(size);
    return panel;
}

ui::Button* UiTheme::makeButton(const std::string& text,
                                const Size& size,
                                const std::function<void()>& onClick,
                                bool primary,
                                float fontSize) {
    const std::string tex = primary ? "images/ui/btn_primary.png" : "images/ui/btn_end_turn.png";
    const std::string texPressed = primary ? "images/ui/btn_primary_pressed.png" : "images/ui/btn_end_turn_pressed.png";
    auto* btn = ui::Button::create(tex, texPressed);
    btn->setScale9Enabled(true);
    btn->setCapInsets(Rect(22, 16, primary ? 196 : 146, 28));
    btn->setContentSize(size);
    btn->setZoomScale(-0.04f);

    auto* lbl = makeLabel(text, fontSize, theme::kCreamText);
    lbl->setDimensions(std::max(16.0f, size.width - 24.0f), std::max(12.0f, size.height - 8.0f));
    lbl->setHorizontalAlignment(TextHAlignment::CENTER);
    lbl->setVerticalAlignment(TextVAlignment::CENTER);
    lbl->setOverflow(Label::Overflow::SHRINK);
    lbl->setPosition(Vec2(size.width * 0.5f, size.height * 0.5f + 1.0f));
    lbl->setName("btn_label");
    btn->addChild(lbl, 2);

    btn->addClickEventListener([onClick](Ref*) {
        if (onClick) onClick();
    });

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) || (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
    auto hovered = std::make_shared<bool>(false);
    auto* mouse = EventListenerMouse::create();
    mouse->onMouseMove = [btn, size, hovered](EventMouse* e) {
        bool allVisible = true;
        for (Node* p = btn; p != nullptr; p = p->getParent()) {
            if (!p->isVisible()) {
                allVisible = false;
                break;
            }
        }
        const bool active = allVisible && btn->isEnabled();
        bool inside = false;
        if (active) {
            const Vec2 local = btn->convertToNodeSpace(e->getLocationInView());
            inside = Rect(0.0f, 0.0f, size.width, size.height).containsPoint(local);
        }
        if (inside != *hovered) {
            *hovered = inside;
            btn->stopActionByTag(8801);
            auto* act = ScaleTo::create(0.08f, inside ? 1.045f : 1.0f);
            act->setTag(8801);
            btn->runAction(act);
            btn->setColor(inside ? Color3B(255, 244, 210) : Color3B::WHITE);
        }
    };
    btn->getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse, btn);
#endif

    return btn;
}

void UiTheme::enableMouseWheelScroll(ui::ScrollView* scroll, float stepPixels, bool fullWindow) {
    if (!scroll) return;
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) || (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
    struct WheelState {
        float targetY = 0.0f;
        bool active = false;
    };
    auto state = std::make_shared<WheelState>();
    auto* listener = EventListenerMouse::create();
    listener->onMouseScroll = [scroll, stepPixels, fullWindow, state](EventMouse* e) {
        if (!scroll->isRunning()) return;
        for (Node* p = scroll; p != nullptr; p = p->getParent()) {
            if (!p->isVisible()) return;
        }
        if (!fullWindow) {
            const Size sz = scroll->getContentSize();
            const Vec2 local = scroll->convertToNodeSpace(e->getLocationInView());
            if (!Rect(0.0f, 0.0f, sz.width, sz.height).containsPoint(local)) return;
        }

        const float minY = scroll->getContentSize().height - scroll->getInnerContainerSize().height;
        if (minY < -0.5f) {
            const float curY = scroll->getInnerContainerPosition().y;
            if (!state->active || !scroll->isAutoScrolling()) {
                state->targetY = curY;
            }
            const float delta = e->getScrollY();
            if (std::abs(delta) > 0.001f) {
                state->targetY = std::clamp(state->targetY + delta * stepPixels, minY, 0.0f);
                state->active = true;
                const float percent = std::clamp(((state->targetY - minY) / (-minY)) * 100.0f, 0.0f, 100.0f);
                scroll->scrollToPercentVertical(percent, 0.13f, true);
            }
        }
        e->stopPropagation();
    };
    scroll->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, scroll);
#else
    (void)stepPixels;
    (void)fullWindow;
#endif
}

void UiTheme::blockMouseWheelPropagation(Node* blocker) {
    if (!blocker) return;
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) || (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
    auto* listener = EventListenerMouse::create();
    listener->onMouseScroll = [blocker](EventMouse* e) {
        if (!blocker->isRunning()) return;
        for (Node* p = blocker; p != nullptr; p = p->getParent()) {
            if (!p->isVisible()) return;
        }
        e->stopPropagation();
    };
    blocker->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, blocker);
#endif
}

} // namespace spire
