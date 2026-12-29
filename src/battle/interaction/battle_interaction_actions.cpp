#include "shared/EventLog.h"
#include "battle_interaction_internal.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace spire::battle::ui {

std::string BattleInteractionLayer::Impl::itemName(EntityId actor, ActionKind kind, std::uint32_t uid) const {
    for (const auto& a : service_->view().party) {
        if (a.id != actor) continue;
        if (kind == ActionKind::PlayCard) {
            for (const auto& card : a.hand)
                if (card.uid == uid)
                    return (feedback_ ? feedback_->displayText(card.nameKey) : card.nameKey) +
                           (card.upgraded ? "+" : "");
        } else {
            for (const auto& potion : a.potions)
                if (potion.slot == uid)
                    return feedback_ ? feedback_->displayText(potion.nameKey) : potion.nameKey;
        }
    }
    return "#" + std::to_string(uid);
}

void BattleInteractionLayer::Impl::onCardPressed(EntityId actor,
                                                 std::uint32_t cardUid) {
    if (service_ == nullptr) return;

    dragKind_ = ActionKind::PlayCard;
    const IntentResult r = canPickCard(actor, cardUid);
    if (!r.accepted) {
        handleReject(r.reason, dragKind_, itemName(actor, dragKind_, cardUid));
        return;
    }

    const std::vector<ActionOption> options = fetchOptions(actor);
    for (const ActionOption& opt : options) {
        if (opt.kind == ActionKind::PlayCard && opt.itemUid == cardUid) {
            beginDrag(opt);
            return;
        }
    }

    handleReject(RejectReason::ForbiddenByRule, dragKind_);
}

void BattleInteractionLayer::Impl::onPotionPressed(EntityId actor,
                                                   std::uint32_t slot) {
    if (service_ == nullptr) return;

    dragKind_ = ActionKind::UsePotion;
    const IntentResult r = canPickPotion(actor, slot);
    if (!r.accepted) {
        handleReject(r.reason, dragKind_, itemName(actor, dragKind_, slot));
        return;
    }

    const std::vector<ActionOption> options = fetchOptions(actor);
    for (const ActionOption& opt : options) {
        if (opt.kind == ActionKind::UsePotion && opt.itemUid == slot) {
            beginDrag(opt);
            return;
        }
    }

    handleReject(RejectReason::ForbiddenByRule, dragKind_);
}

void BattleInteractionLayer::Impl::onEndTurnClicked(EntityId actor) {
    if (service_ == nullptr) return;

    dragKind_ = ActionKind::EndTurn;
    const IntentRequest req{ActionKind::EndTurn, actor, 0, kNoEntity};
    validateAndSubmitIntent(req);
}

void BattleInteractionLayer::Impl::onDeckToggleClicked() {
    if (deckOpen_) {
        closeDeck();
        return;
    }
    const auto version = generation_;
    const auto cards = deckData_ ? deckData_->getDeckCards() : std::vector<BattleCardView>{};
    if (version != generation_) return;
    deckOpen_ = true;
    deckScrollActive_ = false;
    lastDeckScrollY_ = 0.0f;
    inputState_ = InputState::DeckOpen;
    if (feedback_) feedback_->openDeck(cards);
    if (version == generation_ && events_) events_->onDeckToggled(true);
}

std::string BattleInteractionLayer::Impl::choiceNames() const {
    std::string names;
    for (auto id : choicePicks_) {
        for (const auto& option : choicePrompt_.options) {
            if (option.id != id) continue;
            if (!names.empty()) names += "、";
            names += feedback_ ? feedback_->displayText(option.labelKey) : option.labelKey;
            break;
        }
    }
    return names;
}

void BattleInteractionLayer::Impl::onChoiceConfirm() {
    if (service_ == nullptr || !choiceOpen_) return;

    const std::int32_t count = static_cast<std::int32_t>(choicePicks_.size());
    if (count < choicePrompt_.minPick || count > choicePrompt_.maxPick) {
        handleReject(RejectReason::ChoiceMismatch);
        return;
    }

    journal::write(choicePicks_.empty() ? "跳过卡牌选择；" : "确认卡牌选择：" + choiceNames() + "；");
    commitChoice(choicePrompt_.requestId, choicePrompt_.actor, choicePicks_);
}

void BattleInteractionLayer::Impl::onChoiceCancel() {
    if (service_ == nullptr || !choiceOpen_) return;
    if (choicePrompt_.minPick == 0) {
        journal::write("跳过卡牌选择；");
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
    } else if (static_cast<std::int32_t>(choicePicks_.size()) < choicePrompt_.maxPick) {
        choicePicks_.push_back(optionId);
    } else if (choicePrompt_.maxPick == 1) {
        choicePicks_.assign(1, optionId);
    } else {
        return;
    }
    journal::write(choicePicks_.empty() ? "清空卡牌选择；" : "选择卡牌：" + choiceNames() + "；");
    const auto snapshot = choicePicks_;
    if (feedback_) feedback_->setChoiceSelection(snapshot);
}

