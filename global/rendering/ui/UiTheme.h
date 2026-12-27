#pragma once

#include "cocos2d.h"
#include "ui/CocosGUI.h"
#include <functional>
#include <string>

namespace spire {

namespace theme {
inline constexpr const char* kFontPath = "fonts/simhei.ttf";
inline constexpr float kDesignW = 1280.0f;
inline constexpr float kDesignH = 720.0f;

inline const cocos2d::Color3B kCreamText{245, 238, 222};
inline const cocos2d::Color3B kGoldText{246, 206, 98};
inline const cocos2d::Color3B kRedText{240, 88, 78};
inline const cocos2d::Color3B kGreenText{110, 232, 138};
inline const cocos2d::Color3B kBlueText{108, 198, 250};
inline const cocos2d::Color3B kMutedText{172, 168, 164};
} // namespace theme

class UiTheme {
public:
    static cocos2d::Label* makeLabel(const std::string& text,
                                     float fontSize = 20.0f,
                                     const cocos2d::Color3B& color = theme::kCreamText,
                                     cocos2d::TextHAlignment align = cocos2d::TextHAlignment::CENTER,
                                     float maxWidth = 0.0f);

    static cocos2d::Sprite* makeSpriteOrFallback(const std::string& path,
                                                 const cocos2d::Size& fallbackSize,
                                                 const cocos2d::Color4B& fallbackColor);

    static cocos2d::ui::Scale9Sprite* makePanel(const cocos2d::Size& size);

    static cocos2d::ui::Button* makeButton(const std::string& text,
                                           const cocos2d::Size& size,
                                           const std::function<void()>& onClick,
                                           bool primary = true,
                                           float fontSize = 20.0f);

    static void enableMouseWheelScroll(cocos2d::ui::ScrollView* scroll,
                                       float stepPixels = 120.0f,
                                       bool fullWindow = true);

    static void shake(cocos2d::Node* layer, float intensity);
    static void blockMouseWheelPropagation(cocos2d::Node* blocker);
};

} // namespace spire
