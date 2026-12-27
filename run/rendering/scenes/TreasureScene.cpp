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

Scene* TreasureScene::createScene() {
    return TreasureScene::create();
}

bool TreasureScene::init() {
    if (!Scene::init()) return false;

    auto& run = SceneNavigator::instance().run();

    auto* bg = UiTheme::makeSpriteOrFallback("images/bg/bg_combat.png", Size(1280, 720), Color4B(20, 22, 32, 255));
    bg->setPosition(Vec2(640.0f, 360.0f));
    addChild(bg, 0);

    auto* hud = TopHudBar::create(run);
    hud->setOnDeckClicked([this, &run]() {
        addChild(DeckViewerOverlay::create("当前牌组", run.localDeck()), 30);
    });
    hud->setOnPotionDiscarded([this]() {
        if (auto* ov = dynamic_cast<RewardOverlay*>(getChildByName("modal_overlay"))) {
            ov->refresh();
        }
    });
    addChild(hud, 20);

    auto* title = UiTheme::makeLabel(run.isMultiplayer() ? "古代宝箱 · 共享遗物池 (先选先得·锁定)" : "古代宝箱", 32.0f, theme::kGoldText);
    title->setPosition(Vec2(640.0f, 595.0f));
    addChild(title, 2);

    if (run.isMultiplayer()) {
        auto* poolLayer = Node::create();
        addChild(poolLayer, 6);

        auto* subHint = UiTheme::makeLabel("所有玩家共享以下遗物池：每位玩家只能选定 1 个，选定后不可更改，且不可选择已被队友选走的遗物。",
                                           16.0f, theme::kCreamText, TextHAlignment::CENTER, 980.0f);
        subHint->setPosition(Vec2(640.0f, 542.0f));
        addChild(subHint, 3);

        auto* goldBtn = UiTheme::makeButton("领取金币", Size(230.0f, 46.0f), [&run]() { takeGold(run); }, false, 17.5f);
        goldBtn->setPosition(Vec2(480.0f, 118.0f));
        addChild(goldBtn, 6);

        auto* readyBtn = UiTheme::makeButton("准备前进", Size(260.0f, 48.0f), [] { rooms::leave(SceneNavigator::instance()); }, true, 18.0f);
        readyBtn->setPosition(Vec2(790.0f, 118.0f));
        addChild(readyBtn, 6);

        auto* rosterLbl = UiTheme::makeLabel("", 14.5f, theme::kCreamText, TextHAlignment::CENTER, 960.0f);
        rosterLbl->setPosition(Vec2(640.0f, 62.0f));
        addChild(rosterLbl, 6);

        auto rebuildCoopPool = [&run, hud, poolLayer, goldBtn, readyBtn, rosterLbl]() {
            if (hud) hud->refresh();
            poolLayer->removeAllChildren();
            const PlayerId myId = run.localPlayerId();
            const auto& draft = run.treasureDraft();
            const auto& offered = draft.offeredRelics();
            const bool meClaimed = draft.hasPlayerClaimed(myId);

            const int count = static_cast<int>(offered.size());
            const float cardW = 204.0f;
            const float cardH = 270.0f;
            const float spacing = std::min(226.0f, 1120.0f / static_cast<float>(std::max(1, count)));
            const float startX = 640.0f - (count - 1) * 0.5f * spacing;

            for (int i = 0; i < count; ++i) {
                const float x = startX + i * spacing;
                const float y = 345.0f;
                const std::string& rid = offered[static_cast<std::size_t>(i)];
                const auto* rdef = ContentDatabase::instance().findRelic(rid);
                const PlayerId owner = draft.ownerOfSlot(i);
                const bool takenByMe = (owner == myId);
                const bool takenByOther = owner.isValid() && !takenByMe;
                const bool canPick = !owner.isValid() && !meClaimed;

                auto* frame = DrawNode::create();
                const Color4F fill = takenByMe ? Color4F(0.08f, 0.22f, 0.14f, 0.94f)
                                   : (takenByOther ? Color4F(0.10f, 0.10f, 0.14f, 0.80f)
                                                   : Color4F(0.09f, 0.11f, 0.19f, 0.94f));
                const Color4F border = takenByMe ? Color4F(0.32f, 0.90f, 0.48f, 0.96f)
                                     : (takenByOther ? Color4F(0.45f, 0.45f, 0.50f, 0.70f)
                                                     : (canPick ? Color4F(0.92f, 0.74f, 0.30f, 0.95f)
                                                                : Color4F(0.45f, 0.42f, 0.38f, 0.70f)));
                frame->drawSolidRect(Vec2(x - cardW * 0.5f, y - cardH * 0.5f), Vec2(x + cardW * 0.5f, y + cardH * 0.5f), fill);
                frame->drawRect(Vec2(x - cardW * 0.5f, y - cardH * 0.5f), Vec2(x + cardW * 0.5f, y + cardH * 0.5f), border);
                poolLayer->addChild(frame, 0);

                const std::string iconPath = rdef ? ("images/relics/" + rdef->icon + ".png") : "images/relics/relic_vajra.png";
                auto* icon = UiTheme::makeSpriteOrFallback(iconPath, Size(72, 72), Color4B::YELLOW);
                icon->setScale(1.12f);
                icon->setPosition(Vec2(x, y + 72.0f));
                if (takenByOther) icon->setOpacity(120);
                poolLayer->addChild(icon, 1);

                auto* nameLbl = UiTheme::makeLabel(rdef ? rdef->name : rid, 17.5f,
                                                   takenByOther ? theme::kMutedText : theme::kGoldText);
                nameLbl->setDimensions(cardW - 20.0f, 26.0f);
                nameLbl->setHorizontalAlignment(TextHAlignment::CENTER);
                nameLbl->setOverflow(Label::Overflow::SHRINK);
                nameLbl->setPosition(Vec2(x, y + 18.0f));
                poolLayer->addChild(nameLbl, 1);

                auto* descLbl = UiTheme::makeLabel(rdef ? rdef->desc : "", 12.5f,
                                                   takenByOther ? theme::kMutedText : theme::kCreamText,
                                                   TextHAlignment::CENTER, cardW - 24.0f);
                descLbl->setDimensions(cardW - 24.0f, 76.0f);
                descLbl->setVerticalAlignment(TextVAlignment::CENTER);
                descLbl->setOverflow(Label::Overflow::SHRINK);
                descLbl->setPosition(Vec2(x, y - 34.0f));
                poolLayer->addChild(descLbl, 1);

                std::string btnText = "选择此遗物";
                if (takenByMe) {
                    btnText = "[已选定]";
                } else if (takenByOther) {
                    const Player* op = run.findPlayerById(owner);
                    btnText = "已被 " + (op ? op->name() : "队友") + " 选走";
                } else if (meClaimed) {
                    btnText = "不可更改";
                }
                auto* pickBtn = UiTheme::makeButton(btnText, Size(cardW - 24.0f, 40.0f), [i]() {
                    rooms::selectTreasure(i);
                }, canPick, 14.0f);
                pickBtn->setPosition(Vec2(x, y - 102.0f));
                pickBtn->setEnabled(canPick);
                if (!canPick) pickBtn->setOpacity(takenByMe ? 235 : 135);
                poolLayer->addChild(pickBtn, 2);
            }

            const auto& myRw = run.pendingRewardsForPlayer(myId);
            const bool canGold = (!run.hasClaimedReward(myId, 0) && myRw.gold > 0);
            goldBtn->setVisible(canGold);
            if (auto* gl = dynamic_cast<Label*>(goldBtn->getChildByName("btn_label"))) {
                gl->setString("领取金币 +" + std::to_string(myRw.gold));
            }

            const bool meReady = run.isPlayerRoomReady(myId);
            const std::string prog = std::to_string(run.roomReadyCount()) + "/" + std::to_string(run.requiredRoomReadyCount());
            readyBtn->setEnabled(meClaimed);
            readyBtn->setOpacity(meClaimed ? 255 : 130);
            if (auto* rl = dynamic_cast<Label*>(readyBtn->getChildByName("btn_label"))) {
                if (!meClaimed) rl->setString("请先选择遗物");
                else rl->setString(meReady ? ("等待队友 (" + prog + ") · 取消") : ("准备前进 (" + prog + ")"));
            }

            std::string roster;
            for (const Player* p : run.partyPlayers()) {
                if (!p) continue;
                if (!roster.empty()) roster += "   |   ";
                roster += p->name();
                if (run.offline(p->uid)) roster += " [离线]";
                else if (run.isPlayerRoomReady(p->uid)) roster += " [已准备]";
                else if (draft.hasPlayerClaimed(p->uid)) roster += " [已选遗物]";
                else roster += " [选择中]";
            }
            rosterLbl->setString(roster);
        };

        rebuildCoopPool();
        SceneNavigator::instance().setOnCoopStateUpdated(rebuildCoopPool);
        auto* noticeLbl = UiTheme::makeLabel("", 14.0f, theme::kRedText, TextHAlignment::CENTER, 920.0f);
        noticeLbl->setPosition(Vec2(640.0f, 88.0f));
        addChild(noticeLbl, 6);
        rooms::watchNotice(noticeLbl);
        return true;
    }

    opened_ = run.isTreasureOpened();
    const std::string initialChest = opened_ ? "images/ui/chest_open.png" : "images/ui/chest_closed.png";
    auto* chestBtn = ui::Button::create(initialChest, initialChest);
    chestBtn->setPosition(Vec2(640.0f, 340.0f));
    chestBtn->setScale(1.3f);
    addChild(chestBtn, 3);

    auto* hint = UiTheme::makeLabel("点击宝箱开启宝藏", 20.0f, theme::kCreamText);
    hint->setPosition(Vec2(640.0f, 185.0f));
    hint->setVisible(!opened_);
    addChild(hint, 3);

    auto openRewardModal = [this, &run, hud]() { openReward(run, hud); };

    if (opened_) {
        openRewardModal();
    }

    chestBtn->addClickEventListener([this, &run, hud, chestBtn, hint, openRewardModal](Ref*) { openChest(run, hud, chestBtn, hint, openRewardModal); });

    return true;
}

} // namespace spire
