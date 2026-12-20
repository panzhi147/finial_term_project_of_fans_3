#include "battle_interaction_internal.hpp"

#include <memory>

namespace spire::battle::ui {

BattleInteractionLayer::BattleInteractionLayer() = default;
BattleInteractionLayer::~BattleInteractionLayer() = default;

bool BattleInteractionLayer::init() {
    if (!Layer::init()) return false;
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
    if (impl_) {
        impl_->bind(service, layout, feedback, deckData, session,
                    rewardHandler, mapLayout, mapHandler, events, gameFlow);
    }
}

void BattleInteractionLayer::unbind() {
    if (impl_) impl_->unbind();
}

void BattleInteractionLayer::setMode(InteractionMode mode) {
    if (impl_) impl_->setMode(mode);
}

void BattleInteractionLayer::onEnter() {
    Layer::onEnter();
    if (impl_) impl_->attach();
}

void BattleInteractionLayer::onExit() {
    if (impl_) impl_->detach();
    Layer::onExit();
}

void BattleInteractionLayer::update(float dt) {
    if (impl_) impl_->update(dt);
}

}  // namespace spire::battle::ui
