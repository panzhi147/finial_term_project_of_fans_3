#pragma once
#include "global/rendering/global_pages.hpp"
#include "battle/rendering/playback.hpp"
#include "spire/battle/content_loader.hpp"
#include <algorithm>

namespace spire::render {
using HeroPresets = std::unordered_map<string, battle::CharacterPreset>;
inline string heroName(const battle::CharacterPreset& hero) {
    return hero.id == "regent" ? "储君" : hero.name;
}
inline std::vector<Entry> heroEntries(const HeroPresets& heroes) {
    std::vector<Entry> entries;
    for (const auto& [id, h] : heroes)
        entries.push_back(
            {id, heroName(h),
             "生命 " + std::to_string(h.maxHp) + "   ·   能量 " + std::to_string(h.maxEnergy),
             "sprites/" + h.sprite});
    std::sort(entries.begin(), entries.end(),
              [](const Entry& a, const Entry& b) { return a.id < b.id; });
    return entries;
}
std::vector<string> encyclopediaRows(const battle::ContentRegistry& db, const Appearance& look);
Appearance battleAppearance(const battle::ContentRegistry& db, const HeroPresets& heroes);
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
} // namespace spire::render
