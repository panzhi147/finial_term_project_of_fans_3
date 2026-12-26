#pragma once

#include "core/model/Card.h"
#include "json/document.h"
#include <stdexcept>

namespace spire::cardPickJson {
/*
    write 将卡牌选择信息写入 JSON。
    -w      JSON 写入器。
    -card   卡牌数据。
*/
template<class Writer> void write(Writer& w, const CardInstance& card) {
    if (!card.minPick && !card.maxPick) return;
    if (!validPickPair(card.minPick, card.maxPick)) throw std::invalid_argument("Invalid card selection range");
    w.Key("minPick"); w.Int(*card.minPick);
    w.Key("maxPick"); w.Int(*card.maxPick);
}

// Validate before mutating the destination run. A missing pair on old saves
// inherits the card definition. An explicit zero must survive a round trip.
/*
    validate 检查卡牌选择信息的格式。
    -v   卡牌对应的 JSON 值。
*/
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

/*
    read 从 JSON 恢复卡牌选择信息。
    -v      卡牌对应的 JSON 值。
    -card   接收选择信息的卡牌实例。
*/
inline void read(const rapidjson::Value& v, CardInstance& card) {
    if (!v.HasMember("minPick")) return;
    card.minPick = v["minPick"].GetInt();
    card.maxPick = v["maxPick"].GetInt();
}
} // namespace spire::cardPickJson
