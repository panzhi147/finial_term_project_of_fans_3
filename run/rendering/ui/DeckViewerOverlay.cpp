#include "shared/EventLog.h"
#include "run/rendering/ui/DeckViewerOverlay.h"
#include "run/rendering/ui/CardNode.h"
#include "global/rendering/ui/UiTheme.h"
#include "ui/CocosGUI.h"
#include <algorithm>
#include <memory>
#include <unordered_map>

USING_NS_CC;

namespace spire {

DeckViewerOverlay* DeckViewerOverlay::create(const std::string& title,
                                             const std::vector<CardInstance>& cards,
                                             DeckViewerMode mode,
                                             std::function<void(CardInstanceId)> onPick,
                                             std::function<void()> onClose) {
    auto* ov = new (std::nothrow) DeckViewerOverlay();
    if (ov && ov->init(title, cards, mode, std::move(onPick), std::move(onClose))) {
        ov->autorelease();
        return ov;
    }
    delete ov;
    return nullptr;
}

bool DeckViewerOverlay::init(const std::string& title,
                             const std::vector<CardInstance>& cards,
                             DeckViewerMode mode,
                             std::function<void(CardInstanceId)> onPick,
                             std::function<void()> onClose) {
    if (!Node::init()) return false;
    setName("modal_overlay");
    setContentSize(Size(theme::kDesignW, theme::kDesignH));

    journal::view(title == "当前牌组" ? "查看牌组" : "查看" + title);

    // Modal blocker layer
    auto* blocker = LayerColor::create(Color4B(8, 10, 16, 224), theme::kDesignW, theme::kDesignH);
    addChild(blocker, 0);

    auto listener = EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(true);
    listener->onTouchBegan = [](Touch*, Event*) { return true; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, blocker);
    UiTheme::blockMouseWheelPropagation(blocker);

    auto* titleLbl = UiTheme::makeLabel(title, 30.0f, theme::kGoldText);
    titleLbl->setPosition(Vec2(theme::kDesignW * 0.5f, theme::kDesignH - 46.0f));
    addChild(titleLbl, 2);

    std::vector<CardInstance> shown;
    for (const auto& c : cards) {
        if (mode == DeckViewerMode::PickToUpgrade && !c.canUpgrade()) continue;
        shown.push_back(c);
    }

    auto* scroll = ui::ScrollView::create();
    scroll->setContentSize(Size(1080.0f, 540.0f));
    scroll->setPosition(Vec2(100.0f, 88.0f));
    scroll->setDirection(ui::ScrollView::Direction::VERTICAL);
    scroll->setBounceEnabled(true);
    UiTheme::enableMouseWheelScroll(scroll, 125.0f, true);
    addChild(scroll, 2);

    const int cols = 4;
    const float cardScale = 0.78f;
    const float cellW = 250.0f;
    const float cellH = 295.0f;
    const int rows = std::max(1, (static_cast<int>(shown.size()) + cols - 1) / cols);
    const float innerH = std::max(540.0f, rows * cellH + 30.0f);
    scroll->setInnerContainerSize(Size(1080.0f, innerH));

    for (int i = 0; i < static_cast<int>(shown.size()); ++i) {
        const auto& card = shown[static_cast<std::size_t>(i)];
        const int r = i / cols;
        const int col = i % cols;
        const float x = 160.0f + col * cellW;
        const float y = innerH - 165.0f - r * cellH;

        auto* cn = CardNode::create(card, -1, -1, mode != DeckViewerMode::ViewOnly);
        cn->setScale(cardScale);
        cn->setPosition(Vec2(x, y));
        scroll->addChild(cn, 1);

        if (mode != DeckViewerMode::ViewOnly) {
            auto* pickBtn = ui::Button::create();
            pickBtn->setScale9Enabled(true);
            pickBtn->setContentSize(Size(CardNode::kCardWidth * cardScale, CardNode::kCardHeight * cardScale));
            pickBtn->setPosition(Vec2(x, y));
            const CardInstanceId uid = card.uid;
            const CardInstance cardCopy = card;
            pickBtn->addClickEventListener([this, uid, cardCopy, mode, onPick](Ref*) {
                if (mode == DeckViewerMode::PickToUpgrade || mode == DeckViewerMode::PickToTransform) {
                    showCardConfirmDetail(cardCopy, mode, onPick);
                    return;
                }
                journal::write("选择移除卡牌：" + cardCopy.displayName() + "；");
                auto cb = onPick;
                removeFromParent();
                if (cb) cb(uid);
            });
            scroll->addChild(pickBtn, 2);
        }
    }

    if (shown.empty()) {
        auto* emptyLbl = UiTheme::makeLabel("没有符合条件的卡牌", 24.0f, theme::kMutedText);
        emptyLbl->setPosition(Vec2(540.0f, 270.0f));
        scroll->addChild(emptyLbl, 2);
    }

    auto* closeBtn = UiTheme::makeButton(mode == DeckViewerMode::ViewOnly ? "关闭" : "取消", Size(160.0f, 46.0f), [this, onClose, title]() {
        journal::view(title == "当前牌组" ? "关闭牌组" : "关闭" + title);
        auto cb = onClose;
        removeFromParent();
        if (cb) cb();
    }, false, 20.0f);
    closeBtn->setPosition(Vec2(theme::kDesignW * 0.5f, 44.0f));
    addChild(closeBtn, 3);

    return true;
}

DeckViewerOverlay* DeckViewerOverlay::createCombatChoice(const std::string& title,
                                                         const std::vector<CardInstance>& candidates,
                                                         PickRange range,
                                                         std::function<void(std::vector<CardInstanceId>)> onConfirm) {
    auto* ov = new (std::nothrow) DeckViewerOverlay();
    if (ov && ov->initCombatChoice(title, candidates, range, std::move(onConfirm))) {
        ov->autorelease();
        return ov;
    }
    delete ov;
    return nullptr;
}

bool DeckViewerOverlay::initCombatChoice(const std::string& title,
                                         const std::vector<CardInstance>& candidates,
                                         PickRange range,
                                         std::function<void(std::vector<CardInstanceId>)> onConfirm) {
    if (!Node::init()) return false;
    setName("combat_choice_overlay");
    setContentSize(Size(theme::kDesignW, theme::kDesignH));

    auto* blocker = LayerColor::create(Color4B(8, 10, 16, 228), theme::kDesignW, theme::kDesignH);
    addChild(blocker, 0);

    auto listener = EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(true);
    listener->onTouchBegan = [](Touch*, Event*) { return true; };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, blocker);
    UiTheme::blockMouseWheelPropagation(blocker);

