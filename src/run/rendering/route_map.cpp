#include "shared/EventLog.h"
#include "run/rendering/route_map.hpp"
#include "2d/CCClippingRectangleNode.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace spire::render {
namespace {
Rect toolBox(int i) {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    return box(30 + 50 * i, 44, 48, 48);
#else
    return box(26 + 42 * i, 42, 40, 42);
#endif
}
const Rect viewport{135, 0, 820, 659};
const char *icons[] = {"monster", "elite", "unknown", "shop", "rest", "chest", "chest_boss", "start"};
const char *labels[] = {"敌人", "精英", "未知", "商人", "休息", "宝箱", "首领", "起点"};
const Color3B dark{40, 33, 36}, faint{84, 73, 101};
using Draw = cocos2d::DrawNode;
void path(Draw *brush, Vec2 a, Vec2 b, bool used, float start, float end) {
    auto d = b - a;
    float length = d.length();
    if (length <= start + end)
        return;
    Vec2 along = d / length, normal{-along.y, along.x};
    auto at = [&](float t) {
        float f = t / length;
        return a + along * t + normal * (std::sin(3.14159f * f) * std::sin(7 * f + a.x) * 4.5f);
    };
    auto c = used ? cocos2d::Color4F{.11f, .08f, .17f, 1} : cocos2d::Color4F{.28f, .23f, .35f, .82f};
    for (float i = start; i < length - end; i += 15.5f)
        brush->drawSegment(at(i), at(i + 5), 1.65f, c);
}
void circle(Node *p, float diameter) {
    float sz = diameter * 1.62f;
    if (auto *s = art(p, "map/circle", box(-1, 1, sz, sz))) {
        s->setColor(dark);
        s->setRotation(180);
    }
}
} // namespace
void RouteMap::present(const RouteView &v) {
    endMark();
    removeAllChildren();
    points.clear();
    choices.clear();
    rooms.clear();
    tips.clear();
    hovered.clear();
    offset = Vec2::ZERO;
    fit(this);
    if (!v.readOnly && !v.overScene)
        art(this, "bg/bg_combat", screen, true);
    fill(this, screen, {3, 5, 12}, 216);
    std::map<int, std::vector<const RouteNode *>> rows;
    std::map<string, float> radius;
    size_t widest = 0;
    int lanes = 0;
    for (const auto &n : v.nodes) {
        if (n.id.empty() || !points.emplace(n.id, Vec2::ZERO).second)
            continue;
        auto &row = rows[n.floor];
        row.push_back(&n);
        widest = std::max(widest, row.size());
        if (n.lane && *n.lane >= 0 && *n.lane < 10000)
            lanes = std::max(lanes, *n.lane + 1);
    }
    float width = std::max(viewport.size.width, 112.f * std::max(widest, size_t(lanes)));
    float y = 0, prev = 0;
    string current, available;
    for (auto &pair : rows) {
        auto &row = pair.second;
        float margin = 39;
        for (auto *n : row) {
            float r = n->kind == RoomIcon::Boss ? 120 : n->kind == RoomIcon::Start ? 78 : 20;
            radius[n->id] = std::min(r, width / row.size() * .42f);
            margin = std::max(margin, radius[n->id]);
        }
        y += prev ? prev + margin + 44 : margin + 30;
        prev = margin;
        std::set<int> occupied;
        std::map<string, int> columns;
        for (auto *n : row)
            if (n->lane && *n->lane >= 0 && *n->lane < lanes && occupied.insert(*n->lane).second)
                columns[n->id] = *n->lane;
        int next = 0;
        float step = std::min(286.f, width / std::max(row.size(), size_t(lanes)));
        for (auto *n : row) {
            if (!columns.count(n->id)) {
                while (occupied.count(next))
                    ++next;
                columns[n->id] = next++;
            }
            if (n->state == RouteState::Current)
                current = n->id;
            if (n->state == RouteState::Available && available.empty())
                available = n->id;
        }
        for (auto *n : row) {
            int col = columns.at(n->id);
            float x = width / 2 + step * (col + .5f - std::max({int(row.size()), lanes, next}) * .5f);
            float seed = col * 2.13f + pair.first * 3.78f;
            points.at(n->id) = {x + (row.size() > 1 ? 8 * std::sin(seed) : 0),
                                y + (row.size() > 1 ? 10 * std::cos(seed) : 0)};
        }
    }
    float height = std::max(viewport.size.height, y + prev + 36);
    limit = {width - viewport.size.width, height - viewport.size.height};
    float shift = (height - y - prev - 36) * .5f;
    for (auto &p : points)
        p.second.y += shift;
    auto *paperClip = cocos2d::ClippingRectangleNode::create(Rect(0, 0, 1280, 659));
    addChild(paperClip);
    parchment = group(paperClip, "Parchment");
    int count = std::max(2, int(std::ceil(height / 790)));
    float h = (height + 116) / count;
    for (int i = 0; i < count; i++) {
        auto key = i == 0 ? "map/bottom" : i == count - 1 ? "map/top" : "map/middle";
        if (auto *s = art(parchment, key, box(558, (i + .5f) * h - 61, 1148, h + 1), true))
            s->setColor({241, 249, 255});
    }
    auto *clip = cocos2d::ClippingRectangleNode::create(viewport);
    addChild(clip);
    sheet = group(clip, "Routes");
    auto *brush = Draw::create();
    sheet->addChild(brush);
    for (bool used : {false, true})
        for (auto &e : v.edges)
            if (e.traversed == used && points.count(e.from) && points.count(e.to))
                path(brush, points.at(e.from), points.at(e.to), used, radius.at(e.from),
                     radius.at(e.to));
    for (auto &pair : rows)
        for (auto *room : pair.second) {
            const auto &n = *room;
            auto pos = points.at(n.id);
            bool active = n.state == RouteState::Current;
            bool locked = n.state == RouteState::Locked;
            float r = radius.at(n.id);
            auto *node = group(sheet, "Room_" + n.id);
            node->setPosition(pos);
            int kind = static_cast<int>(n.kind);
            bool large = n.kind == RoomIcon::Boss || n.kind == RoomIcon::Start;
            float size = large ? 2 * r : 69;
            auto rect = box(0, 0, size, size);
            if (n.kind == RoomIcon::Rest && n.state == RouteState::Available) {
                using namespace cocos2d;
                node->runAction(RepeatForever::create(
                    Sequence::create(EaseSineInOut::create(ScaleTo::create(.62f, 1.23f)),
                                     EaseSineInOut::create(ScaleTo::create(.62f, .89f)), nullptr)));
            }
            auto *icon = art(node, n.image, rect);
            if (!icon)
                icon = art(node, string("map/") + icons[kind], rect);
            if (icon) {
                if (n.kind == RoomIcon::Start || n.image == "map/waterfall" ||
                    n.image.find("map/boss_") == 0)
                    icon->setColor(locked && n.kind != RoomIcon::Start ? faint : dark);
                else if (locked)
                    icon->setOpacity(139);
            }
            if (active || n.state == RouteState::Visited)
                circle(node, large ? 2 * r + 5 : 81);
            if (active && !v.hero.empty())
                art(node, "map/map_marker_" + v.hero, box(1, large ? r : 34, 23, 30));
            float side = large ? 2 * r : 78;
            rooms[n.id] = box(pos.x, pos.y, side, side);
            if (n.kind != RoomIcon::Monster && n.kind != RoomIcon::Elite && n.kind != RoomIcon::Boss)
                tips[n.id] =
                    (active ? "当前 · " : "") + (n.title.empty() ? string(labels[kind]) : n.title);
            if (!v.readOnly && n.state == RouteState::Available)
                choices[n.id] = rooms.at(n.id);
        }
    if (rows.empty())
        caption(sheet, "暂无路线", box(width / 2, height / 2, 340, 50), 24, dark);
    inkLayer = Draw::create();
    sheet->addChild(inkLayer, 2);
    redrawInk();
    tools = group(this, "MapTools", 2);
    drawTools();
    highlight = group(this, "Focus", 3);
    scrollBy(limit * .5f);
    if (!focus(current) && !focus(available))
        scrollBy({0, -limit.y});
    art(this, "map/legend", box(1146, 388, 245, 341), true);
    caption(this, "图例", box(1145, 512, 160, 41), 31, {28, 49, 64});
    int i = 0;
    for (int kind : {2, 3, 5, 4, 0, 1}) {
        float cy = 461 - 36 * i++;
        art(this, string("map/") + icons[kind], box(1095, cy, 49, 49));
        caption(this, labels[kind], box(1160, cy, 76, 32), 22, {47, 74, 99}, true);
    }
    auto back = group(this, "MapCloseButton");
    back->setPosition(0, 78);
    back->setContentSize({112, 72});
    art(back, "menu/back_button", box(56, 36, 112, 72));
    art(back, "menu/back_button_arrow", box(46, 36, 42, 42));
    if (v.hero.empty())
        caption(this, v.title, box(640, 690, 680, 40), 24, gold);
}
void RouteMap::scrollBy(Vec2 delta) {
    if (!sheet)
        return;
    endMark();
    offset.x = std::clamp(offset.x + delta.x, 0.f, limit.x);
    offset.y = std::clamp(offset.y + delta.y, 0.f, limit.y);
    sheet->setPosition(viewport.origin - offset);
    parchment->setPositionY(-offset.y);
    hoverAt({});
}
std::optional<Vec2> RouteMap::nodePosition(const string& id) const {
    auto pos = points.find(id);
    if (!sheet || pos == points.end()) return {};
    return sheet->convertToWorldSpace(pos->second);
}
Node* RouteMap::addAnnotations() {
    return group(sheet, "RouteVotes", 9);
}
bool RouteMap::focus(const string &id) {
    auto it = points.find(id);
    if (it == points.end())
        return false;
    auto target = it->second - Vec2(viewport.size.width / 2, viewport.size.height / 2);
    scrollBy(target - offset);
    return true;
}
std::optional<string> RouteMap::hitRoute(Vec2 world) const {
    if (tool != Tool::None || !sheet || !viewport.containsPoint(convertToNodeSpace(world)))
        return {};
    auto local = sheet->convertToNodeSpace(world);
    for (auto &p : choices)
        if (p.second.containsPoint(local))
            return p.first;
    return {};
}
void RouteMap::hoverAt(std::optional<Vec2> world) {
    if (!highlight)
        return;
    string id;
    if (world) {
        auto local = convertToNodeSpace(*world);
        for (int i = 0; i < 3; i++)
            if (toolBox(i).containsPoint(local)) {
                auto key = "tool:" + std::to_string(i);
                if (hovered == key)
                    return;
                hovered = key;
                highlight->removeAllChildren();
                plate(highlight, box(1143, 627, 230, 46));
                caption(highlight,
                        i == 0   ? "画笔 · 再点退出"
                        : i == 1 ? "橡皮 · 再点退出"
                                 : "清空本局标记",
                        box(1143, 627, 213, 30), 18);
                return;
            }
    }
    if (tool == Tool::None && world && viewport.containsPoint(convertToNodeSpace(*world))) {
        auto local = sheet->convertToNodeSpace(*world);
        for (auto &p : rooms)
            if (p.second.containsPoint(local)) {
                id = p.first;
                break;
            }
    }
    if (hovered == id)
        return;
    hovered = id;
    highlight->removeAllChildren();
    if (id.empty())
        return;
    auto point = points.at(id) + sheet->getPosition();
    if (choices.count(id)) {
        auto *focusNode = group(highlight);
        focusNode->setPosition(point);
        if (id == "camp" || (tips.count(id) && tips.at(id) == "休息")) {
            auto *sprite = art(focusNode, "rooms/map_rest_outline", box(0, 0, 89, 89));
            if (sprite)
                sprite->setColor({255, 249, 216});
            art(focusNode, "map/rest", box(0, 0, 89, 89));
        } else
            circle(focusNode, rooms.at(id).size.width);
    }
    if (!tips.count(id))
        return;
    float x = std::clamp(point.x, 150.f, 915.f), y = point.y > 110 ? point.y - 65 : point.y + 65;
    plate(highlight, box(x, y, 244, 44));
    caption(highlight, tips.at(id), box(x, y, 226, 32), 19, ivory);
}
string bossMapImage(const string &slug) {
    static const std::map<string, string> names{{"slime_boss", "slime"},
                                                {"the_guardian", "guardian"},
                                                {"hexaghost", "hexaghost"},
                                                {"bronze_automaton", "automaton"},
                                                {"the_champ", "champ"},
                                                {"the_collector", "collector"},
                                                {"awakened_one", "awakened"},
                                                {"time_eater", "timeeater"},
                                                {"donu", "donu"},
                                                {"deca", "donu"},
                                                {"corrupt_heart", "heart"}};
    auto it = names.find(slug);
    return it == names.end() ? string{} : "map/boss_" + it->second;
}
namespace {
const cocos2d::Color4F markColor{.53f, .09f, .13f, .94f};

}
void RouteMap::drawTools() {
    tools->removeAllChildren();
    const char *names[] = {"quill", "eraser", "clear"};
    for (int i = 0; i < 3; ++i) {
        auto area = toolBox(i);
        if ((i == 0 && tool == Tool::Pen) || (i == 1 && tool == Tool::Eraser))
            frame(tools, area, gold);
        art(tools, string("map/drawing_") + names[i], area);
    }
}
void RouteMap::setDrawing(const MapDrawing &lines) {
    endMark();
    strokes = lines;
    redrawInk();
}
void RouteMap::redrawInk() {
    if (!inkLayer)
        return;
    inkLayer->clear();
    for (auto &line : strokes) {
        if (line.size() == 1)
            inkLayer->drawDot(line.front(), 2, markColor);
        for (size_t i = 1; i < line.size(); ++i)
            inkLayer->drawSegment(line[i - 1], line[i], 2, markColor);
    }
}
void RouteMap::endMark() {
    marking = false;
    last.reset();
}
bool RouteMap::stopTool() {
    endMark();
    if (tool == Tool::None)
        return false;
    tool = Tool::None;
    if (tools)
        drawTools();
    return true;
}
bool RouteMap::beginMark(Vec2 world) {
    if (!sheet)
        return false;
    endMark();
    auto local = convertToNodeSpace(world);
    for (int i = 0; i < 3; ++i)
        if (toolBox(i).containsPoint(local)) {
            hoverAt({});
            if (i == 2) {
                journal::write("【地图】清空标记");
                setDrawing({});
                tool = Tool::None;
            } else {
                Tool next = i == 0 ? Tool::Pen : Tool::Eraser;
                tool = tool == next ? Tool::None : next;
                journal::view(tool == Tool::None ? "关闭标记工具" : tool == Tool::Pen ? "选择画笔" : "选择橡皮擦");
            }
            drawTools();
            return true;
        }
    if (tool == Tool::None || !viewport.containsPoint(local))
        return false;
    journal::write(tool == Tool::Pen ? "【地图】添加标记" : "【地图】擦除标记");
    marking = true;
    moveMark(world);
    return true;
}
void RouteMap::moveMark(Vec2 world) {
    if (!marking)
        return;
    if (!viewport.containsPoint(convertToNodeSpace(world))) {
        last.reset();
        return;
    }
    auto p = sheet->convertToNodeSpace(world);
    auto a = last.value_or(p);
    float len = a.distance(p);
    if (last && len < 1.5f)
        return;
    if (tool == Tool::Pen) {
        if (!last) {
            strokes.push_back({p});
            inkLayer->drawDot(p, 2, markColor);
        } else {
            // 密集采样保证快速划线后也能局部擦除。
            int count = std::max(1, int(std::ceil(len / 4)));
            for (int i = 1; i <= count; i++)
                strokes.back().push_back(a + (p - a) * (float(i) / count));
            inkLayer->drawSegment(a, p, 2, markColor);
        }
    } else {
        MapDrawing kept;
        bool changed = false;
        for (auto &line : strokes) {
            bool start = true;
            for (auto v : line) {
                float t = len > 0 ? std::clamp((v - a).dot(p - a) / (len * len), 0.f, 1.f) : 0;
                if (v.distanceSquared(a + (p - a) * t) <= 14 * 14) {
                    start = true;
                    changed = true;
                    continue;
                }
                if (start)
                    kept.emplace_back();
                kept.back().push_back(v);
                start = false;
            }
        }
        if (changed) {
            strokes.swap(kept);
            redrawInk();
        }
    }
    last = p;
}
} // namespace spire::render
