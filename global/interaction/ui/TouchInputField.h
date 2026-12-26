#pragma once

#include "cocos2d.h"
#include "ui/CocosGUI.h"
#include "ui/UIEditBox/UIEditBox.h"
#include <cstddef>
#include <functional>
#include <string>

namespace spire {

/**
 * @brief Cross-platform text input field.
 *
 * Uses native cocos2d::ui::EditBox on Android/iOS so tapping opens the OS soft keyboard
 * with full IME/paste support, and renders a crisp custom DrawNode + Label input box
 * on Desktop (Win32/Mac/Linux) to avoid fullscreen native HWND glitches.
 */
class TouchInputField : public cocos2d::Node {
public:
    enum class FilterMode {
        AnySingleLine = 0,
        DigitsOnly,
        SeedChars,
        HostPort
    };

    static TouchInputField* create(const cocos2d::Size& size,
                                   const std::string& placeholder,
                                   std::size_t maxLen = 24,
                                   FilterMode filter = FilterMode::AnySingleLine,
                                   float fontSize = 15.0f);

    bool init(const cocos2d::Size& size,
              const std::string& placeholder,
              std::size_t maxLen,
              FilterMode filter,
              float fontSize);

    void setText(const std::string& value);
    const std::string& text() const noexcept { return text_; }
    void setPlaceholder(const std::string& placeholder);
    void setFocused(bool focused);
    bool isFocused() const noexcept { return focused_; }
    void setOnChanged(std::function<void(const std::string&)> cb) { onChanged_ = std::move(cb); }
    void setOnReturn(std::function<void(const std::string&)> cb) { onReturn_ = std::move(cb); }
    void update(float dt) override;

    static std::string readClipboardText();
    static std::string sanitize(const std::string& raw, FilterMode filter, std::size_t maxLen);

private:
    void refreshDesktopVisual();

    cocos2d::Size boxSize_;
    std::string text_;
    std::string placeholder_;
    std::size_t maxLen_ = 24;
    FilterMode filter_ = FilterMode::AnySingleLine;
    float fontSize_ = 15.0f;
    bool focused_ = false;
    float caretTimer_ = 0.0f;
    bool caretVisible_ = true;

    std::function<void(const std::string&)> onChanged_;
    std::function<void(const std::string&)> onReturn_;

    cocos2d::DrawNode* bg_ = nullptr;
    cocos2d::Label* label_ = nullptr;
    cocos2d::ui::EditBox* editBox_ = nullptr;
    std::unique_ptr<cocos2d::ui::EditBoxDelegate> editDelegate_;
};

} // namespace spire
