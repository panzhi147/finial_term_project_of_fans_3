#include "run/interaction/RoomJournal.h"
#include "run/interaction/RoomActions.h"
#include "run/rendering/scenes/ShopScene.h"
#include "core/model/ContentDatabase.h"
#include "run/logic/core/model/ShopModel.h"
#include "application/scenes/SceneNavigator.h"
#include "run/rendering/ui/CardNode.h"
#include "run/rendering/ui/DeckViewerOverlay.h"
#include "run/rendering/ui/TopHudBar.h"
#include "global/rendering/ui/UiTheme.h"

USING_NS_CC;

namespace spire {

void ShopScene::bindHover() {
    auto* mouse = EventListenerMouse::create();
    mouse->onMouseMove = [this](EventMouse* e) {
        auto& nav = SceneNavigator::instance();
        if (nav.isSceneTransitioning() || !nav.settings().showHoverTooltip ||
            getChildByName("pause_overlay") || getChildByName("coop_disconnect_overlay")) {
            showDetails(-1);
            return;
        }
        const auto point = shelfLayer_->convertToNodeSpace({e->getCursorX(), e->getCursorY()});
        for (int i = 0; i < static_cast<int>(products_.size()); ++i) {
            if (products_[i].bounds.containsPoint(point)) {
                showDetails(i);
                return;
            }
        }
        showDetails(-1);
    };
    mouse->onMouseDown = [this](EventMouse*) { showDetails(-1); };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouse, this);
}


void ShopScene::buyCard(RunState& run, ShopInventory& shop, int i) {
    if (run.isMultiplayer()) {
        GameCommand cmd;
        cmd.type = CoopCommandType::ShopAction;
        cmd.choiceId = "buy_card";
        cmd.slotIndex = i;
        SceneNavigator::instance().submitGameCommand(cmd);
    } else if (ShopModel::buyCard(run, shop, i)) {
        const auto& item = shop.cards[i];
        rooms::recordResult(run, "【商店】玩家1 购买卡牌：" + item.card.displayName() +
                            "（" + std::to_string(item.price) + " 金币）");
        msgLabel_->setString("购买成功！卡牌已加入牌组。");
        SceneNavigator::instance().saveRun();
        rebuildShelf();
    } else {
        journal::write("【操作失败】商店：金币不足");
        msgLabel_->setString("金币不足！");
    }
}

void ShopScene::buyRelic(RunState& run, ShopInventory& shop, int i, const RelicDef* rdef) {
    if (run.isMultiplayer()) {
        GameCommand cmd;
        cmd.type = CoopCommandType::ShopAction;
        cmd.choiceId = "buy_relic";
        cmd.slotIndex = i;
        SceneNavigator::instance().submitGameCommand(cmd);
    } else if (ShopModel::buyRelic(run, shop, i)) {
        const auto& item = shop.relics[i];
        rooms::recordResult(run, "【商店】玩家1 购买遗物：" + rooms::relicName(item.relicId) +
                            "（" + std::to_string(item.price) + " 金币）");
        msgLabel_->setString(std::string("购得遗物：") + (rdef ? rdef->name : ""));
        SceneNavigator::instance().saveRun();
        rebuildShelf();
    } else {
        journal::write("【操作失败】商店：金币不足");
        msgLabel_->setString("金币不足！");
    }
}

void ShopScene::buyPotion(RunState& run, ShopInventory& shop, int i, const PotionDef* pdef) {
    if (run.isMultiplayer()) {
        GameCommand cmd;
        cmd.type = CoopCommandType::ShopAction;
        cmd.choiceId = "buy_potion";
        cmd.slotIndex = i;
        SceneNavigator::instance().submitGameCommand(cmd);
    } else if (ShopModel::buyPotion(run, shop, i)) {
        const auto& item = shop.potions[i];
        rooms::recordResult(run, "【商店】玩家1 购买药水：" + rooms::potionName(item.potionId) +
                            "（" + std::to_string(item.price) + " 金币）");
        msgLabel_->setString(std::string("购得药水：") + (pdef ? pdef->name : ""));
        SceneNavigator::instance().saveRun();
        rebuildShelf();
    } else {
        journal::write("【操作失败】商店：金币不足或药水栏已满");
        msgLabel_->setString("金币不足或药水栏已满！");
    }
}

void ShopScene::removeCard(RunState& run, ShopInventory& shop, int remCost) {
    if (shop.removalUsedThisShop) return;
    if (run.localPlayer().gold < remCost) {
        journal::write("【操作失败】商店：金币不足以删除卡牌");
        msgLabel_->setString("金币不足以删除卡牌！");
        return;
    }
    auto* ov = DeckViewerOverlay::create(
        "选择要从牌组永久移除的卡牌",
        run.localDeck(),
        DeckViewerMode::PickToRemove,
        [this, &run, &shop](CardInstanceId uid) {
            const auto* card = run.findPlayerDeckCard(run.localPlayerId(), uid);
            const auto name = card ? card->displayName() : std::to_string(uid.value());
            if (run.isMultiplayer()) {
                GameCommand cmd;
                cmd.type = CoopCommandType::ShopAction;
                cmd.choiceId = "remove_card";
                cmd.cardUid = uid;
                SceneNavigator::instance().submitGameCommand(cmd);
            } else if (ShopModel::removeCard(run, shop, uid)) {
                rooms::recordResult(run, "【商店】玩家1 移除卡牌：" + name);
                msgLabel_->setString("已永久移除选定卡牌！");
                SceneNavigator::instance().saveRun();
                rebuildShelf();
            } else {
                journal::write("【操作失败】移除卡牌：" + name);
            }
        });
    ov->setName("modal_overlay");
    addChild(ov, 35);
}

} // namespace spire
