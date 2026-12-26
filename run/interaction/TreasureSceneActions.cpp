#include "shared/EventLog.h"
#include "run/interaction/RoomActions.h"
#include "run/rendering/scenes/TreasureScene.h"
#include "core/model/ContentDatabase.h"
#include "application/scenes/SceneNavigator.h"
#include "run/rendering/ui/DeckViewerOverlay.h"
#include "run/rendering/ui/RewardOverlay.h"
#include "run/rendering/ui/TopHudBar.h"
#include "global/rendering/ui/UiTheme.h"

USING_NS_CC;

namespace spire {

void TreasureScene::takeGold(RunState& run) {
    GameCommand cmd;
    cmd.type = CoopCommandType::ClaimReward;
    cmd.choiceId = "gold";
    SceneNavigator::instance().submitGameCommand(cmd);
}

void TreasureScene::openReward(RunState& run, TopHudBar* hud) {
    if (auto* old = getChildByName("modal_overlay")) old->removeFromParent();
    journal::view("查看奖励");
    auto* ov = RewardOverlay::create(
        run,
        [] { rooms::leave(SceneNavigator::instance()); },
        [hud]() {
            if (hud) hud->refresh();
            SceneNavigator::instance().saveRun();
        });
    ov->setName("modal_overlay");
    addChild(ov, 40);
    if (run.isMultiplayer()) {
        SceneNavigator::instance().setOnCoopStateUpdated([ov, hud]() {
            if (hud) hud->refresh();
            if (ov) ov->refresh();
        });
    }
}

void TreasureScene::openChest(RunState& run, TopHudBar* hud, cocos2d::ui::Button* chestBtn, cocos2d::Label* hint, std::function<void()> openRewardModal) {
    if (opened_) return;
    opened_ = true;
    run.setTreasureOpened(true);
    if (!run.isMultiplayer()) {
        journal::write("【宝箱】玩家1 开启宝箱");
        journal::snapshot(run);
    }
    chestBtn->loadTextures("images/ui/chest_open.png", "images/ui/chest_open.png");
    hint->setVisible(false);
    SceneNavigator::instance().saveRun();
    openRewardModal();
    hud->refresh();
}

} // namespace spire
