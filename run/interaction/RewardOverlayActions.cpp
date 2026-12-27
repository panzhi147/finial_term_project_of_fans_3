#include "run/interaction/RoomJournal.h"
#include "run/interaction/RoomActions.h"
#include "run/rendering/ui/RewardOverlay.h"
#include "core/model/ContentDatabase.h"
#include "application/scenes/SceneNavigator.h"
#include "run/rendering/ui/CardNode.h"
#include "global/rendering/ui/UiTheme.h"
#include <algorithm>

USING_NS_CC;

namespace spire {

void RewardOverlay::proceed() {
    if (run_->isMultiplayer()) {
        rooms::leave(SceneNavigator::instance());
    } else if (onProceed_) {
        onProceed_();
    }
}

void RewardOverlay::takeGold() {
    if (run_->isMultiplayer()) {
        GameCommand cmd;
        cmd.type = CoopCommandType::ClaimReward;
        cmd.choiceId = "gold";
        SceneNavigator::instance().submitGameCommand(cmd);
    } else {
        auto& r = run_->pendingRewards();
        run_->player().gold += r.gold;
        run_->stats().goldEarned += r.gold;
        r.goldClaimed = true;
        rooms::recordResult(*run_, "【领取奖励】玩家1 金币 +" + std::to_string(r.gold));
        if (hintLabel_) hintLabel_->setString("");
        if (onRewardClaimed_) onRewardClaimed_();
        refresh();
    }
}

void RewardOverlay::takeRelic() {
    if (run_->isMultiplayer()) {
        GameCommand cmd;
        cmd.type = CoopCommandType::ClaimReward;
        cmd.choiceId = "relic";
        SceneNavigator::instance().submitGameCommand(cmd);
    } else {
        auto& r = run_->pendingRewards();
        run_->grantRelic(r.relicId);
        r.relicClaimed = true;
        rooms::recordResult(*run_, "【领取奖励】玩家1 遗物：" + rooms::relicName(r.relicId));
        if (hintLabel_) hintLabel_->setString("");
        if (onRewardClaimed_) onRewardClaimed_();
        refresh();
    }
}

void RewardOverlay::takeExtraRelic() {
    if (run_->isMultiplayer()) {
        GameCommand cmd;
        cmd.type = CoopCommandType::ClaimReward;
        cmd.choiceId = "extra_relic";
        SceneNavigator::instance().submitGameCommand(cmd);
    } else {
        auto& r = run_->pendingRewards();
        run_->grantRelic(r.extraRelicId);
        r.extraRelicClaimed = true;
        rooms::recordResult(*run_, "【领取奖励】玩家1 遗物：" + rooms::relicName(r.extraRelicId));
        if (hintLabel_) hintLabel_->setString("");
        if (onRewardClaimed_) onRewardClaimed_();
        refresh();
    }
}

void RewardOverlay::takePotion() {
    const auto& curP = run_->localPlayer();
    if (static_cast<int>(curP.potions.size()) >= curP.maxPotionSlots) {
        journal::write("【操作失败】领取药水失败：药水栏已满");
        if (hintLabel_) {
            hintLabel_->setString("药水栏已满 (" + std::to_string(curP.potions.size()) + "/" +
                                  std::to_string(curP.maxPotionSlots) + ")！请点击下方药水并「丢弃」后再领取");
            hintLabel_->setColor(theme::kRedText);
        }
        if (selectedPotionSlot_ < 0 && !curP.potions.empty()) {
            selectedPotionSlot_ = 0;
            rebuildPotionBar();
        }
        if (potionBarNode_) {
            potionBarNode_->stopActionByTag(9401);
            potionBarNode_->setScale(1.0f);
            auto* pulse = Sequence::create(
                ScaleTo::create(0.08f, 1.045f),
                ScaleTo::create(0.10f, 1.0f),
                nullptr);
            pulse->setTag(9401);
            potionBarNode_->runAction(pulse);
        }
        return;
    }
    if (run_->isMultiplayer()) {
        GameCommand cmd;
        cmd.type = CoopCommandType::ClaimReward;
        cmd.choiceId = "potion";
        SceneNavigator::instance().submitGameCommand(cmd);
        if (hintLabel_) hintLabel_->setString("");
    } else {
        auto& r = run_->pendingRewards();
        if (run_->grantPotion(r.potionId)) {
            r.potionClaimed = true;
            rooms::recordResult(*run_, "【领取奖励】玩家1 药水：" + rooms::potionName(r.potionId));
            if (hintLabel_) {
                hintLabel_->setString("已获得新药水！");
                hintLabel_->setColor(theme::kGreenText);
            }
            if (onRewardClaimed_) onRewardClaimed_();
            refresh();
        } else {
            journal::write("【操作失败】领取药水：" + rooms::potionName(r.potionId));
        }
    }
}

void RewardOverlay::chooseCard() {
    journal::view("查看卡牌奖励");
    showCardPicker();
}

void RewardOverlay::selectSlot(int i) {
    selectedPotionSlot_ = (selectedPotionSlot_ == i) ? -1 : i;
    const auto name = rooms::potionAt(*run_, i);
    journal::write((selectedPotionSlot_ < 0 ? "【取消选中】" : "【选中药水】") + name);
    if (selectedPotionSlot_ >= 0) journal::view("查看药水说明：" + name);
    else journal::view("关闭药水说明");
    rebuildPotionBar();
}

void RewardOverlay::discardPotion(int slotToDiscard) {
    if (!run_) return;
    const auto name = rooms::potionAt(*run_, slotToDiscard);
    if (run_->isMultiplayer()) {
        GameCommand cmd;
        cmd.type = CoopCommandType::DiscardPotion;
        cmd.slotIndex = slotToDiscard;
        SceneNavigator::instance().submitGameCommand(cmd);
        selectedPotionSlot_ = -1;
        if (hintLabel_) {
            hintLabel_->setString("正在丢弃药水...");
            hintLabel_->setColor(theme::kGoldText);
        }
    } else if (run_->discardPotion(slotToDiscard)) {
        rooms::recordResult(*run_, "【丢弃药水】" + name);
        selectedPotionSlot_ = -1;
        if (hintLabel_) {
            hintLabel_->setString("已丢弃药水，现在可以领取新药水！");
            hintLabel_->setColor(theme::kGreenText);
        }
        if (onRewardClaimed_) onRewardClaimed_();
        refresh();
    } else {
        journal::write("【操作失败】丢弃药水：" + name);
    }
}

void RewardOverlay::takeCard(const CardInstance& card, int i) {
    const auto pid = run_->localPlayerId();
    const auto& offers = run_->localRewards().cardChoices;
    if (i < 0 || static_cast<std::size_t>(i) >= offers.size() ||
        offers[i].defId != card.defId || !run_->canReceiveOfferedCard(pid, card.defId)) {
        journal::write("【操作失败】卡牌奖励不可领取");
        return;
    }
    if (run_->isMultiplayer()) {
        GameCommand cmd;
        cmd.type = CoopCommandType::ClaimReward;
        cmd.choiceId = "card";
        cmd.slotIndex = i;
        SceneNavigator::instance().submitGameCommand(cmd);
        pickerNode_->setVisible(false);
    } else {
        const auto name = card.displayName();
        if (!run_->claimCardReward(pid, i)) {
            journal::write("【操作失败】领取卡牌：" + name);
            return;
        }
        rooms::recordResult(*run_, "【领取奖励】玩家1 卡牌：" + name);
        pickerNode_->setVisible(false);
        if (hintLabel_) hintLabel_->setString("");
        if (onRewardClaimed_) onRewardClaimed_();
        refresh();
    }
}

void RewardOverlay::skipCard() {
    journal::write("【奖励】跳过卡牌选择");
    pickerNode_->setVisible(false);
}

} // namespace spire