    if (!range.valid() || range.minPick > static_cast<int>(candidates.size())) return false;
    range.maxPick = std::min(range.maxPick, static_cast<int>(candidates.size()));

    auto* titleLbl = UiTheme::makeLabel(title, 28.0f, theme::kGoldText);
    titleLbl->setPosition(Vec2(theme::kDesignW * 0.5f, theme::kDesignH - 42.0f));
    addChild(titleLbl, 2);

    auto* progressLbl = UiTheme::makeLabel("", 18.0f, theme::kCreamText);
    progressLbl->setPosition(Vec2(theme::kDesignW * 0.5f, theme::kDesignH - 76.0f));
    addChild(progressLbl, 2);

    auto* scroll = ui::ScrollView::create();
    scroll->setContentSize(Size(1080.0f, 515.0f));
    scroll->setPosition(Vec2(100.0f, 96.0f));
    scroll->setDirection(ui::ScrollView::Direction::VERTICAL);
    scroll->setBounceEnabled(true);
    UiTheme::enableMouseWheelScroll(scroll, 125.0f, true);
    addChild(scroll, 2);

    struct CardSlotUi {
        CardInstanceId uid;
        CardNode* node = nullptr;
        Node* badge = nullptr;
    };
    struct ChoiceState {
        std::vector<CardInstanceId> selected;
        std::vector<CardSlotUi> slots;
        PickRange range{};
        Label* progress = nullptr;
        ui::Button* confirmBtn = nullptr;
        std::function<void(std::vector<CardInstanceId>)> confirmCb;
    };
    auto state = std::make_shared<ChoiceState>();
    state->range = range;
    state->progress = progressLbl;
    state->confirmCb = std::move(onConfirm);