void BattleInteractionLayer::Impl::onAbandonClicked() {
    const auto version = generation_;
    clearSessionUi();
    if (version != generation_) return;
    service_ = nullptr;
    if (events_) events_->onBattleExitRequested();
    if (version == generation_ && session_) session_->requestAbandonBattle();
}

void BattleInteractionLayer::Impl::onPauseClicked() {
    if (gameFlow_) gameFlow_->onPauseRequested();
}

void BattleInteractionLayer::Impl::beginDrag(const ActionOption& option) {
    dragKind_ = option.kind;
    selectedName_ = itemName(option.actor, option.kind, option.itemUid);
    previewedTarget_ = kNoEntity;
    journal::write((option.kind == ActionKind::PlayCard ? "【选中卡牌】" : "【选中药水】") + selectedName_);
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
    std::optional<BattleCardView> preview;

    if (layout_ && dragNeedsTarget_) {
        hoverTarget = layout_->hitEntity(worldPos);
        legal = hoverTarget != kNoEntity &&
                std::find(legalTargets_.begin(), legalTargets_.end(),
                          hoverTarget) != legalTargets_.end();
        if (legal && dragKind_ == ActionKind::PlayCard && service_ != nullptr) {
            const EntityId actor =
                dragActor_ != kNoEntity ? dragActor_ : selectedActor_;
            preview = service_->previewCard(actor, dragItemUid_, hoverTarget);
            if (preview && feedback_ && previewedTarget_ != hoverTarget) {
                previewedTarget_ = hoverTarget;
                journal::view("预览卡牌：" + selectedName_ + " → " + feedback_->entityName(hoverTarget));
            }
        }
    }

    if (feedback_) {
        const auto version = generation_;
        feedback_->moveDrag(worldPos, hoverTarget, legal);
        if (version == generation_ && hasActiveDrag()) feedback_->setDragPreview(preview);
    }
}

void BattleInteractionLayer::Impl::finishDrag(EntityId target) {
    if (service_ == nullptr) {
        cancelDrag();
        return;
    }

    validateAndSubmitIntent({dragKind_, dragActor_, dragItemUid_,
                             dragNeedsTarget_ ? target : kNoEntity});
}

void BattleInteractionLayer::Impl::cancelDrag(bool cancelled) {
    if (!hasActiveDrag()) return;
    if (cancelled) journal::write("【取消选中】" + selectedName_);
    selectedName_.clear();
    dragItemUid_ = 0;
    dragKind_ = ActionKind::EndTurn;
    dragActor_ = kNoEntity;
    dragNeedsTarget_ = pointerDown_ = dragging_ = false;
    legalTargets_.clear();
    inputState_ = InputState::Idle;
    const auto version = generation_;
    if (feedback_) feedback_->setDragPreview(std::nullopt);
    if (version == generation_ && feedback_) feedback_->endDrag();
}

namespace {
bool samePrompt(const ChoicePrompt& a, const ChoicePrompt& b) {
    return a.requestId == b.requestId && a.actor == b.actor &&
           a.minPick == b.minPick && a.maxPick == b.maxPick &&
           a.promptKey == b.promptKey &&
           std::equal(a.options.begin(), a.options.end(), b.options.begin(), b.options.end(),
                      [](const ChoiceOption& x, const ChoiceOption& y) {
                          return x.id == y.id && x.labelKey == y.labelKey;
                      });
}

bool validPicks(const ChoicePrompt& prompt, const std::vector<EntityId>& picks) {
    const auto count = static_cast<std::int64_t>(picks.size());
    if (count < prompt.minPick || count > prompt.maxPick) return false;
    for (auto it = picks.begin(); it != picks.end(); ++it) {
        if (std::find(picks.begin(), it, *it) != it ||
            std::none_of(prompt.options.begin(), prompt.options.end(),
                         [id = *it](const ChoiceOption& opt) { return opt.id == id; })) {
            return false;
        }
    }
    return true;
}
}  // namespace

void BattleInteractionLayer::Impl::closeChoice() {
    if (!choiceOpen_) return;
    choiceOpen_ = false;
    choicePrompt_ = {};
    choicePicks_.clear();
    inputState_ = InputState::Idle;
    const auto version = generation_;
    if (feedback_) feedback_->setChoiceSelection({});
    if (version == generation_ && feedback_) feedback_->hideChoicePrompt();
}

void BattleInteractionLayer::Impl::showPendingChoice() {
    const auto version = generation_;
    if (hasActiveDrag()) cancelDrag();
    if (version != generation_) return;
    inputEnabled_ = false;
    const auto prompt = service_ && service_->status() == ServiceStatus::AwaitChoice
        ? service_->pendingChoice() : std::nullopt;
    if (prompt && choiceOpen_ && samePrompt(choicePrompt_, *prompt)) return;
    closeChoice();
    if (!prompt || version != generation_) return;
    choicePrompt_ = *prompt;
    journal::view("卡牌选择：" + prompt->promptKey);
    choicePicks_.clear();
    choiceOpen_ = true;
    inputState_ = InputState::Choosing;
    if (feedback_) feedback_->showChoicePrompt(*prompt);
    if (version != generation_) return;
    if (feedback_) feedback_->setChoiceSelection({});
    if (version == generation_ && events_) events_->onChoicePromptShown(*prompt);
}

