#pragma once

#include "spire/battle/content_loader.hpp"
#include "core/model/ContentDatabase.h"
#include <stdexcept>

namespace spire::battle::detail {
// Numeric IDs are public. Native strings are the original engine's dispatch keys.
struct Catalog {
    mutable ::spire::ContentDatabase database;
    std::unordered_map<CardId,std::string> cards, potions, relics, enemies;
};

inline void require(bool valid, const std::string& reason) {
    if (!valid) throw std::invalid_argument(reason);
}
inline CharacterClass heroClass(const std::string& key) {
    for (auto c : {CharacterClass::Ironclad,CharacterClass::Silent,CharacterClass::Necrobinder,CharacterClass::Regent})
        if (key == characterClassKey(c)) return c;
    throw std::invalid_argument("Unknown heroClass " + key);
}

TargetType publicTarget(::spire::TargetType type);
std::shared_ptr<const Catalog> compileRegistry(const ContentRegistry& source, const EffectLibrary& effects);
} // namespace spire::battle::detail
