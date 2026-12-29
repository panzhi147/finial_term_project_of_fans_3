#include "global/interaction/ui/TouchInputField.h"
#include "global/rendering/ui/UiTheme.h"
#include <cctype>
#include <memory>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

USING_NS_CC;

namespace spire {

namespace {

constexpr bool isMobilePlatform() {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    return true;
#else
    return false;
#endif
}

class MobileEditBoxDelegate : public ui::EditBoxDelegate {
public:
    explicit MobileEditBoxDelegate(std::function<void(const std::string&)> onTextChanged,
                                   std::function<void(const std::string&)> onReturn,
                                   std::function<void(bool)> onFocusChanged)
        : onTextChanged_(std::move(onTextChanged)),
          onReturn_(std::move(onReturn)),
          onFocusChanged_(std::move(onFocusChanged)) {}

    void editBoxEditingDidBegin(ui::EditBox*) override {
        if (onFocusChanged_) onFocusChanged_(true);
    }

    void editBoxTextChanged(ui::EditBox*, const std::string& text) override {
        if (onTextChanged_) onTextChanged_(text);
    }

    void editBoxReturn(ui::EditBox* editBox) override {
        const std::string val = editBox && editBox->getText() ? editBox->getText() : "";
        if (onFocusChanged_) onFocusChanged_(false);
        if (onReturn_) onReturn_(val);
    }

