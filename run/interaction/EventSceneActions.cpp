#include "shared/EventLog.h"
#include "run/interaction/RoomActions.h"
#include "run/rendering/scenes/EventScene.h"
#include "run/logic/core/model/EventModel.h"
#include "application/scenes/SceneNavigator.h"
#include "run/rendering/ui/CardAnimEffects.h"
#include "run/rendering/ui/DeckViewerOverlay.h"
#include "run/rendering/ui/TopHudBar.h"
#include "global/rendering/ui/UiTheme.h"

USING_NS_CC;

namespace spire {

void EventScene::finishEvent(RunState& run, TopHudBar* hud, cocos2d::Label* body, cocos2d::Node* choiceContainer, cocos2d::ui::Button* continueBtn, const std::string& summary) {
    hud->refresh();
    choiceContainer->removeAllChildren();
    body->setString(summary);
    continueBtn->setVisible(true);
    run.setEventResolved(true, summary);
    journal::write("【事件】玩家1 结果：" + summary);
    journal::snapshot(run);
    SceneNavigator::instance().saveRun();
}

void EventScene::chooseEvent(RunState& run, const EventChoiceDef& ch, std::function<void(const std::string&)> showFinished) {
    if (run.isMultiplayer()) {
        if (run.hasPlayerResolvedEvent(run.localPlayerId())) return;
        rooms::voteEvent(this, ch, false);
        return;
    }
    const auto res = EventModel::applyChoice(run, ch);
    journal::write("【事件】玩家1 选择选项：" + ch.label);
    if (!run.player().isAlive()) {
        journal::write("【事件】玩家1 结果：" + res.summaryText);
        journal::snapshot(run);
        journal::finish(run);
        SceneNavigator::instance().gotoGameOver(false);
        return;
    }
    if (res.needsCardSelectionForUpgrade) {
        addChild(DeckViewerOverlay::create("选择一张卡牌升级", run.masterDeck(), DeckViewerMode::PickToUpgrade,
                                           [this, &run, showFinished](CardInstanceId uid) {
                                               const CardInstance* prev = run.findMasterDeckCard(uid);
                                               CardInstance beforeCopy = prev ? *prev : CardInstance{};
                                               if (run.upgradeCardInMasterDeck(uid)) {
                                                   const CardInstance* next = run.findMasterDeckCard(uid);
                                                   CardInstance afterCopy = next ? *next : beforeCopy;
                                                   showFinished("选中的卡牌已完成强化升级！");
                                                   if (prev) {
                                                       CardAnimEffects::playCardUpgradeShowcase(
                                                           this, {{beforeCopy, afterCopy}}, nullptr,
                                                           SceneNavigator::instance().settings().fastMode);
                                                   }
                                               }
                                           }),
                 35);
    } else if (res.needsCardSelectionForRemove) {
        addChild(DeckViewerOverlay::create("选择一张卡牌移除", run.masterDeck(), DeckViewerMode::PickToRemove,
                                           [&run, showFinished](CardInstanceId uid) {
                                               run.removeCardFromMasterDeck(uid);
                                               showFinished("选中的卡牌已从牌组永久移除！");
                                           }),
                 35);
    } else if (res.needsCardSelectionForTransform) {
        addChild(DeckViewerOverlay::create("选择一张卡牌蜕变", run.masterDeck(), DeckViewerMode::PickToTransform,
                                           [this, &run, showFinished](CardInstanceId uid) {
                                               const CardInstance* prev = run.findMasterDeckCard(uid);
                                               CardInstance beforeCopy = prev ? *prev : CardInstance{};
                                               std::string newName;
                                               if (run.transformCardInMasterDeck(uid, &newName)) {
                                                   const CardInstance* next = run.findMasterDeckCard(uid);
                                                   CardInstance afterCopy = next ? *next : beforeCopy;
                                                   showFinished("卡牌蜕变为了【" + newName + "】！");
                                                   if (prev) {
                                                       CardAnimEffects::playCardTransformShowcase(
                                                           this, beforeCopy, afterCopy, nullptr,
                                                           SceneNavigator::instance().settings().fastMode);
                                                   }
                                               }
                                           }),
                 35);
    } else {
        showFinished(res.summaryText);
        if (!res.cardChanges.empty()) {
            std::vector<CardShowcasePair> pairs;
            pairs.reserve(res.cardChanges.size());
            for (const auto& cc : res.cardChanges) {
                pairs.push_back(CardShowcasePair{cc.before, cc.after});
            }
            CardAnimEffects::playCardUpgradeShowcase(
                this, pairs, nullptr, SceneNavigator::instance().settings().fastMode);
        }
    }
}

} // namespace spire
