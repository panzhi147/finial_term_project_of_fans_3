#include "battle_board.hpp"
#include <algorithm>

namespace spire::render {
using namespace battle;
using std::to_string;
namespace {
template <class Map, class Key> string lookup(const Map& map, Key id, const string& fallback) {
    auto i = map.find(id);
    return i == map.end() ? fallback : i->second;
}
void pile(Node* n, float x, const string& type, const string& title, size_t count) {
    art(n, "ui/pile_" + type, box(x, 78, 60, 60));
    caption(n, title + " " + to_string(count), box(x, 29, 87, 26), 17);
}

template <class Unit>
void figure(Board& board, Node* p, const Unit& u, float x, float w, const string& key,
            const string& name, bool selected, const Appearance& look) {
    const float foot = 330;
    Rect bounds = box(x, foot + 115, w, 230);
    if (u.alive)
        board.units[u.id] = bounds;
    auto* base = group(p, "Unit_" + to_string(u.id));
    auto* shadow = cocos2d::DrawNode::create();
    base->addChild(shadow);
    shadow->setScaleY(.09f);
    shadow->setPosition(x, foot + 6);
    shadow->drawSolidCircle({0, 0}, w * .42f, 0, 48, {0, 0, 0, .54f});
    if (selected)
        shadow->drawCircle({0, 0}, w * .46f, 0, 52, false, cocos2d::Color4F(cocos2d::Color4B(gold)));
    auto* sprite = art(base, key, box(x, foot + 138, w, 278));
    if (sprite) {
        sprite->setAnchorPoint({.5f, 0});
        sprite->setPosition(x, foot - 2);
        if (!u.alive)
            sprite->setOpacity(70);
        board.figures[u.id] = sprite;
    }
    fill(base, box(x, foot - 18, std::min(w - 8, 158.f), 26), ink, 170);
    caption(base, name + (u.alive ? "" : " · 倒地"), box(x, foot - 17, w, 28), 19,
            selected ? gold : ivory);
    const float len = std::min(w - 18, 202.f);
    Rect bar = box(x, foot - 47, len, 37);
    art(base, "ui/hp_bar_bg", bar, true);
    float ratio = u.maxHp > 0 ? std::clamp(float(u.hp) / u.maxHp, 0.f, 1.f) : 0;
    if (ratio > 0)
        art(base, "ui/hp_bar_fill", {bar.origin.x + len * .045f, foot - 59, len * .91f * ratio, 23},
            true);
    art(base, u.block > 0 ? "ui/hp_bar_frame_block" : "ui/hp_bar_frame", bar, true);
    caption(base, to_string(u.hp) + " / " + to_string(u.maxHp), box(x, foot - 47, len * .72f, 23), 17);
    if (u.block > 0) {
        auto shield = box(bar.origin.x + 4, foot - 46, 40, 42);
        art(base, "ui/ui_block", shield);
        caption(base, to_string(u.block), shield, 19);
    }
    float step = std::min(62.f, w / std::max<size_t>(u.statuses.size(), 1));
    int idx = 0;
    for (auto& st : u.statuses) {
        float sx = x + step * (idx++ - (u.statuses.size() - 1) * .5f);
        auto path = look.icon("status." + to_string(st.id), st.id == 1   ? "powers/power_vulnerable"
                                                            : st.id == 2 ? "powers/power_weak"
                                                                         : "");
        if (!art(base, path, box(sx - step * .2f, 242, step * .54f, 32)))
            caption(base, look.tr(st.nameKey, "#" + to_string(st.id)),
                    box(sx - step * .2f, 242, step * .54f, 30), 15, gold);
        caption(base, to_string(st.stacks), box(sx + step * .23f, 242, step * .4f, 26), 17);
    }
}
} // namespace
void Board::draw(Node* p, const BattleView& v, EntityId selected, const Appearance& look) {
    p->removeAllChildren();
    *this = Board{};
    art(p, "bg/bg_combat", screen);
    fill(p, {0, 650, 1280, 70}, ink, 228);
    fill(p, {0, 648, 1280, 2}, {151, 121, 77});
    auto* shade = cocos2d::LayerGradient::create({5, 9, 18, 0}, {5, 9, 18, 244}, {0, -1});
    shade->setContentSize({1280, 310});
    p->addChild(shade);
    caption(p, "第 " + to_string(v.round) + " 回合", box(640, 685, 192, 45), 25, gold);
    auto control = [&](string name, float x, float w, string title) {
        Rect r = box(x, 685, w, 42);
        buttons[name] = r;
        button(p, name, r, title);
    };
    control("DeckButton", 970, 102, "牌组");
    control("PauseButton", 1084, 102, "暂停");
    control("AbandonButton", 1209, 120, "放弃");
    buttons["EndTurnButton"] = box(1165, 169, 184, 58);
    art(p, "ui/btn_end_turn", buttons["EndTurnButton"], true);
    caption(p, "结束回合", buttons["EndTurnButton"], 23);

    const BattleActorView* actor = nullptr;
    float step = std::min(274.f, 566.f / std::max<size_t>(1, v.party.size()));
    int i = 0;
    for (const auto& a : v.party) {
        float x = 305 + step * (i++ - (v.party.size() - 1) * .5f);
        string hero = lookup(look.heroes, a.id, "");
        string title = lookup(look.names, a.id,
                              hero == "silent"     ? "静默猎手"
                              : hero == "ironclad" ? "铁甲战士"
                                                   : "角色 " + to_string(a.id));
        figure(*this, p, a, x, step - 10,
               hero.empty() ? "intents/intent_unknown"
                            : look.icon("character." + hero + ".portrait", "sprites/hero_" + hero),
               title + (a.endedTurn ? " · 已结束" : ""), selected == a.id, look);
        if (a.id == selected)
            actor = &a;
    }
    step = std::min(276.f, 643.f / std::max<size_t>(1, v.enemies.size()));
    i = 0;
    for (const auto& e : v.enemies) {
        float x = 946 + step * (i++ - (v.enemies.size() - 1) * .5f);
        figure(*this, p, e, x, step - 12, lookup(look.enemies, e.defId, "intents/intent_unknown"),
               lookup(look.names, e.id, "敌人 " + to_string(e.id)), false, look);
        if (!e.alive)
            continue;
        art(p, lookup(look.intents, e.intentMove, "intents/intent_unknown"), box(x - 24, 607, 50, 50));
        caption(p, to_string(e.intentValue), box(x + 16, 607, 48, 42), 24, coral);
        if (e.intentTarget != kNoEntity) {
            fill(p, box(x, 565, std::min(151.f, step - 16), 25), ink, 176);
            caption(p, "→ " + lookup(look.names, e.intentTarget, to_string(e.intentTarget)),
                    box(x, 565, std::min(148.f, step - 16), 27), 16, ivory);
        }
    }
    if (!actor) {
        caption(p, "等待行动", box(640, 109, 340, 60), 27, muted);
        return;
    }
    auto& a = *actor;
    bool green = lookup(look.heroes, a.id, "") == "silent";
    caption(p, lookup(look.names, a.id, "角色 " + to_string(a.id)), {23, 662, 141, 45}, 22, gold, true);
    float left = 174;
    float dx = std::min(53.f, 342.f / std::max<size_t>(1, a.potions.size() + a.relics.size()));
    for (auto& pot : a.potions) {
        Rect r = box(left + dx / 2, 685, dx - 4, 47);
        left += dx;
        if (pot.consumed)
            continue;
        potions.push_back({pot.slot, r});
        if (!art(p, look.potion(pot.defId), r))
            caption(p, look.tr(pot.nameKey, "药 " + to_string(pot.slot)), r, 14);
    }
    for (auto id : a.relics) {
        if (!art(p, look.relic(id), box(left + dx / 2, 685, dx - 4, 47)))
            caption(p, "遗物 " + to_string(id), box(left + dx / 2, 685, dx, 40), 14);
        left += dx;
    }
    auto drawPile = [&](PileType type, float x, const string& key, const string& label, size_t count) {
        piles[type] = box(x, 62, 92, 104);
        pile(p, x, key, label, count);
    };
    drawPile(PileType::Draw, 86, "draw", "抽牌", a.drawPileCount);
    drawPile(PileType::Discard, 1113, "discard", "弃牌", a.discardPileCount);
    drawPile(PileType::Exhaust, 1212, "exhaust", "消耗", a.exhaustPileCount);
    art(p, green ? "ui/energy_orb_silent" : "ui/energy_orb", box(86, 179, 104, 104));
    caption(p, to_string(a.energy), box(86, 184, 65, 66), 42);
    caption(p, "能量", box(86, 148, 60, 25), 15);
    float gap = std::min(163.f, 690.f / std::max(1, int(a.hand.size()) - 1));
    i = 0;
    for (auto& card : a.hand) {
        float off = gap * (i++ - (a.hand.size() - 1) * .5f);
        Rect r = box(640 + off, 111 - 0.00007f * off * off, 151, 208);
        cards.push_back({card.uid, r});
        cardFace(p, r, card, look, green);
    }
}
} // namespace spire::render
