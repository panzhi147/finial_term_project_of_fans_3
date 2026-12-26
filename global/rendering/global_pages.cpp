#include "global/rendering/ui/UiTheme.h"
#include "global/rendering/global_pages.hpp"
#include <algorithm>

namespace spire::render {
namespace {
void home(Node* p, const GlobalView& v) {
    using namespace cocos2d;
    auto* bg = UiTheme::makeSpriteOrFallback("images/bg/bg_title.png", Size(1280, 720), Color4B(14, 16, 28, 255));
    bg->setPosition(Vec2(640.0f, 360.0f));
    p->addChild(bg, 0);

    // Grand gothic title header (y = 562..684)
    auto* titleShadow = UiTheme::makeLabel(v.title, 56.0f, Color3B(18, 12, 10));
    titleShadow->setPosition(Vec2(643.0f, 647.0f));
    p->addChild(titleShadow, 2);

    auto* title = UiTheme::makeLabel(v.title, 56.0f, theme::kGoldText);
    title->setPosition(Vec2(640.0f, 650.0f));
    p->addChild(title, 3);

    auto* divider = UiTheme::makeSpriteOrFallback("images/ui/title_divider.png", Size(560, 36), Color4B(240, 200, 90, 200));
    divider->setScale(0.95f);
    divider->setPosition(Vec2(640.0f, 604.0f));
    p->addChild(divider, 3);

    auto* subTitle = UiTheme::makeLabel("SLAY THE SPIRE  ·  第一幕：塔底", 18.0f, theme::kCreamText);
    subTitle->setPosition(Vec2(640.0f, 574.0f));
    p->addChild(subTitle, 3);

    // Classic Left Menu Column: x = 50..374, y = 62..526
    auto* menuPanel = UiTheme::makePanel(Size(324.0f, 464.0f));
    menuPanel->setPosition(Vec2(212.0f, 294.0f));
    menuPanel->setOpacity(228);
    p->addChild(menuPanel, 2);

    const bool live = static_cast<bool>(v.onHomeAction);
    const float btnX = 212.f;
    const auto focus = v.focus.empty() ? (v.canContinue ? "Continue" : "NewRun") : v.focus;
    auto item = [&](const string& id, const string& label, float y, bool enabled = true) {
        if (!live) {
            button(p, id, box(btnX, y, 256, 42), label, focus == id, enabled);
            return;
        }
        auto* node = UiTheme::makeButton(label, Size(256, 42), [action = v.onHomeAction, id] {
            action(id);
        }, focus == id, 18.5f);
        node->setName(id);
        node->setEnabled(enabled);
        node->setPosition(Vec2(btnX, y));
        p->addChild(node, 4);
    };
    if (v.canContinue) {
        item("Continue", "继续上次冒险", 474);
        const std::string summary = v.saveSummary;
        auto* sumLbl = UiTheme::makeLabel(summary.empty() ? "存在未完成的冒险存档" : summary, 12.5f, theme::kGoldText,
                                          TextHAlignment::CENTER, 276.0f);
        sumLbl->setDimensions(276.0f, 28.0f);
        sumLbl->setVerticalAlignment(TextVAlignment::CENTER);
        sumLbl->setOverflow(Label::Overflow::SHRINK);
        sumLbl->setPosition(Vec2(btnX, 438.0f));
        p->addChild(sumLbl, 4);

    }
    item("NewRun", "开始新冒险", v.canContinue ? 392 : 452);
    if (live) item("Multiplayer", "多人联机 (2-4人)", v.canContinue ? 340 : 390);
    else item("Achievements", "成就", v.canContinue ? 340 : 390);
    item("Archive", "卡牌图鉴", v.canContinue ? 288 : 330);
    item("Settings", "游戏设置", v.canContinue ? 236 : 272);
    item("Quit", "退出游戏", v.canContinue ? 184 : 214);
    if (!live) {
        if (!v.canContinue) item("Continue", "继续旅程", 156, false);
        button(p, "Profile", box(1125, 664, 230, 52), v.player.empty() ? "玩家档案" : v.player,
               v.focus == "Profile");
        return;
    }
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    auto* keyTip = UiTheme::makeLabel("点选/上滑出牌  ·  点击角色查看状态", 13.0f, theme::kMutedText);
#else
    auto* keyTip = UiTheme::makeLabel("F11 切换全屏  ·  Esc 打开暂停/设置", 13.0f, theme::kMutedText);
#endif
    keyTip->setDimensions(290.0f, 24.0f);
    keyTip->setHorizontalAlignment(TextHAlignment::CENTER);
    keyTip->setVerticalAlignment(TextVAlignment::CENTER);
    keyTip->setOverflow(Label::Overflow::SHRINK);
    keyTip->setPosition(Vec2(btnX, 102.0f));
    p->addChild(keyTip, 4);
}
void heroes(Node* p, const GlobalView& v) {
    const float step = std::min(410.f, 1100.f / std::max<size_t>(1, v.entries.size()));
    int i = 0;
    for (const auto& e : v.entries) {
        float x = 640 + step * (i++ - (static_cast<float>(v.entries.size()) - 1) / 2);
        Rect r = box(x, 389, step - 22, 400);
        auto* tile = group(p, e.id);
        tile->setPosition(r.origin);
        tile->setContentSize(r.size);
        float mid = r.size.width / 2;
        plate(tile, {0, 0, r.size.width, 400});
        if (e.id == v.focus)
            frame(tile, {0, 0, r.size.width, 400}, gold, 3);
        art(tile, e.icon, box(mid, 257, r.size.width - 32, 234));
        caption(tile, e.title, box(mid, 106, r.size.width - 24, 40), 30, e.enabled ? gold : muted);
        caption(tile, e.detail, box(mid, 55, r.size.width - 40, 58), 18);
    }
    button(p, "Difficulty", box(490, 104, 250, 54), v.difficulty);
    button(p, "Start", box(790, 104, 250, 54), "确认出发", true);
}
void records(Node* p, const GlobalView& v) {
    plate(p, box(640, 365, 944, 478));
    size_t first = std::min(v.first, v.entries.size());
    auto end = std::min(first + 5, v.entries.size());
    for (size_t i = first; i < end; ++i) {
        const auto& e = v.entries[i];
        auto y = 538.f - (i - first) * 86;
        auto* n = group(p, e.id);
        n->setPosition(201, y - 37);
        n->setContentSize({878, 74});
        fill(n, {0, 0, 878, 74}, e.id == v.focus ? Color3B{80, 55, 47} : Color3B{31, 43, 60});
        art(n, e.icon, box(48, 37, 64, 64));
        caption(n, e.title, {102, 10, 305, 54}, 23, e.enabled ? gold : muted, true);
        caption(n, e.detail, box(632, 37, v.page == Page::Settings ? 270 : 450, 58), 20,
                e.enabled ? ivory : muted);
        if (v.page == Page::Settings && e.enabled) {
            button(n, e.id + ".less", box(457, 37, 46, 42), "−");
            button(n, e.id + ".more", box(810, 37, 46, 42), "+");
        }
    }
    if (first == end)
        caption(p, "暂无记录", box(640, 370, 600, 65), 26, muted);
    if (first > 0)
        button(p, "Previous", box(453, 73, 148, 46), "上一页");
    if (end < v.entries.size())
        button(p, "Next", box(827, 73, 148, 46), "下一页");
    caption(p, std::to_string(end) + " / " + std::to_string(v.entries.size()), box(640, 73, 160, 40), 19,
            muted);
}
} // namespace
Node* globalPage(const GlobalView& v) {
    auto* p = Node::create();
    fit(p);
    if (v.page == Page::Home) {
        home(p, v);
    } else {
        const Rect sky = box(640, 360, 1350, 750);
        art(p, "bg/bg_title", sky, true);
        art(p, "bg/tower", sky, true);
        fill(p, screen, ink, 156);
        button(p, "Back", box(104, 660, 140, 46), "返回");
        const char* headings[] = {"", "选择角色", "游戏设置", "玩家档案", "图鉴", "成就"};
        caption(p, headings[static_cast<int>(v.page)], box(640, 665, 620, 64), 42, gold);
        art(p, "ui/title_divider", box(640, 624, 460, 28));
        if (v.page == Page::Heroes)
            heroes(p, v);
        else
            records(p, v);
    }
    if (!v.dialogTitle.empty())
        dialog(p, v.dialogTitle, v.dialogText, v.confirm, v.cancel);
    return p;
}
} // namespace spire::render
