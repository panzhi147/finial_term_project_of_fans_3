#include "run/interaction/RoomActions.h"
#include "run/rendering/ui/RewardOverlay.h"
#include "core/model/ContentDatabase.h"
#include "application/scenes/SceneNavigator.h"
#include "run/rendering/ui/CardNode.h"
#include "global/rendering/ui/UiTheme.h"
#include <algorithm>

USING_NS_CC;

namespace spire {

RewardOverlay* RewardOverlay::create(RunState& run,
                                     std::function<void()> onProceed,
                                     std::function<void()> onRewardClaimed) {
    auto* ov = new (std::nothrow) RewardOverlay();
    if (ov && ov->init(run, std::move(onProceed), std::move(onRewardClaimed))) {
        ov->autorelease();
        return ov;
    }
    delete ov;
    return nullptr;
}

bool RewardOverlay::init(RunState& run, std::function<void()> onProceed, std::function<void()> onRewardClaimed) {
    if (!Node::init()) return false;
    run_ = &run;
    onProceed_ = std::move(onProceed);
    onRewardClaimed_ = std::move(onRewardClaimed);
    setContentSize(Size(theme::kDesignW, theme::kDesignH));

    // Keep the top 56px HUD bar visible and clickable when the card picker is closed.
    auto* bg = LayerColor::create(Color4B(8, 10, 16, 206), theme::kDesignW, theme::kDesignH - 56.0f);
    bg->setPosition(Vec2(0.0f, 0.0f));
    addChild(bg, 0);

    auto listener = EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(true);
    listener->onTouchBegan = [this](Touch* t, Event*) {
        if (pickerNode_ && pickerNode_->isVisible()) {
            return true;
        }
        return t->getLocation().y < theme::kDesignH - 56.0f;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, bg);
    UiTheme::blockMouseWheelPropagation(bg);

    // Main panel: x=330..950, y=48..640 (strictly below TopHudBar at y=664..720)
    auto* panel = UiTheme::makePanel(Size(620.0f, 592.0f));
    panel->setPosition(Vec2(theme::kDesignW * 0.5f, 344.0f));
    addChild(panel, 1);

    const std::string titleText = run.isMultiplayer()
                                      ? ("联机战利品 · " + std::string(characterNameCn(run.localPlayer().characterClass)) + " (各自领取)")
                                      : "战利品";
    auto* title = UiTheme::makeLabel(titleText, 27.0f, theme::kGoldText);
    title->setDimensions(580.0f, 36.0f);
    title->setHorizontalAlignment(TextHAlignment::CENTER);
    title->setVerticalAlignment(TextVAlignment::CENTER);
    title->setOverflow(Label::Overflow::SHRINK);
    title->setPosition(Vec2(theme::kDesignW * 0.5f, 608.0f));
    addChild(title, 2);

    contentNode_ = Node::create();
    addChild(contentNode_, 3);

    hintLabel_ = UiTheme::makeLabel("", 14.5f, theme::kGoldText, TextHAlignment::CENTER, 560.0f);
    hintLabel_->setDimensions(560.0f, 26.0f);
    hintLabel_->setVerticalAlignment(TextVAlignment::CENTER);
    hintLabel_->setOverflow(Label::Overflow::SHRINK);
    hintLabel_->setPosition(Vec2(theme::kDesignW * 0.5f, 320.0f));
    addChild(hintLabel_, 3);

    potionBarNode_ = Node::create();
    potionBarNode_->setPosition(Vec2(theme::kDesignW * 0.5f, 249.0f));
    addChild(potionBarNode_, 4);

    pickerNode_ = Node::create();
    pickerNode_->setVisible(false);
    addChild(pickerNode_, 10);

    const std::string proceedTitle = run.isPendingActTransition()
                                         ? (run.currentAct() == 1 ? "前往第二幕 · 城市" : "前往第三幕 · 终幕")
                                         : "继续前进";
    auto* nextBtn = UiTheme::makeButton(proceedTitle, Size(290.0f, 46.0f), [this]() { proceed(); }, true, 18.0f);
    nextBtn->setPosition(Vec2(theme::kDesignW * 0.5f, 108.0f));
    addChild(nextBtn, 4);
    nextBtnLabel_ = dynamic_cast<Label*>(nextBtn->getChildByName("btn_label"));

    if (run.isMultiplayer()) {
        auto* roster = UiTheme::makeLabel("", 13.5f, theme::kCreamText, TextHAlignment::CENTER, 560.0f);
        roster->setName("coop_ready_roster");
        roster->setPosition(Vec2(theme::kDesignW * 0.5f, 166.0f));
        addChild(roster, 4);

        rooms::watchNotice(hintLabel_);
    }

    refresh();
    return true;
}

void RewardOverlay::refresh() {
    if (!run_) return;
    const auto& potions = run_->localPlayer().potions;
    if (selectedPotionSlot_ >= static_cast<int>(potions.size())) {
        selectedPotionSlot_ = -1;
    }

    if (nextBtnLabel_) {
        if (run_->isMultiplayer()) {
            const bool meReady = run_->isPlayerRoomReady(run_->localPlayerId());
            const std::string prog = std::to_string(run_->roomReadyCount()) + "/" + std::to_string(run_->requiredRoomReadyCount());
            nextBtnLabel_->setString(meReady ? ("等待队友 (" + prog + ") · 取消") : ("准备前进 (" + prog + ")"));
            if (auto* roster = dynamic_cast<Label*>(getChildByName("coop_ready_roster"))) {
                std::string txt;
                for (const Player* p : run_->partyPlayers()) {
                    if (!p) continue;
                    if (!txt.empty()) txt += "   ";
                    txt += p->name() + (run_->offline(p->uid) ? " [离线]" : run_->isPlayerRoomReady(p->uid) ? " [已准备]" : " [领取中]");
                }
                roster->setString(txt);
            }
        } else {
            nextBtnLabel_->setString(run_->isPendingActTransition()
                                         ? (run_->currentAct() == 1 ? "前往第二幕 · 城市" : "前往第三幕 · 终幕")
                                         : "继续前进");
        }
    }
    rebuildList();
    rebuildPotionBar();
}

void RewardOverlay::rebuildList() {
    contentNode_->removeAllChildren();
    const PlayerId myId = run_->localPlayerId();
    auto& rw = run_->pendingRewardsForPlayer(myId);

    const bool hasGold = !run_->hasClaimedReward(myId, 0) && rw.gold > 0;
    const bool hasRelic = !run_->hasClaimedReward(myId, 1) && !rw.relicId.empty();
    const bool hasExtraRelic = !run_->hasClaimedReward(myId, 2) && !rw.extraRelicId.empty();
    const bool hasPotion = !run_->hasClaimedReward(myId, 3) && !rw.potionId.empty();
    const auto cardCount = std::count_if(rw.cardChoices.begin(), rw.cardChoices.end(), [&](const auto& c) {
        return run_->canReceiveOfferedCard(myId, c.defId);
    });
    const bool hasCard = !run_->hasClaimedReward(myId, 4) && cardCount > 0;

    const int itemCount = (hasGold ? 1 : 0) + (hasRelic ? 1 : 0) + (hasExtraRelic ? 1 : 0) +
                          (hasPotion ? 1 : 0) + (hasCard ? 1 : 0);
    const float btnH = (itemCount >= 5) ? 42.0f : 46.0f;
    const float step = (itemCount >= 5) ? 48.0f : 54.0f;
    float y = (itemCount >= 5) ? 560.0f : 556.0f;

    if (hasGold) {
        auto* btn = UiTheme::makeButton("金币 +" + std::to_string(rw.gold), Size(420.0f, btnH), [this]() { takeGold(); }, false, 18.5f);
        btn->setPosition(Vec2(theme::kDesignW * 0.5f, y));
        contentNode_->addChild(btn);
        y -= step;
    }

    if (hasRelic) {
        const auto* rdef = ContentDatabase::instance().findRelic(rw.relicId);
        const std::string label = "遗物：" + (rdef ? rdef->name : rw.relicId);
        auto* btn = UiTheme::makeButton(label, Size(420.0f, btnH), [this]() { takeRelic(); }, true, 18.5f);
        btn->setPosition(Vec2(theme::kDesignW * 0.5f, y));
        contentNode_->addChild(btn);
        y -= step;
    }

    if (hasExtraRelic) {
        const auto* rdef = ContentDatabase::instance().findRelic(rw.extraRelicId);
        const std::string label = "黑星遗物：" + (rdef ? rdef->name : rw.extraRelicId);
        auto* btn = UiTheme::makeButton(label, Size(420.0f, btnH), [this]() { takeExtraRelic(); }, true, 18.5f);
        btn->setPosition(Vec2(theme::kDesignW * 0.5f, y));
        contentNode_->addChild(btn);
        y -= step;
    }

    if (hasPotion) {
        const auto* pdef = ContentDatabase::instance().findPotion(rw.potionId);
        const auto& myP = run_->localPlayer();
        const bool isFull = static_cast<int>(myP.potions.size()) >= myP.maxPotionSlots;
        std::string label = "药水：" + (pdef ? pdef->name : rw.potionId);
        if (isFull) {
            label += " (药水栏已满)";
        }
        auto* btn = UiTheme::makeButton(label, Size(420.0f, btnH), [this]() { takePotion(); }, false, 18.0f);
        btn->setPosition(Vec2(theme::kDesignW * 0.5f, y));
        contentNode_->addChild(btn);
        y -= step;
    }

    if (hasCard) {
        auto* btn = UiTheme::makeButton("将一张卡牌加入牌组 (" + std::to_string(cardCount) + "选1)", Size(420.0f, btnH), [this]() { chooseCard(); }, true, 18.5f);
        btn->setPosition(Vec2(theme::kDesignW * 0.5f, y));
        contentNode_->addChild(btn);
    }

    if (itemCount == 0) {
        auto* emptyLbl = UiTheme::makeLabel("所有战利品已领取完毕", 17.0f, theme::kMutedText);
        emptyLbl->setPosition(Vec2(theme::kDesignW * 0.5f, 455.0f));
        contentNode_->addChild(emptyLbl);
    }
}

void RewardOverlay::rebuildPotionBar() {
    if (!potionBarNode_ || !run_) return;
    potionBarNode_->removeAllChildren();

    const auto& p = run_->localPlayer();
    const int nPot = static_cast<int>(p.potions.size());
    const int maxSlots = std::max(1, p.maxPotionSlots);
    const bool isFull = nPot >= maxSlots;

    // Local coordinates centered around (0, 0) representing world (640, 249), box size 560 x 106
    auto* box = DrawNode::create();
    box->drawSolidRect(Vec2(-280.0f, -53.0f), Vec2(280.0f, 53.0f), Color4F(0.06f, 0.08f, 0.13f, 0.90f));
    box->drawRect(Vec2(-280.0f, -53.0f), Vec2(280.0f, 53.0f),
                  isFull ? Color4F(0.90f, 0.42f, 0.34f, 0.88f) : Color4F(0.62f, 0.52f, 0.32f, 0.78f));
    potionBarNode_->addChild(box, 0);

    const std::string hdrText = "当前药水栏 (" + std::to_string(nPot) + "/" + std::to_string(maxSlots) +
                                ") · 点击已有药水可查看并丢弃";
    auto* hdr = UiTheme::makeLabel(hdrText, 13.5f, isFull ? theme::kRedText : theme::kGoldText);
    hdr->setPosition(Vec2(0.0f, 37.0f));
    potionBarNode_->addChild(hdr, 1);

    const float slotStep = (maxSlots > 6) ? std::min(52.0f, 380.0f / static_cast<float>(maxSlots - 1)) : 52.0f;
    const float startX = -0.5f * static_cast<float>(maxSlots - 1) * slotStep;
    const float slotY = -3.0f;

    for (int i = 0; i < maxSlots; ++i) {
        const float sx = startX + static_cast<float>(i) * slotStep;
        const bool selected = (i == selectedPotionSlot_ && i < nPot);
        auto* socket = DrawNode::create();
        socket->drawSolidCircle(Vec2(sx, slotY), 19.0f, 0.0f, 24, Color4F(0.11f, 0.13f, 0.19f, 0.94f));
        socket->drawCircle(Vec2(sx, slotY), 19.0f, 0.0f, 24, false,
                           selected ? Color4F(1.0f, 0.86f, 0.32f, 1.0f) : Color4F(0.56f, 0.46f, 0.30f, 0.78f));
        if (selected) {
            socket->drawCircle(Vec2(sx, slotY), 22.0f, 0.0f, 24, false, Color4F(1.0f, 0.76f, 0.20f, 0.85f));
        }
        potionBarNode_->addChild(socket, 1);

        if (i < nPot) {
            const auto* pdef = ContentDatabase::instance().findPotion(p.potions[static_cast<std::size_t>(i)].defId);
            const std::string icon = pdef ? ("images/potions/" + pdef->icon + ".png") : "images/potions/potion_fire.png";
            auto* btn = ui::Button::create(icon, icon);
            btn->setScale(0.62f);
            btn->setPosition(Vec2(sx, slotY));
            btn->addClickEventListener([this, i](Ref*) { selectSlot(i); });
            potionBarNode_->addChild(btn, 2);
        }
    }

    const float detailY = -37.0f;
    if (selectedPotionSlot_ >= 0 && selectedPotionSlot_ < nPot) {
        const auto* pdef = ContentDatabase::instance().findPotion(p.potions[static_cast<std::size_t>(selectedPotionSlot_)].defId);
        const std::string desc = pdef ? ("【" + pdef->name + "】" + pdef->desc) : "未知药水";
        auto* detailLbl = UiTheme::makeLabel(desc, 13.0f, theme::kCreamText, TextHAlignment::LEFT, 424.0f);
        detailLbl->setAnchorPoint(Vec2(0.0f, 0.5f));
        detailLbl->setDimensions(424.0f, 28.0f);
        detailLbl->setVerticalAlignment(TextVAlignment::CENTER);
        detailLbl->setOverflow(Label::Overflow::SHRINK);
        detailLbl->setPosition(Vec2(-264.0f, detailY));
        potionBarNode_->addChild(detailLbl, 2);

        const int slotToDiscard = selectedPotionSlot_;
        auto* discardBtn = UiTheme::makeButton("丢弃", Size(92.0f, 30.0f), [this, slotToDiscard]() { discardPotion(slotToDiscard); }, false, 14.5f);
        discardBtn->setPosition(Vec2(220.0f, detailY));
        potionBarNode_->addChild(discardBtn, 3);
    } else {
        const std::string msg = p.potions.empty() ? "药水栏空，可直接领取药水" : "点击上方药水图标可查看效果或丢弃";
        auto* tip = UiTheme::makeLabel(msg, 12.5f, theme::kMutedText);
        tip->setPosition(Vec2(0.0f, detailY));
        potionBarNode_->addChild(tip, 2);
    }
}

void RewardOverlay::showCardPicker() {
    pickerNode_->removeAllChildren();
    pickerNode_->setVisible(true);

    auto* shade = LayerColor::create(Color4B(6, 8, 12, 236), theme::kDesignW, theme::kDesignH);
    pickerNode_->addChild(shade, 0);

    auto* hdr = UiTheme::makeLabel("选择一张牌加入你的牌组", 30.0f, theme::kGoldText);
    hdr->setPosition(Vec2(theme::kDesignW * 0.5f, 610.0f));
    pickerNode_->addChild(hdr, 2);

    const auto& choices = run_->pendingRewardsForPlayer(run_->localPlayerId()).cardChoices;
    const float spacing = 290.0f;
    // Preserve authoritative indices when filtering stale offers.
    std::vector<int> visible;
    for (int i = 0; i < static_cast<int>(choices.size()); ++i)
        if (run_->canReceiveOfferedCard(run_->localPlayerId(), choices[i].defId)) visible.push_back(i);
    const float startX = theme::kDesignW * 0.5f - (static_cast<float>(visible.size()) - 1) * 0.5f * spacing;
    for (std::size_t pos = 0; pos < visible.size(); ++pos) {
        const int i = visible[pos];
        const float x = startX + pos * spacing;
        const auto& card = choices[static_cast<std::size_t>(i)];
        auto* cn = CardNode::create(card, -1, -1, true);
        cn->setPosition(Vec2(x, 370.0f));
        cn->setScale(0.95f);
        pickerNode_->addChild(cn, 2);

        auto* pick = ui::Button::create();
        pick->setScale9Enabled(true);
        pick->setContentSize(Size(CardNode::kCardWidth * 0.95f, CardNode::kCardHeight * 0.95f));
        pick->setPosition(Vec2(x, 370.0f));
        pick->addClickEventListener([this, card, i](Ref*) { takeCard(card, i); });
        pickerNode_->addChild(pick, 3);
    }

    auto* skipBtn = UiTheme::makeButton("跳过", Size(160.0f, 46.0f), [this]() { skipCard(); }, false, 20.0f);
    skipBtn->setPosition(Vec2(theme::kDesignW * 0.5f, 110.0f));
    pickerNode_->addChild(skipBtn, 3);
}

} // namespace spire
