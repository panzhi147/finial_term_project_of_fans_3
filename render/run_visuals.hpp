#pragma once
#include "global_pages.hpp"
#include "playback.hpp"
#include "src/match.hpp"
#include <algorithm>

namespace spire::render {
// 资源沿用本项目图片包。名字、费用、效果和角色顺序均由单局目录提供。
inline string heroSkin(size_t index) {
    switch (index) {
    case 0:
        return "ironclad";
    case 1:
        return "silent";
    case 2:
        return "regent";
    default:
        return "";
    }
}
inline std::vector<Entry> heroEntries(const Catalog& catalog) {
    std::vector<Entry> entries;
    for (size_t i = 0; i < catalog.heroes.size(); ++i) {
        const auto& h = catalog.heroes[i];
        entries.push_back({std::to_string(i), h.name,
                           "生命 " + std::to_string(h.hp) + "   ·   能量 " + std::to_string(h.energy),
                           "sprites/hero_" + heroSkin(i)});
    }
    return entries;
}
inline Appearance matchAppearance(const Match& match) {
    Appearance look;
    const auto& db = match.catalog().content;
    const char* artKeys[] = {"starlight_slash", "defend_r",     "flash_of_steel", "poisoned_stab",
                             "catalyst",        "acrobatics",   "falling_star",   "backflip",
                             "deadly_poison",   "gather_light", "stardust_dart",  "blood"};
    for (const auto& card : db.cards()) {
        look.artById[card.id] =
            card.id < std::size(artKeys) ? "cards/art_" + string(artKeys[card.id]) : "ui/hud_deck";
        look.description[card.id] = spire::describe(card.effects);
        look.upgradedDescription[card.id] = card.upgradedEffects.empty()
                                                ? look.description[card.id]
                                                : spire::describe(card.upgradedEffects);
    }
    const char* relicKeys[] = {"anchor", "bag_of_marbles", "vajra", "akabeko", "lantern"};
    for (auto& relic : db.relics()) {
        auto key = "relic." + std::to_string(relic.id);
        look.text[key] = relic.key;
        if (relic.id < std::size(relicKeys))
            look.images[key] = "relics/relic_" + string(relicKeys[relic.id]);
    }
    look.images["potion.0"] = "potions/potion_blood";
    look.images["status.0"] = "powers/power_poison";
    look.text["status.0"] = db.status(0).key;
    look.enemies = {{0, "sprites/enemy_byrdonis"},
                    {1, "sprites/enemy_boss_guardian"},
                    {2, "sprites/enemy_boss_kin_priest"}};
    const auto& heroes = match.config().heroes;
    for (auto& actor : match.view().party) {
        look.names[actor.id] = match.actorName(actor.id);
        // Match::actorName 使用从 1 开始的出战编号，查询牌堆仍传完整 EntityId。
        if (actor.id && actor.id <= heroes.size())
            look.heroes[actor.id] = heroSkin(heroes[actor.id - 1]);
    }
    for (auto& enemy : match.view().enemies) {
        look.names[enemy.id] = match.actorName(enemy.id);
        for (auto move : db.enemy(enemy.defId).pattern)
            look.intents[move] =
                db.move(move).block ? "intents/intent_attack_defend" : "intents/intent_attack";
    }
    return look;
}
// 输入方先确认可见性，再于开窗、切换、战斗推进时调用。滚动不查询。
inline void showPile(BattleRenderer& ui, const battle::BattleService* service, battle::EntityId actor,
                     battle::PileType type) {
    if (!service) {
        ui.closeDeck();
        return;
    }
    const auto& party = service->view().party;
    if (std::none_of(party.begin(), party.end(), [actor](const auto& a) { return a.id == actor; })) {
        ui.closeDeck();
        return;
    }
    ui.openPile(actor, type, service->pile(actor, type));
}
inline void tickMatch(Playback& playback, Match& match, float dt, bool skip = false) {
    playback.tick(match.view(), match.takeEvents(), dt, skip);
}
} // namespace spire::render
