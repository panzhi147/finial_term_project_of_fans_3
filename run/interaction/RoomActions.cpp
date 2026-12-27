#include "shared/EventLog.h"
#include "run/interaction/RoomActions.h"
#include "run/rendering/ui/DeckViewerOverlay.h"
#include <algorithm>
#include "run/logic/core/model/EventModel.h"
#include "ui/CocosGUI.h"
#include "application/scenes/SceneNavigator.h"
namespace spire::rooms {
void watchNotice(cocos2d::Label* label) {
    if (!label) return;
    auto& nav = SceneNavigator::instance();
    // The listener belongs to the label, so replacing its scene cancels it.
    label->schedule([label, &nav, last = nav.coopNoticeSeq()](float) mutable {
        if (nav.isSceneTransitioning() || last == nav.coopNoticeSeq()) return;
        last = nav.coopNoticeSeq();
        label->setColor({244, 112, 104});
        label->setString(nav.coopNoticeText());
    }, "coop_notice");
}

void rewardClaimed() {
    SceneNavigator::instance().saveRun();
}

bool selectNode(SceneNavigator& nav, MapNodeId id) {
    auto& run = nav.run();
    if (run.phase() != RunPhase::MapScreen) return false;
    auto reachable = run.map().reachableNextNodes(run.currentNodeId());
    if (std::find(reachable.begin(), reachable.end(), id) == reachable.end()) return false;
    if (run.isMultiplayer()) {
        const auto& votes = run.mapVote().votes();
        auto mine = votes.find(run.localPlayerId().value());
        GameCommand cmd;
        cmd.type = CoopCommandType::VoteMapNode;
        cmd.mapNodeId = mine != votes.end() && mine->second == id ? MapNodeId::invalid() : id;
        return nav.submitGameCommand(cmd);
    }
    if (!run.enterMapNode(id)) {
        journal::write("【操作失败】进入节点 #" + std::to_string(id.value()));
        return false;
    }
    journal::write("【地图】选择节点：第" + std::to_string(run.currentFloor()) + "层 " +
                   roomTypeNameCn(run.currentRoomType()) + " (#" + std::to_string(id.value()) + ")");
    nav.enterCurrentRoom();
    return true;
}

void leave(SceneNavigator& nav) {
    auto& run = nav.run();
    if (run.isMultiplayer()) {
        GameCommand cmd;
        cmd.type = CoopCommandType::RoomReady;
        cmd.readyFlag = !run.isPlayerRoomReady(run.localPlayerId());
        nav.submitGameCommand(cmd);
        return;
    }
    journal::write("【继续前进】玩家1");
    run.completeNonCombatRoomAndOpenMap();
    nav.gotoMap();
}

void selectTreasure(int slot) {
    GameCommand cmd;
    cmd.type = CoopCommandType::TreasurePickRelic;
    cmd.slotIndex = slot;
    SceneNavigator::instance().submitGameCommand(cmd);
}

void bindChoices(cocos2d::Node* container, const EventDef& event,
                 std::function<void(const EventChoiceDef&)> choose) {
    auto& run = SceneNavigator::instance().run();
    for (const auto& ch : event.choices) {
        auto* tile = static_cast<cocos2d::ui::Layout*>(container->getChildByName(ch.id));
        const bool enabled = EventModel::isChoiceAvailableForPlayer(run, run.localPlayerId(), ch);
        tile->setTouchEnabled(enabled);
        tile->setCascadeOpacityEnabled(true);
        if (!enabled) tile->setOpacity(120);
        if (enabled) {
            tile->addTouchEventListener([tile](cocos2d::Ref*, cocos2d::ui::Widget::TouchEventType type) {
                if (type == cocos2d::ui::Widget::TouchEventType::BEGAN) tile->setOpacity(205);
                else if (type == cocos2d::ui::Widget::TouchEventType::ENDED ||
                         type == cocos2d::ui::Widget::TouchEventType::CANCELED) tile->setOpacity(255);
            });
        }
        tile->addClickEventListener([choose, ch](cocos2d::Ref*) { choose(ch); });
    }
}

void voteEvent(cocos2d::Node* parent, const EventChoiceDef& choice, bool blessing) {
    auto submit = [id = choice.id, blessing](CardInstanceId uid) {
        GameCommand cmd;
        cmd.type = blessing ? CoopCommandType::CompleteNeow : CoopCommandType::VoteEventChoice;
        cmd.choiceId = id;
        cmd.cardUid = uid;
        SceneNavigator::instance().submitGameCommand(cmd);
    };
    auto pick = [&](const char* title, DeckViewerMode mode) {
        journal::write((blessing ? "【涅奥】选择祝福：" : "【事件】选择选项：") + choice.label);
        auto& run = SceneNavigator::instance().run();
        parent->addChild(DeckViewerOverlay::create(title, run.localDeck(), mode, submit), 35);
    };
    auto effect = [&](const char* name) { return choice.effect.rfind(name, 0) == 0; };
    if (effect("upgrade_card")) pick("选择一张卡牌升级", DeckViewerMode::PickToUpgrade);
    else if (effect("remove_card") || effect("pay_gold_remove"))
        pick("选择一张卡牌移除", DeckViewerMode::PickToRemove);
    else if (effect("transform_card")) pick("选择一张卡牌蜕变", DeckViewerMode::PickToTransform);
    else submit(CardInstanceId::invalid());
}
}
