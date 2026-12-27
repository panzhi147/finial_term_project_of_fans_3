#pragma once
#include "shared/EventLog.h"
#include "run/logic/core/model/RunState.h"

namespace spire::rooms {
inline std::string potionName(const std::string& id) {
    const auto* def = ContentDatabase::instance().findPotion(id);
    return def ? def->name : id;
}

inline std::string potionAt(const RunState& run, int slot) {
    const auto& items = run.localPlayer().potions;
    if (slot < 0 || static_cast<std::size_t>(slot) >= items.size()) return "未知药水";
    return potionName(items[slot].defId);
}

inline std::string relicName(const std::string& id) {
    const auto* def = ContentDatabase::instance().findRelic(id);
    return def ? def->name : id;
}

inline void recordResult(const RunState& run, const std::string& text) {
    journal::write(text);
    journal::snapshot(run);
}
} // namespace spire::rooms
