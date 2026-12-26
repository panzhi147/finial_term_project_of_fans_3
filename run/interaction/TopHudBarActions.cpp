#include "run/interaction/RoomJournal.h"
#include "run/rendering/ui/TopHudBar.h"
#include "core/model/ContentDatabase.h"
#include "core/model/Potion.h"
#include "application/scenes/SceneNavigator.h"
#include "global/rendering/ui/UiTheme.h"
#include <algorithm>

USING_NS_CC;

namespace spire {

void TopHudBar::openMap(float x) {
    hidePotionPopup();
    if (onMapClicked_) {
        journal::view("查看地图");
        onMapClicked_();
    } else {
        journal::view("查看地图提示");
        showTooltip("完成当前房间后即可返回地图", x);
    }
}

void TopHudBar::openDeck() {
    hidePotionPopup();
    if (onDeckClicked_) onDeckClicked_();
}

void TopHudBar::openPause() {
    hidePotionPopup();
    if (onPauseClicked_) {
        onPauseClicked_();
    } else {
        SceneNavigator::instance().togglePauseMenu(Director::getInstance()->getRunningScene());
    }
}

void TopHudBar::switchWindowMode() {
    SceneNavigator::instance().toggleFullscreen();
}

void TopHudBar::usePotion(int slot, const PotionDef* def) {
    if (!run_) return;
    const bool combatNow = (run_->phase() == RunPhase::InCombat);
    if (combatNow && onPotionUseRequested_) {
        hidePotionPopup();
        onPotionUseRequested_(slot);
    } else if (!combatNow && PotionExecutor::canUseOutsideCombat(def->id)) {
        if (run_->isMultiplayer()) {
            GameCommand cmd;
            cmd.type = CoopCommandType::UsePotion;
            cmd.slotIndex = slot;
            cmd.targetAlly = run_->localPlayerId();
            SceneNavigator::instance().submitGameCommand(cmd);
            hidePotionPopup();
        } else if (PotionExecutor::useOutsideCombat(*run_, slot)) {
            rooms::recordResult(*run_, "【使用药水】玩家1 " + def->name);
            hidePotionPopup();
            SceneNavigator::instance().saveRun();
            refresh();
        } else {
            journal::write("【操作失败】使用药水：" + def->name);
        }
    }
}

void TopHudBar::discardPotion(int slot) {
    if (!run_) return;
    const auto name = rooms::potionAt(*run_, slot);
    if (run_->isMultiplayer()) {
        GameCommand cmd;
        cmd.type = CoopCommandType::DiscardPotion;
        cmd.slotIndex = slot;
        SceneNavigator::instance().submitGameCommand(cmd);
        hidePotionPopup();
    } else if (run_->discardPotion(slot)) {
        rooms::recordResult(*run_, "【丢弃药水】" + name);
        hidePotionPopup();
        SceneNavigator::instance().saveRun();
        refresh();
        if (onPotionDiscarded_) onPotionDiscarded_();
    } else {
        journal::write("【操作失败】丢弃药水：" + name);
    }
}

void TopHudBar::selectPotion(int i) {
    showPotionPopup(i);
}

void TopHudBar::previousRelics() {
    if (relicPage_ > 0) {
        --relicPage_;
        journal::view("查看遗物：第" + std::to_string(relicPage_ + 1) + "页");
        refresh();
    }
}

void TopHudBar::nextRelics() {
    if (relicPage_ + 1 < relicTotalPages_) {
        ++relicPage_;
        journal::view("查看遗物：第" + std::to_string(relicPage_ + 1) + "页");
        refresh();
    }
}

} // namespace spire
