#include "battle_interaction_internal.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace spire::battle::ui {

void BattleInteractionLayer::Impl::bind(
    BattleService* service, IBattleLayoutQuery* layout,
    IBattleUiFeedback* feedback, IDeckViewData* deckData,
    IBattleSessionFlow* session, IRewardSelectionHandler* rewardHandler,
    IMapLayoutQuery* mapLayout, IMapSelectionHandler* mapHandler,
    IInteractionEventSink* events, IGameFlowHandler* gameFlow) {
    closeTransientWindows();
    if (selectedActor_ != kNoEntity) {
        if (feedback_) feedback_->setSelectedActor(kNoEntity);
        if (events_) events_->onActorSelected(kNoEntity);
    }
    clearActorHover();
    resetInteractionState();

    service_ = service;
    layout_ = layout;
    feedback_ = feedback;
    deckData_ = deckData;
    session_ = session;
    rewardHandler_ = rewardHandler;
    mapLayout_ = mapLayout;
    mapHandler_ = mapHandler;
    events_ = events;
    gameFlow_ = gameFlow;
    battleFinishedNotified_ = false;
    battleVictory_ = false;
    if (inputPerception_) inputPerception_->attach(owner_);
    refreshInputEnabled();
    syncFromService();
}

void BattleInteractionLayer::Impl::unbind() {
    cancelDrag();
    closeTransientWindows();
    if (selectedActor_ != kNoEntity) {
        if (feedback_) feedback_->setSelectedActor(kNoEntity);
        if (events_) events_->onActorSelected(kNoEntity);
    }
    clearActorHover();
    if (mapHandler_ && hoveredMapNode_ != 0) {
        mapHandler_->onMapNodeHovered(0);
    }
    hoveredMapNode_ = 0;
    if (inputPerception_) inputPerception_->detach();

    service_ = nullptr;
    layout_ = nullptr;
    feedback_ = nullptr;
    deckData_ = nullptr;
    session_ = nullptr;
    rewardHandler_ = nullptr;
    mapLayout_ = nullptr;
    mapHandler_ = nullptr;
    events_ = nullptr;
    gameFlow_ = nullptr;
    mode_ = InteractionMode::None;
    battleFinishedNotified_ = false;
    battleVictory_ = false;

    resetInteractionState();
}

void BattleInteractionLayer::Impl::setMode(InteractionMode mode) {
    closeTransientWindows();
    if (selectedActor_ != kNoEntity) {
        if (feedback_) feedback_->setSelectedActor(kNoEntity);
        if (events_) events_->onActorSelected(kNoEntity);
    }
    clearActorHover();
    mode_ = mode;
    battleFinishedNotified_ = false;
    battleVictory_ = false;
    resetInteractionState();
    refreshInputEnabled();
    syncFromService();
}

std::vector<ActionOption> BattleInteractionLayer::Impl::fetchOptions(
    EntityId actor) const {
    if (service_ == nullptr) return {};
    return service_->options(actor);
}

IntentResult BattleInteractionLayer::Impl::canPickCard(
    EntityId actor, std::uint32_t cardUid) const {
    if (service_ == nullptr) {
        return IntentResult{false, RejectReason::BattleFinished};
    }
    return service_->checkCard(actor, cardUid);
}

IntentResult BattleInteractionLayer::Impl::canPickPotion(
    EntityId actor, std::uint32_t slot) const {
    if (service_ == nullptr) {
        return IntentResult{false, RejectReason::BattleFinished};
    }
    return service_->checkPotion(actor, slot);
}

IntentResult BattleInteractionLayer::Impl::canSubmit(
    const IntentRequest& intent) const {
    if (service_ == nullptr) {
        return IntentResult{false, RejectReason::BattleFinished};
    }
    return service_->check(intent);
}

void BattleInteractionLayer::Impl::commitIntent(
    const IntentRequest& intent) {
    if (service_ == nullptr) return;

    const IntentResult r = service_->submit(intent);
    if (!r.accepted) {
        handleReject(r.reason);
        return;
    }

    selectedActor_ = intent.actor;
    refreshInputEnabled();
    handlePostSubmitStatus();
}

void BattleInteractionLayer::Impl::validateAndSubmitIntent(
    const IntentRequest& intent) {
    const IntentResult checkResult = canSubmit(intent);
    if (!checkResult.accepted) {
        handleReject(checkResult.reason);
        return;
    }
    commitIntent(intent);
}

void BattleInteractionLayer::Impl::handlePostSubmitStatus() {
    if (service_ == nullptr) return;

    switch (service_->status()) {
    case ServiceStatus::AwaitChoice:
        showPendingChoice();
        break;
    case ServiceStatus::Finished:
        handleBattleFinished();
        break;
    case ServiceStatus::AwaitAction:
    default:
        break;
    }
}

