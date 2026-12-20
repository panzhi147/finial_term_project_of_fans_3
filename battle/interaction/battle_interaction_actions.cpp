#include "battle_interaction_internal.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace spire::battle::ui {

void BattleInteractionLayer::Impl::onCardPressed(EntityId actor,
                                                 std::uint32_t cardUid) {
    if (service_ == nullptr) return;

    dragKind_ = ActionKind::PlayCard;
    IntentResult r = canPickCard(actor, cardUid);
    if (!r.accepted) {
        handleReject(r.reason);
        return;
    }

    std::vector<ActionOption> options = fetchOptions(actor);
    for (const ActionOption& opt : options) {
        if (opt.kind == ActionKind::PlayCard && opt.itemUid == cardUid) {
            beginDrag(opt);
            return;
        }
    }

    handleReject(RejectReason::ForbiddenByRule);
}

void BattleInteractionLayer::Impl::onPotionPressed(EntityId actor,
                                                   std::uint32_t slot) {
    if (service_ == nullptr) return;

    dragKind_ = ActionKind::UsePotion;
    IntentResult r = canPickPotion(actor, slot);
    if (!r.accepted) {
        handleReject(r.reason);
        return;
    }

    std::vector<ActionOption> options = fetchOptions(actor);
    for (const ActionOption& opt : options) {
        if (opt.kind == ActionKind::UsePotion && opt.itemUid == slot) {
            beginDrag(opt);
            return;
        }
    }

    handleReject(RejectReason::ForbiddenByRule);
}

void BattleInteractionLayer::Impl::onEndTurnClicked(EntityId actor) {
    if (service_ == nullptr) return;

    dragKind_ = ActionKind::EndTurn;
    IntentRequest req{ActionKind::EndTurn, actor, 0, kNoEntity};
    validateAndSubmitIntent(req);
}

void BattleInteractionLayer::Impl::onDeckToggleClicked() {
    if (feedback_ == nullptr) return;

    if (!deckOpen_) {
        std::vector<BattleCardView> cards;
        if (deckData_) cards = deckData_->getDeckCards();

        feedback_->openDeck(cards);
        deckOpen_ = true;
        deckScrollActive_ = false;
        lastDeckScrollY_ = 0.0f;
        inputState_ = InputState::DeckOpen;
        if (events_) events_->onDeckToggled(true);
    } else {
        feedback_->closeDeck();
        deckOpen_ = false;
        deckScrollActive_ = false;
        lastDeckScrollY_ = 0.0f;
        inputState_ = InputState::Idle;
        if (events_) events_->onDeckToggled(false);
    }
}

void BattleInteractionLayer::Impl::onChoiceConfirm() {
    if (service_ == nullptr || !choiceOpen_) return;

    const std::int32_t count = static_cast<std::int32_t>(choicePicks_.size());
    if (count < choicePrompt_.minPick || count > choicePrompt_.maxPick) {
        handleReject(RejectReason::ChoiceMismatch);
        return;
    }

    commitChoice(choicePrompt_.requestId, choicePrompt_.actor, choicePicks_);
}

void BattleInteractionLayer::Impl::onChoiceCancel() {
    if (service_ == nullptr || !choiceOpen_) return;
    if (choicePrompt_.minPick == 0) {
        commitChoice(choicePrompt_.requestId, choicePrompt_.actor, {});
    } else {
        handleReject(RejectReason::ChoiceMismatch);
    }
}

void BattleInteractionLayer::Impl::onChoiceOptionClicked(EntityId optionId) {
    if (!choiceOpen_) return;

    const bool exists = std::any_of(
        choicePrompt_.options.begin(), choicePrompt_.options.end(),
        [optionId](const ChoiceOption& opt) { return opt.id == optionId; });
    if (!exists) return;

    auto it = std::find(choicePicks_.begin(), choicePicks_.end(), optionId);
    if (it != choicePicks_.end()) {
        choicePicks_.erase(it);
        return;
    }
    if (choicePrompt_.maxPick <= 0) return;

    if (static_cast<std::int32_t>(choicePicks_.size()) <
        choicePrompt_.maxPick) {
        choicePicks_.push_back(optionId);
    } else if (choicePrompt_.maxPick == 1) {
        choicePicks_.assign(1, optionId);
    }
}

