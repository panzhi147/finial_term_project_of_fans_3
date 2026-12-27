#include "shared/EventLog.h"
#include "run/rendering/ui/TopHudBar.h"
#include "core/model/ContentDatabase.h"
#include "core/model/Potion.h"
#include "application/scenes/SceneNavigator.h"
#include "global/rendering/ui/UiTheme.h"
#include <algorithm>

USING_NS_CC;

namespace spire {

TopHudBar* TopHudBar::create(RunState& run) {
    auto* bar = new (std::nothrow) TopHudBar();
    if (bar && bar->init(run)) {
        bar->autorelease();
        return bar;
    }
    delete bar;
    return nullptr;
}

bool TopHudBar::init(RunState& run) {
    if (!Node::init()) return false;
    run_ = &run;
    setContentSize(Size(theme::kDesignW, 56.0f));
    setPosition(Vec2(0.0f, theme::kDesignH - 56.0f));

    auto* bg = DrawNode::create();
    bg->drawSolidRect(Vec2::ZERO, Vec2(theme::kDesignW, 56.0f), Color4F(0.06f, 0.07f, 0.11f, 0.94f));
    bg->drawSolidRect(Vec2(0.0f, 32.0f), Vec2(theme::kDesignW, 56.0f), Color4F(0.11f, 0.12f, 0.17f, 0.42f));
    bg->drawLine(Vec2(0.0f, 1.0f), Vec2(theme::kDesignW, 1.0f), Color4F(0.72f, 0.58f, 0.34f, 0.90f));
    bg->drawLine(Vec2(0.0f, 55.0f), Vec2(theme::kDesignW, 55.0f), Color4F(0.28f, 0.30f, 0.38f, 0.65f));
    for (float divX : {302.0f, 448.0f, 590.0f, 940.0f}) {
        bg->drawLine(Vec2(divX, 11.0f), Vec2(divX, 45.0f), Color4F(0.55f, 0.46f, 0.30f, 0.42f));
    }
    addChild(bg, 0);

    auto* title = UiTheme::makeLabel(characterNameCn(run_->localPlayer().characterClass), 18.0f, theme::kGoldText);
    title->setAnchorPoint(Vec2(0.0f, 0.5f));
    title->setDimensions(104.0f, 28.0f);
    title->setVerticalAlignment(TextVAlignment::CENTER);
    title->setOverflow(Label::Overflow::SHRINK);
    title->setPosition(Vec2(14.0f, 28.0f));
    addChild(title, 1);

    auto* heart = UiTheme::makeSpriteOrFallback("images/ui/ui_heart.png", Size(28, 28), Color4B::RED);
    heart->setScale(0.72f);
    heart->setPosition(Vec2(126.0f, 28.0f));
    addChild(heart, 1);

    hpLabel_ = UiTheme::makeLabel("80/80", 18.0f, theme::kRedText);
    hpLabel_->setAnchorPoint(Vec2(0.0f, 0.5f));
    hpLabel_->setPosition(Vec2(144.0f, 28.0f));
    addChild(hpLabel_, 1);

    auto* coin = UiTheme::makeSpriteOrFallback("images/ui/ui_gold.png", Size(28, 28), Color4B::YELLOW);
    coin->setScale(0.72f);
    coin->setPosition(Vec2(228.0f, 28.0f));
    addChild(coin, 1);

    goldLabel_ = UiTheme::makeLabel("99", 18.0f, theme::kGoldText);
    goldLabel_->setAnchorPoint(Vec2(0.0f, 0.5f));
    goldLabel_->setPosition(Vec2(246.0f, 28.0f));
    addChild(goldLabel_, 1);

    floorLabel_ = UiTheme::makeLabel("第一幕 · 第0层", 16.5f, theme::kCreamText);
    floorLabel_->setAnchorPoint(Vec2(0.0f, 0.5f));
    floorLabel_->setDimensions(132.0f, 28.0f);
    floorLabel_->setVerticalAlignment(TextVAlignment::CENTER);
    floorLabel_->setOverflow(Label::Overflow::SHRINK);
    floorLabel_->setPosition(Vec2(312.0f, 28.0f));
    addChild(floorLabel_, 1);

    potionRow_ = Node::create();
    potionRow_->setPosition(Vec2(476.0f, 28.0f));
    addChild(potionRow_, 2);

    relicRow_ = Node::create();
    relicRow_->setPosition(Vec2(0.0f, 28.0f));
    addChild(relicRow_, 2);

#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    auto* mapBtn = UiTheme::makeButton("地图", Size(78.0f, 40.0f), [this]() { openMap(996.f); }, false, 16.0f);
    mapBtn->setPosition(Vec2(996.0f, 28.0f));
    addChild(mapBtn, 2);

    auto* deckBtn = UiTheme::makeButton("牌组", Size(108.0f, 40.0f), [this]() { openDeck(); }, true, 16.0f);
    deckBtn->setPosition(Vec2(1100.0f, 28.0f));
    addChild(deckBtn, 2);
    deckCountLabel_ = dynamic_cast<Label*>(deckBtn->getChildByName("btn_label"));

    auto* pauseBtn = UiTheme::makeButton("暂停", Size(84.0f, 40.0f), [this]() { openPause(); }, false, 16.0f);
    pauseBtn->setPosition(Vec2(1214.0f, 28.0f));
    addChild(pauseBtn, 2);
#else
    auto* mapBtn = UiTheme::makeButton("地图", Size(64.0f, 36.0f), [this]() { openMap(980.f); }, false, 15.5f);
    mapBtn->setPosition(Vec2(980.0f, 28.0f));
    addChild(mapBtn, 2);

    auto* deckBtn = UiTheme::makeButton("牌组", Size(92.0f, 36.0f), [this]() { openDeck(); }, true, 15.5f);
    deckBtn->setPosition(Vec2(1064.0f, 28.0f));
    addChild(deckBtn, 2);
    deckCountLabel_ = dynamic_cast<Label*>(deckBtn->getChildByName("btn_label"));

    auto* fsBtn = UiTheme::makeButton(SceneNavigator::instance().isFullscreen() ? "窗口" : "全屏", Size(64.0f, 36.0f), [this]() { switchWindowMode(); }, false, 15.5f);
    fsBtn->setPosition(Vec2(1148.0f, 28.0f));
    addChild(fsBtn, 2);
    fullscreenLabel_ = dynamic_cast<Label*>(fsBtn->getChildByName("btn_label"));

    auto* pauseBtn = UiTheme::makeButton("暂停", Size(72.0f, 36.0f), [this]() { openPause(); }, false, 15.5f);
    pauseBtn->setPosition(Vec2(1226.0f, 28.0f));
    addChild(pauseBtn, 2);

    auto* resizeListener = EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED, [this](EventCustom*) {
        if (fullscreenLabel_) {
            fullscreenLabel_->setString(SceneNavigator::instance().isFullscreen() ? "窗口" : "全屏");
        }
    });
    _eventDispatcher->addEventListenerWithSceneGraphPriority(resizeListener, this);