void BattleInteractionLayer::Impl::handleBattleFinished() {
    if (service_ == nullptr || battleFinishedNotified_) return;
    if (service_->status() != ServiceStatus::Finished) return;

    const bool victory = service_->outcome().victory;
    battleFinishedNotified_ = true;
    battleVictory_ = victory;
    inputEnabled_ = false;
    if (hasActiveDrag()) cancelDrag();
    pointerDown_ = false;
    dragging_ = false;
    inputState_ = InputState::Finished;

    if (selectedActor_ != kNoEntity) {
        selectedActor_ = kNoEntity;
        if (feedback_) feedback_->setSelectedActor(kNoEntity);
        if (events_) events_->onActorSelected(kNoEntity);
    }
    clearActorHover();
    closeTransientWindows();

    if (session_) session_->notifyBattleFinished();
    service_ = nullptr;
    if (victory) showRewardWindow();
}

void BattleInteractionLayer::Impl::handleReject(RejectReason reason) {
    if (feedback_) feedback_->showReject(reason);
    if (events_) events_->onIntentRejected(dragKind_, reason);

    switch (reason) {
    case RejectReason::BattleFinished:
    case RejectReason::ActorNotFound:
    case RejectReason::ActorDead:
    case RejectReason::ActorEndedTurn:
    case RejectReason::ItemNotFound:
    case RejectReason::PotionConsumed:
    case RejectReason::WrongPhase:
        refreshInputEnabled();
        break;
    default:
        break;
    }
}

void BattleInteractionLayer::Impl::syncFromService() {
    if (service_ == nullptr || mode_ != InteractionMode::Battle) return;

    switch (service_->status()) {
    case ServiceStatus::AwaitChoice:
        if (!choiceOpen_) showPendingChoice();
        break;
    case ServiceStatus::Finished:
        if (!battleFinishedNotified_) handleBattleFinished();
        break;
    case ServiceStatus::AwaitAction:
        if (choiceOpen_) {
            choiceOpen_ = false;
            choicePrompt_ = ChoicePrompt{};
            choicePicks_.clear();
            if (feedback_) feedback_->hideChoicePrompt();
            inputState_ = InputState::Idle;
            refreshInputEnabled();
        }
        break;
    default:
        break;
    }
}

void BattleInteractionLayer::Impl::closeTransientWindows() {
    if (deckOpen_) {
        if (feedback_) feedback_->closeDeck();
        deckOpen_ = false;
        deckScrollActive_ = false;
        lastDeckScrollY_ = 0.0f;
        if (events_) events_->onDeckToggled(false);
    }
    if (choiceOpen_) {
        if (feedback_) feedback_->hideChoicePrompt();
        choiceOpen_ = false;
        choicePrompt_ = ChoicePrompt{};
        choicePicks_.clear();
    }
    if (rewardOpen_) {
        if (hoveredRewardId_ != 0 && feedback_) {
            feedback_->setHoveredReward(0);
        }
        if (feedback_) feedback_->hideRewardWindow();
        rewardOpen_ = false;
        rewards_.clear();
        hoveredRewardId_ = 0;
    }
}

void BattleInteractionLayer::Impl::refreshInputEnabled() {
    if (service_ == nullptr || mode_ != InteractionMode::Battle) {
        inputEnabled_ = false;
        return;
    }

    switch (service_->status()) {
    case ServiceStatus::AwaitAction: {
        const BattleView& view = service_->view();
        if (view.readyActors.empty()) {
            inputEnabled_ = false;
            if (selectedActor_ != kNoEntity) {
                selectedActor_ = kNoEntity;
                if (feedback_) feedback_->setSelectedActor(kNoEntity);
            }
            break;
        }

        inputEnabled_ = true;
        const bool selectedReady =
            selectedActor_ != kNoEntity &&
            std::find(view.readyActors.begin(), view.readyActors.end(),
                      selectedActor_) != view.readyActors.end();
        if (!selectedReady) {
            selectedActor_ = view.readyActors.front();
            if (feedback_) feedback_->setSelectedActor(selectedActor_);
        }
        break;
    }
    case ServiceStatus::AwaitChoice:
    case ServiceStatus::Finished:
    default:
        inputEnabled_ = false;
        break;
    }
}

void BattleInteractionLayer::Impl::resetInteractionState() {
    cancelDrag();
    selectedActor_ = kNoEntity;
    clearActorHover();
    if (mapHandler_ && hoveredMapNode_ != 0) {
        mapHandler_->onMapNodeHovered(0);
    }
    hoveredMapNode_ = 0;
    if (choiceOpen_) {
        if (feedback_) feedback_->hideChoicePrompt();
    }
    if (rewardOpen_) {
        if (hoveredRewardId_ != 0 && feedback_) {
            feedback_->setHoveredReward(0);
        }
        if (feedback_) feedback_->hideRewardWindow();
    }
    choiceOpen_ = false;
    choicePrompt_ = ChoicePrompt{};
    choicePicks_.clear();
    rewardOpen_ = false;
    rewards_.clear();
    hoveredRewardId_ = 0;
    deckScrollActive_ = false;
    lastDeckScrollY_ = 0.0f;
    inputEnabled_ = false;
    inputState_ = InputState::Idle;
}

}  // namespace spire::battle::ui
