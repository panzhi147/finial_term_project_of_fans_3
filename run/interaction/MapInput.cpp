#include "run/interaction/MapInput.h"
#include "run/interaction/RoomActions.h"
#include "application/scenes/SceneNavigator.h"
#include "run/rendering/route_map.hpp"

namespace spire::rooms {
using namespace cocos2d;

void bindMapInput(render::RouteMap* route, bool preview) {
    auto blocked = [route] {
        auto* scene = route->getParent();
        return !scene || scene->getChildByName("pause_overlay") ||
               scene->getChildByName("modal_overlay") || scene->getChildByName("coop_disconnect_overlay");
    };
    auto* mouse = EventListenerMouse::create();
    mouse->onMouseMove = [=](EventMouse* e) {
        if (!blocked() && SceneNavigator::instance().settings().showHoverTooltip)
            route->hoverAt(Vec2(e->getCursorX(), e->getCursorY()));
    };
    mouse->onMouseScroll = [=](EventMouse* e) {
        if (!blocked()) route->scrollBy({0, -e->getScrollY() * 64});
    };
    route->getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse, route);

    struct Gesture { bool drawing = false, dragged = false; };
    auto gesture = std::make_shared<Gesture>();
    auto* input = EventListenerTouchOneByOne::create();
    input->setSwallowTouches(true);
    input->onTouchBegan = [=](Touch* t, Event*) {
        if (blocked() || route->convertToNodeSpace(t->getLocation()).y >= 659) return false;
        gesture->dragged = false;
        gesture->drawing = route->beginMark(t->getLocation());
        return true;
    };
    input->onTouchMoved = [=](Touch* t, Event*) {
        if (blocked()) return;
        if (gesture->drawing) route->moveMark(t->getLocation());
        else if (gesture->dragged || t->getLocation().distance(t->getStartLocation()) > 7) {
            gesture->dragged = true;
            route->scrollBy(-t->getDelta() / route->getScale());
        }
    };
    input->onTouchCancelled = [=](Touch*, Event*) { route->endMark(); };
    input->onTouchEnded = [=](Touch* t, Event*) {
        route->endMark();
        if (blocked() || preview || gesture->drawing || gesture->dragged) return;
        auto id = route->hitRoute(t->getLocation());
        if (id) selectNode(SceneNavigator::instance(), MapNodeId(std::stoul(*id)));
    };
    route->getEventDispatcher()->addEventListenerWithSceneGraphPriority(input, route);
}
}
