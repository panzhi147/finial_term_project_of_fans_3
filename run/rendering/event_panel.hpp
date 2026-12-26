#pragma once
#include "global/rendering/widgets.hpp"
namespace spire {
struct EventDef;
namespace render {
// 只读展示，宿主决定何时打开面板和如何处理选项 ID。
struct EventPanel {
    Node* root;
    cocos2d::Label* body;
    Node* choices;
};
EventPanel buildEventPanel(Node* parent, const EventDef& event, bool interactive);
Node *eventPanel(Node *parent, const EventDef &event);
} // namespace render
} // namespace spire