void BattleInteractionLayer::Impl::onAbandonClicked() {
    if (events_) events_->onBattleExitRequested();
    if (session_) session_->requestAbandonBattle();
    service_ = nullptr;
    inputEnabled_ = false;
}

void BattleInteractionLayer::Impl::onPauseClicked() {
    if (gameFlow_) gameFlow_->onPauseRequested();
}

void BattleInteractionLayer::Impl::beginDrag(const ActionOption& option) {
    dragKind_ = option.kind;
    dragActor_ = option.actor;
    dragItemUid_ = option.itemUid;
    dragNeedsTarget_ = option.needsTarget;
    legalTargets_ = option.targets;
    inputState_ = InputState::CardSelected;

    if (feedback_) {
        feedback_->beginDrag(option.kind, option.actor, option.itemUid,
                             option.targets);
    }
}

void BattleInteractionLayer::Impl::updateDrag(
    const cocos2d::Vec2& worldPos) {
    EntityId hoverTarget = kNoEntity;
    bool legal = false;

    if (layout_ && dragNeedsTarget_) {
        hoverTarget = layout_->hitEntity(worldPos);
        legal = hoverTarget != kNoEntity &&
                std::find(legalTargets_.begin(), legalTargets_.end(),
                          hoverTarget) != legalTargets_.end();
    }

    if (feedback_) {
        feedback_->moveDrag(worldPos, hoverTarget, legal);
    }
}

void BattleInteractionLayer::Impl::finishDrag(EntityId target) {
    if (service_ == nullptr) return;

    if (!dragNeedsTarget_) target = kNoEntity;

    const EntityId actor =
        dragActor_ != kNoEntity ? dragActor_ : selectedActor_;
    IntentRequest req{dragKind_, actor, dragItemUid_, target};
    IntentResult checkResult = canSubmit(req);
    if (!checkResult.accepted) {
        handleReject(checkResult.reason);
        cancelDrag();
        return;
    }

    IntentResult submitResult = service_->submit(req);
    if (!submitResult.accepted) {
        handleReject(submitResult.reason);
        resetInteractionState();
        selectedActor_ = actor;
        refreshInputEnabled();
        return;
    }

    resetInteractionState();
    selectedActor_ = actor;
    refreshInputEnabled();
    handlePostSubmitStatus();
}

void BattleInteractionLayer::Impl::cancelDrag() {
    if (feedback_) feedback_->endDrag();

    dragItemUid_ = 0;
    dragKind_ = ActionKind::EndTurn;
    dragActor_ = kNoEntity;
    dragNeedsTarget_ = false;
    legalTargets_.clear();
    pointerDown_ = false;
    dragging_ = false;
    if (inputState_ == InputState::CardSelected ||
        inputState_ == InputState::Dragging) {
        inputState_ = InputState::Idle;
    }
}

void BattleInteractionLayer::Impl::showPendingChoice() {
    if (service_ == nullptr ||
        service_->status() != ServiceStatus::AwaitChoice) {
        return;
    }

    auto prompt = service_->pendingChoice();
    if (!prompt.has_value()) {
        inputState_ = InputState::Idle;
        inputEnabled_ = false;
        return;
    }

    choicePrompt_ = *prompt;
    choicePicks_.clear();
    choiceOpen_ = true;
    inputState_ = InputState::Choosing;
    inputEnabled_ = false;

    if (feedback_) feedback_->showChoicePrompt(choicePrompt_);
    if (events_) events_->onChoicePromptShown(choicePrompt_);
}