    const int cols = 4;
    const float cardScale = 0.78f;
    const float cellW = 250.0f;
    const float cellH = 295.0f;
    const int rows = std::max(1, (static_cast<int>(candidates.size()) + cols - 1) / cols);
    const float innerH = std::max(515.0f, rows * cellH + 30.0f);
    scroll->setInnerContainerSize(Size(1080.0f, innerH));

    auto* confirmBtn = UiTheme::makeButton("确认选择", Size(210.0f, 48.0f), [this, state]() {
        if (!state->range.accepts(state->selected.size())) return;
        auto chosen = state->selected;
        auto cb = state->confirmCb;
        removeFromParent();
        if (cb) cb(std::move(chosen));
    }, true, 22.0f);
    confirmBtn->setPosition(Vec2(theme::kDesignW * 0.5f, 46.0f));
    confirmBtn->setName("ChoiceConfirmButton");
    confirmBtn->setEnabled(false);
    confirmBtn->setOpacity(120);
    addChild(confirmBtn, 3);
    state->confirmBtn = confirmBtn;

    auto syncUi = [state]() {
        for (const auto& s : state->slots) {
            const bool isSel = std::find(state->selected.begin(), state->selected.end(), s.uid) != state->selected.end();
            s.node->setHighlighted(isSel);
            if (s.badge) s.badge->setVisible(isSel);
        }
        const int cur = static_cast<int>(state->selected.size());
        const auto limits = state->range;
        std::string count = std::to_string(limits.minPick);
        if (limits.minPick != limits.maxPick) count += "～" + std::to_string(limits.maxPick);
        state->progress->setString("请选择 " + count + " 张牌，已选择 " + std::to_string(cur) + " 张");
        const bool ready = limits.accepts(state->selected.size());
        state->progress->setColor(ready ? theme::kGreenText : theme::kCreamText);
        state->confirmBtn->setEnabled(ready);
        state->confirmBtn->setOpacity(ready ? 255 : 120);
    };

    for (int i = 0; i < static_cast<int>(candidates.size()); ++i) {
        const auto& card = candidates[static_cast<std::size_t>(i)];
        const int r = i / cols;
        const int col = i % cols;
        const float x = 160.0f + col * cellW;
        const float y = innerH - 165.0f - r * cellH;

        auto* cn = CardNode::create(card, -1, -1, false);
        cn->setScale(cardScale);
        cn->setPosition(Vec2(x, y));
        scroll->addChild(cn, 1);

        auto* badge = Node::create();
        badge->setPosition(Vec2(x, y + CardNode::kCardHeight * cardScale * 0.45f));
        auto* badgeBg = DrawNode::create();
        badgeBg->drawSolidRect(Vec2(-36.0f, -13.0f), Vec2(36.0f, 13.0f), Color4F(0.85f, 0.65f, 0.14f, 0.96f));
        badgeBg->drawRect(Vec2(-36.0f, -13.0f), Vec2(36.0f, 13.0f), Color4F(1.0f, 0.94f, 0.7f, 1.0f));
        badge->addChild(badgeBg, 0);
        auto* badgeLbl = UiTheme::makeLabel("已选", 16.0f, Color3B(22, 16, 10));
        badge->addChild(badgeLbl, 1);
        badge->setVisible(false);
        scroll->addChild(badge, 3);

        state->slots.push_back(CardSlotUi{card.uid, cn, badge});

        auto* pickBtn = ui::Button::create();
        pickBtn->setScale9Enabled(true);
        pickBtn->setContentSize(Size(CardNode::kCardWidth * cardScale, CardNode::kCardHeight * cardScale));
        pickBtn->setPosition(Vec2(x, y));
        const CardInstanceId uid = card.uid;
        pickBtn->addClickEventListener([state, uid, syncUi](Ref*) {
            auto it = std::find(state->selected.begin(), state->selected.end(), uid);
            if (it != state->selected.end()) {
                state->selected.erase(it);
            } else if (state->range.maxPick == 1) {
                state->selected.clear();
                state->selected.push_back(uid);
            } else if (static_cast<int>(state->selected.size()) < state->range.maxPick) {
                state->selected.push_back(uid);
            }
            syncUi();
        });
        scroll->addChild(pickBtn, 2);
    }

