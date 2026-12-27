#include "run/interaction/RoomActions.h"
#include <algorithm>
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

Scene* ShopScene::createScene() {
    return ShopScene::create();
}

bool ShopScene::init() {
    if (!Scene::init()) return false;

    auto& run = SceneNavigator::instance().run();

    auto* bg = UiTheme::makeSpriteOrFallback("images/bg/bg_shop.png", Size(1280, 720), Color4B(24, 18, 32, 255));
    bg->setPosition(Vec2(640.0f, 360.0f));
    addChild(bg, 0);

    auto* rug = UiTheme::makeSpriteOrFallback("images/ui/shop_rug.png", Size(980, 520), Color4B(92, 26, 36, 240));
    rug->setPosition(Vec2(640.0f, 350.0f));
    addChild(rug, 1);

    hudBar_ = TopHudBar::create(run);
    hudBar_->setOnDeckClicked([this, &run]() {
        auto* ov = DeckViewerOverlay::create("当前牌组", run.localDeck());
        ov->setName("modal_overlay");
        addChild(ov, 30);
    });
    addChild(hudBar_, 20);

    msgLabel_ = UiTheme::makeLabel("“欢迎光临，看看这些好货吧……”", 20.0f, theme::kGoldText);
    msgLabel_->setPosition(Vec2(640.0f, 622.0f));
    addChild(msgLabel_, 4);

    shelfLayer_ = Node::create();
    addChild(shelfLayer_, 5);

    auto* leaveBtn = UiTheme::makeButton(run.isMultiplayer() ? "准备离开" : "离开商店", Size(240.0f, 46.0f), [] { rooms::leave(SceneNavigator::instance()); }, false, 17.5f);
    leaveBtn->setPosition(Vec2(1110.0f, 60.0f));
    addChild(leaveBtn, 6);

    Label* coopStatusLbl = nullptr;
    if (run.isMultiplayer()) {
        coopStatusLbl = UiTheme::makeLabel("", 14.0f, theme::kCreamText, TextHAlignment::LEFT, 760.0f);
        coopStatusLbl->setAnchorPoint(Vec2(0.0f, 0.5f));
        coopStatusLbl->setPosition(Vec2(180.0f, 60.0f));
        addChild(coopStatusLbl, 6);

        auto updateLeaveAndRoster = [&run, leaveBtn, coopStatusLbl]() {
            const bool meReady = run.isPlayerRoomReady(run.localPlayerId());
            const std::string prog = std::to_string(run.roomReadyCount()) + "/" + std::to_string(run.requiredRoomReadyCount());
            if (auto* lbl = dynamic_cast<Label*>(leaveBtn->getChildByName("btn_label"))) {
                lbl->setString(meReady ? ("等待队友 (" + prog + ") · 取消") : ("准备离开 (" + prog + ")"));
            }
            if (coopStatusLbl) {
                std::string txt = "独立商店 · ";
                for (const Player* p : run.partyPlayers()) {
                    if (!p) continue;
                    txt += p->name() + (run.offline(p->uid) ? "[离线] " : run.isPlayerRoomReady(p->uid) ? "[已准备] " : "[逛店] ");
                }
                coopStatusLbl->setString(txt);
            }
        };
        updateLeaveAndRoster();

        SceneNavigator::instance().setOnCoopStateUpdated([this, updateLeaveAndRoster]() {
            rebuildShelf();
            updateLeaveAndRoster();
        });
        rooms::watchNotice(msgLabel_);
    }

    rebuildShelf();
    bindHover();
    return true;
}

void ShopScene::onExit() {
    showDetails(-1);
    Scene::onExit();
}

