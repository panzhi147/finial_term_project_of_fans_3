#pragma once
#include "global/rendering/widgets.hpp"
#include <map>
#include <optional>
#include <vector>

namespace spire::render {
enum class RoomIcon { Monster, Elite, Event, Shop, Rest, Chest, Boss, Start };
enum class RouteState { Locked, Available, Visited, Current };
struct RouteNode {
    string id;
    int floor = 0;
    RoomIcon kind = RoomIcon::Event;
    RouteState state = RouteState::Locked;
    string title, image;     // image 使用相对 images 的路径，留空则按 kind 绘制。
    std::optional<int> lane; // 指定列号可在稀疏的楼层保留空位。
};
struct RouteEdge {
    string from, to;
    bool traversed = false;
};
struct RouteView {
    string title, subtitle;
    bool readOnly = false;
    // 同层按传入顺序从左到右排列。连线只取 edges，不推断可走路径。
    std::vector<RouteNode> nodes;
    std::vector<RouteEdge> edges;
    string hero;
    bool overScene = false;
};

// 笔迹以地图坐标保存，宿主按单局持有，打开战斗地图时可复用。
using MapDrawing = std::vector<std::vector<Vec2>>;
string bossMapImage(const string &monsterSlug);

class RouteMap final : public cocos2d::Node {
  public:
    CREATE_FUNC(RouteMap);
    void present(const RouteView &);
    // 输入为世界坐标。返回单局层的原始 ID，不按行列重新编号。
    std::optional<string> hitRoute(Vec2 world) const;
    void hoverAt(std::optional<Vec2> world);
    void scrollBy(Vec2 delta); // 逻辑像素，正值向右、向高层浏览。
    bool focus(const string &id);
    std::optional<Vec2> nodePosition(const string& id) const;
    Node* addAnnotations();
    void setDrawing(const MapDrawing &lines);
    const MapDrawing &drawing() const { return strokes; }
    // 返回 true 表示工具已消费按下事件，宿主不再选路。
    bool beginMark(Vec2 world);
    void moveMark(Vec2 world);
    void endMark();
    bool stopTool();

  private:
    enum class Tool { None, Pen, Eraser };
    Tool tool = Tool::None;
    MapDrawing strokes;
    bool marking = false;
    std::optional<Vec2> last;
    cocos2d::DrawNode *inkLayer = nullptr;
    Node *tools = nullptr;
    void redrawInk();
    void drawTools();
    Node *sheet = nullptr;
    Node *highlight = nullptr, *parchment = nullptr;
    std::map<string, Rect> rooms;
    std::map<string, string> tips;
    string hovered;
    std::map<string, Vec2> points;
    std::map<string, Rect> choices;
    Vec2 offset, limit;
};
} // namespace spire::render