    syncUi();
    return true;
}

void DeckViewerOverlay::showCardConfirmDetail(const CardInstance& card,
                                              DeckViewerMode mode,
                                              std::function<void(CardInstanceId)> onPick) {
    if (auto* prev = getChildByName("confirm_detail_modal")) {
        prev->removeFromParent();
    }

    auto* modal = Node::create();
    modal->setName("confirm_detail_modal");
    modal->setContentSize(Size(theme::kDesignW, theme::kDesignH));

    auto* dim = LayerColor::create(Color4B(4, 6, 12, 232), theme::kDesignW, theme::kDesignH);
    modal->addChild(dim, 0);

    auto touchLock = EventListenerTouchOneByOne::create();
    touchLock->setSwallowTouches(true);
    touchLock->onTouchBegan = [](Touch*, Event*) { return true; };
    modal->getEventDispatcher()->addEventListenerWithSceneGraphPriority(touchLock, dim);
    UiTheme::blockMouseWheelPropagation(dim);

    auto* panel = UiTheme::makePanel(Size(860.0f, 540.0f));
    panel->setPosition(Vec2(theme::kDesignW * 0.5f, theme::kDesignH * 0.5f));
    modal->addChild(panel, 1);

    const bool isUpgrade = (mode == DeckViewerMode::PickToUpgrade);
    const auto action = (isUpgrade ? "升级卡牌：" : "蜕变卡牌：") + card.displayName() + "；";
    journal::write("选择" + action);
    auto* hdr = UiTheme::makeLabel(
        isUpgrade ? "确认升级此卡牌" : "确认蜕变此卡牌",
        30.0f,
        isUpgrade ? theme::kGoldText : Color3B(204, 152, 255));
    hdr->setPosition(Vec2(theme::kDesignW * 0.5f, 594.0f));
    modal->addChild(hdr, 2);

    const Vec2 leftPos(445.0f, 386.0f);
    const Vec2 rightPos(835.0f, 386.0f);

    auto* beforeNode = CardNode::create(card, -1, -1, false);
    beforeNode->setScale(0.92f);
    beforeNode->setPosition(leftPos);
    modal->addChild(beforeNode, 3);

    auto* beforeTag = UiTheme::makeLabel(isUpgrade ? "当前状态" : "蜕变前", 16.0f, theme::kMutedText);
    beforeTag->setPosition(Vec2(leftPos.x, 222.0f));
    modal->addChild(beforeTag, 3);

    auto* arrowLbl = UiTheme::makeLabel("➜", 42.0f, isUpgrade ? theme::kGoldText : Color3B(188, 132, 255));
    arrowLbl->setPosition(Vec2(theme::kDesignW * 0.5f, 386.0f));
    arrowLbl->runAction(RepeatForever::create(Sequence::create(
        MoveBy::create(0.45f, Vec2(8.0f, 0.0f)),
        MoveBy::create(0.45f, Vec2(-8.0f, 0.0f)),
        nullptr)));
    modal->addChild(arrowLbl, 3);

    const auto* def = card.def();
    std::string detailLine;
    if (def) {
        detailLine = std::string(cardTypeNameCn(def->type)) + " · " + cardRarityNameCn(def->rarity) + "   ";
    }

    if (isUpgrade) {
        CardInstance preview = card;
        preview.upgrade();
        auto* afterNode = CardNode::create(preview, -1, -1, true);
        afterNode->setScale(0.92f);
        afterNode->setPosition(rightPos);
        modal->addChild(afterNode, 3);

        auto* afterTag = UiTheme::makeLabel("升级后 (+)", 16.0f, theme::kGreenText);
        afterTag->setPosition(Vec2(rightPos.x, 222.0f));
        modal->addChild(afterTag, 3);

        const std::string costOld = card.isXCost() ? "X" : std::to_string(card.cost());
        const std::string costNew = preview.isXCost() ? "X" : std::to_string(preview.cost());
        detailLine += "耗能 " + costOld + " ➜ " + costNew + "   效果：" + preview.formatDescription(-1, -1);
    } else {
        auto* mysteryCard = Node::create();
        mysteryCard->setPosition(rightPos);
        auto* box = DrawNode::create();
        const float hw = 108.0f, hh = 150.0f;
        box->drawSolidRect(Vec2(-hw, -hh), Vec2(hw, hh), Color4F(0.09f, 0.07f, 0.16f, 0.96f));
        box->drawRect(Vec2(-hw, -hh), Vec2(hw, hh), Color4F(0.75f, 0.45f, 1.0f, 0.95f));
        box->drawRect(Vec2(-hw + 8.0f, -hh + 8.0f), Vec2(hw - 8.0f, hh - 8.0f), Color4F(0.36f, 0.78f, 0.96f, 0.65f));
        mysteryCard->addChild(box, 0);
        auto* qLbl = UiTheme::makeLabel("?", 76.0f, Color3B(212, 168, 255));
        qLbl->setPosition(Vec2(0.0f, 24.0f));
        mysteryCard->addChild(qLbl, 1);
        auto* mSub = UiTheme::makeLabel("随机同稀有度\n本职业新卡牌", 18.0f, theme::kCreamText, TextHAlignment::CENTER, 180.0f);
        mSub->setPosition(Vec2(0.0f, -58.0f));
        mysteryCard->addChild(mSub, 1);
        modal->addChild(mysteryCard, 3);

        auto* afterTag = UiTheme::makeLabel("随机蜕变结果", 16.0f, Color3B(188, 232, 255));
        afterTag->setPosition(Vec2(rightPos.x, 222.0f));
        modal->addChild(afterTag, 3);

        detailLine += "当前效果：" + card.formatDescription(-1, -1);
    }

    auto* detailLbl = UiTheme::makeLabel(detailLine, 16.5f, theme::kCreamText, TextHAlignment::CENTER, 780.0f);
    detailLbl->setDimensions(780.0f, 44.0f);
    detailLbl->setHorizontalAlignment(TextHAlignment::CENTER);
    detailLbl->setVerticalAlignment(TextVAlignment::CENTER);
    detailLbl->setOverflow(Label::Overflow::SHRINK);
    detailLbl->setPosition(Vec2(theme::kDesignW * 0.5f, 182.0f));
    modal->addChild(detailLbl, 3);

    const CardInstanceId uid = card.uid;
    auto* confirmBtn = UiTheme::makeButton(isUpgrade ? "确认升级" : "确认蜕变", Size(210.0f, 48.0f), [this, uid, onPick, action]() {
        journal::write("确认" + action);
        auto cb = onPick;
        removeFromParent();
        if (cb) cb(uid);
    }, true, 20.0f);
    confirmBtn->setPosition(Vec2(theme::kDesignW * 0.5f - 130.0f, 128.0f));
    modal->addChild(confirmBtn, 4);

    auto* backBtn = UiTheme::makeButton("返回重选", Size(210.0f, 48.0f), [modal, action]() {
        journal::write("取消" + action);
        modal->removeFromParent();
    }, false, 20.0f);
    backBtn->setPosition(Vec2(theme::kDesignW * 0.5f + 130.0f, 128.0f));
    modal->addChild(backBtn, 4);

    addChild(modal, 20);
}

} // namespace spire