void ShopScene::showDetails(int index) {
    if (index == hovered_) return;
    hovered_ = index;
    if (details_) {
        details_->removeFromParent();
        details_ = nullptr;
    }
    if (index < 0) return;
    const auto& item = products_.at(index);
    constexpr float width = 314.f;
    auto* body = UiTheme::makeLabel(item.effect, 18.f, theme::kCreamText, TextHAlignment::LEFT, width - 36);
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    const float extraH = 72.f;
#else
    const float extraH = 0.f;
#endif
    const float height = std::clamp(body->getContentSize().height + 96.f + extraH, 142.f + extraH, 350.f + extraH);
    auto* panel = UiTheme::makePanel({width, height});
    panel->setName("ShopDetails");
    // Scale9Sprite and labels have no touch listeners.
    const float right = item.bounds.getMaxX() + 12;
    const float left = right + width <= theme::kDesignW - 10 ? right : item.bounds.getMinX() - width - 12;
    panel->setPosition({std::clamp(left, 10.f, theme::kDesignW - width - 10) + width/2,
                        std::clamp(item.bounds.getMidY(), height/2 + 10, theme::kDesignH - height/2 - 10)});
    addChild(panel, 15);
    details_ = panel;
    auto label = [panel](Label* text, float y, float h) {
        text->setDimensions(278.f, h);
        text->setOverflow(Label::Overflow::SHRINK);
        text->setAnchorPoint({0,1});
        text->setHorizontalAlignment(TextHAlignment::LEFT);
        text->setPosition({18,y});
        panel->addChild(text, 1);
    };
    label(UiTheme::makeLabel(item.name, 21, theme::kGoldText), height-14, 28);
    label(UiTheme::makeLabel(item.category, 16, theme::kBlueText), height-45, 24);
    label(body, height-76, height-90-extraH);
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    auto* hint = UiTheme::makeLabel("再次点击商品或点击下方按钮购买", 13.f, theme::kMutedText);
    hint->setPosition({width * 0.5f, 62.f});
    panel->addChild(hint, 2);
    auto* buyBtn = UiTheme::makeButton(
        item.affordable ? ("购买 (" + std::to_string(item.price) + " G)") : "金币不足",
        Size(210.f, 40.f),
        [this, index]() { purchaseProduct(index); },
        item.affordable, 16.5f);
    buyBtn->setPosition({width * 0.5f, 30.f});
    buyBtn->setEnabled(item.affordable);
    if (!item.affordable) buyBtn->setOpacity(135);
    panel->addChild(buyBtn, 3);
#endif
}