    void editBoxEditingDidEndWithAction(ui::EditBox* editBox, EditBoxEndAction) override {
        const std::string val = editBox && editBox->getText() ? editBox->getText() : "";
        if (onFocusChanged_) onFocusChanged_(false);
        if (onEditingEnded_) onEditingEnded_(val);
    }

private:
    std::function<void(const std::string&)> onTextChanged_;
    std::function<void(const std::string&)> onReturn_;
    std::function<void(bool)> onFocusChanged_;
    std::function<void(const std::string&)> onEditingEnded_;
public:
    void setOnEditingEnded(std::function<void(const std::string&)> cb) { onEditingEnded_ = std::move(cb); }
};

} // namespace

std::string TouchInputField::readClipboardText() {
#ifdef _WIN32
    std::string out;
    if (!OpenClipboard(nullptr)) return out;
    HANDLE hData = GetClipboardData(CF_TEXT);
    if (hData) {
        const char* txt = static_cast<const char*>(GlobalLock(hData));
        if (txt) {
            out = txt;
            GlobalUnlock(hData);
        }
    }
    CloseClipboard();
    return out;
#else
    return "";
#endif
}

std::string TouchInputField::sanitize(const std::string& raw, FilterMode filter, std::size_t maxLen) {
    std::string out;
    out.reserve(raw.size());
    for (unsigned char ch : raw) {
        if (out.size() >= maxLen) break;
        bool ok = false;
        switch (filter) {
            case FilterMode::DigitsOnly:
                ok = (ch >= '0' && ch <= '9');
                break;
            case FilterMode::SeedChars:
                ok = std::isalnum(ch) || ch == '-' || ch == '_';
                break;
            case FilterMode::HostPort:
                ok = std::isalnum(ch) || ch == '.' || ch == ':' || ch == '-' || ch == '_';
                break;
            case FilterMode::AnySingleLine:
            default:
                ok = (ch >= 32 && ch != 127);
                break;
        }
        if (ok) {
            if (filter == FilterMode::SeedChars) {
                out.push_back(static_cast<char>(std::toupper(ch)));
            } else {
                out.push_back(static_cast<char>(ch));
            }
        }
    }
    return out;
}

TouchInputField* TouchInputField::create(const Size& size,
                                         const std::string& placeholder,
                                         std::size_t maxLen,
                                         FilterMode filter,
                                         float fontSize) {
    auto* node = new (std::nothrow) TouchInputField();
    if (node && node->init(size, placeholder, maxLen, filter, fontSize)) {
        node->autorelease();
        return node;
    }
    delete node;
    return nullptr;
}

bool TouchInputField::init(const Size& size,
                           const std::string& placeholder,
                           std::size_t maxLen,
                           FilterMode filter,
                           float fontSize) {
    if (!Node::init()) return false;
    boxSize_ = size;
    placeholder_ = placeholder;
    maxLen_ = maxLen;
    filter_ = filter;
    fontSize_ = fontSize;
    setContentSize(size);
    setAnchorPoint(Vec2(0.0f, 0.0f));

    bg_ = DrawNode::create();
    addChild(bg_, 0);

    if (isMobilePlatform()) {
        auto* bg9 = ui::Scale9Sprite::create("images/ui/panel_dark.png", Rect(0, 0, 160, 160), Rect(24, 24, 112, 112));
        if (!bg9) {
            bg9 = ui::Scale9Sprite::create();
        }
        bg9->setOpacity(180);

        editBox_ = ui::EditBox::create(size, bg9);
        editBox_->setAnchorPoint(Vec2(0.0f, 0.0f));
        editBox_->setPosition(Vec2::ZERO);
        editBox_->setFontName("");
        editBox_->setFontSize(static_cast<int>(fontSize_));
        editBox_->setFontColor(theme::kCreamText);
        editBox_->setPlaceholderFontName("");
        editBox_->setPlaceholderFontSize(static_cast<int>(fontSize_));
        editBox_->setPlaceholderFontColor(theme::kMutedText);
        editBox_->setPlaceHolder(placeholder_.c_str());
        editBox_->setMaxLength(static_cast<int>(maxLen_));
        editBox_->setReturnType(ui::EditBox::KeyboardReturnType::DONE);
        editBox_->setInputMode(filter_ == FilterMode::DigitsOnly
                                   ? ui::EditBox::InputMode::NUMERIC
                                   : ui::EditBox::InputMode::SINGLE_LINE);
        if (filter_ != FilterMode::AnySingleLine) {
            editBox_->setInputFlag(ui::EditBox::InputFlag::SENSITIVE);
        }

        auto syncing = std::make_shared<bool>(false);
        auto* delegate = new MobileEditBoxDelegate(
            [this, syncing](const std::string& raw) {
                if (*syncing) return;
                const std::string clean = sanitize(raw, filter_, maxLen_);
                if (filter_ != FilterMode::AnySingleLine && clean != raw && editBox_) {
                    *syncing = true;
                    editBox_->setText(clean.c_str());
                    *syncing = false;
                }
                if (clean != text_) {
                    text_ = clean;
                    if (onChanged_) onChanged_(text_);
                }
            },
            [this, syncing](const std::string& raw) {
                const std::string clean = sanitize(raw, filter_, maxLen_);
                text_ = clean;
                if (editBox_) {
                    *syncing = true;
                    editBox_->setText(clean.c_str());
                    *syncing = false;
                }
                if (onChanged_) onChanged_(text_);
                if (onReturn_) onReturn_(text_);
            },
            [this](bool f) {
                focused_ = f;
                refreshDesktopVisual();
            });
        delegate->setOnEditingEnded([this, syncing](const std::string& raw) {
            const std::string clean = sanitize(raw, filter_, maxLen_);
            if (editBox_ && clean != raw) {
                *syncing = true;
                editBox_->setText(clean.c_str());
                *syncing = false;
            }
            if (clean != text_) {
                text_ = clean;
                if (onChanged_) onChanged_(text_);
            }
        });
        editDelegate_.reset(delegate);
        editBox_->setDelegate(editDelegate_.get());
        addChild(editBox_, 2);
        refreshDesktopVisual();
        return true;
    }

    // Desktop crisp DrawNode + Label input box
    label_ = UiTheme::makeLabel("", fontSize_, theme::kCreamText);
    label_->setAnchorPoint(Vec2(0.0f, 0.5f));
    label_->setDimensions(std::max(16.0f, boxSize_.width - 16.0f), std::max(14.0f, boxSize_.height - 6.0f));
    label_->setVerticalAlignment(TextVAlignment::CENTER);
    label_->setOverflow(Label::Overflow::SHRINK);
    label_->setPosition(Vec2(8.0f, boxSize_.height * 0.5f));
    addChild(label_, 2);

    auto* touch = EventListenerTouchOneByOne::create();
    touch->onTouchBegan = [this](Touch* t, Event*) {
        if (!isRunning()) return false;
        for (Node* p = this; p != nullptr; p = p->getParent()) {
            if (!p->isVisible()) return false;
        }
        const Vec2 local = convertToNodeSpace(t->getLocation());
        const bool hit = Rect(0.0f, 0.0f, boxSize_.width, boxSize_.height).containsPoint(local);
        setFocused(hit);
        return false;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(touch, this);

    auto ctrlHeld = std::make_shared<bool>(false);
    auto* kb = EventListenerKeyboard::create();
    kb->onKeyPressed = [this, ctrlHeld](EventKeyboard::KeyCode code, Event* e) {
        if (code == EventKeyboard::KeyCode::KEY_CTRL || code == EventKeyboard::KeyCode::KEY_RIGHT_CTRL) {
            *ctrlHeld = true;
            return;
        }
        if (!focused_) return;
        if (code == EventKeyboard::KeyCode::KEY_ESCAPE ||
            code == EventKeyboard::KeyCode::KEY_RETURN ||
            code == EventKeyboard::KeyCode::KEY_KP_ENTER) {
            setFocused(false);
            if (code != EventKeyboard::KeyCode::KEY_ESCAPE && onReturn_) {
                onReturn_(text_);
            }
            e->stopPropagation();
            return;
        }
        if (*ctrlHeld && code == EventKeyboard::KeyCode::KEY_V) {
            const std::string clip = readClipboardText();
            const std::string merged = sanitize(text_ + clip, filter_, maxLen_);
            if (merged != text_) {
                text_ = merged;
                refreshDesktopVisual();
                if (onChanged_) onChanged_(text_);
            }
            e->stopPropagation();
            return;
        }
        if (code == EventKeyboard::KeyCode::KEY_BACKSPACE || code == EventKeyboard::KeyCode::KEY_DELETE) {
            if (!text_.empty()) {
                text_.pop_back();
                refreshDesktopVisual();
                if (onChanged_) onChanged_(text_);
            }
            e->stopPropagation();
            return;
        }

        char typed = '\0';
        const int ci = static_cast<int>(code);
        if (ci >= static_cast<int>(EventKeyboard::KeyCode::KEY_0) &&
            ci <= static_cast<int>(EventKeyboard::KeyCode::KEY_9)) {
            typed = static_cast<char>('0' + (ci - static_cast<int>(EventKeyboard::KeyCode::KEY_0)));
        } else if (ci >= static_cast<int>(EventKeyboard::KeyCode::KEY_A) &&
                   ci <= static_cast<int>(EventKeyboard::KeyCode::KEY_Z)) {
            const char base = (filter_ == FilterMode::SeedChars) ? 'A' : 'a';
            typed = static_cast<char>(base + (ci - static_cast<int>(EventKeyboard::KeyCode::KEY_A)));
        } else if (ci >= static_cast<int>(EventKeyboard::KeyCode::KEY_CAPITAL_A) &&
                   ci <= static_cast<int>(EventKeyboard::KeyCode::KEY_CAPITAL_Z)) {
            typed = static_cast<char>('A' + (ci - static_cast<int>(EventKeyboard::KeyCode::KEY_CAPITAL_A)));
        } else if (code == EventKeyboard::KeyCode::KEY_PERIOD) {
            typed = '.';
        } else if (code == EventKeyboard::KeyCode::KEY_SEMICOLON || code == EventKeyboard::KeyCode::KEY_COLON) {
            typed = ':';
        } else if (code == EventKeyboard::KeyCode::KEY_MINUS) {
            typed = '-';
        } else if (code == EventKeyboard::KeyCode::KEY_UNDERSCORE) {
            typed = '_';
        }
        if (typed != '\0') {
            std::string candidate = text_;
            candidate.push_back(typed);
            const std::string clean = sanitize(candidate, filter_, maxLen_);
            if (clean != text_) {
                text_ = clean;
                caretTimer_ = 0.0f;
                caretVisible_ = true;
                refreshDesktopVisual();
                if (onChanged_) onChanged_(text_);
                e->stopPropagation();
            }
        }
    };
    kb->onKeyReleased = [ctrlHeld](EventKeyboard::KeyCode code, Event*) {
        if (code == EventKeyboard::KeyCode::KEY_CTRL || code == EventKeyboard::KeyCode::KEY_RIGHT_CTRL) {
            *ctrlHeld = false;
        }
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(kb, this);

    refreshDesktopVisual();
    scheduleUpdate();
    return true;
}

void TouchInputField::setText(const std::string& value) {
    text_ = sanitize(value, filter_, maxLen_);
    if (editBox_) {
        editBox_->setText(text_.c_str());
    }
    refreshDesktopVisual();
}

void TouchInputField::setPlaceholder(const std::string& placeholder) {
    placeholder_ = placeholder;
    if (editBox_) {
        editBox_->setPlaceHolder(placeholder_.c_str());
    }
    refreshDesktopVisual();
}

void TouchInputField::setFocused(bool focused) {
    if (focused_ == focused) return;
    focused_ = focused;
    caretTimer_ = 0.0f;
    caretVisible_ = true;
    refreshDesktopVisual();
}

void TouchInputField::update(float dt) {
    if (!focused_ || editBox_) return;
    caretTimer_ += dt;
    const bool nextVis = (static_cast<int>(caretTimer_ * 2.0f) % 2 == 0);
    if (nextVis != caretVisible_) {
        caretVisible_ = nextVis;
        refreshDesktopVisual();
    }
}

void TouchInputField::refreshDesktopVisual() {
    if (bg_) {
        bg_->clear();
        bg_->drawSolidRect(Vec2::ZERO, Vec2(boxSize_.width, boxSize_.height), Color4F(0.06f, 0.08f, 0.13f, 0.95f));
        bg_->drawRect(Vec2::ZERO, Vec2(boxSize_.width, boxSize_.height),
                      focused_ ? Color4F(0.95f, 0.78f, 0.30f, 0.98f)
                               : Color4F(0.45f, 0.40f, 0.30f, 0.85f));
    }
    if (!label_) return;
    if (text_.empty() && !focused_) {
        label_->setString(placeholder_);
        label_->setColor(theme::kMutedText);
    } else {
        label_->setString(text_ + ((focused_ && caretVisible_) ? "|" : ""));
        label_->setColor(theme::kCreamText);
    }
}

} // namespace spire
