#pragma once
#include <string_view>
#include <vector>

namespace spire::offers {

// Both the campaign database and the public battle catalog use these fields.
// This rule only applies to offered cards. Events and card effects can still
// create special cards, curses and statuses.
template<class Definition>
bool eligible(const Definition& card, std::string_view hero, bool multiplayer) {
    using Type = decltype(card.type);
    using Rarity = decltype(card.rarity);
    return (!card.multiplayerOnly || multiplayer) &&
           (card.cardClass == "Colorless" || (!hero.empty() && card.cardClass == hero)) &&
           (card.type == Type::Attack || card.type == Type::Skill || card.type == Type::Power) &&
           (card.rarity == Rarity::Common || card.rarity == Rarity::Uncommon || card.rarity == Rarity::Rare);
}

// Preserve the original RNG draws for existing seeds. If random retries
// run out, scan for an eligible unused card instead of repeating slot 0.
template<class Definition, class Random, class Seen, class Allowed>
const Definition* pickUnique(const std::vector<const Definition*>& pool, Random& rng,
                             Seen& seen, Allowed allowed) {
    if (pool.empty()) return nullptr;
    auto take = [&](const Definition* card) {
        return allowed(card->id) && seen.insert(card->id).second;
    };
    for (int attempt = 0; attempt < 24; ++attempt) {
        const auto* card = pool[static_cast<std::size_t>(rng.nextInt(0, static_cast<int>(pool.size()) - 1))];
        if (take(card)) return card;
    }
    for (const auto* card : pool)
        if (take(card)) return card;
    return nullptr;
}

} // namespace spire::offers
