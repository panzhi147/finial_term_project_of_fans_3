#include "battle_interaction_internal.hpp"

#include "base/CCDirector.h"
#include "base/CCRefPtr.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>

namespace spire::battle::ui {
namespace {

// GLViewImpl-desktop has already converted cursor Y to design coordinates.
// EventMouse::getLocation() would apply Director::convertToGL a second time.
cocos2d::Vec2 mouseWorld(const cocos2d::EventMouse& event) {
    return {event.getCursorX(), event.getCursorY()};
}

constexpr char kEndTurnButtonName[] = "EndTurnButton";
constexpr char kDeckButtonName[] = "DeckButton";
constexpr char kAbandonButtonName[] = "AbandonButton";
constexpr char kPauseButtonName[] = "PauseButton";
constexpr char kCancelDragButtonName[] = "CancelDragButton";
constexpr char kRewardSkipButtonName[] = "RewardSkipButton";
constexpr char kChoiceConfirmButtonName[] = "ChoiceConfirmButton";
constexpr char kChoiceCancelButtonName[] = "ChoiceCancelButton";
constexpr char kChoiceOptionPrefix[] = "ChoiceOption_";

bool IsNodeHit(const cocos2d::Node* owner, const std::string& name,
               const cocos2d::Vec2& world) {
    if (owner == nullptr) return false;
    const cocos2d::Node* node = owner->getChildByName(name);
    if (node == nullptr || !node->isVisible()) return false;
    const cocos2d::Vec2 local = owner->convertToNodeSpace(world);
    return node->getBoundingBox().containsPoint(local);
}

}  // namespace

BattleInputPerception::BattleInputPerception(IBattleInputHandler* handler)
    : handler_(handler) {}

void BattleInputPerception::attach(cocos2d::Node* owner) {
    if (handler_ == nullptr || owner == nullptr || mouseListener_ != nullptr ||
        touchListener_ != nullptr) {
        return;
    }

    dispatcher_ = owner->getEventDispatcher();
    if (dispatcher_ == nullptr) return;

    mouseListener_ = cocos2d::EventListenerMouse::create();
    touchListener_ = cocos2d::EventListenerTouchOneByOne::create();
    if (!mouseListener_ || !touchListener_) {
        mouseListener_ = nullptr;
        touchListener_ = nullptr;
        dispatcher_ = nullptr;
        return;
    }
    // Keep listener handles valid even if the dispatcher clears its list first.
    mouseListener_->retain();
    touchListener_->retain();
    mouseListener_->onMouseDown =
        CC_CALLBACK_1(BattleInputPerception::handleMouseDown, this);
    mouseListener_->onMouseMove =
        CC_CALLBACK_1(BattleInputPerception::handleMouseMove, this);
    mouseListener_->onMouseUp =
        CC_CALLBACK_1(BattleInputPerception::handleMouseUp, this);
    mouseListener_->onMouseScroll =
        CC_CALLBACK_1(BattleInputPerception::handleMouseScroll, this);
    dispatcher_->addEventListenerWithSceneGraphPriority(mouseListener_, owner);

    touchListener_->setSwallowTouches(true);
    touchListener_->onTouchBegan =
        CC_CALLBACK_2(BattleInputPerception::handleTouchBegan, this);
    touchListener_->onTouchMoved =
        CC_CALLBACK_2(BattleInputPerception::handleTouchMoved, this);
    touchListener_->onTouchEnded =
        CC_CALLBACK_2(BattleInputPerception::handleTouchEnded, this);
    touchListener_->onTouchCancelled =
        CC_CALLBACK_2(BattleInputPerception::handleTouchCancelled, this);
    dispatcher_->addEventListenerWithSceneGraphPriority(touchListener_, owner);
}

void BattleInputPerception::detach() {
    cocos2d::EventDispatcher* dispatcher = dispatcher_;
    if (!dispatcher && (mouseListener_ || touchListener_)) {
        cocos2d::Director* director = cocos2d::Director::getInstance();
        if (director != nullptr) dispatcher = director->getEventDispatcher();
    }
    if (dispatcher != nullptr) {
        if (mouseListener_ != nullptr) {
            dispatcher->removeEventListener(mouseListener_);
        }
        if (touchListener_ != nullptr) {
            dispatcher->removeEventListener(touchListener_);
        }
    }
    if (mouseListener_) mouseListener_->release();
    if (touchListener_) touchListener_->release();
    mouseDown_ = false;
    mouseListener_ = nullptr;
    touchListener_ = nullptr;
    dispatcher_ = nullptr;
    activeTouchId_ = -1;
}

void BattleInputPerception::setMouseEnabled(bool enabled) {
    mouseEnabled_ = enabled;
    if (!enabled) mouseDown_ = false;
}

void BattleInputPerception::setTouchEnabled(bool enabled) {
    touchEnabled_ = enabled;
    if (!enabled) activeTouchId_ = -1;
}

void BattleInputPerception::handleMouseDown(cocos2d::Event* event) {
    if (!mouseEnabled_ || !handler_) return;
    cocos2d::RefPtr<cocos2d::Node> hold(event->getCurrentTarget());
    auto* mouse = static_cast<cocos2d::EventMouse*>(event);
    if (mouse->getMouseButton() == cocos2d::EventMouse::MouseButton::BUTTON_RIGHT) {
        mouseDown_ = false;
        handler_->onPointerCancel(activeTouchId_ == -1 ? InputSource::Mouse : InputSource::Touch);
        return;
    }
    if (activeTouchId_ != -1) return;
    if (mouse->getMouseButton() !=
        cocos2d::EventMouse::MouseButton::BUTTON_LEFT) {
        return;
    }
    // Win32 sends touch-began before mouse-down for the same left press.
    if (detachedTouchFrame_) {
        const bool duplicate = *detachedTouchFrame_ ==
            cocos2d::Director::getInstance()->getTotalFrames() &&
            detachedTouchWorld_.getDistance(mouseWorld(*mouse)) < 1.0f;
        detachedTouchFrame_.reset();
        if (duplicate) return;
    }
    if (mouseDown_) return;
    mouseDown_ = true;
    handler_->onPointerDown(mouseWorld(*mouse), InputSource::Mouse);
}

void BattleInputPerception::handleMouseMove(cocos2d::Event* event) {
    if (!mouseEnabled_ || !handler_ || activeTouchId_ != -1) return;
    cocos2d::RefPtr<cocos2d::Node> hold(event->getCurrentTarget());

    auto* mouse = static_cast<cocos2d::EventMouse*>(event);
    const auto button = mouse->getMouseButton();
    if (button != cocos2d::EventMouse::MouseButton::BUTTON_UNSET &&
        button != cocos2d::EventMouse::MouseButton::BUTTON_LEFT) return;
    handler_->onPointerMove(mouseWorld(*mouse), InputSource::Mouse);
}

void BattleInputPerception::handleMouseUp(cocos2d::Event* event) {
    if (!mouseEnabled_ || !handler_ || activeTouchId_ != -1) return;
    cocos2d::RefPtr<cocos2d::Node> hold(event->getCurrentTarget());

    auto* mouse = static_cast<cocos2d::EventMouse*>(event);
    if (mouse->getMouseButton() !=
        cocos2d::EventMouse::MouseButton::BUTTON_LEFT) {
        return;
    }
    if (!mouseDown_) return;
    mouseDown_ = false;
    handler_->onPointerUp(mouseWorld(*mouse), InputSource::Mouse);
}

void BattleInputPerception::handleMouseScroll(cocos2d::Event* event) {
    if (!mouseEnabled_ || !handler_ || activeTouchId_ != -1) return;
    cocos2d::RefPtr<cocos2d::Node> hold(event->getCurrentTarget());

    auto* mouse = static_cast<cocos2d::EventMouse*>(event);
    if (mouse->getScrollY() == 0.0f) return;
    handler_->onWheel(mouse->getScrollY(), mouseWorld(*mouse));
}

bool BattleInputPerception::handleTouchBegan(cocos2d::Touch* touch,
                                             cocos2d::Event* event) {
    cocos2d::RefPtr<cocos2d::Node> hold(event->getCurrentTarget());
    if (!touchEnabled_ || handler_ == nullptr) return false;

    if (activeTouchId_ != -1 || mouseDown_) return true;
    activeTouchId_ = touch->getID();
    const auto* listener = touchListener_;
    const auto world = touch->getLocation();
    handler_->onPointerDown(world, InputSource::Touch);
    // Cocos only swallows claimed touches while the listener remains registered.
    // A map selection may unbind and rebind before GLFW emits its mouse event.
    if (touchListener_ != listener) {
        event->stopPropagation();
        detachedTouchFrame_ = cocos2d::Director::getInstance()->getTotalFrames();
        detachedTouchWorld_ = world;
    }
    return true;
}

void BattleInputPerception::handleTouchMoved(cocos2d::Touch* touch,
                                             cocos2d::Event* event) {
    cocos2d::RefPtr<cocos2d::Node> hold(event->getCurrentTarget());
    if (!touchEnabled_ || handler_ == nullptr) return;
    if (touch->getID() != activeTouchId_) return;

    handler_->onPointerMove(touch->getLocation(), InputSource::Touch);
}

void BattleInputPerception::handleTouchEnded(cocos2d::Touch* touch,
                                             cocos2d::Event* event) {
    cocos2d::RefPtr<cocos2d::Node> hold(event->getCurrentTarget());
    if (handler_ == nullptr) return;
    if (touch->getID() != activeTouchId_) return;

    activeTouchId_ = -1;
    if (!touchEnabled_) return;
    handler_->onPointerUp(touch->getLocation(), InputSource::Touch);
}

void BattleInputPerception::handleTouchCancelled(cocos2d::Touch* touch,
                                                 cocos2d::Event* event) {
    cocos2d::RefPtr<cocos2d::Node> hold(event->getCurrentTarget());
    if (handler_ == nullptr) return;
    if (touch->getID() != activeTouchId_) return;

    activeTouchId_ = -1;
    handler_->onPointerCancel(InputSource::Touch);
}

BattleInteractionLayer::Impl::Impl(BattleInteractionLayer* owner)
    : owner_(owner) {}

BattleInteractionLayer::Impl::~Impl() {
    if (inputPerception_) inputPerception_->detach();
}

bool BattleInteractionLayer::Impl::init() {
    inputPerception_ = std::make_unique<BattleInputPerception>(this);
    owner_->scheduleUpdate();
    return true;
}

void BattleInteractionLayer::Impl::setInputSuspended(bool suspended) {
    inputPerception_->setMouseEnabled(!suspended);
    inputPerception_->setTouchEnabled(!suspended);
    if (suspended) onPointerCancel(InputSource::Mouse);
}

bool BattleInteractionLayer::Impl::handleBackAction() {
    if (hasActiveDrag()) {
        cancelDrag();
        return true;
    }
    if (deckOpen_) {
        closeDeck();
        return true;
    }
    return false;
}

void BattleInteractionLayer::Impl::attach() {
    if (reschedule_) owner_->scheduleUpdate();
    reschedule_ = false;
    entered_ = true;
    if (bound_) inputPerception_->attach(owner_);
    syncFromService();
}

void BattleInteractionLayer::Impl::changeDispatcher(cocos2d::EventDispatcher* dispatcher) {
    inputPerception_->detach();
    owner_->Layer::setEventDispatcher(dispatcher);
    if (bound_ && entered_) inputPerception_->attach(owner_);
    onPointerCancel(InputSource::Mouse);
}

void BattleInteractionLayer::Impl::detach() {
    ++generation_;
    entered_ = false;
    owner_->unscheduleUpdate();
    reschedule_ = true;
    inputPerception_->detach();
    clearSessionUi();
}

// A transition between frames must not deliver the previous UI's click
// to a freshly opened prompt, another actor or a reward button.
bool BattleInteractionLayer::Impl::synchronizePointer() {
    if (mode_ != InteractionMode::Battle || !service_) return true;
    const auto version = generation_;
    const auto previous = inputState_;
    const auto request = choicePrompt_.requestId;
    const auto actor = selectedActor_;
    syncFromService();
    return version == generation_ && previous == inputState_ &&
           request == choicePrompt_.requestId && actor == selectedActor_;
}

void BattleInteractionLayer::Impl::update(float dt) {
    (void)dt;
    syncFromService();
    if (mode_ != InteractionMode::Battle || service_ == nullptr) return;
    if (rewardOpen_ || choiceOpen_ || deckOpen_) return;
    if (hoveredActor_ == kNoEntity) return;
    if (service_->status() != ServiceStatus::AwaitAction) return;

    std::vector<ActionOption> options = fetchOptions(hoveredActor_);
    if (feedback_) feedback_->setHoveredActor(hoveredActor_, options);
}

void BattleInteractionLayer::Impl::onPointerDown(const cocos2d::Vec2& world,
                                                 InputSource source) {
    if (!synchronizePointer()) return;
    lastMouseWorld_ = world;

    if (mode_ == InteractionMode::Map) {
        handleMapPointerDown(world);
        return;
    }
    if (mode_ != InteractionMode::Battle) return;

    if (rewardOpen_ || choiceOpen_) {
        handleModalPointerDown(world);
        return;
    }
    if (deckOpen_) {
        handleDeckPointerDown(world);
        return;
    }
    if (service_ == nullptr) return;
    if (!inputEnabled_) return;

    if (hasActiveDrag()) {
        handlePendingSelectionPointerDown(world);
        return;
    }

    if (layout_ && feedback_ && selectedActor_ != kNoEntity) {
        if (auto type = layout_->hitPile(world)) {
            deckOpen_ = feedback_->presentPile(selectedActor_, *type,
                                               service_->pile(selectedActor_, *type));
            deckScrollActive_ = false;
            if (deckOpen_) {
                inputState_ = InputState::DeckOpen;
                if (events_) events_->onDeckToggled(true);
            }
            return;
        }
    }
    handleBattleFirstPointerDown(world, source);
}

void BattleInteractionLayer::Impl::onPointerMove(const cocos2d::Vec2& world,
                                                 InputSource source) {
    if (!synchronizePointer()) return;
    lastMouseWorld_ = world;

    if (mode_ == InteractionMode::Map) {
        if (source == InputSource::Mouse) updateMapHover(world);
        return;
    }
    if (mode_ != InteractionMode::Battle) return;

    if (rewardOpen_) {
        updateRewardHover(world);
        return;
    }
    if (deckOpen_) {
        if (deckScrollActive_ && pointerDown_) {
            if (pressPos_.getDistance(world) > kDeckScrollTapThreshold) {
                deckScrollDragged_ = true;
            }
            updateDeckScrollByPointer(world, source);
        }
        return;
    }
    if (choiceOpen_) return;

    if (hasActiveDrag()) {
        const float threshold = (source == InputSource::Touch) ? kTouchDragThreshold : kDragThreshold;
        if (pointerDown_ &&
            pressPos_.getDistance(world) > threshold) {
            dragging_ = true;
            activeDragSource_ = source;
            inputState_ = InputState::Dragging;
        }
        updateDrag(world);
        return;
    }

    if (source == InputSource::Mouse && service_ &&
        service_->status() == ServiceStatus::AwaitAction) {
        updateActorHover(world);
    }
}

void BattleInteractionLayer::Impl::onPointerUp(const cocos2d::Vec2& world,
                                               InputSource source) {
    if (!synchronizePointer()) return;
    if (deckOpen_ && deckScrollActive_) {
        const bool wasTap = (source == InputSource::Touch && !deckScrollDragged_);
        deckScrollActive_ = false;
        deckScrollDragged_ = false;
        pointerDown_ = false;
        if (wasTap && feedback_) {
            feedback_->inspectAt(world);
        }
        return;
    }

    const float threshold = (source == InputSource::Touch) ? kTouchDragThreshold : kDragThreshold;
    if (mode_ == InteractionMode::Battle && pointerDown_ &&
        hasActiveDrag() && (dragging_ || pressPos_.getDistance(world) > threshold)) {
        EntityId target = kNoEntity;
        if (dragNeedsTarget_ && layout_) {
            target = layout_->hitEntity(world);
        }
        if (source == InputSource::Touch) {
            if (dragNeedsTarget_) {
                if (target != kNoEntity) {
                    finishDrag(target);
                } else {
                    cancelDrag();
                }
            } else if (dragKind_ == ActionKind::PlayCard && world.y <= 220.0f) {
                cancelDrag();
            } else if (dragKind_ == ActionKind::UsePotion && world.y >= 630.0f) {
                cancelDrag();
            } else {
                finishDrag(kNoEntity);
            }
            return;
        }
        finishDrag(target);
        return;
    }

    pointerDown_ = false;
    dragging_ = false;
}

void BattleInteractionLayer::Impl::onPointerCancel(InputSource source) {
    (void)source;
    cancelDrag();
    deckScrollActive_ = false;
    deckScrollDragged_ = false;
    pointerDown_ = false;
    dragging_ = false;
}

void BattleInteractionLayer::Impl::onWheel(float deltaY,
                                           const cocos2d::Vec2& world) {
    if (!deckOpen_ || layout_ == nullptr || feedback_ == nullptr) return;
    if (!layout_->hitDeckScrollArea(world)) return;

    feedback_->scrollDeck(deltaY);
}

bool BattleInteractionLayer::Impl::handleMapPointerDown(
    const cocos2d::Vec2& world) {
    handleMapClick(world);
    return true;
}

bool BattleInteractionLayer::Impl::handleModalPointerDown(
    const cocos2d::Vec2& world) {
    if (rewardOpen_) {
        if (layout_) {
            auto reward = layout_->hitReward(world);
            if (reward.has_value()) {
                onRewardClicked(*reward);
                return true;
            }
        }
        if (isRewardSkipButtonHit(world)) {
            onRewardSkipClicked();
        }
        return true;
    }
    if (choiceOpen_) {
        handleChoicePointerDown(world);
        return true;
    }
    return false;
}

bool BattleInteractionLayer::Impl::handleDeckPointerDown(
    const cocos2d::Vec2& world) {
    if (layout_ && layout_->hitDeckScrollArea(world)) {
        deckScrollActive_ = true;
        deckScrollDragged_ = false;
        lastDeckScrollY_ = world.y;
        pointerDown_ = true;
        pressPos_ = world;
        return true;
    }
    if (feedback_ && feedback_->deckClick(world)) return true;
    onDeckToggleClicked();
    return true;
}

bool BattleInteractionLayer::Impl::handlePendingSelectionPointerDown(
    const cocos2d::Vec2& world) {
    if (layout_ != nullptr) {
        const auto card = layout_->hitCard(world);
        if (dragKind_ == ActionKind::PlayCard && card.has_value() &&
            *card == dragItemUid_) {
            cancelDrag();
            return true;
        }

        const auto potion = layout_->hitPotion(world);
        if (dragKind_ == ActionKind::UsePotion && potion.has_value() &&
            *potion == dragItemUid_) {
            cancelDrag();
            return true;
        }

        if (isCancelDragButtonHit(world) || isEndTurnButtonHit(world) || isDeckButtonHit(world) ||
            isAbandonButtonHit(world) || isPauseButtonHit(world)) {
            cancelDrag();
            return true;
        }

        if (card.has_value() || potion.has_value()) {
            cancelDrag();
            return true;
        }

        const EntityId target = layout_->hitEntity(world);
        if (!dragNeedsTarget_) {
            if (target == kNoEntity) {
                finishDrag(kNoEntity);
            } else {
                cancelDrag();
            }
            return true;
        }
        if (target != kNoEntity) {
            finishDrag(target);
            return true;
        }
    }
    cancelDrag();
    return true;
}

void BattleInteractionLayer::Impl::handleBattleFirstPointerDown(
    const cocos2d::Vec2& world, InputSource source) {
    pressPos_ = world;
    pointerDown_ = true;
    if (tryPickCard(world) || tryPickPotion(world)) {
        if (!hasActiveDrag()) pointerDown_ = false;
        return;
    }
    pointerDown_ = false;
    if (tryClickBattleButton(world)) return;
    if (source == InputSource::Touch && feedback_ && feedback_->inspectAt(world)) {
        return;
    }
    if (source == InputSource::Touch && feedback_) {
        feedback_->clearInspect();
    }
    trySelectActor(world, source);
}

void BattleInteractionLayer::Impl::handleChoicePointerDown(
    const cocos2d::Vec2& world) {
    if (owner_ == nullptr) return;
    for (const ChoiceOption& opt : choicePrompt_.options) {
        const std::string name =
            std::string(kChoiceOptionPrefix) + std::to_string(opt.id);
        if (IsNodeHit(owner_, name, world)) {
            onChoiceOptionClicked(opt.id);
            return;
        }
    }
    if (IsNodeHit(owner_, kChoiceConfirmButtonName, world)) {
        onChoiceConfirm();
        return;
    }
    if (IsNodeHit(owner_, kChoiceCancelButtonName, world)) {
        onChoiceCancel();
    }
}

bool BattleInteractionLayer::Impl::tryPickCard(const cocos2d::Vec2& world) {
    if (layout_ == nullptr) return false;
    auto card = layout_->hitCard(world);
    if (!card.has_value()) return false;
    onCardPressed(selectedActor_, *card);
    return true;
}

bool BattleInteractionLayer::Impl::tryPickPotion(const cocos2d::Vec2& world) {
    if (layout_ == nullptr) return false;
    auto potion = layout_->hitPotion(world);
    if (!potion.has_value()) return false;
    onPotionPressed(selectedActor_, *potion);
    return true;
}

bool BattleInteractionLayer::Impl::tryClickBattleButton(
    const cocos2d::Vec2& world) {
    if (isEndTurnButtonHit(world)) {
        onEndTurnClicked(selectedActor_);
        return true;
    }
    if (isDeckButtonHit(world)) {
        onDeckToggleClicked();
        return true;
    }
    if (isAbandonButtonHit(world)) {
        onAbandonClicked();
        return true;
    }
    if (gameFlow_ && IsNodeHit(owner_, "MapButton", world)) {
        gameFlow_->onRouteRequested();
        return true;
    }
    if (isPauseButtonHit(world)) {
        onPauseClicked();
        return true;
    }
    return false;
}

bool BattleInteractionLayer::Impl::trySelectActor(const cocos2d::Vec2& world,
                                                  InputSource source) {
    if (layout_ == nullptr) return false;
    const EntityId actor = layout_->hitEntity(world);
    if (actor != kNoEntity) {
        bool selectable = false;
        if (service_ != nullptr) {
            const std::vector<EntityId>& readyActors =
                service_->view().readyActors;
            selectable =
                std::find(readyActors.begin(), readyActors.end(), actor) !=
                readyActors.end();
        }
        const auto version = generation_;
        if (selectable) onActorSelected(actor);
        if (version != generation_) return true;
        if (source == InputSource::Touch) {
            updateActorHover(world);
        }
        return true;
    }
    if (source == InputSource::Touch) {
        updateActorHover(world);
    }
    return false;
}

void BattleInteractionLayer::Impl::updateMapHover(
    const cocos2d::Vec2& world) {
    if (mapLayout_ == nullptr || mapHandler_ == nullptr) return;

    const std::uint32_t nodeId = mapLayout_->hitMapNode(world);
    if (nodeId == hoveredMapNode_) return;

    hoveredMapNode_ = nodeId;
    mapHandler_->onMapNodeHovered(nodeId);
}

void BattleInteractionLayer::Impl::handleMapClick(
    const cocos2d::Vec2& world) {
    if (mapLayout_ == nullptr || mapHandler_ == nullptr) return;

    const std::uint32_t nodeId = mapLayout_->hitMapNode(world);
    if (nodeId == 0) return;

    mapHandler_->onMapNodeClicked(nodeId);
}

void BattleInteractionLayer::Impl::updateActorHover(
    const cocos2d::Vec2& world) {
    if (layout_ == nullptr || service_ == nullptr) return;

    const EntityId actor = layout_->hitEntity(world);
    if (actor == hoveredActor_) return;

    if (actor == kNoEntity) {
        clearActorHover();
        return;
    }

    const auto version = generation_;
    hoveredActor_ = actor;
    const std::vector<ActionOption> options = fetchOptions(actor);
    if (feedback_) feedback_->setHoveredActor(actor, options);
    if (version == generation_ && events_) events_->onActorHovered(actor);
}

void BattleInteractionLayer::Impl::clearActorHover() {
    if (hoveredActor_ == kNoEntity) return;

    const auto version = generation_;
    hoveredActor_ = kNoEntity;
    if (feedback_) feedback_->setHoveredActor(kNoEntity, {});
    if (version == generation_ && events_) events_->onActorHovered(kNoEntity);
}

void BattleInteractionLayer::Impl::onActorSelected(EntityId actor) {
    if (selectedActor_ == actor) return;
    const auto version = generation_;
    selectedActor_ = actor;
    if (feedback_) feedback_->setSelectedActor(actor);
    if (version != generation_) return;
    if (events_) events_->onActorSelected(actor);
    if (version != generation_) return;

    if (actor != kNoEntity && hoveredActor_ == actor && feedback_) {
        const std::vector<ActionOption> options = fetchOptions(actor);
        feedback_->setHoveredActor(actor, options);
    }
}

void BattleInteractionLayer::Impl::updateDeckScrollByPointer(
    const cocos2d::Vec2& world, InputSource source) {
    if (!deckOpen_ || !deckScrollActive_ || feedback_ == nullptr) return;

    const float rawDelta = lastDeckScrollY_ - world.y;
    const float scale = (source == InputSource::Touch) ? (1.0f / 54.0f) : kTouchScrollScale;
    const float deltaY = rawDelta * scale;
    lastDeckScrollY_ = world.y;
    feedback_->scrollDeck(deltaY);
}

bool BattleInteractionLayer::Impl::hasActiveDrag() const {
    return inputState_ == InputState::CardSelected ||
           inputState_ == InputState::Dragging;
}

bool BattleInteractionLayer::Impl::isEndTurnButtonHit(
    const cocos2d::Vec2& world) const {
    return IsNodeHit(owner_, kEndTurnButtonName, world);
}

bool BattleInteractionLayer::Impl::isDeckButtonHit(
    const cocos2d::Vec2& world) const {
    return IsNodeHit(owner_, kDeckButtonName, world);
}

bool BattleInteractionLayer::Impl::isAbandonButtonHit(
    const cocos2d::Vec2& world) const {
    return IsNodeHit(owner_, kAbandonButtonName, world);
}

bool BattleInteractionLayer::Impl::isPauseButtonHit(
    const cocos2d::Vec2& world) const {
    return IsNodeHit(owner_, kPauseButtonName, world);
}

bool BattleInteractionLayer::Impl::isCancelDragButtonHit(
    const cocos2d::Vec2& world) const {
    return IsNodeHit(owner_, kCancelDragButtonName, world);
}

bool BattleInteractionLayer::Impl::isRewardSkipButtonHit(
    const cocos2d::Vec2& world) const {
    return IsNodeHit(owner_, kRewardSkipButtonName, world);
}

}  // namespace spire::battle::ui
