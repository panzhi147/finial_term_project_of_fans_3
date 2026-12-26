#include "shared/EventLog.h"
#include "run/interaction/RoomActions.h"
#include "run/rendering/scenes/NeowScene.h"
#include "run/logic/core/model/EventModel.h"
#include "application/scenes/SceneNavigator.h"
#include "run/rendering/ui/CardAnimEffects.h"
#include "run/rendering/ui/DeckViewerOverlay.h"
#include "run/rendering/ui/TopHudBar.h"
#include "global/rendering/ui/UiTheme.h"

USING_NS_CC;

namespace spire {

void NeowScene::chooseBlessing(RunState& run, TopHudBar* hud, const EventChoiceDef& ch, std::function<void()> refreshCoop) {
    if (run.isMultiplayer()) {
        rooms::voteEvent(this, ch, true);
        refreshCoop();
        return;
    }
    const auto res = EventModel::applyChoice(run, ch);
    journal::write("【涅奥】选择祝福：" + ch.label + "；结果：" + res.summaryText);
    hud->refresh();
    if (res.needsCardSelectionForUpgrade) {
        auto* ov = DeckViewerOverlay::create(
            "选择一张牌进行升级",
            run.masterDeck(),
            DeckViewerMode::PickToUpgrade,
            [this, &run, hud](CardInstanceId uid) {
                const CardInstance* prev = run.findMasterDeckCard(uid);
                CardInstance beforeCopy = prev ? *prev : CardInstance{};
                run.upgradeCardInMasterDeck(uid);
                const CardInstance* next = run.findMasterDeckCard(uid);
                CardInstance afterCopy = next ? *next : beforeCopy;
                hud->refresh();
                if (prev) {
                    CardAnimEffects::playCardUpgradeShowcase(
                        this,
                        {{beforeCopy, afterCopy}},
                        [&run]() {
                            run.completeNeowAndOpenMap();
                            SceneNavigator::instance().gotoMap();
                        },
                        SceneNavigator::instance().settings().fastMode);
                } else {
                    run.completeNeowAndOpenMap();
                    SceneNavigator::instance().gotoMap();
                }
            });
        addChild(ov, 35);
    } else {
        run.completeNeowAndOpenMap();
        SceneNavigator::instance().gotoMap();
    }
}

} // namespace spire
