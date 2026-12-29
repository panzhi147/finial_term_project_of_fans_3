#include "shared/EventLog.h"
#include "run/interaction/RoomActions.h"
#include "run/rendering/scenes/RestScene.h"
#include "application/scenes/SceneNavigator.h"
#include "run/rendering/ui/CardAnimEffects.h"
#include "run/rendering/ui/DeckViewerOverlay.h"
#include "run/rendering/ui/TopHudBar.h"
#include "global/rendering/ui/UiTheme.h"

USING_NS_CC;

namespace spire {

void RestScene::rest(int healAmt, bool isCoop) {
    if (actionTaken_) return;
    if (isCoop) {
        GameCommand cmd;
        cmd.type = CoopCommandType::RestHeal;
        SceneNavigator::instance().submitGameCommand(cmd);
    } else {
        auto& run = SceneNavigator::instance().run();
        const int hp = run.player().hp();
        run.applyRestHeal();
        journal::write("【休息】玩家1 休息回复 " + std::to_string(run.player().hp() - hp) + " 点生命");
        markDoneUi("你安稳地休息了一会儿，回复了 " + std::to_string(healAmt) + " 点生命！");
    }
}

void RestScene::smith(bool isCoop) {
    if (actionTaken_) return;
    auto* ov = DeckViewerOverlay::create(
        "选择一张卡牌进行锻造升级",
        SceneNavigator::instance().run().localDeck(),
        DeckViewerMode::PickToUpgrade,
        [this, isCoop](CardInstanceId uid) {
            if (actionTaken_) return;
            if (isCoop) {
                GameCommand cmd;
                cmd.type = CoopCommandType::RestSmith;
                cmd.cardUid = uid;
                SceneNavigator::instance().submitGameCommand(cmd);
                return;
            }
            auto& r = SceneNavigator::instance().run();
            const CardInstance* beforePtr = r.findMasterDeckCard(uid);
            CardInstance beforeCopy = beforePtr ? *beforePtr : CardInstance{};
            if (r.upgradeCardInMasterDeck(uid)) {
                const CardInstance* afterPtr = r.findMasterDeckCard(uid);
                CardInstance afterCopy = afterPtr ? *afterPtr : beforeCopy;
                journal::write("【休息】玩家1 锻造升级：" + afterCopy.displayName());
                markDoneUi("铁锤落下，卡牌已完成强化升级！");
                if (beforePtr) {
                    CardAnimEffects::playCardUpgradeShowcase(
                        this, {{beforeCopy, afterCopy}}, nullptr, SceneNavigator::instance().settings().fastMode);
                }
            }
        });
    ov->setName("modal_overlay");
    addChild(ov, 35);
}

void RestScene::healAlly(std::shared_ptr<PlayerId> targetAllyId) {
    if (actionTaken_ || !targetAllyId->isValid()) return;
    GameCommand cmd;
    cmd.type = CoopCommandType::RestMendAlly;
    cmd.targetAlly = *targetAllyId;
    SceneNavigator::instance().submitGameCommand(cmd);
}

void RestScene::recordRest() {
    SceneNavigator::instance().run().setRestActionTaken(true);
    journal::snapshot(SceneNavigator::instance().run());
    SceneNavigator::instance().saveRun();
}

} // namespace spire
