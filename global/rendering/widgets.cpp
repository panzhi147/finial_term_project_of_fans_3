#include "global/rendering/widgets.hpp"
#include <algorithm>

namespace spire::render {
using namespace cocos2d;
Rect box(float x, float y, float w, float h) { return {x - w / 2, y - h / 2, w, h}; }
Vec2 center(const Rect& r) { return {r.getMidX(), r.getMidY()}; }
Node* group(Node* p, const string& name, int z) {
    auto* node = Node::create();
    node->setName(name);
    p->addChild(node, z);
    return node;
}
void fit(Node* root) {
    auto* d = Director::getInstance();
    auto size = d->getVisibleSize();
    float s = std::min(size.width / 1280, size.height / 720);
    root->setContentSize(screen.size);
    root->setScale(s);
    root->setPosition(d->getVisibleOrigin() +
                      Vec2((size.width - 1280 * s) / 2, (size.height - 720 * s) / 2));
}
void fill(Node* p, Rect r, Color3B color, int alpha) {
    auto* b = LayerColor::create(Color4B(color.r, color.g, color.b, static_cast<GLubyte>(alpha)),
                                 r.size.width, r.size.height);
    b->setPosition(r.origin);
    p->addChild(b);
}
void frame(Node* p, Rect r, Color3B color, float t) {
    auto* b = DrawNode::create();
    p->addChild(b);
    const Vec2 a = r.origin, bottom{r.getMaxX(), r.getMinY()}, c{r.getMaxX(), r.getMaxY()},
               top{r.getMinX(), r.getMaxY()};
    for (auto edge : {std::make_pair(a, bottom), std::make_pair(bottom, c), std::make_pair(c, top),
                      std::make_pair(top, a)})
        b->drawSegment(edge.first, edge.second, t / 2, Color4F(Color4B(color)));
}
Sprite* art(Node* p, const string& key, Rect r, bool stretch) {
    if (key.empty())
        return nullptr;
    const auto path = "Resources/images/" + key + (key.size()>=4 && key.substr(key.size()-4)==".jpg" ? "" : ".png");
    if (!FileUtils::getInstance()->isFileExist(path))
        return nullptr;
    auto* s = Sprite::create(path);
    if (!s)
        return nullptr;
    auto sz = s->getContentSize();
    float x = r.size.width / sz.width, y = r.size.height / sz.height;
    if (stretch) {
        s->setScaleX(x);
        s->setScaleY(y);
    } else
        s->setScale(std::min(x, y));
    s->setPosition(center(r));
    p->addChild(s);
    return s;
}
Label* caption(Node* p, const string& value, Rect r, float size, Color3B color, bool left) {
    if (value.empty())
        return nullptr;
    Label* l = nullptr;
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    TTFConfig cfg("fonts/simhei.ttf", size);
    l = Label::createWithTTF(cfg, value);
    if (!l)
        l = Label::createWithSystemFont(value, "sans-serif", size);
#elif CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
    l = Label::createWithSystemFont(value, "Microsoft YaHei", size);
#else
    l = Label::createWithSystemFont(value, "sans-serif", size);
#endif
    if (!l)
        return nullptr;
    l->setTextColor(Color4B(color));
    auto sz = l->getContentSize();
    if (sz.width > 0 && sz.height > 0)
        l->setScale(std::min({1.f, r.size.width / sz.width, r.size.height / sz.height}));
    l->setAnchorPoint({left ? 0.f : 0.5f, 0.5f});
    l->setPosition(left ? r.getMinX() : r.getMidX(), r.getMidY());
    p->addChild(l);
    return l;
}
void plate(Node* p, Rect r) {
    fill(p, r, ink, 242);
    frame(p, r, {145, 116, 75});
    Rect inner{r.origin.x + 5, r.origin.y + 5, r.size.width - 10, r.size.height - 10};
    frame(p, inner, {65, 64, 63}, 1);
}
Node* button(Node* p, const string& name, Rect r, const string& title, bool focus, bool enabled) {
    auto* n = group(p, name);
    n->setPosition(r.origin);
    n->setContentSize(r.size);
    Rect area{0, 0, r.size.width, r.size.height};
    if (focus && enabled)
        art(n, "ui/btn_primary", area, true);
    else {
        fill(n, area, {27, 38, 53}, 229);
        frame(n, area, enabled ? Color3B{146, 124, 84} : Color3B{69, 78, 88}, 2);
    }
    caption(n, title, box(area.getMidX(), area.getMidY(), area.size.width - 18, area.size.height - 6),
            22, enabled ? ivory : muted);
    return n;
}
Node* dialog(Node* p, const string& title, const string& body, const string& yes, const string& no) {
    auto* n = group(p, "Dialog", 100);
    fill(n, screen, ink, 178);
    plate(n, box(640, 360, 600, 315));
    caption(n, title, box(640, 455, 530, 50), 32, gold);
    caption(n, body, box(640, 365, 520, 100), 22);
    button(n, "Cancel", box(515, 265, 200, 50), no);
    button(n, "Confirm", box(765, 265, 200, 50), yes, true);
    return n;
}
} // namespace spire::render