    auto* wheelListener = EventListenerMouse::create();
    wheelListener->onMouseScroll = [this](EventMouse* e) {
        if (relicTotalPages_ <= 1) return;
        const Vec2 p = e->getLocationInView();
        if (p.x >= 590.0f && p.x <= 940.0f && p.y >= theme::kDesignH - 56.0f && p.y <= theme::kDesignH) {
            const float delta = e->getScrollY();
            if (delta < 0.0f && relicPage_ + 1 < relicTotalPages_) {
                ++relicPage_;
                refresh();
                e->stopPropagation();
            } else if (delta > 0.0f && relicPage_ > 0) {
                --relicPage_;
                refresh();
                e->stopPropagation();
            }
        }
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(wheelListener, this);
#endif

    tooltipBox_ = Node::create();
    tooltipBox_->setPosition(Vec2(640.0f, -34.0f));
    tooltipBox_->setVisible(false);
    addChild(tooltipBox_, 20);
    tooltipPanel_ = UiTheme::makePanel(Size(420.0f, 48.0f));
    tooltipBox_->addChild(tooltipPanel_, 0);
    tooltipLabel_ = UiTheme::makeLabel("", 14.5f, theme::kCreamText, TextHAlignment::CENTER, 400.0f);
    tooltipBox_->addChild(tooltipLabel_, 1);

    potionPopup_ = Node::create();
    potionPopup_->setVisible(false);
    addChild(potionPopup_, 25);

    auto* dismissTouch = EventListenerTouchOneByOne::create();
    dismissTouch->setSwallowTouches(false);
    dismissTouch->onTouchBegan = [this](Touch* t, Event*) {
        if (!potionPopup_ || !potionPopup_->isVisible()) return false;
        const Vec2 world = t->getLocation();
        const Vec2 inBar = convertToNodeSpace(world);
        if (potionRow_ && Rect(450.0f, 0.0f, 175.0f, 56.0f).containsPoint(inBar)) return false;
        if (potionPopup_->getChildrenCount() > 0) {
            const Vec2 inPopup = potionPopup_->convertToNodeSpace(world);
            if (auto* panel = potionPopup_->getChildren().at(0)) {
                const Size sz = panel->getContentSize();
                if (Rect(-sz.width * 0.5f, -sz.height * 0.5f, sz.width, sz.height).containsPoint(inPopup)) {
                    return false;
                }
            }
        }
        hidePotionPopup();
        return false;
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(dismissTouch, this);

    refresh();
    return true;
}

float TopHudBar::potionSlotStep() const {
    if (!run_) return 42.0f;
    const int maxSlots = run_->localPlayer().maxPotionSlots;
    return (maxSlots > 3) ? std::min(42.0f, 108.0f / static_cast<float>(std::max(1, maxSlots - 1))) : 42.0f;
}

Vec2 TopHudBar::potionSlotWorldPos(int slot) const {
    return Vec2(476.0f + static_cast<float>(slot) * potionSlotStep(), theme::kDesignH - 28.0f);
}

void TopHudBar::showTooltip(const std::string& text, float worldX) {
    if (!tooltipBox_ || !tooltipPanel_ || !tooltipLabel_) return;
    hidePotionPopup();
    tooltipLabel_->setString(text);
    const Size tsz = tooltipLabel_->getContentSize();
    const float pw = std::clamp(tsz.width + 36.0f, 240.0f, 464.0f);
    const float ph = std::max(44.0f, tsz.height + 22.0f);
    tooltipPanel_->setContentSize(Size(pw, ph));
    const float clampedX = std::clamp(worldX, pw * 0.5f + 16.0f, theme::kDesignW - pw * 0.5f - 16.0f);
    tooltipBox_->setPosition(Vec2(clampedX, -ph * 0.5f - 8.0f));
    tooltipBox_->setVisible(true);
    tooltipBox_->stopAllActions();
    tooltipBox_->runAction(Sequence::create(DelayTime::create(2.6f), Hide::create(), nullptr));
}

void TopHudBar::hidePotionPopup() {
    if (potionPopup_ && potionPopup_->isVisible()) journal::view("关闭药水说明");
    openPotionSlot_ = -1;
    if (potionPopup_) {
        potionPopup_->setVisible(false);
        potionPopup_->removeAllChildren();
    }
}

void TopHudBar::showPotionPopup(int slot) {
    if (!run_ || !potionPopup_) return;
    const auto& potions = run_->localPlayer().potions;
    if (slot < 0 || slot >= static_cast<int>(potions.size())) {
        hidePotionPopup();
        return;
    }
    if (openPotionSlot_ == slot && potionPopup_->isVisible()) {
        hidePotionPopup();
        return;
    }

    const auto* def = ContentDatabase::instance().findPotion(potions[static_cast<std::size_t>(slot)].defId);
    if (!def) {
        hidePotionPopup();
        return;
    }

    if (tooltipBox_) tooltipBox_->setVisible(false);
    openPotionSlot_ = slot;
    potionPopup_->removeAllChildren();
    journal::view("查看药水说明：" + def->name);
    potionPopup_->setVisible(true);

    constexpr float kBoxW = 290.0f;
    constexpr float kPadX = 16.0f;
    constexpr float kTextW = kBoxW - 2.0f * kPadX;

    std::string rarityStr = "普通药水";
    if (def->rarity == PotionRarity::Uncommon) rarityStr = "罕见药水";
    else if (def->rarity == PotionRarity::Rare) rarityStr = "稀有药水";

    auto* nameLbl = UiTheme::makeLabel(def->name, 17.5f, theme::kGoldText);
    nameLbl->setAnchorPoint(Vec2(0.0f, 1.0f));
    nameLbl->setDimensions(170.0f, 24.0f);
    nameLbl->setVerticalAlignment(TextVAlignment::CENTER);
    nameLbl->setOverflow(Label::Overflow::SHRINK);

    auto* rarLbl = UiTheme::makeLabel(rarityStr, 12.5f, theme::kMutedText);
    rarLbl->setAnchorPoint(Vec2(1.0f, 1.0f));

    auto* descLbl = UiTheme::makeLabel(def->desc, 14.5f, theme::kCreamText, TextHAlignment::LEFT, kTextW);
    descLbl->setAnchorPoint(Vec2(0.5f, 1.0f));

    const float descH = std::max(28.0f, descLbl->getContentSize().height);
    const float kBoxH = 14.0f + 26.0f + 8.0f + descH + 14.0f + 36.0f + 14.0f;

    auto* panel = UiTheme::makePanel(Size(kBoxW, kBoxH));
    potionPopup_->addChild(panel, 0);

    nameLbl->setPosition(Vec2(-kBoxW * 0.5f + kPadX, kBoxH * 0.5f - 14.0f));
    potionPopup_->addChild(nameLbl, 2);
    rarLbl->setPosition(Vec2(kBoxW * 0.5f - kPadX, kBoxH * 0.5f - 17.0f));
    potionPopup_->addChild(rarLbl, 2);

    descLbl->setPosition(Vec2(0.0f, kBoxH * 0.5f - 46.0f));
    potionPopup_->addChild(descLbl, 2);

    const float btnY = -kBoxH * 0.5f + 32.0f;
    const bool inCombat = (run_->phase() == RunPhase::InCombat);
    const bool passive = (def->target == TargetType::None);
    const bool usableNow = !passive && (inCombat || PotionExecutor::canUseOutsideCombat(def->id));
    std::string useLabel = "使用";
    if (passive) useLabel = "被动生效";
    else if (!inCombat && !PotionExecutor::canUseOutsideCombat(def->id)) useLabel = "仅限战斗";

    auto* useBtn = UiTheme::makeButton(useLabel, Size(134.0f, 36.0f), [this, slot, def]() { usePotion(slot, def); }, usableNow, 15.0f);
    useBtn->setPosition(Vec2(-52.0f, btnY));
    useBtn->setEnabled(usableNow);
    if (!usableNow) useBtn->setOpacity(135);
    potionPopup_->addChild(useBtn, 3);

    auto* discardBtn = UiTheme::makeButton("丢弃", Size(94.0f, 36.0f), [this, slot]() { discardPotion(slot); }, false, 15.0f);
    discardBtn->setPosition(Vec2(76.0f, btnY));
    potionPopup_->addChild(discardBtn, 3);

    const float slotX = std::clamp(potionSlotWorldPos(slot).x, kBoxW * 0.5f + 16.0f, theme::kDesignW - kBoxW * 0.5f - 16.0f);
    potionPopup_->setPosition(Vec2(slotX, -kBoxH * 0.5f - 8.0f));
}

void TopHudBar::refresh() {
    if (!run_) return;
    const auto& p = run_->localPlayer();
    hpLabel_->setString(std::to_string(p.hp()) + "/" + std::to_string(p.maxHp()));
    goldLabel_->setString(std::to_string(p.gold));
    floorLabel_->setString(std::string(actNameCn(run_->currentAct())) + " · 第" + std::to_string(run_->currentFloor()) + "层");
    if (deckCountLabel_) {
        deckCountLabel_->setString("牌组(" + std::to_string(run_->localDeck().size()) + ")");
    }
    if (openPotionSlot_ >= static_cast<int>(p.potions.size())) {
        hidePotionPopup();
    }

    potionRow_->removeAllChildren();
    const float potStep = potionSlotStep();
    for (int i = 0; i < p.maxPotionSlots; ++i) {
        const float x = i * potStep;
        auto* socket = DrawNode::create();
        socket->drawSolidCircle(Vec2(x, 0.0f), 16.5f, 0.0f, 24, Color4F(0.11f, 0.13f, 0.19f, 0.92f));
        socket->drawCircle(Vec2(x, 0.0f), 16.5f, 0.0f, 24, false, Color4F(0.56f, 0.46f, 0.30f, 0.78f));
        potionRow_->addChild(socket, 0);

        if (i < static_cast<int>(p.potions.size())) {
            const auto* pdef = ContentDatabase::instance().findPotion(p.potions[static_cast<std::size_t>(i)].defId);
            const std::string icon = pdef ? ("images/potions/" + pdef->icon + ".png") : "images/potions/potion_fire.png";
            auto* btn = ui::Button::create(icon, icon);
            btn->setScale(0.56f);
            btn->setPosition(Vec2(x, 0.0f));
            btn->addClickEventListener([this, i](Ref*) { selectPotion(i); });
            potionRow_->addChild(btn, 1);
        }
    }

    relicRow_->removeAllChildren();
    const int nRelics = static_cast<int>(p.relics.size());
    const CombatEngine* ce = run_->combat();

    auto addRelicIcon = [&](const RelicInstance& r, float rx) {
        const auto* rdef = ContentDatabase::instance().findRelic(r.defId);
        const std::string icon = rdef ? ("images/relics/" + rdef->icon + ".png") : "images/relics/relic_burning_blood.png";
        const bool isChokerInCombat = (r.defId == "velvet_choker" && ce != nullptr);
        const int chokerPlayed = isChokerInCombat ? ce->cardsPlayedThisTurn(p.uid) : 0;

        auto* btn = ui::Button::create(icon, icon);
        btn->setScale(0.56f);
        btn->setPosition(Vec2(rx, 0.0f));
        btn->addClickEventListener([this, rdef, rx, isChokerInCombat, chokerPlayed](Ref*) {
            if (!rdef) return;
            journal::view("查看遗物说明：" + rdef->name);
            std::string tip = rdef->name + ": " + rdef->desc;
            if (isChokerInCombat) {
                tip += " (本回合已出 " + std::to_string(chokerPlayed) + "/6 张)";
            }
            showTooltip(tip, rx);
        });
        relicRow_->addChild(btn, 1);

        if (isChokerInCombat) {
            auto* cnt = UiTheme::makeLabel(std::to_string(chokerPlayed) + "/6", 11.5f,
                                           chokerPlayed >= 6 ? theme::kRedText : theme::kCreamText);
            cnt->setPosition(Vec2(rx + 9.0f, -13.0f));
            relicRow_->addChild(cnt, 2);
        } else if (r.counter >= 0) {
            auto* cnt = UiTheme::makeLabel(std::to_string(r.counter), 13.0f, theme::kCreamText);
            cnt->setPosition(Vec2(rx + 12.0f, -12.0f));
            relicRow_->addChild(cnt, 2);
        }
    };

    if (nRelics <= 8) {
        relicTotalPages_ = 1;
        relicPage_ = 0;
        for (int i = 0; i < nRelics; ++i) {
            addRelicIcon(p.relics[static_cast<std::size_t>(i)], 612.0f + i * 38.0f);
        }
    } else {
        constexpr int kPerPage = 6;
        relicTotalPages_ = (nRelics + kPerPage - 1) / kPerPage;
        relicPage_ = std::clamp(relicPage_, 0, relicTotalPages_ - 1);

        const bool canPrev = (relicPage_ > 0);
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
        const Size pagerSize(32.0f, 36.0f);
#else
        const Size pagerSize(26.0f, 30.0f);
#endif
        auto* prevBtn = UiTheme::makeButton("<", pagerSize, [this]() { previousRelics(); }, false, 15.0f);
        prevBtn->setPosition(Vec2(609.0f, 0.0f));
        prevBtn->setEnabled(canPrev);
        if (!canPrev) prevBtn->setOpacity(115);
        relicRow_->addChild(prevBtn, 3);

        const int start = relicPage_ * kPerPage;
        const int end = std::min(nRelics, start + kPerPage);
        for (int idx = start; idx < end; ++idx) {
            const float rx = 644.0f + static_cast<float>(idx - start) * 38.0f;
            addRelicIcon(p.relics[static_cast<std::size_t>(idx)], rx);
        }

        const bool canNext = (relicPage_ + 1 < relicTotalPages_);
        auto* nextBtn = UiTheme::makeButton(">", pagerSize, [this]() { nextRelics(); }, false, 15.0f);
        nextBtn->setPosition(Vec2(870.0f, 0.0f));
        nextBtn->setEnabled(canNext);
        if (!canNext) nextBtn->setOpacity(115);
        relicRow_->addChild(nextBtn, 3);

        auto* pageLbl = UiTheme::makeLabel(std::to_string(relicPage_ + 1) + "/" + std::to_string(relicTotalPages_),
                                           13.0f, theme::kGoldText);
        pageLbl->setDimensions(44.0f, 24.0f);
        pageLbl->setHorizontalAlignment(TextHAlignment::CENTER);
        pageLbl->setVerticalAlignment(TextVAlignment::CENTER);
        pageLbl->setOverflow(Label::Overflow::SHRINK);
        pageLbl->setPosition(Vec2(910.0f, 0.0f));
        relicRow_->addChild(pageLbl, 3);
    }
}

} // namespace spire
