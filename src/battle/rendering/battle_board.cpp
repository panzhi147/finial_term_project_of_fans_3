#include "battle/rendering/battle_board.hpp"
#include <algorithm>

namespace spire::render {
using namespace battle;
using std::to_string;
namespace {
template <class Map, class Key> string lookup(const Map &map, Key id, const string &fallback) {
    auto i = map.find(id);
    return i == map.end() ? fallback : i->second;
}
const Color3B red{255, 78, 79};
void number(Node *p, const string &value, Rect r, int size, Color3B color = ivory) {
    Rect shadow = r;
    shadow.origin += Vec2(1, -2);
    caption(p, value, shadow, size, ink);
    caption(p, value, r, size, color);
}
void vulnerable(Node *p, Rect r) {
    auto *d = cocos2d::DrawNode::create();
    p->addChild(d);
    d->setPosition(center(r));
    d->setScale(std::min(r.size.width, r.size.height) / 32);
    const cocos2d::Color4F c{.98f, .16f, .19f, 1};
    d->drawSolidCircle({-6, 5}, 8, 0, 24, c);
    d->drawSolidCircle({6, 5}, 8, 0, 24, c);
    d->drawTriangle({-14, 5}, {14, 5}, {0, -14}, c);
    const cocos2d::Color4F line{.24f, .02f, .04f, 1};
    d->drawSegment({1, 12}, {-3, 2}, 1.5f, line);
    d->drawSegment({-3, 2}, {3, 2}, 1.5f, line);
    d->drawSegment({3, 2}, {-1, -11}, 1.5f, line);
}
template <class Unit>
void figure(Board &board, Node *p, const Unit &u, float x, float w, const string &key,
            const string &name, bool selected, const Appearance &look) {
    const float foot = 249;
    Rect bounds = box(x, foot + 115, w, 230);
    if (u.alive)
        board.units[u.id] = bounds;
    auto *base = group(p, "Unit_" + to_string(u.id));
    auto *shadow = cocos2d::DrawNode::create();
    base->addChild(shadow);
    shadow->setScaleY(.09f);
    shadow->setPosition(x, foot + 6);
    shadow->drawSolidCircle({0, 0}, w * .42f, 0, 48, {0, 0, 0, .54f});
    cocos2d::Sprite *sprite = nullptr;
    if constexpr (std::is_same_v<Unit, BattleActorView>)
        if (u.alive)
            sprite = animatedArt(base, u.characterId, box(x, foot + 126, w, 252));
    if (!sprite)
        sprite = art(base, key, box(x, foot + 115, w, 230));
    if (sprite) {
        sprite->setAnchorPoint({.5f, 0});
        sprite->setPosition(x, foot - 2);
        if (!u.alive)
            sprite->setOpacity(70);
        board.figures[u.id] = sprite;
    }
    if (!u.alive || selected)
        caption(base, name + (u.alive ? "" : " · 倒地"), box(x, foot + 244, w, 25), 16, gold);
    float len = std::min(w - 16, 158.f);
    Rect bar = box(x, foot - 30, len, 12);
    fill(base, bar, ink);
    float ratio = u.maxHp > 0 ? std::clamp(float(u.hp) / u.maxHp, 0.f, 1.f) : 0;
    if (ratio > 0)
        fill(base, {bar.getMinX() + 2, bar.getMinY() + 2, (len - 4) * ratio, 8}, red);
    frame(base, bar, u.block > 0 ? aqua : Color3B{37, 67, 65}, 1.5f);
    number(base, to_string(u.hp) + "/" + to_string(u.maxHp), box(x, foot - 29, len * .7f, 26), 19);
    if (u.block > 0) {
        Rect shield = box(bar.getMinX(), foot - 29, 38, 38);
        art(base, "ui/ui_block", shield);
        number(base, to_string(u.block), shield, 17);
    }
    float step = std::min(36.f, len / std::max<size_t>(1, u.statuses.size()));
    int idx = 0;
    for (auto &st : u.statuses) {
        auto key = "status." + to_string(st.id);
        auto title = look.tr(key, look.tr(st.nameKey, "状态"));
        float sx = bar.getMinX() + step * (idx++ + .5f);
        Rect area = box(sx, 193, step - 1, 30);
        const bool hurt = title == "易伤" || look.icon(key, "") == "powers/power_vulnerable";
        if (hurt)
            vulnerable(base, area);
        else if (!art(base, look.icon(key, ""), area))
            caption(base, title, area, 14, gold);
        number(base, to_string(st.stacks), box(sx + step * .3f, 185, 20, 18), 15, hurt ? red : ivory);
        board.hints.push_back({area, title + "  × " + to_string(st.stacks),
                               hurt ? "受到攻击时承受更多伤害。" : name + " 的当前状态"});
    }
}
} // namespace
cocos2d::Sprite *animatedArt(Node *p, const string &name, Rect area) {
    auto path = "rooms/" + name + "_";
    auto sprite = art(p, path + "0", area);
    if (!sprite)
        return nullptr;
    auto anim = cocos2d::Animation::create();
    for (int i = 0; i < 32; i++)
        anim->addSpriteFrameWithFile("Resources/images/" + path + to_string(i) + ".png");
    anim->setDelayPerUnit((name.find("restsite_") == 0 ? 7.f
                           : name == "neow"            ? 12.f
                           : name == "silent"          ? 1.07f
                           : name == "regent"          ? 9.f
                                                       : 2.f) /
                          32.f);
    sprite->runAction(cocos2d::RepeatForever::create(cocos2d::Animate::create(anim)));
    return sprite;
}
void Board::hud(Node *p, const BattleView &v, const BattleActorView &a, const Appearance &look) {
    art(p, "hud/top_bar", box(640, 689, 1280, 62), true);
    auto control = [&](string key, float x, string icon, string title, string detail) {
        Rect area = box(x, 694, 45, 45);
        buttons[key] = area;
        art(p, "hud/" + icon, area);
        hints.push_back({area, title, detail});
    };
    control("DeckButton", 1190, "top_bar_deck", "牌组", "查看本场出战牌组。");
    control("PauseButton", 1244, "top_bar_settings", "暂停", "打开战斗菜单。");
    if (look.deckSize)
        number(p, to_string(*look.deckSize), box(1204, 681, 28, 20), 16);
    buttons["MapButton"] = box(1137, 694, 46, 46);
    art(p, "hud/top_bar_map", box(1137, 694, 41, 41));
    hints.push_back({buttons["MapButton"], "地图",
                     "遭遇编号 " + to_string(v.encounter) + "   第 " + to_string(v.round) + " 回合"});
    auto portrait = box(35, 694, 46, 46);
    art(p, "hud/top_bar_char_backdrop", portrait);
    art(p, "hud/" + a.characterId, box(35, 694, 40, 40));
    hints.push_back(
        {portrait, lookup(look.names, a.id, a.characterId), "第 " + to_string(v.round) + " 回合"});
    art(p, "hud/top_bar_heart", box(94, 694, 34, 34));
    auto hp = to_string(a.hp) + "/" + to_string(a.maxHp);
    number(p, hp, box(148, 694, 74, 32), 21, red);
    hints.push_back({box(131, 694, 110, 40), "生命值", hp + "   格挡 " + to_string(a.block)});
    if (look.goldCount) {
        art(p, "hud/top_bar_gold", box(227, 694, 33, 33));
        number(p, to_string(*look.goldCount), box(270, 694, 53, 32), 21, gold);
        hints.push_back(
            {box(252, 694, 92, 42), "金币", "当前持有 " + to_string(*look.goldCount) + " 枚金币。"});
    }
    size_t slots = 3;
    for (const auto &pot : a.potions)
        slots = std::max(slots, size_t(pot.slot) + 1);
    float dx = std::min(46.f, 164.f / slots);
    fill(p, box(391, 694, dx * slots + 10, 42), ink, 212);
    auto slotRect = [&](int index) {
        return box(391 + (index + .5f - slots * .5f) * dx, 694, dx - 3, 38);
    };
    for (size_t j = 0; j < slots; j++) {
        auto area = slotRect(j);
        float x = area.getMidX();
        auto flask = group(p);
        flask->setPosition(x, 694);
        flask->setRotation(46);
        flask->setScale(std::min(1.f, dx / 39));
        auto d = cocos2d::DrawNode::create();
        flask->addChild(d);
        d->drawSegment({0, -10}, {0, 6}, 6, {.18f, .23f, .25f, 1});
        d->drawSegment({-2, -9}, {-2, 6}, 1, {.25f, .30f, .31f, 1});
        fill(flask, box(0, 11, 8, 6), {49, 63, 69});
        fill(flask, box(0, 14, 12, 3), {63, 77, 81});
    }
    for (const auto &pot : a.potions) {
        if (pot.consumed)
            continue;
        auto area = slotRect(pot.slot);
        potions.push_back({pot.slot, area});
        auto key = "potion." + to_string(pot.defId);
        if (!art(p, look.potion(pot.defId), area))
            caption(p, "药水", area, 13);
        hints.push_back({area, look.tr(key, "药水"), look.tr(key + ".desc", "拖动以使用。")});
    }
    if (look.floor) {
        art(p, "hud/top_bar_floor", box(530, 694, 33, 33));
        number(p, to_string(*look.floor), box(564, 694, 35, 32), 21);
        hints.push_back({box(546, 694, 70, 44), "第 " + to_string(*look.floor) + " 层",
                         "第 " + to_string(v.round) + " 回合"});
    }
    dx = std::min(45.f, 620.f / std::max<size_t>(1, a.relics.size()));
    int j = 0;
    for (auto id : a.relics) {
        auto area = box(30 + dx * j++, 638, dx - 2, 42);
        auto key = "relic." + to_string(id);
        if (!art(p, look.relic(id), area))
            caption(p, look.tr(key, "遗物"), area, 14);
        hints.push_back({area, look.tr(key, "遗物"), look.tr(key + ".desc", "已装备")});
    }
}
void Board::draw(Node *p, const BattleView &v, EntityId selected, const Appearance &look) {
    p->removeAllChildren();
    *this = Board{};
    for (auto layer : {"00", "01_c", "02_c"})
        art(p, string("hud/dock_") + layer, screen, true);
    art(p, "hud/dock_03_c", box(640, 507, 1280, 426), true);
    art(p, "hud/dock_04_b", box(640, 196, 1280, 392), true);
    art(p, "hud/dock_05_b", screen, true);
    fill(p, screen, {15, 32, 71}, 83);

    auto *shade = cocos2d::LayerGradient::create({5, 9, 18, 0}, {5, 9, 18, 244}, {0, -1});
    shade->setContentSize({1280, 310});
    p->addChild(shade);
    buttons["EndTurnButton"] = box(1165, 169, 184, 58);
    art(p, "ui/btn_end_turn", box(1165, 169, 222, 92), true);
    const bool waiting = std::any_of(v.party.begin(), v.party.end(), [&](const auto& a) {
        return a.id == selected && a.endedTurn &&
               std::find(v.readyActors.begin(), v.readyActors.end(), a.id) != v.readyActors.end();
    });
    caption(p, waiting ? "取消结束" : "结束回合", buttons["EndTurnButton"], 23);

    const BattleActorView *actor = nullptr;
    float step = std::min(274.f, 566.f / std::max<size_t>(1, v.party.size()));
    int i = 0;
    for (const auto &a : v.party) {
        float x = 305 + step * (i++ - (v.party.size() - 1) * .5f);
        if (v.party.size() == 1 && a.characterId == "necrobinder") {
            x = 199;
            if (a.ostyHp > 0 && a.ostyMaxHp > 0) {
                auto companion = group(p, "Osty");
                auto fire = cocos2d::DrawNode::create();
                companion->addChild(fire);
                auto flame = [fire](float t) {
                    fire->clear();
                    for (int edge = 1; edge >= 0; --edge)
                        for (int i = 0; i < 38; i++) {
                            float u = i / 38.f;
                            float x = 386 - 42 * u + 6 * u * sinf(t * 9 + u * 13), y = 374 + 69 * u;
                            float radius = (1 - u) * (30 + 4 * sinf(u * 18 + t * 12));
                            if (edge)
                                fire->drawDot({x, y}, radius + 2, {.08f, .55f, 1.f, .55f});
                            else
                                fire->drawDot({x, y}, radius,
                                              {.02f, .05f + .35f * u, .13f + .81f * u, 1});
                        }
                };
                flame(0);
                fire->schedule(
                    [flame, t = 0.f](float dt) mutable {
                        t += dt;
                        flame(t);
                    },
                    .04f, "fire");
                auto hand = art(companion, "sprites/osty_0", box(414, 333, 176, 124));
                if (hand) {
                    auto idle = cocos2d::Animation::create();
                    for (int j = 0; j < 12; ++j)
                        idle->addSpriteFrameWithFile("Resources/images/sprites/osty_" + to_string(j) + ".png");
                    idle->setDelayPerUnit(1.f / 18);
                    hand->runAction(cocos2d::RepeatForever::create(cocos2d::Animate::create(idle)));
                }
                fill(companion, box(414, 257, 165, 16), ink);
                fill(companion, box(414, 257, 160, 10), {60, 22, 33});
                fill(companion, Rect(334, 252, 160.f * a.ostyHp / a.ostyMaxHp, 10), red);
                number(companion, to_string(a.ostyHp) + "/" + to_string(a.ostyMaxHp),
                       box(414, 257, 140, 26), 19);
                art(companion, "menu/die_for_you_power", box(349, 233, 30, 30));
                hints.push_back({box(414, 335, 174, 235), "奥斯提 · 为你而死",
                                 "奥斯提会吸收未被格挡的攻击伤害，直至生命耗尽。"});
            }
        }
        string hero = lookup(look.heroes, a.id, "");
        string title = lookup(look.names, a.id,
                              hero == "silent"     ? "静默猎手"
                              : hero == "ironclad" ? "铁甲战士"
                                                   : "角色 " + to_string(a.id));
        figure(*this, p, a, x, step - 10,
               hero.empty() ? "intents/intent_unknown"
                            : look.icon("character." + hero + ".portrait", "sprites/hero_" + hero),
               title + (v.party.size() > 1 && a.alive && a.endedTurn ? " · 已结束" : ""),
               v.party.size() > 1 && (selected == a.id || a.endedTurn), look);
        if (a.id == selected)
            actor = &a;
    }
    step = std::min(276.f, 643.f / std::max<size_t>(1, v.enemies.size()));
    i = 0;
    for (const auto &e : v.enemies) {
        float x = 946 + step * (i++ - (v.enemies.size() - 1) * .5f);
        figure(*this, p, e, x, step - 12, lookup(look.enemies, e.defId, "intents/intent_unknown"),
               lookup(look.names, e.id, "敌人 " + to_string(e.id)), false, look);
        if (!e.alive)
            continue;
        string kind = e.intentHits ? (e.intentBlock ? "attack_defend" : "attack")
                                   : (e.intentBlock ? "defend" : "unknown");
        string values;
        if (e.intentHits) {
            values = e.intentTargets.size() > 1 ? "攻击" : to_string(e.intentValue);
            if (e.intentHits > 1)
                values += " × " + to_string(e.intentHits);
        }
        if (e.intentBlock)
            values += " 格挡 " + to_string(e.intentBlock);
        float y = std::min(574.f, units.at(e.id).getMaxY() + 33);
        if (figures.count(e.id))
            y = std::min(574.f, figures.at(e.id)->getBoundingBox().getMaxY() + 40);
        art(p, lookup(look.intents, e.intentMove, "intents/intent_" + kind), box(x, y, 47, 47));
        number(p, values, box(x, y - 18, step - 18, 23), 17);
        string targets;
        for (auto id : e.intentTargets) {
            if (!targets.empty())
                targets += "、";
            targets += lookup(look.names, id, to_string(id));
        }
        if (targets.empty() && e.intentTarget != kNoEntity)
            targets = lookup(look.names, e.intentTarget, to_string(e.intentTarget));
        hints.push_back({box(x, y - 7, 90, 69), e.intentName.empty() ? "敌方意图" : e.intentName,
                         values + (targets.empty() ? "" : "   目标 · " + targets)});
    }
    if (!actor) {
        caption(p, "等待行动", box(640, 109, 340, 60), 27, muted);
        return;
    }
    auto &a = *actor;
    bool green = lookup(look.heroes, a.id, "") == "silent";
    hud(p, v, a, look);
    auto drawPile = [&](PileType type, float x, string key, string title, size_t count) {
        auto area = box(x, 47, 78, 86);
        piles[type] = area;
        art(p, "ui/pile_" + key, box(x, 47, 71, 71));
        auto badge = box(x + (x < 640 ? 19 : -18), 31, 36, 36);
        art(p, "hud/pile_button_count", badge);
        number(p, to_string(count), badge, 17);
        hints.push_back({area, title, "共 " + to_string(count) + " 张，点击查看。"});
    };
    drawPile(PileType::Draw, 49, "draw", "抽牌堆", a.drawPileCount);
    drawPile(PileType::Discard, 1230, "discard", "弃牌堆", a.discardPileCount);
    drawPile(PileType::Exhaust, 1142, "exhaust", "消耗堆", a.exhaustPileCount);
    auto orb = box(108, 152, 92, 92);
    auto energyIcon = art(p, "cards/orb_" + a.characterId, orb);
    if (!energyIcon)
        energyIcon = art(p, "ui/energy_orb", orb);
    if (energyIcon && !a.energy)
        energyIcon->setColor({124, 117, 129});
    number(p, to_string(a.energy) + "/" + to_string(a.maxEnergy), box(108, 154, 67, 37), 26,
           a.energy ? ivory : red);
    if (a.characterId == "regent" || a.stars || a.forgeBonus) {
        auto area = box(78, 110, 63, 63);
        art(p, "hud/energy_star", area);
        number(p, to_string(a.stars), box(78, 110, 32, 27), 19);
        hints.push_back(
            {area, "辉星", "剩余 " + to_string(a.stars) + "   铸造加成 " + to_string(a.forgeBonus)});
    }
    hints.push_back({orb, "能量", "用于打出手牌。"});
    float gap = std::min(132.f, 700.f / std::max(1, int(a.hand.size()) - 1));
    i = 0;
    for (const auto &card : a.hand) {
        float off = gap * (i++ - (a.hand.size() - 1) * .5f);
        Rect area = box(640 + off, 39 - .00038f * off * off, 167, 230);
        float angle = off * .024f;
        cards.push_back({card.uid, area, angle});
        auto *pivot = group(p, "Hand_" + to_string(card.uid));
        pivot->setPosition(center(area));
        pivot->setRotation(angle);
        cardFace(pivot, box(0, 0, 167, 230), card, look, green, a.energy);
    }
}
} // namespace spire::render