void BattleInteractionLayer::Impl::commitChoice(
    std::uint32_t requestId, EntityId actor, const std::vector<EntityId>& picks) {
    if (!service_ || !choiceOpen_) return;
    const auto version = generation_;
    const auto prompt = service_->pendingChoice();
    IntentResult result{false, RejectReason::ChoiceMismatch};
    if (prompt && prompt->requestId == requestId && prompt->actor == actor &&
        samePrompt(*prompt, choicePrompt_) && validPicks(*prompt, picks)) {
        const auto names = picks.empty() ? std::string("跳过") : choiceNames();
        result = service_->submitChoice(requestId, actor, picks);
        if (result.accepted && version == generation_ && (!session_ || !session_->networked()))
            journal::write("【提交卡牌选择】玩家" + std::to_string(actor) + " " + prompt->promptKey + "：" + names);
    }
    if (!result.accepted) handleReject(result.reason);
    if (version != generation_) return;
    if (result.accepted || result.reason == RejectReason::ChoiceMismatch ||
        service_->status() != ServiceStatus::AwaitChoice) closeChoice();
    if (version == generation_) handlePostSubmitStatus();
}

void BattleInteractionLayer::Impl::showRewardWindow() {
    if (rewardHandler_ == nullptr) return;
    if (!battleFinishedNotified_ || !battleVictory_) return;
    if (rewardOpen_) return;

    const auto version = generation_;
    const auto rewards = rewardHandler_->getPendingRewards();
    if (version != generation_) return;
    if (rewards.empty()) return;

    rewards_ = rewards;
    rewardOpen_ = true;
    hoveredRewardId_ = 0;
    inputState_ = InputState::RewardOpen;
    inputEnabled_ = false;

    if (feedback_) feedback_->showRewardWindow(rewards);
    if (version == generation_ && events_) events_->onRewardWindowShown();
}

void BattleInteractionLayer::Impl::closeRewardWindow() {
    if (!rewardOpen_) return;

    const auto version = generation_;
    rewardOpen_ = false;
    if (hoveredRewardId_ != 0 && feedback_) {
        feedback_->setHoveredReward(0);
    }
    if (version != generation_) return;
    rewards_.clear();
    hoveredRewardId_ = 0;

    if (feedback_) feedback_->hideRewardWindow();

    if (version != generation_) return;
    inputState_ = battleFinishedNotified_ ? InputState::Finished
                                          : InputState::Idle;
    refreshInputEnabled();
}

void BattleInteractionLayer::Impl::updateRewardHover(
    const cocos2d::Vec2& world) {
    if (!rewardOpen_ || layout_ == nullptr || feedback_ == nullptr) return;

    const auto id = layout_->hitReward(world);
    const std::uint32_t rewardId = id.value_or(0);
    if (rewardId == hoveredRewardId_) return;

    hoveredRewardId_ = rewardId;
    feedback_->setHoveredReward(rewardId);
}

void BattleInteractionLayer::Impl::onRewardClicked(std::uint32_t rewardId) {
    if (!rewardOpen_ || rewardHandler_ == nullptr) return;
    const auto version = generation_;

    const RewardResult check = rewardHandler_->checkReward(rewardId);
    if (version != generation_) return;
    if (!check.accepted) {
        if (feedback_) feedback_->showRewardReject(check.reason);
        if (version == generation_ && check.reason == RewardRejectReason::RewardExpired) {
            closeRewardWindow();
        }
        return;
    }

    const RewardResult r = rewardHandler_->selectReward(rewardId);
    if (version != generation_) return;
    if (!r.accepted) {
        if (feedback_) feedback_->showRewardReject(r.reason);
        if (version == generation_ && r.reason == RewardRejectReason::RewardExpired) {
            closeRewardWindow();
        }
        return;
    }

    closeRewardWindow();
    if (version == generation_ && events_) events_->onRewardSelected(rewardId);
}

void BattleInteractionLayer::Impl::onRewardSkipClicked() {
    if (!rewardOpen_ || rewardHandler_ == nullptr) return;
    const auto version = generation_;

    const RewardResult r = rewardHandler_->skipReward();
    if (version != generation_) return;
    if (!r.accepted) {
        if (feedback_) feedback_->showRewardReject(r.reason);
        if (version == generation_ && r.reason == RewardRejectReason::RewardExpired) {
            closeRewardWindow();
        }
        return;
    }

    closeRewardWindow();
    if (version == generation_ && events_) events_->onRewardSkipped();
}

}  // namespace spire::battle::ui
