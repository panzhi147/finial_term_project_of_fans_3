#include "global_pages.hpp"
#include <algorithm>

namespace spire::render {
namespace {
void home(Node* p, const GlobalView& v) {
    auto* shade = cocos2d::LayerGradient::create({5, 10, 22, 245}, {5, 10, 22, 0}, {1, 0});
    shade->setContentSize({715, 720});
    p->addChild(shade);
    caption(p, v.title, box(295, 558, 470, 105), 82, gold);
    art(p, "ui/title_divider", box(295, 494, 424, 30));
    const auto mainFocus = v.focus.empty() ? (v.canContinue ? "Continue" : "NewRun") : v.focus;
    int row = 0;
    for (const Entry& item : std::vector<Entry>{{"NewRun", "开始冒险"},
                                                {"Continue", "继续旅程", "", "", v.canContinue},
                                                {"Archive", "图鉴"},
                                                {"Achievements", "成就"},
                                                {"Settings", "设置"},
                                                {"Quit", "退出游戏"}}) {
        button(p, item.id, box(295, 428 - row++ * 61, 280, 50), item.title, item.id == mainFocus,
               item.enabled);
    }
    button(p, "Profile", box(1125, 664, 230, 52), v.player.empty() ? "玩家档案" : v.player,
           v.focus == "Profile");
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
    const Rect sky = box(640, 360, 1350, 750);
    art(p, "bg/bg_title", sky, true);
    art(p, "bg/tower", sky, true);
    if (v.page == Page::Home)
        home(p, v);
    else {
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