void BattleInteractionLayer::Impl::commitChoice(
    std::uint32_t requestId, EntityId actor,
    const std::vector<EntityId>& picks) {
    if (service_ == nullptr) return;

    IntentResult r = service_->submitChoice(requestId, actor, picks);
    if (!r.accepted) {
        handleReject(r.reason);
        if (r.reason == RejectReason::ChoiceMismatch) {
            choiceOpen_ = false;
            choicePicks_.clear();
            if (feedback_) feedback_->hideChoicePrompt();
            showPendingChoice();
            if (!choiceOpen_) {
                inputState_ = InputState::Idle;
                refreshInputEnabled();
                syncFromService();
            }
            return;
        }
        if (service_ != nullptr &&
            service_->status() != ServiceStatus::AwaitChoice) {
            choiceOpen_ = false;
            choicePrompt_ = ChoicePrompt{};
            choicePicks_.clear();
            if (feedback_) feedback_->hideChoicePrompt();
            inputState_ = InputState::Idle;
            refreshInputEnabled();
            syncFromService();
        }
        return;
    }

    choiceOpen_ = false;
    choicePrompt_ = ChoicePrompt{};
    choicePicks_.clear();
    if (feedback_) feedback_->hideChoicePrompt();

    inputState_ = InputState::Idle;
    refreshInputEnabled();
    handlePostSubmitStatus();
}

void BattleInteractionLayer::Impl::showRewardWindow() {
    if (rewardHandler_ == nullptr || feedback_ == nullptr) return;
    if (!battleFinishedNotified_ || !battleVictory_) return;
    if (rewardOpen_) return;

    std::vector<RewardView> rewards = rewardHandler_->getPendingRewards();
    if (rewards.empty()) return;

    rewards_ = std::move(rewards);
    rewardOpen_ = true;
    hoveredRewardId_ = 0;
    inputState_ = InputState::RewardOpen;
    inputEnabled_ = false;

    feedback_->showRewardWindow(rewards_);
    if (events_) events_->onRewardWindowShown();
}

void BattleInteractionLayer::Impl::closeRewardWindow() {
    if (!rewardOpen_) return;

    rewardOpen_ = false;
    if (hoveredRewardId_ != 0 && feedback_) {
        feedback_->setHoveredReward(0);
    }
    rewards_.clear();
    hoveredRewardId_ = 0;

    if (feedback_) feedback_->hideRewardWindow();

    inputState_ = battleFinishedNotified_ ? InputState::Finished
                                          : InputState::Idle;
    refreshInputEnabled();
}

void BattleInteractionLayer::Impl::updateRewardHover(
    const cocos2d::Vec2& world) {
    if (!rewardOpen_ || layout_ == nullptr || feedback_ == nullptr) return;

    auto id = layout_->hitReward(world);
    std::uint32_t rewardId = id.value_or(0);
    if (rewardId == hoveredRewardId_) return;

    hoveredRewardId_ = rewardId;
    feedback_->setHoveredReward(rewardId);
}

void BattleInteractionLayer::Impl::onRewardClicked(std::uint32_t rewardId) {
    if (!rewardOpen_ || rewardHandler_ == nullptr) return;

    RewardResult check = rewardHandler_->checkReward(rewardId);
    if (!check.accepted) {
        if (feedback_) feedback_->showRewardReject(check.reason);
        if (check.reason == RewardRejectReason::RewardExpired) {
            closeRewardWindow();
        }
        return;
    }

    RewardResult r = rewardHandler_->selectReward(rewardId);
    if (!r.accepted) {
        if (feedback_) feedback_->showRewardReject(r.reason);
        if (r.reason == RewardRejectReason::RewardExpired) {
            closeRewardWindow();
        }
        return;
    }

    closeRewardWindow();
    if (events_) events_->onRewardSelected(rewardId);
}

void BattleInteractionLayer::Impl::onRewardSkipClicked() {
    if (!rewardOpen_ || rewardHandler_ == nullptr) return;

    RewardResult r = rewardHandler_->skipReward();
    if (!r.accepted) {
        if (feedback_) feedback_->showRewardReject(r.reason);
        if (r.reason == RewardRejectReason::RewardExpired) {
            closeRewardWindow();
        }
        return;
    }

    closeRewardWindow();
    if (events_) events_->onRewardSkipped();
}

}  // namespace spire::battle::ui
