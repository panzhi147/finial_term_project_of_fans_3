#include "run/interaction/MapInput.h"
#include "run/interaction/RoomActions.h"
#include "application/scenes/SceneNavigator.h"
#include "run/rendering/route_map.hpp"

namespace spire::rooms {
using namespace cocos2d;

void bindMapInput(render::RouteMap* route, bool preview, std::function<void()> onClose) {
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

    auto hitClose = [route](const Vec2& world) {
        auto* back = route->getChildByName("MapCloseButton");
        if (!back || !back->isVisible()) return false;
        Rect r = back->getBoundingBox();
        r.origin -= Vec2(12.0f, 12.0f);
        r.size.width += 24.0f;
        r.size.height += 24.0f;
        return r.containsPoint(route->convertToNodeSpace(world));
    };

#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    constexpr float kMapDragThreshold = 14.0f;
#else
    constexpr float kMapDragThreshold = 7.0f;
#endif

    struct Gesture { bool drawing = false, dragged = false, closing = false; };
    auto gesture = std::make_shared<Gesture>();
    auto* input = EventListenerTouchOneByOne::create();
    input->setSwallowTouches(true);
    input->onTouchBegan = [=](Touch* t, Event*) {
        if (blocked() || route->convertToNodeSpace(t->getLocation()).y >= 659) return false;
        gesture->dragged = false;
        gesture->closing = (preview && onClose && hitClose(t->getLocation()));
        if (gesture->closing) {
            gesture->drawing = false;
            return true;
        }
        gesture->drawing = route->beginMark(t->getLocation());
        return true;
    };
    input->onTouchMoved = [=](Touch* t, Event*) {
        if (blocked() || gesture->closing) return;
        if (gesture->drawing) route->moveMark(t->getLocation());
        else if (gesture->dragged || t->getLocation().distance(t->getStartLocation()) > kMapDragThreshold) {
            gesture->dragged = true;
            route->scrollBy(-t->getDelta() / route->getScale());
        }
    };
    input->onTouchCancelled = [=](Touch*, Event*) {
        gesture->closing = false;
        route->endMark();
    };
    input->onTouchEnded = [=](Touch* t, Event*) {
        if (gesture->closing) {
            gesture->closing = false;
            if (!blocked() && onClose && hitClose(t->getLocation())) {
                onClose();
            }
            return;
        }
        route->endMark();
        if (blocked() || gesture->drawing || gesture->dragged) return;
        if (!preview) {
            auto id = route->hitRoute(t->getLocation());
            if (id) {
                selectNode(SceneNavigator::instance(), MapNodeId(std::stoul(*id)));
                return;
            }
        }
        route->hoverAt(t->getLocation());
    };
    route->getEventDispatcher()->addEventListenerWithSceneGraphPriority(input, route);
}
}
