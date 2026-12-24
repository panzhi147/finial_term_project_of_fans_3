#pragma once
#include "widgets.hpp"
#include <vector>

namespace spire::render {
enum class Page { Home, Heroes, Settings, Profile, Archive, Achievements };
// 字符串均为 G-L 提供的显示值。id 由 G-I 用于定位按钮或条目。
struct Entry {
    string id, title, detail, icon;
    bool enabled = true;
};
struct GlobalView {
    Page page = Page::Home;
    string title = "杀戮尖塔", player, focus, difficulty;
    bool canContinue = false;
    std::vector<Entry> entries;
    size_t first = 0;
    string dialogTitle, dialogText, confirm = "确认", cancel = "取消";
};
// 返回自动释放的画布，宿主挂到场景。切页时替换画布，弹窗期间只查询 Dialog。
Node* globalPage(const GlobalView& view);
} // namespace spire::render