void ShopScene::rebuildShelf() {
    selectedProduct_ = -1;
    showDetails(-1);
    products_.clear();
    shelfLayer_->removeAllChildren();
    auto& run = SceneNavigator::instance().run();
    auto& shop = run.localShop();
    hudBar_->refresh();

    // 7 Cards across top shelf
    const float cardScale = 0.50f;
    for (int i = 0; i < static_cast<int>(shop.cards.size()); ++i) {
        const auto& sc = shop.cards[static_cast<std::size_t>(i)];
        if (!run.canReceiveOfferedCard(run.localPlayerId(), sc.card.defId)) continue;
        const float x = 230.0f + i * 136.0f;
        const float y = 472.0f;
        if (sc.sold) {
            auto* soldLbl = UiTheme::makeLabel("已售", 18.0f, theme::kMutedText);
            soldLbl->setPosition(Vec2(x, y));
            shelfLayer_->addChild(soldLbl);
            continue;
        }
        auto* cn = CardNode::create(sc.card, -1, -1, run.localPlayer().gold >= sc.price);
        const auto& card = sc.card;
        std::string cost = card.isXCost() ? "X" : std::to_string(card.cost());
        std::string meta = std::string(cardTypeNameCn(card.def()->type)) + "  ·  " + cost + " 能量";
        if (card.starCost() > 0) meta += "  ·  " + std::to_string(card.starCost()) + " 星辰";
        const int prodIdx = static_cast<int>(products_.size());
        products_.push_back({Rect(x-64,y-111,128,201), card.displayName(), meta, card.formatDescription(),
                             ProductTip::Kind::Card, i, sc.price, run.localPlayer().gold >= sc.price, nullptr, nullptr});
        cn->setScale(cardScale);
        cn->setPosition(Vec2(x, y));
        shelfLayer_->addChild(cn, 1);

        if (sc.onSale) {
            auto* sale = UiTheme::makeSpriteOrFallback("images/ui/sale_tag.png", Size(76, 30), Color4B::RED);
            sale->setPosition(Vec2(x + 28.0f, y + 66.0f));
            shelfLayer_->addChild(sale, 3);
            auto* sLbl = UiTheme::makeLabel("5折!", 13.0f, Color3B::WHITE);
            sLbl->setPosition(sale->getPosition());
            shelfLayer_->addChild(sLbl, 4);
        }

        auto* priceLbl = UiTheme::makeLabel(std::to_string(sc.price) + " G", 17.0f,
                                            run.localPlayer().gold >= sc.price ? theme::kGoldText : theme::kRedText);
        priceLbl->setPosition(Vec2(x, y - 98.0f));
        shelfLayer_->addChild(priceLbl, 2);

        auto* btn = ui::Button::create();
        btn->setScale9Enabled(true);
        btn->setContentSize(Size(CardNode::kCardWidth * cardScale, CardNode::kCardHeight * cardScale));
        btn->setPosition(Vec2(x, y));
        btn->addClickEventListener([this, prodIdx](Ref*) { handleProductTap(prodIdx); });
        shelfLayer_->addChild(btn, 5);
    }

    // 3 Relics bottom-left
    for (int i = 0; i < static_cast<int>(shop.relics.size()); ++i) {
        const auto& sr = shop.relics[static_cast<std::size_t>(i)];
        const float x = 250.0f + i * 135.0f;
        const float y = 232.0f;
        if (sr.sold) continue;
        const auto* rdef = ContentDatabase::instance().findRelic(sr.relicId);
        const std::string icon = rdef ? ("images/relics/" + rdef->icon + ".png") : "images/relics/relic_vajra.png";

        auto* btn = ui::Button::create(icon, icon);
        btn->setPosition(Vec2(x, y));
        const int prodIdx = static_cast<int>(products_.size());
        products_.push_back({Rect(x-58,y-78,116,110), rdef ? rdef->name : sr.relicId, "遗物  ·  获得后生效",
                             rdef ? rdef->desc : "",
                             ProductTip::Kind::Relic, i, sr.price, run.localPlayer().gold >= sr.price, rdef, nullptr});
        btn->setScale(1.05f);
        btn->addClickEventListener([this, prodIdx](Ref*) { handleProductTap(prodIdx); });
        shelfLayer_->addChild(btn, 2);

        auto* nameLbl = UiTheme::makeLabel(rdef ? rdef->name : sr.relicId, 14.0f, theme::kCreamText);
        nameLbl->setDimensions(116.0f, 24.0f);
        nameLbl->setHorizontalAlignment(TextHAlignment::CENTER);
        nameLbl->setVerticalAlignment(TextVAlignment::CENTER);
        nameLbl->setOverflow(Label::Overflow::SHRINK);
        nameLbl->setPosition(Vec2(x, y - 42.0f));
        shelfLayer_->addChild(nameLbl, 2);

        auto* pLbl = UiTheme::makeLabel(std::to_string(sr.price) + " G", 16.0f,
                                        run.localPlayer().gold >= sr.price ? theme::kGoldText : theme::kRedText);
        pLbl->setPosition(Vec2(x, y - 64.0f));
        shelfLayer_->addChild(pLbl, 2);
    }

    // 3 Potions bottom-center
    for (int i = 0; i < static_cast<int>(shop.potions.size()); ++i) {
        const auto& sp = shop.potions[static_cast<std::size_t>(i)];
        const float x = 670.0f + i * 110.0f;
        const float y = 232.0f;
        if (sp.sold) continue;
        const auto* pdef = ContentDatabase::instance().findPotion(sp.potionId);
        const std::string icon = pdef ? ("images/potions/" + pdef->icon + ".png") : "images/potions/potion_fire.png";

        auto* btn = ui::Button::create(icon, icon);
        btn->setPosition(Vec2(x, y));
        const int prodIdx = static_cast<int>(products_.size());
        const char* use = pdef ? (pdef->target == TargetType::None ? "满足条件时自动触发" :
                                  pdef->target == TargetType::SingleEnemy ? "战斗中选择敌人" :
                                  pdef->id == "blood_potion" ? "使用后回复生命" : "战斗中对自己使用")
                               : "战斗中使用";
        products_.push_back({Rect(x-51,y-78,102,110), pdef ? pdef->name : sp.potionId,
                             std::string("药水  ·  ") + use, pdef ? pdef->desc : "",
                             ProductTip::Kind::Potion, i, sp.price, run.localPlayer().gold >= sp.price, nullptr, pdef});
        btn->setScale(0.95f);
        btn->addClickEventListener([this, prodIdx](Ref*) { handleProductTap(prodIdx); });
        shelfLayer_->addChild(btn, 2);

        auto* nLbl = UiTheme::makeLabel(pdef ? pdef->name : sp.potionId, 14.0f, theme::kCreamText);
        nLbl->setDimensions(102.0f, 24.0f);
        nLbl->setHorizontalAlignment(TextHAlignment::CENTER);
        nLbl->setVerticalAlignment(TextVAlignment::CENTER);
        nLbl->setOverflow(Label::Overflow::SHRINK);
        nLbl->setPosition(Vec2(x, y - 42.0f));
        shelfLayer_->addChild(nLbl, 2);

        auto* pLbl = UiTheme::makeLabel(std::to_string(sp.price) + " G", 16.0f,
                                        run.localPlayer().gold >= sp.price ? theme::kGoldText : theme::kRedText);
        pLbl->setPosition(Vec2(x, y - 64.0f));
        shelfLayer_->addChild(pLbl, 2);
    }

    // Card Removal Service bottom-right
    const int remCost = ShopModel::currentRemovalCostForPlayer(run, run.localPlayerId());
    const std::string remText = shop.removalUsedThisShop
                                    ? "本次已删牌"
                                    : ("删牌服务\n" + std::to_string(remCost) + " G");
    auto* remBtn = UiTheme::makeButton(remText, Size(160.0f, 78.0f), [this, &run, &shop, remCost]() { removeCard(run, shop, remCost); }, !shop.removalUsedThisShop, 17.0f);
    remBtn->setPosition(Vec2(1015.0f, 224.0f));
    remBtn->setEnabled(!shop.removalUsedThisShop);
    shelfLayer_->addChild(remBtn, 4);
}

} // namespace spire
