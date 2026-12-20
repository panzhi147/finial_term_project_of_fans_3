#pragma once

#include <functional>
#include <string>

namespace cocos2d {

class Vec2 {
public:
    float x{0.0f};
    float y{0.0f};

    Vec2() = default;
    Vec2(float xValue, float yValue) : x(xValue), y(yValue) {}

    static const Vec2 ZERO;

    float getDistance(const Vec2& other) const;
};

inline const Vec2 Vec2::ZERO{0.0f, 0.0f};

class Rect {
public:
    float originX{0.0f};
    float originY{0.0f};
    float width{0.0f};
    float height{0.0f};

    bool containsPoint(const Vec2& point) const;
};

class Event {
public:
    virtual ~Event() = default;
};

class EventMouse : public Event {
public:
    enum class MouseButton {
        BUTTON_LEFT,
        BUTTON_RIGHT,
        BUTTON_MIDDLE,
    };

    MouseButton getMouseButton() const;
    float getScrollY() const;
    float getScrollX() const;
    Vec2 getLocation() const;
};

class Touch {
public:
    int getID() const;
    Vec2 getLocation() const;
};

class EventTouch : public Event {};

class EventListener {
public:
    virtual ~EventListener() = default;
};

class EventListenerMouse : public EventListener {
public:
    static EventListenerMouse* create();

    std::function<void(Event*)> onMouseDown;
    std::function<void(Event*)> onMouseMove;
    std::function<void(Event*)> onMouseUp;
    std::function<void(Event*)> onMouseScroll;
};

class EventListenerTouchOneByOne : public EventListener {
public:
    static EventListenerTouchOneByOne* create();

    void setSwallowed(bool swallowed);

    std::function<bool(Touch*, Event*)> onTouchBegan;
    std::function<void(Touch*, Event*)> onTouchMoved;
    std::function<void(Touch*, Event*)> onTouchEnded;
    std::function<void(Touch*, Event*)> onTouchCancelled;
};

class Node;

class EventDispatcher {
public:
    void addEventListenerWithSceneGraphPriority(EventListener* listener,
                                                Node* node);
    void removeEventListener(EventListener* listener);
};

class Node {
public:
    virtual ~Node() = default;

    virtual bool init();
    virtual void onEnter();
    virtual void onExit();
    virtual void update(float dt);

    void scheduleUpdate();
    EventDispatcher* getEventDispatcher() const;
    Vec2 convertToNodeSpace(const Vec2& worldPoint) const;
    Vec2 convertToWorldSpace(const Vec2& nodePoint) const;
    Rect getBoundingBox() const;
    bool isVisible() const;
    Node* getChildByName(const std::string& name) const;
};

class Layer : public Node {};

class Director {
public:
    static Director* getInstance();
    EventDispatcher* getEventDispatcher() const;
};

}  // namespace cocos2d

#define CC_CALLBACK_1(selector, target) \
    std::bind(&selector, target, std::placeholders::_1)
#define CC_CALLBACK_2(selector, target) \
    std::bind(&selector, target, std::placeholders::_1, \
              std::placeholders::_2)
