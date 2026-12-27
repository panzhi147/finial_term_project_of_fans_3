#include "battle_interaction_internal.hpp"

#include "base/CCRefPtr.h"
#include <memory>
#include <new>

namespace spire::battle::ui {

BattleInteractionLayer::BattleInteractionLayer() = default;

BattleInteractionLayer* BattleInteractionLayer::create() {
    auto* layer = new (std::nothrow) BattleInteractionLayer();
    if (layer && layer->init()) {
        layer->autorelease();
        return layer;
    }
    delete layer;
    return nullptr;
}
BattleInteractionLayer::~BattleInteractionLayer() = default;

bool BattleInteractionLayer::init() {
    if (impl_ || !Layer::init()) return false;
    impl_ = std::make_unique<Impl>(this);
    return impl_->init();
}

void BattleInteractionLayer::bind(BattleService* service,
                                  IBattleLayoutQuery* layout,
                                  IBattleUiFeedback* feedback,
                                  IDeckViewData* deckData,
                                  IBattleSessionFlow* session,
                                  IRewardSelectionHandler* rewardHandler,
                                  IMapLayoutQuery* mapLayout,
                                  IMapSelectionHandler* mapHandler,
                                  IInteractionEventSink* events,
                                  IGameFlowHandler* gameFlow) {
    cocos2d::RefPtr<BattleInteractionLayer> hold(this);
    if (impl_) {
        impl_->bind(service, layout, feedback, deckData, session,
                    rewardHandler, mapLayout, mapHandler, events, gameFlow);
    }
}

void BattleInteractionLayer::unbind() {
    cocos2d::RefPtr<BattleInteractionLayer> hold(this);
    if (impl_) impl_->unbind();
}

void BattleInteractionLayer::setMode(InteractionMode mode) {
    cocos2d::RefPtr<BattleInteractionLayer> hold(this);
    if (impl_) impl_->setMode(mode);
}

void BattleInteractionLayer::setInputSuspended(bool suspended) {
    cocos2d::RefPtr<BattleInteractionLayer> hold(this);
    if (impl_) impl_->setInputSuspended(suspended);
}

bool BattleInteractionLayer::handleBackAction() {
    cocos2d::RefPtr<BattleInteractionLayer> hold(this);
    return impl_ ? impl_->handleBackAction() : false;
}

void BattleInteractionLayer::onEnter() {
    cocos2d::RefPtr<BattleInteractionLayer> hold(this);
    Layer::onEnter();
    if (impl_) impl_->attach();
}

void BattleInteractionLayer::setEventDispatcher(cocos2d::EventDispatcher* dispatcher) {
    if (!dispatcher || dispatcher == getEventDispatcher()) return;
    cocos2d::RefPtr<BattleInteractionLayer> hold(this);
    if (impl_) impl_->changeDispatcher(dispatcher);
    else Layer::setEventDispatcher(dispatcher);
}

void BattleInteractionLayer::onExit() {
    if (impl_) impl_->detach();
    Layer::onExit();
}

void BattleInteractionLayer::update(float dt) {
    cocos2d::RefPtr<BattleInteractionLayer> hold(this);
    if (impl_) impl_->update(dt);
}

}  // namespace spire::battle::ui
