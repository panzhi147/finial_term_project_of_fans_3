#pragma once
#include "cocos2d.h"
#include <string>

namespace spire::render {
using cocos2d::Color3B;
using cocos2d::Node;
using cocos2d::Rect;
using cocos2d::Vec2;
using std::string;

inline const Color3B gold{248, 201, 112}, ivory{255, 246, 219}, muted{172, 197, 210},
    aqua{128, 244, 215}, coral{255, 132, 108}, ink{15, 21, 34};
inline const Rect screen{0, 0, 1280, 720};
Rect box(float x, float y, float width, float height);
Vec2 center(const Rect& r);
Node* group(Node* parent, const string& name = {}, int z = 0);
// 同一设计坐标用于绘制和命中。父节点为场景或未做额外变换的全屏 Layer。
void fit(Node* canvas);
void fill(Node* parent, Rect r, Color3B color, int alpha = 255);
void frame(Node* parent, Rect r, Color3B color, float thickness = 2);
cocos2d::Sprite* art(Node* parent, const string& key, Rect r, bool stretch = false);
cocos2d::Label* caption(Node* parent, const string& value, Rect r, float size, Color3B color = ivory,
                        bool left = false);
void plate(Node* parent, Rect r);
Node* button(Node* parent, const string& name, Rect r, const string& title, bool focus = false,
             bool enabled = true);
Node* dialog(Node* parent, const string& title, const string& body, const string& yes, const string& no);
} // namespace spire::render
