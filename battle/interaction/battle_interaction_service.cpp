#include "shared/EventLog.h"
#include "battle_interaction_internal.hpp"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <vector>

namespace spire::battle::ui {

void BattleInteractionLayer::Impl::bind(
    BattleService* service, IBattleLayoutQuery* layout,
    IBattleUiFeedback* feedback, IDeckViewData* deckData,
    IBattleSessionFlow* session, IRewardSelectionHandler* rewardHandler,
    IMapLayoutQuery* mapLayout, IMapSelectionHandler* mapHandler,
    IInteractionEventSink* events, IGameFlowHandler* gameFlow) {
    const auto binding = ++bindingVersion_;
    ++generation_;
    bound_ = false;
    clearSessionUi();
    if (binding != bindingVersion_) return;
    bound_ = true;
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
    if (entered_) inputPerception_->attach(owner_);
    syncFromService();
}

void BattleInteractionLayer::Impl::unbind() {
    ++bindingVersion_;
    ++generation_;
    bound_ = false;
    inputPerception_->detach();
    clearSessionUi();
    // A close callback may switch modes or remove the node. Only a new
    // binding can take ownership of the dependency slots during teardown.
    if (bound_) return;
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
}

void BattleInteractionLayer::Impl::setMode(InteractionMode mode) {
    const auto version = ++generation_;
    clearSessionUi();
    if (version != generation_) return;
    mode_ = mode;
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

    const auto version = generation_;
    const bool networked = session_ && session_->networked();
    const auto item = selectedName_;
    const auto result = service_->submit(intent);
    if (result.accepted && !networked && intent.kind == ActionKind::EndTurn)
        journal::write("【结束回合】玩家" + std::to_string(intent.actor));
    if (result.accepted && intent.target && feedback_ && version == generation_ &&
        (intent.kind == ActionKind::UsePotion || networked))
        journal::write("【选择目标】" + selectedName_ + " → " + feedback_->entityName(intent.target));
    if (hasActiveDrag()) {
        cancelDrag(!result.accepted);
        if (version != generation_) return;
        clearActorHover();
    }
    if (version != generation_) return;
    if (!result.accepted) {
        refreshInputEnabled();
        if (version == generation_) handleReject(result.reason, intent.kind, item);
        return;
    }
    handlePostSubmitStatus();
}

void BattleInteractionLayer::Impl::validateAndSubmitIntent(
    const IntentRequest& intent) {
    const auto result = canSubmit(intent);
    if (result.accepted) {
        commitIntent(intent);
        return;
    }
    const auto version = generation_;
    const auto item = selectedName_;
    if (hasActiveDrag()) cancelDrag();
    if (version == generation_) handleReject(result.reason, intent.kind, item);
}

void BattleInteractionLayer::Impl::handlePostSubmitStatus() {
    syncFromService();
}

void BattleInteractionLayer::Impl::handleBattleFinished() {
    if (!service_ || battleFinishedNotified_ ||
        service_->status() != ServiceStatus::Finished) return;
    battleVictory_ = service_->outcome().victory;
    battleFinishedNotified_ = true;
    const auto version = generation_;
    clearSessionUi();
    if (version != generation_) return;
    inputState_ = InputState::Finished;
    // The session can release the service and synchronously bind another one.
    service_ = nullptr;
    if (session_) session_->notifyBattleFinished();
    if (version == generation_ && battleVictory_) showRewardWindow();
}

void BattleInteractionLayer::Impl::handleReject(RejectReason reason, ActionKind kind, const std::string& item) {
    static const char* reasons[] = {"操作被拒绝", "战斗已结束", "未找到角色", "角色已倒地", "本回合已结束",
                                    "找不到该物品", "能量不足", "当前无法使用", "目标无效", "药水已使用",
                                    "选择不匹配", "当前阶段无法操作"};
    const auto index = static_cast<unsigned>(reason);
    const auto action = (choiceOpen_ || reason == RejectReason::ChoiceMismatch) ? "卡牌选择" :
                        kind == ActionKind::PlayCard ? "打出卡牌" :
                        kind == ActionKind::UsePotion ? "使用药水" : "结束回合";
    journal::write(std::string("【操作失败】") + action + (item.empty() ? "" : "【" + item + "】") + "失败：" +
                   (index < std::size(reasons) ? reasons[index] : reasons[0]));
    const auto version = generation_;
    if (feedback_) feedback_->showReject(reason);
    if (version != generation_) return;
    if (events_) events_->onIntentRejected(kind, reason);
    if (version != generation_) return;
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
    if (!bound_ || mode_ != InteractionMode::Battle || !service_ || battleFinishedNotified_) return;
    const auto version = generation_;
    switch (service_->status()) {
    case ServiceStatus::AwaitChoice:
        inputEnabled_ = false;
        closeDeck();
        if (version == generation_) showPendingChoice();
        break;
    case ServiceStatus::Finished:
        handleBattleFinished();
        break;
    case ServiceStatus::AwaitAction:
        closeChoice();
        if (version == generation_) refreshInputEnabled();
        break;
    }
}

void BattleInteractionLayer::Impl::closeDeck() {
    if (!deckOpen_) return;
    deckOpen_ = deckScrollActive_ = pointerDown_ = false;
    lastDeckScrollY_ = 0.0f;
    inputState_ = InputState::Idle;
    const auto version = generation_;
    if (feedback_) feedback_->closeDeck();
    if (version == generation_ && events_) events_->onDeckToggled(false);
}

void BattleInteractionLayer::Impl::closeTransientWindows() {
    const auto version = generation_;
    closeDeck();
    if (version == generation_) closeChoice();
    if (version == generation_) closeRewardWindow();
}

void BattleInteractionLayer::Impl::refreshInputEnabled() {
    inputEnabled_ = false;
    if (!service_ || mode_ != InteractionMode::Battle ||
        service_->status() != ServiceStatus::AwaitAction) return;

    const auto& ready = service_->view().readyActors;
    const auto next = ready.empty() ? kNoEntity :
        (std::find(ready.begin(), ready.end(), selectedActor_) == ready.end()
            ? ready.front() : selectedActor_);
    inputEnabled_ = next != kNoEntity;
    if (next == selectedActor_) return;
    const auto version = generation_;
    if (hasActiveDrag()) cancelDrag();
    if (version != generation_) return;
    if (next != kNoEntity) {
        onActorSelected(next);
    } else {
        selectedActor_ = kNoEntity;
        if (feedback_) feedback_->setSelectedActor(kNoEntity);
    }
}

void BattleInteractionLayer::Impl::clearSessionUi() {
    const auto version = generation_;
    inputEnabled_ = false;
    pointerDown_ = dragging_ = false;
    if (hasActiveDrag()) cancelDrag(false);
    if (version != generation_) return;
    closeTransientWindows();
    if (version == generation_) resetInteractionState();
}

void BattleInteractionLayer::Impl::resetInteractionState() {
    const auto version = generation_;
    inputEnabled_ = false;
    inputState_ = InputState::Idle;
    dragKind_ = ActionKind::EndTurn;
    deckScrollActive_ = false;
    if (selectedActor_ != kNoEntity) onActorSelected(kNoEntity);
    if (version != generation_) return;
    clearActorHover();
    if (version != generation_) return;
    if (hoveredMapNode_ != 0) {
        hoveredMapNode_ = 0;
        if (mapHandler_) mapHandler_->onMapNodeHovered(0);
    }
}

}  // namespace spire::battle::ui
