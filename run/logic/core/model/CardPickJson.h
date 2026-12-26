#pragma once

#include "core/model/Card.h"
#include "json/document.h"
#include <stdexcept>

namespace spire::cardPickJson {
template<class Writer> void write(Writer& w, const CardInstance& card) {
    if (!card.minPick && !card.maxPick) return;
    if (!validPickPair(card.minPick, card.maxPick)) throw std::invalid_argument("Invalid card selection range");
    w.Key("minPick"); w.Int(*card.minPick);
    w.Key("maxPick"); w.Int(*card.maxPick);
}

// Validate before mutating the destination run. A missing pair on old saves
// inherits the card definition. An explicit zero must survive a round trip.
inline bool validate(const rapidjson::Value& v) {
    if (v.IsArray()) {
        for (const auto& member : v.GetArray()) if (!validate(member)) return false;
    } else if (v.IsObject()) {
        if (v.HasMember("minPick") || (v.HasMember("maxPick") && !v.HasMember("req"))) {
            if (!v.HasMember("minPick") || !v["minPick"].IsInt() ||
                !v.HasMember("maxPick") || !v["maxPick"].IsInt() ||
                !PickRange{v["minPick"].GetInt(), v["maxPick"].GetInt()}.valid()) return false;
        }
        for (auto it = v.MemberBegin(); it != v.MemberEnd(); ++it)
            if (!validate(it->value)) return false;
    }
    return true;
}

inline void read(const rapidjson::Value& v, CardInstance& card) {
    if (!v.HasMember("minPick")) return;
    card.minPick = v["minPick"].GetInt();
    card.maxPick = v["maxPick"].GetInt();
}
} // namespace spire::cardPickJson
