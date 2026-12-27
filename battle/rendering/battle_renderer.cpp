#include "battle/rendering/battle_renderer.hpp"
#include <algorithm>
#include <iterator>

namespace spire::render {
using namespace battle;
using std::to_string;
namespace {
std::optional<std::uint32_t> findHit(const std::vector<Area> &areas, Vec2 local) {
    for (auto i = areas.rbegin(); i != areas.rend(); ++i)
        if (i->bounds.containsPoint(
                local.rotateByAngle(center(i->bounds), CC_DEGREES_TO_RADIANS(i->angle))))
            return i->id;
    return {};
}
} // namespace
BattleRenderer::BattleRenderer(Node &owner, Appearance look) : host(&owner), style(std::move(look)) {
    host->retain();
    root = group(host, "BattleCanvas");
    fit(root);
    field = group(root, "Field");
    hover = group(root, "Hover", 1);
    drag = group(root, "Targets", 2);
    cursor = group(root, "Cursor", 3);
    effects = group(root, "Effects", 4);
    modal = group(root, "Modal", 5);
    toast = group(root, "Toast", 6);
}
BattleRenderer::~BattleRenderer() {
    clearProxies();
    root->removeFromParent();
    host->release();
}
void BattleRenderer::clearProxies() {
    for (auto *node : proxies)
        node->removeFromParent();
    proxies.clear();
}
void BattleRenderer::syncButtons() {
    clearProxies();
    if (busy)
        return;
    // 交互分支只检查 owner->getChildByName()。实际绘制在画布中，直属空节点提供等尺寸包围盒。
    for (auto &pair : window == Window::None ? board.buttons : modalButtons) {
        const Rect &r = pair.second;
        auto *node = group(host, pair.first);
        node->setPosition(root->getPosition() + r.origin * root->getScale());
        node->setContentSize({r.size.width * root->getScale(), r.size.height * root->getScale()});
        proxies.push_back(node);
    }
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    if (window == Window::None && dragging) {
        const Rect cancelRect = box(1165, 240, 152, 46);
        auto* node = group(host, "CancelDragButton");
        node->setPosition(root->getPosition() + cancelRect.origin * root->getScale());
        node->setContentSize({cancelRect.size.width * root->getScale(), cancelRect.size.height * root->getScale()});
        proxies.push_back(node);
    }
#endif
}
void BattleRenderer::resize() {
    fit(root);
    syncButtons();
}
void BattleRenderer::setAppearance(Appearance look) {
    style = std::move(look);
    if (!busy)
        present(snapshot);
    redrawWindow();
}
void BattleRenderer::present(const BattleView &v) {
    if (&v != &snapshot)
        snapshot = v;
    for (const auto &a : snapshot.party) {
        if (a.characterId.empty())
            continue;
        style.heroes[a.id] = a.characterId;
        style.names[a.id] = style.tr("character." + a.characterId + ".name", a.characterId);
    }
    for (const auto &e : snapshot.enemies)
        if (style.enemyNames.count(e.defId))
            style.names[e.id] = style.enemyNames.at(e.defId);
    if (window == Window::Deck && pileTab &&
        std::none_of(snapshot.party.begin(), snapshot.party.end(),
                     [&](const auto &a) { return a.id == pileOwner; }))
        closeDeck();
    liftCard();
    hoverText.clear();
    hover->removeAllChildren();
    board.draw(field, snapshot, selected, style);
    if (draggedCard && dragActor == selected)
        liftCard(draggedCard->uid);
    syncButtons();
}
void BattleRenderer::lock(bool value) {
    busy = value;
    if (value) {
        endDrag();
        setHoveredActor(kNoEntity, {});
    }
    modal->setVisible(!busy);
    syncButtons();
}
EntityId BattleRenderer::hitEntity(const Vec2 &w) const {
    if (!blocked())
        for (auto &pair : board.units)
            if (pair.second.containsPoint(root->convertToNodeSpace(w)))
                return pair.first;
    return kNoEntity;
}
BattleRenderer::Hit BattleRenderer::hitCard(const Vec2 &w) const {
    return blocked() ? Hit{} : findHit(board.cards, root->convertToNodeSpace(w));
}
BattleRenderer::Hit BattleRenderer::hitPotion(const Vec2 &w) const {
    return blocked() ? Hit{} : findHit(board.potions, root->convertToNodeSpace(w));
}
BattleRenderer::Hit BattleRenderer::hitReward(const Vec2 &w) const {
    return !busy && window == Window::Reward ? findHit(rewardAreas, root->convertToNodeSpace(w)) : Hit{};
}
// 拖动或放大时仅隐藏对应实例，手牌位置和命中区域保持不变。
void BattleRenderer::liftCard(Hit uid) {
    if (lifted)
        if (auto *node = field->getChildByName("Hand_" + to_string(*lifted)))
            node->setVisible(true);
    lifted = uid;
    if (lifted)
        if (auto *node = field->getChildByName("Hand_" + to_string(*lifted)))
            node->setVisible(false);
}
void BattleRenderer::hoverAt(std::optional<Vec2> world) {
    if (window == Window::Deck) {
        deckHover(world);
        return;
    }
    if (!world || blocked() || dragging) {
        setHoveredActor(kNoEntity, {});
        return;
    }
    auto point = root->convertToNodeSpace(*world);
    for (const auto &hint : board.hints) {
        if (!hint.bounds.containsPoint(point))
            continue;
        auto key = hint.title + "\n" + hint.detail + to_string(hint.bounds.getMidX());
        if (hoverText == key)
            return;
        liftCard();
        hoverText = key;
        hover->removeAllChildren();
        float x = std::clamp(hint.bounds.getMidX(), 164.f, 1116.f);
        float y = hint.bounds.getMinY() > 125 ? hint.bounds.getMinY() - 57 : hint.bounds.getMaxY() + 57;
        if (hint.title == "奥斯提 · 为你而死") {
            x = hint.bounds.getMaxX() + 166;
            y = hint.bounds.getMidY() + 41;
        }
        plate(hover, box(x, y, 310, 98));
        caption(hover, hint.title, box(x, y + 25, 278, 30), 21, gold, true);
        string lines;
        int width = 0;
        for (unsigned char c : hint.detail) {
            if (c == '\n')
                width = 0;
            else if ((c & 0xc0) != 0x80) {
                int n = c < 128 ? 1 : 2;
                if (width + n > 32) {
                    lines += '\n';
                    width = 0;
                }
                width += n;
            }
            lines += c;
        }
        caption(hover, lines, box(x, y - 14, 278, 47), 17, ivory, true);
        return;
    }
    if (auto uid = hitCard(*world)) {
        string key = "card:" + to_string(*uid);
        if (hoverText == key)
            return;
        for (const auto &a : snapshot.party)
            if (a.id == selected)
                for (const auto &card : a.hand)
                    if (card.uid == *uid) {
                        liftCard(*uid);
                        hoverText = key;
                        hover->removeAllChildren();
                        cardFace(hover, box(std::clamp(point.x, 126.f, 1154.f), 191, 238, 327), card,
                                 style, a.characterId == "silent", a.energy);
                        return;
                    }
    }
    setHoveredActor(hitEntity(*world), {});
}
bool BattleRenderer::inspectAt(const Vec2& world) {
    if (window == Window::Deck) {
        const int before = focusIndex;
        deckHover(world);
        if (focusIndex >= 0 && focusIndex == before) {
            deckHover({});
        }
        return true;
    }
    if (busy || window != Window::None || dragging)
        return false;
    auto point = root->convertToNodeSpace(world);
    for (const auto& pair : board.buttons)
        if (pair.second.containsPoint(point)) return false;
    for (const auto& pair : board.piles)
        if (pair.second.containsPoint(point)) return false;
    for (const auto& pot : board.potions)
        if (pot.bounds.containsPoint(point)) return false;
    for (const auto& hint : board.hints) {
        if (!hint.bounds.containsPoint(point))
            continue;
        auto key = hint.title + "\n" + hint.detail + to_string(hint.bounds.getMidX());
        if (hoverText == key) {
            clearInspect();
            return true;
        }
        liftCard();
        hoverText = key;
        hover->removeAllChildren();
        float x = std::clamp(hint.bounds.getMidX(), 164.f, 1116.f);
        float y = hint.bounds.getMinY() > 125 ? hint.bounds.getMinY() - 57 : hint.bounds.getMaxY() + 57;
        if (hint.title == "奥斯提 · 为你而死") {
            x = hint.bounds.getMaxX() + 166;
            y = hint.bounds.getMidY() + 41;
        }
        plate(hover, box(x, y, 310, 98));
        caption(hover, hint.title, box(x, y + 25, 278, 30), 21, gold, true);
        string lines;
        int width = 0;
        for (unsigned char c : hint.detail) {
            if (c == '\n')
                width = 0;
            else if ((c & 0xc0) != 0x80) {
                int n = c < 128 ? 1 : 2;
                if (width + n > 32) {
                    lines += '\n';
                    width = 0;
                }
                width += n;
            }
            lines += c;
        }
        caption(hover, lines, box(x, y - 14, 278, 47), 17, ivory, true);
        return true;
    }
    return false;
}
void BattleRenderer::clearInspect() {
    if (window == Window::Deck) {
        deckHover({});
        return;
    }
    if (!dragging) {
        setHoveredActor(kNoEntity, {});
    }
}
void BattleRenderer::setSelectedActor(Id id) {
    if (selected == id)
        return;
    selected = id;
    if (!busy)
        present(snapshot);
}
void BattleRenderer::setHoveredActor(Id id, const std::vector<ActionOption> &options) {
    string title, actions, detail;
    if (!blocked() && !dragging && id != kNoEntity && board.units.count(id)) {
        title = style.names.count(id) ? style.names.at(id) : "角色 " + to_string(id);
        for (auto &a : snapshot.party)
            if (a.id == id) {
                title += "     生命 " + to_string(a.hp) + " / " + to_string(a.maxHp) + "    格挡 " +
                         to_string(a.block) + "    能量 " + to_string(a.energy);
                for (const auto& st : a.statuses) {
                    if (!detail.empty()) detail += "  ";
                    detail += style.tr("status." + to_string(st.id), style.tr(st.nameKey, "状态")) + "×" + to_string(st.stacks);
                }
            }
        for (const auto &e : snapshot.enemies) {
            if (e.id == id) {
                title += "    生命 " + to_string(e.hp) + " / " + to_string(e.maxHp) + "    格挡 " +
                         to_string(e.block);
                if (!e.intentName.empty()) detail = "意图：" + e.intentName;
                for (const auto& st : e.statuses) {
                    if (!detail.empty()) detail += "  ";
                    detail += style.tr("status." + to_string(st.id), style.tr(st.nameKey, "状态")) + "×" + to_string(st.stacks);
                }
            }
        }
        for (const auto &o : options) {
            auto label =
                o.kind == ActionKind::EndTurn
                    ? "结束回合"
                    : (o.kind == ActionKind::UsePotion ? "药水 " : "卡牌 ") + to_string(o.itemUid);
            if (!actions.empty())
                actions += "    ";
            actions += o.labelKey.empty() ? label : style.tr(o.labelKey, label);
        }
    }
    const auto key = title + "\n" + actions + "\n" + detail;
    if (key == hoverText)
        return;
    if (!dragging)
        liftCard();
    hoverText = key;
    hover->removeAllChildren();
    if (!title.empty()) {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
        const bool showDetail = !detail.empty();
        plate(hover, box(330, 596, 618, showDetail ? 86 : 67));
        caption(hover, title, box(330, showDetail ? 620 : (actions.empty() ? 596 : 609), 586, 26), 19);
        if (showDetail) {
            caption(hover, detail, box(330, 594, 586, 22), 16, aqua);
            if (!actions.empty()) caption(hover, actions, box(330, 570, 586, 22), 16, gold);
        } else {
            caption(hover, actions, box(330, 582, 586, 23), 17, gold);
        }
#else
        plate(hover, box(330, 596, 618, 67));
        caption(hover, title, box(330, actions.empty() ? 596 : 609, 586, 26), 19);
        caption(hover, actions, box(330, 582, 586, 23), 17, gold);
#endif
    }
}
void BattleRenderer::beginDrag(ActionKind kind, Id actor, Uid item, const std::vector<Id> &targets) {
    endDrag();
    if (blocked())
        return;
    setHoveredActor(kNoEntity, {});
    dragging = true;
    for (auto id : targets)
        if (board.units.count(id))
            frame(drag, board.units.at(id), gold, 2);
    start = {640, 110};
    auto &areas = kind == ActionKind::PlayCard ? board.cards : board.potions;
    for (auto &a : areas)
        if (a.id == item)
            start = center(a.bounds);
    ghost = group(drag, "DragPreview");
    Vec2 initialPos = start;
    for (auto &a : snapshot.party)
        if (a.id == actor) {
            if (kind == ActionKind::PlayCard) {
                for (auto &c : a.hand)
                    if (c.uid == item) {
                        liftCard(item);
                        draggedCard = c;
                        dragActor = actor;
                        dragEnergy = a.energy;
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
                        initialPos = {std::clamp(start.x, 128.f, 1152.f), std::max(start.y + 130.f, 200.f)};
                        cardHints(drag, c, style,
                                  initialPos.x + (initialPos.x > 820.f ? -260.f : 260.f),
                                  initialPos.y + 90.f);
#endif
                        cardFace(ghost, box(0, 0, 182, 250), c, style, a.characterId == "silent",
                                 a.energy);
                    }
            } else
                for (auto &p : a.potions)
                    if (p.slot == item)
                        art(ghost, style.potion(p.defId), box(0, 0, 74, 74));
        }
    ghost->setPosition(initialPos);
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    button(drag, "CancelDragVisual", box(1165, 240, 152, 46), "取消选择", false, true);
    syncButtons();
#endif
}
void BattleRenderer::moveDrag(const Vec2 &w, Id target, bool legal) {
    if (!dragging)
        return;
    Id next = legal ? target : kNoEntity;
    if (draggedCard && previewCard && next != previewTarget) {
        previewTarget = next;
        setDragPreview(next == kNoEntity ? std::nullopt
                                         : previewCard(dragActor, draggedCard->uid, next));
    }
    Vec2 point = root->convertToNodeSpace(w);
    cursor->removeAllChildren();
    auto col = legal ? aqua : (target == kNoEntity ? gold : coral);
    if (board.units.count(target))
        frame(cursor, board.units.at(target), col, 4);
    auto *line = cocos2d::DrawNode::create();
    cursor->addChild(line);
    Vec2 d = point - start;
    float length = d.length();
    if (length < 1) {
        ghost->setPosition(point);
        return;
    }
    Vec2 unit = d / length, side{-unit.y, unit.x};
    if (target == kNoEntity) {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
        ghost->setPosition({std::clamp(point.x, 96.f, 1184.f), std::clamp(point.y + 56.f, 160.f, 600.f)});
#else
        ghost->setPosition(point);
#endif
        return;
    }
    Vec2 anchor = start + d * .33f;
    if (draggedCard)
        anchor.y = std::max(anchor.y, 348.f);
    ghost->setPosition(anchor);
    d = point - anchor;
    length = d.length();
    if (length < 1)
        return;
    unit = d / length;
    side = {-unit.y, unit.x};
    auto color = cocos2d::Color4F(cocos2d::Color4B(col));
    for (float i = draggedCard ? 92.f : 39.f; i < length - 24; i += 14)
        line->drawDot(anchor + unit * i, 3.2f, color);
    line->drawTriangle(point, point - unit * 24 + side * 11, point - unit * 24 - side * 11, color);
}
void BattleRenderer::setDragPreview(std::optional<BattleCardView> preview) {
    if (!draggedCard || !ghost || (preview && preview->uid != draggedCard->uid))
        return;
    if (!preview && !displayedPreview)
        return;
    if (preview && displayedPreview && preview->previewDamage == displayedPreview->previewDamage &&
        preview->previewBlock == displayedPreview->previewBlock &&
        preview->cost == displayedPreview->cost && preview->starCost == displayedPreview->starCost)
        return;
    displayedPreview = std::move(preview);
    ghost->removeAllChildren();
    cardFace(ghost, box(0, 0, 182, 250), displayedPreview ? *displayedPreview : *draggedCard, style,
             style.heroes[dragActor] == "silent", dragEnergy);
}
void BattleRenderer::endDrag() {
    displayedPreview.reset();
    if (draggedCard)
        liftCard();
    draggedCard.reset();
    previewTarget = kNoEntity;
    dragging = false;
    ghost = nullptr;
    cursor->removeAllChildren();
    drag->removeAllChildren();
#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    syncButtons();
#endif
}
void BattleRenderer::message(const string &text) {
    toast->removeAllChildren();
    auto *note = group(toast);
    note->setCascadeOpacityEnabled(true);
    plate(note, box(640, 622, 460, 60));
    caption(note, text, box(640, 622, 422, 44), 22, coral);
    note->runAction(cocos2d::Sequence::create(cocos2d::DelayTime::create(1.4f),
                                              cocos2d::FadeOut::create(.25f),
                                              cocos2d::RemoveSelf::create(), nullptr));
}
void BattleRenderer::showReject(RejectReason r) {
    if (r == RejectReason::ChoiceMismatch) {
        message("请按提示重新选择，检查数量和候选牌");
        return;
    }
    static const char *messages[] = {
        "",         "战斗已经结束", "未找到角色", "角色已倒地", "本回合已结束", "找不到该物品",
        "能量不足", "当前无法使用", "目标无效",   "药水已使用", "选择已过期",   "当前阶段无法操作"};
    if (r != RejectReason::None)
        message(static_cast<unsigned>(r) < std::size(messages) ? messages[static_cast<unsigned>(r)]
                                                               : "操作被拒绝");
}
void BattleRenderer::showRewardReject(ui::RewardRejectReason r) {
    static const char *messages[] = {"",           "找不到该奖励", "奖励已领取",
                                     "奖励已失效", "无法领取",     "当前阶段无法领取"};
    if (r != ui::RewardRejectReason::None)
        message(static_cast<unsigned>(r) < std::size(messages) ? messages[static_cast<unsigned>(r)]
                                                               : "无法领取奖励");
}
} // namespace spire::render
