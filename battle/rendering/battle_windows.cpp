#include "shared/EventLog.h"
#include "battle/rendering/battle_renderer.hpp"
#include <algorithm>
#include <cmath>
#ifdef _WIN32
#include <windows.h>
#endif

namespace spire::render {
using namespace battle;
using namespace battle::ui;
using std::to_string;
namespace {
const Rect scrollArea{132, 78, 1030, 508};
float maxScroll(size_t count) {
    return std::max(0.f, 260.f * ((count + 4) / 5) - scrollArea.size.height);
}
Rect cell(size_t index, size_t count, float top, float height, size_t columns) {
    const size_t rows = (count + columns - 1) / columns;
    float w = 1000.f / std::min(count, columns), h = std::min(140.f, height / rows);
    return box(140 + w * (index % columns + .5f), top - h * (index / columns + .5f), w - 14, h * .91f);
}
} // namespace
void BattleRenderer::redrawWindow() {
    modal->removeAllChildren();
    rewardAreas.clear();
    modalButtons.clear();
    tabs.clear();
    if (window != Window::None) {
        endDrag();
        setHoveredActor(kNoEntity, {});
        fill(modal, screen, ink, 182);
        if (window != Window::Deck)
            plate(modal, box(640, 360, 1112, 608));
        switch (window) {
        case Window::Deck:
            drawDeck();
            break;
        case Window::Choice:
            drawChoice();
            break;
        case Window::Reward:
            drawRewards();
            break;
        default:
            break;
        }
    }
    syncButtons();
}
void BattleRenderer::closeWindow(Window which) {
    if (window != which)
        return;
    window = Window::None;
    redrawWindow();
}
void BattleRenderer::openDeck(const std::vector<BattleCardView> &cards) {
    journal::view("查看牌组");
    pileTab.reset();
    pileOwner = kNoEntity;
    resumeChoice = window == Window::Choice || (window == Window::Deck && resumeChoice);
    toast->removeAllChildren();
    sortKey = -1;
    plus = false;
    descending = false;
    deck = cards;
    offset = 0;
    window = Window::Deck;
    redrawWindow();
}
void BattleRenderer::openPile(Id actor, PileType type, const std::vector<BattleCardView> &cards) {
    if (window == Window::Reward)
        return;
    if (std::none_of(snapshot.party.begin(), snapshot.party.end(),
                     [actor](const auto &a) { return a.id == actor; })) {
        closeDeck();
        return;
    }
    resumeChoice = window == Window::Choice || (window == Window::Deck && resumeChoice);
    journal::view(type == PileType::Draw ? "查看牌堆：抽牌堆" :
                  type == PileType::Discard ? "查看牌堆：弃牌堆" : "查看牌堆：消耗堆");
    if (cards.empty()) {
        closeDeck();
        toast->removeAllChildren();
        auto cloud = group(toast, "EmptyPile");
        float x = board.units.count(actor) ? board.units.at(actor).getMidX() + 137 : 400;
        cloud->setPosition(x, 526);
        if (auto bg = art(cloud, "rooms/speech_bubble3", box(0, 0, 308, 148), true))
            bg->setColor({108, 115, 123});
        string name = type == PileType::Draw      ? "抽牌堆"
                      : type == PileType::Discard ? "弃牌堆"
                                                  : "消耗堆";
        caption(cloud, "我的" + name + "是", box(-33, 11, 135, 34), 22);
        caption(cloud, "空的", box(57, 11, 47, 34), 22, coral);
        caption(cloud, "。", box(91, 11, 25, 34), 22);
        cloud->setScale(.75f);
        cloud->runAction(cocos2d::Sequence::create(cocos2d::ScaleTo::create(.13f, 1),
                                                   cocos2d::DelayTime::create(1.6f),
                                                   cocos2d::RemoveSelf::create(), nullptr));
        return;
    }
    pileOwner = actor;
    pileTab = type;
    toast->removeAllChildren();
    sortKey = -1;
    plus = false;
    descending = false;
    deck = cards;
    offset = 0;
    window = Window::Deck;
    redrawWindow();
}
std::optional<PileType> BattleRenderer::hitPile(const Vec2 &world) const {
    if (busy || (window != Window::None && window != Window::Deck))
        return {};
    const auto local = root->convertToNodeSpace(world);
    for (const auto &item : window == Window::Deck ? tabs : board.piles)
        if (item.second.containsPoint(local))
            return item.first;
    return {};
}
void BattleRenderer::closeDeck() {
    if (window == Window::Deck) journal::view(pileTab ? "关闭牌堆" : "关闭牌组");
    pileTab.reset();
    pileOwner = kNoEntity;
    deck.clear();
    offset = 0;
    if (window == Window::Deck && resumeChoice) {
        window = Window::Choice;
        redrawWindow();
    } else
        closeWindow(Window::Deck);
    resumeChoice = false;
}
bool BattleRenderer::hitDeckScrollArea(const Vec2 &w) const {
    return !busy && window == Window::Deck && scrollArea.containsPoint(root->convertToNodeSpace(w));
}
void BattleRenderer::scrollDeck(float dy) {
    if (window != Window::Deck || busy || !std::isfinite(dy))
        return;
    float value = std::clamp(offset - dy * 54.f, 0.f, maxScroll(deck.size()));
    if (offset == value)
        return;
    deckHover({});
    offset = value;
    auto *list = modal->getChildByName("DeckClip")->getChildByName("Cards");
    list->setPositionY(offset);
    if (auto *thumb = modal->getChildByName("Thumb"))
        thumb->setPositionY(516 - offset * 368 / maxScroll(deck.size()));
}
namespace {
Rect gridBox(int i) { return box(241 + 201 * (i % 5), 453 - 260 * (i / 5), 174, 239); }
Rect sortBox(int i) { return box(322 + 212 * i, 624, 191, 35); }
} // namespace
bool BattleRenderer::deckClick(Vec2 w) {
    auto point = root->convertToNodeSpace(w);
    if (!pileTab) {
        for (int i = 0; i < 4; i++)
            if (sortBox(i).containsPoint(point)) {
                descending = i == sortKey ? !descending : false;
                sortKey = i;
                journal::view("调整牌组排序");
                offset = 0;
                redrawWindow();
                return true;
            }
        if (box(88, 42, 166, 54).containsPoint(point)) {
            plus = !plus;
            journal::view(plus ? "查看升级牌组" : "关闭升级预览");
            redrawWindow();
            return true;
        }
    }
    return scrollArea.containsPoint(point);
}
void BattleRenderer::drawDeck() {
    focusIndex = -1;
    shown = deck;
    fill(modal, screen, {0, 0, 0}, 177);
    string name = "牌组", note = "本场战斗的出战卡牌";
    if (pileTab) {
        if (*pileTab == PileType::Draw) {
            name = "抽牌堆";
            note = "每回合开始时会从这里抽牌。按稀有度显示，隐藏实际顺序。";
            std::stable_sort(shown.begin(), shown.end(), [&](auto &a, auto &b) {
                return style.rarity[a.defId] < style.rarity[b.defId];
            });
        } else if (*pileTab == PileType::Discard) {
            name = "弃牌堆";
            note = "抽牌堆不足时，弃牌会洗回抽牌堆。";
        } else {
            name = "消耗堆";
            note = "本场战斗中已经消耗的牌。";
        }
    } else {
        fill(modal, box(640, 624, 1000, 44), {139, 67, 89});
        const char *names[] = {"获得顺序", "类型", "耗能", "拼音顺序"};
        for (int i = 0; i < 4; i++) {
            fill(modal, sortBox(i), {71, 30, 48});
            caption(modal, names[i] + string(i == sortKey ? (descending ? " ↓" : " ↑") : ""), sortBox(i),
                    19, gold);
        }
        caption(modal, plus ? "☑ 查看升级" : "□ 查看升级", box(88, 42, 160, 40), 20, gold);
        for (auto &c : shown)
            if (plus && !c.upgraded && style.plusCost.count(c.defId) && c.type != CardType::Curse &&
                c.type != CardType::Status) {
                c.upgraded = true;
                c.cost = style.plusCost[c.defId];
                c.starCost = style.plusStar[c.defId];
            }
        if (sortKey >= 0)
            std::stable_sort(shown.begin(), shown.end(), [this](auto a, auto b) {
                if (descending)
                    std::swap(a, b);
                if (sortKey == 0)
                    return a.uid < b.uid;
                if (sortKey == 1)
                    return a.type < b.type;
                if (sortKey == 2)
                    return a.cost < b.cost;
#ifdef _WIN32
                std::u16string x, y;
                cocos2d::StringUtils::UTF8ToUTF16(style.cardNames[a.defId], x);
                cocos2d::StringUtils::UTF8ToUTF16(style.cardNames[b.defId], y);
                return CompareStringW(0x0804, 0, (LPCWSTR)x.c_str(), -1, (LPCWSTR)y.c_str(), -1) ==
                       CSTR_LESS_THAN;
#else
                return style.cardNames[a.defId] < style.cardNames[b.defId];
#endif
            });
    }
    caption(modal, name + " · " + to_string(shown.size()) + " 张",
            box(640, pileTab ? 626 : 680, 550, 46), 27, gold);
    caption(modal, note, box(640, 40, 840, 39), 19);
    art(modal, "menu/back_button", box(52, 130, 112, 72));
    art(modal, "menu/back_button_arrow", box(42, 130, 42, 42));
    auto clip = cocos2d::ClippingRectangleNode::create(scrollArea);
    clip->setName("DeckClip");
    modal->addChild(clip);
    auto list = group(clip, "Cards");
    list->setPositionY(offset);
    for (int i = 0; i < int(shown.size()); i++)
        cardFace(list, gridBox(i), shown[i], style);
    if (maxScroll(deck.size()) > 0) {
        fill(modal, {1171, 91, 9, 463}, {53, 69, 84});
        auto thumb = group(modal, "Thumb");
        thumb->setPosition(1175, 516 - offset * 368 / maxScroll(deck.size()));
        fill(thumb, box(0, 0, 13, 72), gold);
    }
}
void BattleRenderer::deckHover(std::optional<Vec2> w) {
    int idx = -1;
    if (w) {
        auto point = root->convertToNodeSpace(*w);
        if (scrollArea.containsPoint(point))
            for (int i = 0; i < int(shown.size()); ++i)
                if (gridBox(i).containsPoint(point - Vec2(0, offset))) {
                    idx = i;
                    break;
                }
    }
    if (focusIndex == idx)
        return;
    auto list = modal->getChildByName("DeckClip")->getChildByName("Cards");
    if (focusIndex >= 0)
        list->getChildren().at(focusIndex)->setVisible(true);
    modal->removeChildByName("Zoom");
    focusIndex = idx;
    if (idx < 0)
        return;
    list->getChildren().at(idx)->setVisible(false);
    auto zoom = group(modal, "Zoom", 5);
    auto pos = center(gridBox(idx)) + Vec2(0, offset);
    pos.y = std::clamp(pos.y, 216.f, 475.f);
    auto tile = group(zoom);
    tile->setPosition(pos);
    tile->setScale(.8f);
    cardFace(tile, box(0, 0, 215, 296), shown[idx], style);
    tile->runAction(cocos2d::ScaleTo::create(.1f, 1));
    cardHints(zoom, shown[idx], style, pos.x + (pos.x > 850 ? -255 : 255), pos.y + 102);
}
void BattleRenderer::showRewardWindow(const std::vector<RewardView> &items) {
    rewards = items;
    hotReward = 0;
    window = Window::Reward;
    redrawWindow();
}
void BattleRenderer::hideRewardWindow() {
    rewards.clear();
    hotReward = 0;
    closeWindow(Window::Reward);
}
void BattleRenderer::setHoveredReward(Uid id) {
    if (window != Window::Reward || hotReward == id)
        return;
    hotReward = id;
    redrawWindow();
}
void BattleRenderer::drawRewards() {
    caption(modal, "选择战利品", box(640, 601, 650, 60), 36, gold);
    art(modal, "ui/title_divider", box(640, 551, 480, 30));
    for (size_t i = 0; i < rewards.size(); ++i) {
        const auto &item = rewards[i];
        Rect r = cell(i, rewards.size(), 485, 270, 4);
        rewardAreas.push_back({item.rewardId, r});
        bool hot = hotReward == item.rewardId;
        fill(modal, r, hot ? Color3B{64, 55, 47} : Color3B{31, 44, 60});
        frame(modal, r, hot ? gold : muted, hot ? 3.f : 1.f);
        string key;
        string fallback;
        switch (item.kind) {
        case RewardKind::Gold:
            key = "ui/ui_gold";
            fallback = "金币";
            break;
        case RewardKind::Card:
            key = style.cardArt(item.defId);
            fallback = style.cardNames.count(item.defId) ? style.cardNames.at(item.defId) : "卡牌";
            break;
        case RewardKind::Potion:
            key = style.potion(item.defId);
            fallback = style.tr("potion." + std::to_string(item.defId), "药水");
            break;
        case RewardKind::Relic:
            key = style.relic(item.defId);
            fallback = style.tr("relic." + std::to_string(item.defId), "遗物");
            break;
        }
        float x = r.getMidX(), y = r.getMidY(), h = r.size.height;
        art(modal, key, box(x, y + h * .13f, r.size.width * .8f, h * .57f));
        string title = style.tr(item.nameKey, fallback);
        if (item.kind == RewardKind::Gold)
            title += " × " + to_string(item.amount);
        caption(modal, title, box(x, y - h * .29f, r.size.width - 12, h * .3f), 22, hot ? gold : ivory);
        if (hot) {
            const string type = item.kind == RewardKind::Card ? "card" :
                                item.kind == RewardKind::Potion ? "potion" : "relic";
            const auto detail = item.kind == RewardKind::Gold ? title :
                style.tr(type + "." + to_string(item.defId) + ".desc", "暂无说明");
            caption(modal, style.tr(item.descKey, detail), box(640, 193, 928, 46), 22);
        }
    }
    auto &r = modalButtons["RewardSkipButton"];
    r = box(640, 120, 205, 51);
    button(modal, "RewardSkipButton", r, "跳过");
}
void BattleRenderer::showChoicePrompt(const ChoicePrompt &data) {
    prompt = data;
    highlights.reset();
    window = Window::Choice;
    redrawWindow();
}
void BattleRenderer::hideChoicePrompt() {
    resumeChoice = false;
    prompt = {};
    highlights.reset();
    closeWindow(Window::Choice);
}
void BattleRenderer::setChoiceHighlights(Uid request, const std::vector<Id> &ids) {
    if (window != Window::Choice || prompt.requestId != request)
        return;
    highlights.emplace();
    for (const auto &option : prompt.options)
        if (std::find(ids.begin(), ids.end(), option.id) != ids.end())
            highlights->push_back(option.id);
    redrawWindow();
}
void BattleRenderer::drawChoice() {
    caption(modal, style.tr(prompt.promptKey, "请选择"), box(640, 594, 935, 63), 33, gold);
    // 数量由本次请求决定，同名牌的不同实例可能要求不同。
    string range = prompt.minPick == prompt.maxPick ? "请选择 " + to_string(prompt.minPick) + " 张"
                                                    : "可选 " + to_string(prompt.minPick) + " 至 " +
                                                          to_string(prompt.maxPick) + " 张";
    if (highlights)
        range += "     已选 " + to_string(highlights->size()) + " 张";
    caption(modal, range, box(640, 536, 825, 39), 20, muted);
    for (size_t i = 0; i < prompt.options.size(); ++i) {
        auto &opt = prompt.options[i];
        auto name = "ChoiceOption_" + to_string(opt.id);
        auto r = cell(i, prompt.options.size(), 491, 300, 3);
        r = box(r.getMidX(), r.getMidY(), std::min(410.f, r.size.width), std::min(76.f, r.size.height));
        modalButtons[name] = r;
        const bool picked =
            highlights && std::find(highlights->begin(), highlights->end(), opt.id) != highlights->end();
        button(modal, name, r, style.tr(opt.labelKey, "选项 " + to_string(i + 1)), picked);
    }
    // 未同步已选项的旧交互层仍可提交，由战斗服务检查选择数量。
    const bool valid = !highlights || (int(highlights->size()) >= prompt.minPick &&
                                       int(highlights->size()) <= prompt.maxPick);
    const auto confirm = box(prompt.minPick == 0 ? 765.f : 640.f, 128, 210, 54);
    if (valid)
        modalButtons["ChoiceConfirmButton"] = confirm;
    button(modal, "ChoiceConfirmButton", confirm, "确认", true, valid);
    if (prompt.minPick == 0) {
        auto skip = box(515, 128, 210, 54);
        modalButtons["ChoiceCancelButton"] = skip;
        button(modal, "ChoiceCancelButton", skip, "跳过");
    }
}
} // namespace spire::render
