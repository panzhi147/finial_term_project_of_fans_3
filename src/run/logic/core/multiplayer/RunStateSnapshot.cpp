#include "run/logic/core/model/CardPickJson.h"
#include "run/logic/core/multiplayer/RunStateSnapshot.h"
#include "core/model/CombatEngine.h"
#include "core/model/ContentDatabase.h"
#include "run/logic/core/model/RunState.h"
#include "json/document.h"
#include "json/stringbuffer.h"
#include "json/writer.h"
#include <algorithm>
#include <vector>

namespace spire {

namespace {

using JsonWriter = rapidjson::Writer<rapidjson::StringBuffer>;

void writeCardInstance(JsonWriter& w, const CardInstance& c, bool includeCombatFields) {
    w.StartObject();
    w.Key("uid"); w.Uint(c.uid.value());
    w.Key("id"); w.String(c.defId.c_str());
    w.Key("upg"); w.Bool(c.upgraded);
    cardPickJson::write(w, c);
    if (includeCombatFields) {
        if (c.combatCostDelta != 0) { w.Key("ccd"); w.Int(c.combatCostDelta); }
        if (c.combatDamageBonus != 0) { w.Key("cdb"); w.Int(c.combatDamageBonus); }
        if (c.tempTurnCost != -1) { w.Key("ttc"); w.Int(c.tempTurnCost); }
    }
    w.EndObject();
}

void readCardInstance(const rapidjson::Value& v, CardInstance& c) {
    c = CardInstance{};
    if (v.HasMember("uid") && v["uid"].IsUint()) c.uid = CardInstanceId(v["uid"].GetUint());
    if (v.HasMember("id") && v["id"].IsString()) c.defId = v["id"].GetString();
    if (v.HasMember("upg") && v["upg"].IsBool()) c.upgraded = v["upg"].GetBool();
    cardPickJson::read(v, c);
    if (v.HasMember("ccd") && v["ccd"].IsInt()) c.combatCostDelta = v["ccd"].GetInt();
    if (v.HasMember("cdb") && v["cdb"].IsInt()) c.combatDamageBonus = v["cdb"].GetInt();
    if (v.HasMember("ttc") && v["ttc"].IsInt()) c.tempTurnCost = v["ttc"].GetInt();
}

void writeCardArray(JsonWriter& w, const std::vector<CardInstance>& cards, bool includeCombatFields) {
    w.StartArray();
    for (const auto& c : cards) writeCardInstance(w, c, includeCombatFields);
    w.EndArray();
}

void readCardArray(const rapidjson::Value& arr, std::vector<CardInstance>& out) {
    out.clear();
    if (!arr.IsArray()) return;
    out.reserve(arr.Size());
    for (const auto& v : arr.GetArray()) {
        if (!v.IsObject()) continue;
        CardInstance c;
        readCardInstance(v, c);
        out.push_back(std::move(c));
    }
}

void writePowers(JsonWriter& w, const PowerCollection& powers) {
    std::vector<PowerInstance> list;
    list.reserve(powers.entries().size());
    for (const auto& kv : powers.entries()) list.push_back(kv.second);
    std::sort(list.begin(), list.end(), [](const PowerInstance& a, const PowerInstance& b) {
        return static_cast<int>(a.id) < static_cast<int>(b.id);
    });
    w.StartArray();
    for (const auto& pi : list) {
        w.StartObject();
        w.Key("id"); w.Int(static_cast<int>(pi.id));
        w.Key("amt"); w.Int(pi.amount);
        if (pi.justApplied) { w.Key("ja"); w.Bool(true); }
        w.EndObject();
    }
    w.EndArray();
}

void readPowers(const rapidjson::Value& arr, PowerCollection& powers) {
    powers.clear();
    if (!arr.IsArray()) return;
    for (const auto& v : arr.GetArray()) {
        if (!v.IsObject()) continue;
        if (!v.HasMember("id") || !v["id"].IsInt()) continue;
        const int rawId = v["id"].GetInt();
        if (rawId < 0 || rawId >= static_cast<int>(PowerId::Count)) continue;
        const int amt = (v.HasMember("amt") && v["amt"].IsInt()) ? v["amt"].GetInt() : 0;
        const bool ja = (v.HasMember("ja") && v["ja"].IsBool()) ? v["ja"].GetBool() : false;
        powers.setWithFlag(static_cast<PowerId>(rawId), amt, ja);
    }
}

void writePlayer(JsonWriter& w, const Player& p) {
    w.StartObject();
    w.Key("uid"); w.Uint(p.uid.value());
    w.Key("name"); w.String(p.name().c_str());
    w.Key("cls"); w.Int(static_cast<int>(p.characterClass));
    w.Key("hp"); w.Int(p.hp());
    w.Key("maxHp"); w.Int(p.maxHp());
    w.Key("blk"); w.Int(p.block());
    w.Key("down"); w.Bool(p.downedInCombat);
    w.Key("en"); w.Int(p.energy);
    w.Key("maxEn"); w.Int(p.maxEnergy);
    w.Key("gold"); w.Int(p.gold);
    w.Key("potSlots"); w.Int(p.maxPotionSlots);
    w.Key("hpLossCnt"); w.Int(p.combatHpLossCount);
    w.Key("atkCombat"); w.Int(p.attacksPlayedThisCombat);
    w.Key("atkTurn"); w.Int(p.attacksPlayedThisTurn);
    w.Key("stars"); w.Int(p.stars);
    w.Key("starsTurn"); w.Int(p.starsGainedThisTurn);
    w.Key("forge"); w.Int(p.forgeBonus);
    w.Key("ostyHp"); w.Int(p.ostyHp);
    w.Key("ostyMax"); w.Int(p.ostyMaxHp);
    w.Key("hpLostTurn"); w.Int(p.hpLostThisTurn);

    w.Key("relics");
    w.StartArray();
    for (const auto& r : p.relics) {
        w.StartObject();
        w.Key("id"); w.String(r.defId.c_str());
        w.Key("cnt"); w.Int(r.counter);
        if (r.usedThisCombat) { w.Key("used"); w.Bool(true); }
        w.EndObject();
    }
    w.EndArray();

    w.Key("pots");
    w.StartArray();
    for (const auto& pot : p.potions) w.String(pot.defId.c_str());
    w.EndArray();

    w.Key("powers");
    writePowers(w, p.powers());
    w.EndObject();
}

void readPlayer(const rapidjson::Value& v, Player& p) {
    p = Player{};
    if (v.HasMember("uid") && v["uid"].IsUint()) p.uid = PlayerId(v["uid"].GetUint());
    if (v.HasMember("name") && v["name"].IsString()) p.setName(v["name"].GetString());
    if (v.HasMember("cls") && v["cls"].IsInt()) {
        p.characterClass = static_cast<CharacterClass>(std::clamp(v["cls"].GetInt(), 0, 3));
    }
    const int maxHp = (v.HasMember("maxHp") && v["maxHp"].IsInt()) ? v["maxHp"].GetInt() : characterMaxHp(p.characterClass);
    const int hp = (v.HasMember("hp") && v["hp"].IsInt()) ? v["hp"].GetInt() : maxHp;
    p.initHp(hp, maxHp);
    if (v.HasMember("blk") && v["blk"].IsInt()) p.setBlock(v["blk"].GetInt());
    if (v.HasMember("down") && v["down"].IsBool()) p.downedInCombat = v["down"].GetBool();
    if (v.HasMember("en") && v["en"].IsInt()) p.energy = v["en"].GetInt();
    if (v.HasMember("maxEn") && v["maxEn"].IsInt()) p.maxEnergy = v["maxEn"].GetInt();
    if (v.HasMember("gold") && v["gold"].IsInt()) p.gold = v["gold"].GetInt();
    if (v.HasMember("potSlots") && v["potSlots"].IsInt()) p.maxPotionSlots = v["potSlots"].GetInt();
    if (v.HasMember("hpLossCnt") && v["hpLossCnt"].IsInt()) p.combatHpLossCount = v["hpLossCnt"].GetInt();
    if (v.HasMember("atkCombat") && v["atkCombat"].IsInt()) p.attacksPlayedThisCombat = v["atkCombat"].GetInt();
    if (v.HasMember("atkTurn") && v["atkTurn"].IsInt()) p.attacksPlayedThisTurn = v["atkTurn"].GetInt();
    if (v.HasMember("stars") && v["stars"].IsInt()) p.stars = v["stars"].GetInt();
    if (v.HasMember("starsTurn") && v["starsTurn"].IsInt()) p.starsGainedThisTurn = v["starsTurn"].GetInt();
    if (v.HasMember("forge") && v["forge"].IsInt()) p.forgeBonus = v["forge"].GetInt();
    if (v.HasMember("ostyHp") && v["ostyHp"].IsInt()) p.ostyHp = v["ostyHp"].GetInt();
    if (v.HasMember("ostyMax") && v["ostyMax"].IsInt()) p.ostyMaxHp = v["ostyMax"].GetInt();
    if (v.HasMember("hpLostTurn") && v["hpLostTurn"].IsInt()) p.hpLostThisTurn = v["hpLostTurn"].GetInt();

    p.relics.clear();
    if (v.HasMember("relics") && v["relics"].IsArray()) {
        for (const auto& rv : v["relics"].GetArray()) {
            if (!rv.IsObject()) continue;
            RelicInstance ri;
            if (rv.HasMember("id") && rv["id"].IsString()) ri.defId = rv["id"].GetString();
            if (rv.HasMember("cnt") && rv["cnt"].IsInt()) ri.counter = rv["cnt"].GetInt();
            if (rv.HasMember("used") && rv["used"].IsBool()) ri.usedThisCombat = rv["used"].GetBool();
            p.relics.push_back(std::move(ri));
        }
    }

    p.potions.clear();
    if (v.HasMember("pots") && v["pots"].IsArray()) {
        for (const auto& pv : v["pots"].GetArray()) {
            if (pv.IsString()) p.potions.push_back(PotionInstance{pv.GetString()});
        }
    }

    if (v.HasMember("powers")) readPowers(v["powers"], p.powers());
}

void writeMonster(JsonWriter& w, const Monster& m) {
    w.StartObject();
    w.Key("uid"); w.Uint(m.uid.value());
    w.Key("defId"); w.String(m.defId.c_str());
    w.Key("name"); w.String(m.name().c_str());
    w.Key("spr"); w.String(m.spriteKey.c_str());
    w.Key("scale"); w.Double(static_cast<double>(m.spriteScale));
    w.Key("tr"); w.Int(m.tintR);
    w.Key("tg"); w.Int(m.tintG);
    w.Key("tb"); w.Int(m.tintB);
    w.Key("tier"); w.Int(static_cast<int>(m.tier));
    w.Key("hp"); w.Int(m.hp());
    w.Key("maxHp"); w.Int(m.maxHp());
    w.Key("blk"); w.Int(m.block());
    w.Key("powers"); writePowers(w, m.powers());

    w.Key("intent");
    w.StartObject();
    w.Key("type"); w.Int(static_cast<int>(m.intent.type));
    w.Key("mid"); w.Int(m.intent.moveId);
    w.Key("mname"); w.String(m.intent.moveName.c_str());
    w.Key("dmg"); w.Int(m.intent.baseDamage);
    w.Key("hits"); w.Int(m.intent.hitCount);
    w.Key("blk"); w.Int(m.intent.blockGain);
    w.Key("dp"); w.Int(static_cast<int>(m.intent.debuffPower));
    w.Key("da"); w.Int(m.intent.debuffAmount);
    w.Key("bp"); w.Int(static_cast<int>(m.intent.buffPower));
    w.Key("ba"); w.Int(m.intent.buffAmount);
    if (!m.intent.statusCardId.empty()) { w.Key("sc"); w.String(m.intent.statusCardId.c_str()); }
    if (m.intent.statusCount != 0) { w.Key("scn"); w.Int(m.intent.statusCount); }
    if (m.intent.healAllies != 0) { w.Key("ha"); w.Int(m.intent.healAllies); }
    if (m.intent.buffAllMonsters) { w.Key("bam"); w.Bool(true); }
    if (m.intent.blockAllMonsters) { w.Key("blam"); w.Bool(true); }
    w.EndObject();

    w.Key("hist");
    w.StartArray();
    for (int mv : m.moveHistory) w.Int(mv);
    w.EndArray();

    w.Key("tc"); w.Int(m.turnCount);
    w.Key("phase"); w.Int(m.aiPhase);
    w.Key("asleep"); w.Bool(m.asleep);
    w.Key("split"); w.Bool(m.splitTriggered);
    w.Key("msBase"); w.Int(m.modeShiftBase);
    w.Key("msRem"); w.Int(m.modeShiftRemaining);
    w.Key("defMode"); w.Bool(m.defensiveMode);
    w.Key("slot"); w.Int(m.slotIndex);
    if (m.flankingSource.isValid()) { w.Key("flank"); w.Uint(m.flankingSource.value()); }
    if (!m.attacksReceivedByPlayerThisTurn.empty()) {
        w.Key("ar");
        w.StartArray();
        for (const auto& kv : m.attacksReceivedByPlayerThisTurn) {
            w.StartArray();
            w.Uint(kv.first);
            w.Int(kv.second);
            w.EndArray();
        }
        w.EndArray();
    }
    w.EndObject();
}

void readMonster(const rapidjson::Value& v, Monster& m) {
    m = Monster{};
    if (v.HasMember("uid") && v["uid"].IsUint()) m.uid = MonsterInstanceId(v["uid"].GetUint());
    if (v.HasMember("defId") && v["defId"].IsString()) m.defId = v["defId"].GetString();
    if (v.HasMember("name") && v["name"].IsString()) m.setName(v["name"].GetString());
    if (v.HasMember("spr") && v["spr"].IsString()) m.spriteKey = v["spr"].GetString();
    if (v.HasMember("scale") && v["scale"].IsNumber()) m.spriteScale = static_cast<float>(v["scale"].GetDouble());
    if (v.HasMember("tr") && v["tr"].IsInt()) m.tintR = v["tr"].GetInt();
    if (v.HasMember("tg") && v["tg"].IsInt()) m.tintG = v["tg"].GetInt();
    if (v.HasMember("tb") && v["tb"].IsInt()) m.tintB = v["tb"].GetInt();
    if (v.HasMember("tier") && v["tier"].IsInt()) m.tier = static_cast<MonsterTier>(v["tier"].GetInt());
    const int maxHp = (v.HasMember("maxHp") && v["maxHp"].IsInt()) ? v["maxHp"].GetInt() : 30;
    const int hp = (v.HasMember("hp") && v["hp"].IsInt()) ? v["hp"].GetInt() : maxHp;
    m.initHp(hp, maxHp);
    if (v.HasMember("blk") && v["blk"].IsInt()) m.setBlock(v["blk"].GetInt());
    if (v.HasMember("powers")) readPowers(v["powers"], m.powers());

    if (v.HasMember("intent") && v["intent"].IsObject()) {
        const auto& iv = v["intent"];
        if (iv.HasMember("type") && iv["type"].IsInt()) m.intent.type = static_cast<IntentType>(iv["type"].GetInt());
        if (iv.HasMember("mid") && iv["mid"].IsInt()) m.intent.moveId = iv["mid"].GetInt();
        if (iv.HasMember("mname") && iv["mname"].IsString()) m.intent.moveName = iv["mname"].GetString();
        if (iv.HasMember("dmg") && iv["dmg"].IsInt()) m.intent.baseDamage = iv["dmg"].GetInt();
        if (iv.HasMember("hits") && iv["hits"].IsInt()) m.intent.hitCount = iv["hits"].GetInt();
        if (iv.HasMember("blk") && iv["blk"].IsInt()) m.intent.blockGain = iv["blk"].GetInt();
        if (iv.HasMember("dp") && iv["dp"].IsInt()) m.intent.debuffPower = static_cast<PowerId>(iv["dp"].GetInt());
        if (iv.HasMember("da") && iv["da"].IsInt()) m.intent.debuffAmount = iv["da"].GetInt();
        if (iv.HasMember("bp") && iv["bp"].IsInt()) m.intent.buffPower = static_cast<PowerId>(iv["bp"].GetInt());
        if (iv.HasMember("ba") && iv["ba"].IsInt()) m.intent.buffAmount = iv["ba"].GetInt();
        if (iv.HasMember("sc") && iv["sc"].IsString()) m.intent.statusCardId = iv["sc"].GetString();
        if (iv.HasMember("scn") && iv["scn"].IsInt()) m.intent.statusCount = iv["scn"].GetInt();
        if (iv.HasMember("ha") && iv["ha"].IsInt()) m.intent.healAllies = iv["ha"].GetInt();
        if (iv.HasMember("bam") && iv["bam"].IsBool()) m.intent.buffAllMonsters = iv["bam"].GetBool();
        if (iv.HasMember("blam") && iv["blam"].IsBool()) m.intent.blockAllMonsters = iv["blam"].GetBool();
    }

    if (v.HasMember("hist") && v["hist"].IsArray()) {
        for (const auto& hv : v["hist"].GetArray()) {
            if (hv.IsInt()) m.moveHistory.push_back(hv.GetInt());
        }
    }
    if (v.HasMember("tc") && v["tc"].IsInt()) m.turnCount = v["tc"].GetInt();
    if (v.HasMember("phase") && v["phase"].IsInt()) m.aiPhase = v["phase"].GetInt();
    if (v.HasMember("asleep") && v["asleep"].IsBool()) m.asleep = v["asleep"].GetBool();
    if (v.HasMember("split") && v["split"].IsBool()) m.splitTriggered = v["split"].GetBool();
    if (v.HasMember("msBase") && v["msBase"].IsInt()) m.modeShiftBase = v["msBase"].GetInt();
    if (v.HasMember("msRem") && v["msRem"].IsInt()) m.modeShiftRemaining = v["msRem"].GetInt();
    if (v.HasMember("defMode") && v["defMode"].IsBool()) m.defensiveMode = v["defMode"].GetBool();
    if (v.HasMember("slot") && v["slot"].IsInt()) m.slotIndex = v["slot"].GetInt();
    if (v.HasMember("flank") && v["flank"].IsUint()) m.flankingSource = PlayerId(v["flank"].GetUint());
    if (v.HasMember("ar") && v["ar"].IsArray()) {
        for (const auto& pair : v["ar"].GetArray()) {
            if (pair.IsArray() && pair.Size() == 2 && pair[0].IsUint() && pair[1].IsInt()) {
                m.attacksReceivedByPlayerThisTurn[pair[0].GetUint()] = pair[1].GetInt();
            }
        }
    }
}

void writeRewards(JsonWriter& w, const CombatRewards& rw) {
    w.StartObject();
    w.Key("g"); w.Int(rw.gold);
    if (!rw.potionId.empty()) { w.Key("pot"); w.String(rw.potionId.c_str()); }
    if (!rw.relicId.empty()) { w.Key("rel"); w.String(rw.relicId.c_str()); }
    if (!rw.extraRelicId.empty()) { w.Key("exRel"); w.String(rw.extraRelicId.c_str()); }
    w.Key("gc"); w.Bool(rw.goldClaimed);
    w.Key("pc"); w.Bool(rw.potionClaimed);
    w.Key("rc"); w.Bool(rw.relicClaimed);
    w.Key("ec"); w.Bool(rw.extraRelicClaimed);
    w.Key("cc"); w.Bool(rw.cardClaimed);
    w.Key("cards");
    writeCardArray(w, rw.cardChoices, false);
    w.EndObject();
}

void readRewards(const rapidjson::Value& v, CombatRewards& rw) {
    rw = CombatRewards{};
    if (v.HasMember("g") && v["g"].IsInt()) rw.gold = v["g"].GetInt();
    if (v.HasMember("pot") && v["pot"].IsString()) rw.potionId = v["pot"].GetString();
    if (v.HasMember("rel") && v["rel"].IsString()) rw.relicId = v["rel"].GetString();
    if (v.HasMember("exRel") && v["exRel"].IsString()) rw.extraRelicId = v["exRel"].GetString();
    if (v.HasMember("gc") && v["gc"].IsBool()) rw.goldClaimed = v["gc"].GetBool();
    if (v.HasMember("pc") && v["pc"].IsBool()) rw.potionClaimed = v["pc"].GetBool();
    if (v.HasMember("rc") && v["rc"].IsBool()) rw.relicClaimed = v["rc"].GetBool();
    if (v.HasMember("ec") && v["ec"].IsBool()) rw.extraRelicClaimed = v["ec"].GetBool();
    if (v.HasMember("cc") && v["cc"].IsBool()) rw.cardClaimed = v["cc"].GetBool();
    if (v.HasMember("cards")) readCardArray(v["cards"], rw.cardChoices);
}

void writeShop(JsonWriter& w, const ShopInventory& sh) {
    w.StartObject();
    w.Key("remUsed"); w.Bool(sh.removalUsedThisShop);
    w.Key("cards");
    w.StartArray();
    for (const auto& sc : sh.cards) {
        w.StartObject();
        w.Key("c"); writeCardInstance(w, sc.card, false);
        w.Key("p"); w.Int(sc.price);
        w.Key("sale"); w.Bool(sc.onSale);
        w.Key("sold"); w.Bool(sc.sold);
        w.EndObject();
    }
    w.EndArray();
    w.Key("relics");
    w.StartArray();
    for (const auto& sr : sh.relics) {
        w.StartObject();
        w.Key("id"); w.String(sr.relicId.c_str());
        w.Key("p"); w.Int(sr.price);
        w.Key("sold"); w.Bool(sr.sold);
        w.EndObject();
    }
    w.EndArray();
    w.Key("pots");
    w.StartArray();
    for (const auto& sp : sh.potions) {
        w.StartObject();
        w.Key("id"); w.String(sp.potionId.c_str());
        w.Key("p"); w.Int(sp.price);
        w.Key("sold"); w.Bool(sp.sold);
        w.EndObject();
    }
    w.EndArray();
    w.EndObject();
}

void readShop(const rapidjson::Value& v, ShopInventory& sh) {
    sh = ShopInventory{};
    if (v.HasMember("remUsed") && v["remUsed"].IsBool()) sh.removalUsedThisShop = v["remUsed"].GetBool();
    if (v.HasMember("cards") && v["cards"].IsArray()) {
        for (const auto& cv : v["cards"].GetArray()) {
            if (!cv.IsObject()) continue;
            ShopCardEntry sc;
            if (cv.HasMember("c") && cv["c"].IsObject()) readCardInstance(cv["c"], sc.card);
            if (cv.HasMember("p") && cv["p"].IsInt()) sc.price = cv["p"].GetInt();
            if (cv.HasMember("sale") && cv["sale"].IsBool()) sc.onSale = cv["sale"].GetBool();
            if (cv.HasMember("sold") && cv["sold"].IsBool()) sc.sold = cv["sold"].GetBool();
            sh.cards.push_back(std::move(sc));
        }
    }
    if (v.HasMember("relics") && v["relics"].IsArray()) {
        for (const auto& rv : v["relics"].GetArray()) {
            if (!rv.IsObject()) continue;
            ShopRelicEntry sr;
            if (rv.HasMember("id") && rv["id"].IsString()) sr.relicId = rv["id"].GetString();
            if (rv.HasMember("p") && rv["p"].IsInt()) sr.price = rv["p"].GetInt();
            if (rv.HasMember("sold") && rv["sold"].IsBool()) sr.sold = rv["sold"].GetBool();
            sh.relics.push_back(std::move(sr));
        }
    }
    if (v.HasMember("pots") && v["pots"].IsArray()) {
        for (const auto& pv : v["pots"].GetArray()) {
            if (!pv.IsObject()) continue;
            ShopPotionEntry sp;
            if (pv.HasMember("id") && pv["id"].IsString()) sp.potionId = pv["id"].GetString();
            if (pv.HasMember("p") && pv["p"].IsInt()) sp.price = pv["p"].GetInt();
            if (pv.HasMember("sold") && pv["sold"].IsBool()) sp.sold = pv["sold"].GetBool();
            sh.potions.push_back(std::move(sp));
        }
    }
}

void writeU32Set(JsonWriter& w, const std::unordered_set<std::uint32_t>& s) {
    std::vector<std::uint32_t> vals(s.begin(), s.end());
    std::sort(vals.begin(), vals.end());
    w.StartArray();
    for (std::uint32_t v : vals) w.Uint(v);
    w.EndArray();
}

void readU32Set(const rapidjson::Value& arr, std::unordered_set<std::uint32_t>& out) {
    out.clear();
    if (!arr.IsArray()) return;
    for (const auto& v : arr.GetArray()) {
        if (v.IsUint()) out.insert(v.GetUint());
    }
}

void writeU32IntMap(JsonWriter& w, const std::unordered_map<std::uint32_t, int>& m) {
    std::vector<std::uint32_t> keys;
    keys.reserve(m.size());
    for (const auto& kv : m) keys.push_back(kv.first);
    std::sort(keys.begin(), keys.end());
    w.StartArray();
    for (std::uint32_t k : keys) {
        w.StartArray();
        w.Uint(k);
        w.Int(m.at(k));
        w.EndArray();
    }
    w.EndArray();
}

void readU32IntMap(const rapidjson::Value& arr, std::unordered_map<std::uint32_t, int>& out) {
    out.clear();
    if (!arr.IsArray()) return;
    for (const auto& p : arr.GetArray()) {
        if (p.IsArray() && p.Size() == 2 && p[0].IsUint() && p[1].IsInt()) {
            out[p[0].GetUint()] = p[1].GetInt();
        }
    }
}

void writeU32StrMap(JsonWriter& w, const std::unordered_map<std::uint32_t, std::string>& m) {
    std::vector<std::uint32_t> keys;
    keys.reserve(m.size());
    for (const auto& kv : m) keys.push_back(kv.first);
    std::sort(keys.begin(), keys.end());
    w.StartArray();
    for (std::uint32_t k : keys) {
        w.StartArray();
        w.Uint(k);
        w.String(m.at(k).c_str());
        w.EndArray();
    }
    w.EndArray();
}

void readU32StrMap(const rapidjson::Value& arr, std::unordered_map<std::uint32_t, std::string>& out) {
    out.clear();
    if (!arr.IsArray()) return;
    for (const auto& p : arr.GetArray()) {
        if (p.IsArray() && p.Size() == 2 && p[0].IsUint() && p[1].IsString()) {
            out[p[0].GetUint()] = p[1].GetString();
        }
    }
}

} // namespace

/*
    serializeMapJson 单独编码地图结构，供地图变更时同步。
    -map   要发送的地图。
*/
std::string RunStateSnapshot::serializeMapJson(const SpireMap& map) {
    rapidjson::StringBuffer sb;
    JsonWriter w(sb);
    w.StartObject();
    w.Key("act"); w.Int(map.actNumber);
    w.Key("boss"); w.String(map.actBossId.c_str());
    w.Key("nodes");
    w.StartArray();
    for (const auto& n : map.nodes) {
        w.StartObject();
        w.Key("id"); w.Uint(n.id.value());
        w.Key("fl"); w.Int(n.floor);
        w.Key("col"); w.Int(n.col);
        w.Key("jx"); w.Double(static_cast<double>(n.jitterX));
        w.Key("jy"); w.Double(static_cast<double>(n.jitterY));
        w.Key("t"); w.Int(static_cast<int>(n.type));
        w.Key("vis"); w.Bool(n.visited);
        w.Key("enc"); w.Int(n.encounterId);
        w.Key("nx");
        w.StartArray();
        for (const auto& nxt : n.nextNodes) w.Uint(nxt.value());
        w.EndArray();
        w.EndObject();
    }
    w.EndArray();
    w.EndObject();
    return sb.GetString();
}

/*
    deserializeMapJson 解析地图结构。
    -jsonText   待读取的 JSON 文本。
    -outMap     接收解析后的地图。
    返回 解析成功时为 true。
*/
bool RunStateSnapshot::deserializeMapJson(const std::string& jsonText, SpireMap& outMap) {
    rapidjson::Document doc;
    doc.Parse(jsonText.c_str());
    if (doc.HasParseError() || !doc.IsObject()) return false;
    SpireMap m;
    if (doc.HasMember("act") && doc["act"].IsInt()) m.actNumber = doc["act"].GetInt();
    if (doc.HasMember("boss") && doc["boss"].IsString()) m.actBossId = doc["boss"].GetString();
    if (doc.HasMember("nodes") && doc["nodes"].IsArray()) {
        for (const auto& nv : doc["nodes"].GetArray()) {
            if (!nv.IsObject()) continue;
            MapNode node;
            if (nv.HasMember("id") && nv["id"].IsUint()) node.id = MapNodeId(nv["id"].GetUint());
            if (nv.HasMember("fl") && nv["fl"].IsInt()) node.floor = nv["fl"].GetInt();
            if (nv.HasMember("col") && nv["col"].IsInt()) node.col = nv["col"].GetInt();
            if (nv.HasMember("jx") && nv["jx"].IsNumber()) node.jitterX = static_cast<float>(nv["jx"].GetDouble());
            if (nv.HasMember("jy") && nv["jy"].IsNumber()) node.jitterY = static_cast<float>(nv["jy"].GetDouble());
            if (nv.HasMember("t") && nv["t"].IsInt()) node.type = static_cast<RoomType>(nv["t"].GetInt());
            if (nv.HasMember("vis") && nv["vis"].IsBool()) node.visited = nv["vis"].GetBool();
            if (nv.HasMember("enc") && nv["enc"].IsInt()) node.encounterId = nv["enc"].GetInt();
            if (nv.HasMember("nx") && nv["nx"].IsArray()) {
                for (const auto& nx : nv["nx"].GetArray()) {
                    if (nx.IsUint()) node.nextNodes.push_back(MapNodeId(nx.GetUint()));
                }
            }
            m.nodes.push_back(std::move(node));
        }
    }
    outMap = std::move(m);
    return true;
}

/*
    serializeStateJson 将联机单局状态编码为 JSON。
    -run   当前单局状态。
*/
std::string RunStateSnapshot::serializeStateJson(const RunState& run) {
    rapidjson::StringBuffer sb;
    JsonWriter w(sb);
    w.StartObject();

    w.Key("ver"); w.Uint64(run.stateVersion_);
    w.Key("mapVer"); w.Uint64(run.mapVersion_);
    w.Key("seed"); w.Uint64(run.rng_.masterSeed());
    w.Key("act"); w.Int(run.currentAct_);
    w.Key("pendAct"); w.Bool(run.pendingActTransition_);
    w.Key("floor"); w.Int(run.currentFloor_);
    w.Key("nodeId"); w.Uint(run.currentNodeId_.value());
    w.Key("roomType"); w.Int(static_cast<int>(run.currentRoomType_));
    w.Key("phase"); w.Int(static_cast<int>(run.fsm_.currentState()));
    w.Key("evId"); w.String(run.activeEventId_.c_str());
    w.Key("restDone"); w.Bool(run.restActionTaken_);
    w.Key("trOpen"); w.Bool(run.treasureOpened_);
    w.Key("evDone"); w.Bool(run.eventResolved_);
    w.Key("evSum"); w.String(run.eventSummary_.c_str());
    w.Key("deckGen"); w.Uint(run.deckIdGen_.peekNext());
    w.Key("nFight"); w.Int(run.normalFightCount_);
    w.Key("eFight"); w.Int(run.eliteFightCount_);
    w.Key("usedN");
    w.StartArray();
    for (int id : run.usedNormalEncounters_) w.Int(id);
    w.EndArray();
    w.Key("usedE");
    w.StartArray();
    for (int id : run.usedEliteEncounters_) w.Int(id);
    w.EndArray();

    w.Key("stats");
    w.StartObject();
    w.Key("ms"); w.Int(run.stats_.monstersSlain);
    w.Key("es"); w.Int(run.stats_.elitesSlain);
    w.Key("dmg"); w.Int(run.stats_.totalDamageDealt);
    w.Key("cp"); w.Int(run.stats_.cardsPlayed);
    w.Key("ge"); w.Int(run.stats_.goldEarned);
    w.EndObject();

    // Primary player + deck
    w.Key("player"); writePlayer(w, run.player_);
    w.Key("deck"); writeCardArray(w, run.masterDeck_, false);

    // Allies + decks
    w.Key("allies");
    w.StartArray();
    for (const auto& a : run.allies_) writePlayer(w, a);
    w.EndArray();
    w.Key("allyDecks");
    w.StartArray();
    for (const auto& ad : run.allyDecks_) writeCardArray(w, ad, false);
    w.EndArray();

    // Per-player room/event/rest/pity/rewards/shops
    w.Key("offline"); writeU32Set(w, run.offlinePlayers_);
    w.Key("rr"); writeU32Set(w, run.roomReadyPlayers_);
    w.Key("restSet"); writeU32Set(w, run.restActionTakenByPlayer_);
    w.Key("evSet"); writeU32Set(w, run.eventResolvedByPlayer_);
    w.Key("evSums"); writeU32StrMap(w, run.eventSummaryByPlayer_);
    w.Key("restSums"); writeU32StrMap(w, run.restSummaryByPlayer_);
    w.Key("shopRem"); writeU32IntMap(w, run.shopRemovalsByPlayer_);
    w.Key("cardPity"); writeU32IntMap(w, run.cardRarityPityByPlayer_);
    w.Key("potChance"); writeU32IntMap(w, run.potionDropChanceByPlayer_);
    w.Key("rwGoldC"); writeU32Set(w, run.rewardGoldClaimed_);
    w.Key("rwRelC"); writeU32Set(w, run.rewardRelicClaimed_);
    w.Key("rwExRelC"); writeU32Set(w, run.rewardExtraRelicClaimed_);
    w.Key("rwPotC"); writeU32Set(w, run.rewardPotionClaimed_);
    w.Key("rwCardC"); writeU32Set(w, run.rewardCardClaimed_);

    w.Key("rws");
    w.StartArray();
    for (const auto& kv : run.rewardsByPlayer_) {
        w.StartObject();
        w.Key("pid"); w.Uint(kv.first);
        w.Key("rw"); writeRewards(w, kv.second);
        w.EndObject();
    }
    w.EndArray();

    w.Key("shops");
    w.StartArray();
    for (const auto& kv : run.shopsByPlayer_) {
        w.StartObject();
        w.Key("pid"); w.Uint(kv.first);
        w.Key("sh"); writeShop(w, kv.second);
        w.EndObject();
    }
    w.EndArray();

    // Map vote session
    w.Key("votes");
    w.StartArray();
    for (const auto& kv : run.mapVote_.votes_) {
        w.StartArray();
        w.Uint(kv.first);
        w.Uint(kv.second.value());
        w.EndArray();
    }
    w.EndArray();

    // Treasure draft
    w.Key("trDraft");
    w.StartObject();
    w.Key("players");
    w.StartArray();
    for (PlayerId pid : run.treasureDraft_.players_) w.Uint(pid.value());
    w.EndArray();
    w.Key("relics");
    w.StartArray();
    for (const auto& rid : run.treasureDraft_.relics_) w.String(rid.c_str());
    w.EndArray();
    w.Key("picked");
    writeU32IntMap(w, run.treasureDraft_.pickedIndex_);
    w.Key("claimed");
    w.StartArray();
    for (const auto& kv : run.treasureDraft_.claimedBySlot_) {
        w.StartArray();
        w.Int(kv.first);
        w.Uint(kv.second.value());
        w.EndArray();
    }
    w.EndArray();
    w.Key("rps");
    w.StartArray();
    for (const auto& kv : run.treasureDraft_.rpsMoves_) {
        w.StartArray();
        w.Uint(kv.first);
        w.Int(static_cast<int>(kv.second));
        w.EndArray();
    }
    w.EndArray();
    w.Key("awarded");
    writeU32StrMap(w, run.treasureDraft_.awarded_);
    w.Key("res"); w.Bool(run.treasureDraft_.resolved_);
    w.EndObject();

    // Active CombatEngine snapshot
    const bool hasCombat = (run.combat_ != nullptr);
    w.Key("hasCombat"); w.Bool(hasCombat);
    if (hasCombat) {
        const CombatEngine& ce = *run.combat_;
        w.Key("combat");
        w.StartObject();
        w.Key("phase"); w.Int(static_cast<int>(ce.fsm_.currentState()));
        w.Key("turn"); w.Int(ce.turnNumber_);
        w.Key("elite"); w.Bool(ce.isElite_);
        w.Key("boss"); w.Bool(ce.isBoss_);
        w.Key("dmg"); w.Int(ce.totalDamageDealt_);
        w.Key("kills"); w.Int(ce.monstersKilled_);
        w.Key("cGen"); w.Uint(ce.cardIdGen_.peekNext());
        w.Key("mGen"); w.Uint(ce.monsterIdGen_.peekNext());

        w.Key("barrier");
        w.StartArray();
        for (const auto& kv : ce.turnBarrier_.readyByPlayer_) {
            w.StartArray();
            w.Uint(kv.first);
            w.Bool(kv.second);
            w.EndArray();
        }
        w.EndArray();

        w.Key("slots");
        w.StartArray();
        for (const auto& s : ce.slots_) {
            w.StartObject();
            w.Key("pid"); w.Uint(s.player ? s.player->uid.value() : 0U);
            w.Key("draw"); writeCardArray(w, s.drawPile, true);
            w.Key("hand"); writeCardArray(w, s.hand, true);
            w.Key("disc"); writeCardArray(w, s.discardPile, true);
            w.Key("exh"); writeCardArray(w, s.exhaustPile, true);
            w.Key("dTurn"); w.Bool(s.discardedThisTurn);
            w.Key("tEnd"); w.Bool(s.turnEnded);
            w.Key("tForce"); w.Bool(s.turnForcedEnded);
            w.Key("played"); w.Int(s.cardsPlayedThisTurn);

            w.Key("hasFlight"); w.Bool(s.inFlightCard.has_value());
            if (s.inFlightCard.has_value()) {
                w.Key("flight"); writeCardInstance(w, *s.inFlightCard, true);
                w.Key("fAtk"); w.Bool(s.inFlightIsAttack);
                w.Key("fPow"); w.Bool(s.inFlightIsPower);
                w.Key("fTm"); w.Uint(s.inFlightTarget.value());
                w.Key("fTa"); w.Uint(s.inFlightTargetAlly.value());
            }

            w.Key("choice");
            w.StartObject();
            w.Key("act"); w.Bool(s.pendingChoice.active);
            if (s.pendingChoice.active) {
                w.Key("purp"); w.Int(static_cast<int>(s.pendingChoice.purpose));
                w.Key("req"); w.Int(s.pendingChoice.minPick);
                w.Key("maxPick"); w.Int(s.pendingChoice.maxPick);
                w.Key("title"); w.String(s.pendingChoice.promptTitle.c_str());
                w.Key("cands"); writeCardArray(w, s.pendingChoice.candidates, true);
            }
            w.EndObject();
            w.EndObject();
        }
        w.EndArray();

        w.Key("monsters");
        w.StartArray();
        for (const auto& m : ce.monsters_) writeMonster(w, m);
        w.EndArray();
        w.EndObject();
    }

    w.EndObject();
    return sb.GetString();
}

/*
    applySnapshot 用主机快照更新本机状态。
    -run   当前单局状态。
    -env   主机发送的快照包。
    返回 应用成功时为 true。
*/
bool RunStateSnapshot::applySnapshot(RunState& run, const StateSnapshotEnvelope& env) {
    if (env.stateJson.empty()) return false;
    rapidjson::Document doc;
    doc.Parse(env.stateJson.c_str());
    if (doc.HasParseError() || !doc.IsObject() || !cardPickJson::validate(doc)) return false;

    if (!env.mapJson.empty()) {
        deserializeMapJson(env.mapJson, run.map_);
    }

    if (doc.HasMember("seed") && doc["seed"].IsUint64()) {
        const std::uint64_t seed = doc["seed"].GetUint64();
        if (run.rng_.masterSeed() != seed) {
            run.rng_.reseed(seed);
        }
    }
    if (doc.HasMember("act") && doc["act"].IsInt()) run.currentAct_ = std::clamp(doc["act"].GetInt(), 1, RunState::kMaxActs);
    if (doc.HasMember("pendAct") && doc["pendAct"].IsBool()) run.pendingActTransition_ = doc["pendAct"].GetBool();
    if (doc.HasMember("floor") && doc["floor"].IsInt()) run.currentFloor_ = doc["floor"].GetInt();
    if (doc.HasMember("nodeId") && doc["nodeId"].IsUint()) run.currentNodeId_ = MapNodeId(doc["nodeId"].GetUint());
    if (doc.HasMember("roomType") && doc["roomType"].IsInt()) run.currentRoomType_ = static_cast<RoomType>(doc["roomType"].GetInt());
    if (doc.HasMember("evId") && doc["evId"].IsString()) {
        run.activeEventId_ = doc["evId"].GetString();
        run.activeEvent_ = run.activeEventId_.empty() ? nullptr : ContentDatabase::instance().findEvent(run.activeEventId_);
    }
    if (doc.HasMember("restDone") && doc["restDone"].IsBool()) run.restActionTaken_ = doc["restDone"].GetBool();
    if (doc.HasMember("trOpen") && doc["trOpen"].IsBool()) run.treasureOpened_ = doc["trOpen"].GetBool();
    if (doc.HasMember("evDone") && doc["evDone"].IsBool()) run.eventResolved_ = doc["evDone"].GetBool();
    if (doc.HasMember("evSum") && doc["evSum"].IsString()) run.eventSummary_ = doc["evSum"].GetString();
    if (doc.HasMember("deckGen") && doc["deckGen"].IsUint()) run.deckIdGen_.reset(doc["deckGen"].GetUint());
    if (doc.HasMember("nFight") && doc["nFight"].IsInt()) run.normalFightCount_ = doc["nFight"].GetInt();
    if (doc.HasMember("eFight") && doc["eFight"].IsInt()) run.eliteFightCount_ = doc["eFight"].GetInt();
    run.usedNormalEncounters_.clear();
    if (doc.HasMember("usedN") && doc["usedN"].IsArray()) {
        for (const auto& v : doc["usedN"].GetArray()) if (v.IsInt()) run.usedNormalEncounters_.push_back(v.GetInt());
    }
    run.usedEliteEncounters_.clear();
    if (doc.HasMember("usedE") && doc["usedE"].IsArray()) {
        for (const auto& v : doc["usedE"].GetArray()) if (v.IsInt()) run.usedEliteEncounters_.push_back(v.GetInt());
    }

    if (doc.HasMember("stats") && doc["stats"].IsObject()) {
        const auto& st = doc["stats"];
        if (st.HasMember("ms") && st["ms"].IsInt()) run.stats_.monstersSlain = st["ms"].GetInt();
        if (st.HasMember("es") && st["es"].IsInt()) run.stats_.elitesSlain = st["es"].GetInt();
        if (st.HasMember("dmg") && st["dmg"].IsInt()) run.stats_.totalDamageDealt = st["dmg"].GetInt();
        if (st.HasMember("cp") && st["cp"].IsInt()) run.stats_.cardsPlayed = st["cp"].GetInt();
        if (st.HasMember("ge") && st["ge"].IsInt()) run.stats_.goldEarned = st["ge"].GetInt();
    }

    // Reconstruct party players & decks FIRST so CombatEngine slots can safely bind pointers.
    if (doc.HasMember("player") && doc["player"].IsObject()) {
        readPlayer(doc["player"], run.player_);
    }
    if (doc.HasMember("deck")) {
        readCardArray(doc["deck"], run.masterDeck_);
    }
    run.allies_.clear();
    if (doc.HasMember("allies") && doc["allies"].IsArray()) {
        for (const auto& av : doc["allies"].GetArray()) {
            if (!av.IsObject()) continue;
            Player a;
            readPlayer(av, a);
            run.allies_.push_back(std::move(a));
        }
    }
    run.allyDecks_.clear();
    if (doc.HasMember("allyDecks") && doc["allyDecks"].IsArray()) {
        for (const auto& dv : doc["allyDecks"].GetArray()) {
            std::vector<CardInstance> d;
            readCardArray(dv, d);
            run.allyDecks_.push_back(std::move(d));
        }
    }

    // Per-player coop maps/sets
    run.offlinePlayers_.clear();
    if (doc.HasMember("offline")) readU32Set(doc["offline"], run.offlinePlayers_);
    if (doc.HasMember("rr")) readU32Set(doc["rr"], run.roomReadyPlayers_);
    if (doc.HasMember("restSet")) readU32Set(doc["restSet"], run.restActionTakenByPlayer_);
    if (doc.HasMember("evSet")) readU32Set(doc["evSet"], run.eventResolvedByPlayer_);
    if (doc.HasMember("evSums")) readU32StrMap(doc["evSums"], run.eventSummaryByPlayer_);
    if (doc.HasMember("restSums")) readU32StrMap(doc["restSums"], run.restSummaryByPlayer_);
    if (doc.HasMember("shopRem")) readU32IntMap(doc["shopRem"], run.shopRemovalsByPlayer_);
    if (doc.HasMember("cardPity")) readU32IntMap(doc["cardPity"], run.cardRarityPityByPlayer_);
    if (doc.HasMember("potChance")) readU32IntMap(doc["potChance"], run.potionDropChanceByPlayer_);
    if (doc.HasMember("rwGoldC")) readU32Set(doc["rwGoldC"], run.rewardGoldClaimed_);
    if (doc.HasMember("rwRelC")) readU32Set(doc["rwRelC"], run.rewardRelicClaimed_);
    if (doc.HasMember("rwExRelC")) readU32Set(doc["rwExRelC"], run.rewardExtraRelicClaimed_);
    if (doc.HasMember("rwPotC")) readU32Set(doc["rwPotC"], run.rewardPotionClaimed_);
    if (doc.HasMember("rwCardC")) readU32Set(doc["rwCardC"], run.rewardCardClaimed_);

    run.rewardsByPlayer_.clear();
    if (doc.HasMember("rws") && doc["rws"].IsArray()) {
        for (const auto& entry : doc["rws"].GetArray()) {
            if (!entry.IsObject() || !entry.HasMember("pid") || !entry["pid"].IsUint() || !entry.HasMember("rw")) continue;
            CombatRewards rw;
            readRewards(entry["rw"], rw);
            run.rewardsByPlayer_[entry["pid"].GetUint()] = std::move(rw);
        }
    }

    run.shopsByPlayer_.clear();
    if (doc.HasMember("shops") && doc["shops"].IsArray()) {
        for (const auto& entry : doc["shops"].GetArray()) {
            if (!entry.IsObject() || !entry.HasMember("pid") || !entry["pid"].IsUint() || !entry.HasMember("sh")) continue;
            ShopInventory sh;
            readShop(entry["sh"], sh);
            run.shopsByPlayer_[entry["pid"].GetUint()] = std::move(sh);
        }
    }

    // Map votes
    run.mapVote_.votes_.clear();
    if (doc.HasMember("votes") && doc["votes"].IsArray()) {
        for (const auto& pair : doc["votes"].GetArray()) {
            if (pair.IsArray() && pair.Size() == 2 && pair[0].IsUint() && pair[1].IsUint()) {
                run.mapVote_.votes_[pair[0].GetUint()] = MapNodeId(pair[1].GetUint());
            }
        }
    }

    // Treasure draft
    if (doc.HasMember("trDraft") && doc["trDraft"].IsObject()) {
        const auto& tv = doc["trDraft"];
        auto& td = run.treasureDraft_;
        td.players_.clear();
        if (tv.HasMember("players") && tv["players"].IsArray()) {
            for (const auto& pv : tv["players"].GetArray()) if (pv.IsUint()) td.players_.push_back(PlayerId(pv.GetUint()));
        }
        td.relics_.clear();
        if (tv.HasMember("relics") && tv["relics"].IsArray()) {
            for (const auto& rv : tv["relics"].GetArray()) if (rv.IsString()) td.relics_.push_back(rv.GetString());
        }
        if (tv.HasMember("picked")) readU32IntMap(tv["picked"], td.pickedIndex_);
        td.claimedBySlot_.clear();
        if (tv.HasMember("claimed") && tv["claimed"].IsArray()) {
            for (const auto& pair : tv["claimed"].GetArray()) {
                if (pair.IsArray() && pair.Size() == 2 && pair[0].IsInt() && pair[1].IsUint()) {
                    td.claimedBySlot_[pair[0].GetInt()] = PlayerId(pair[1].GetUint());
                }
            }
        }
        td.rpsMoves_.clear();
        if (tv.HasMember("rps") && tv["rps"].IsArray()) {
            for (const auto& pair : tv["rps"].GetArray()) {
                if (pair.IsArray() && pair.Size() == 2 && pair[0].IsUint() && pair[1].IsInt()) {
                    td.rpsMoves_[pair[0].GetUint()] = static_cast<RpsMove>(pair[1].GetInt());
                }
            }
        }
        if (tv.HasMember("awarded")) readU32StrMap(tv["awarded"], td.awarded_);
        if (tv.HasMember("res") && tv["res"].IsBool()) td.resolved_ = tv["res"].GetBool();
    }

    // Refresh local convenience mirrors
    // A missing inventory is empty. Refreshing the local view must not
    // insert empty entries into the authoritative maps.
    const auto& view = static_cast<const RunState&>(run);
    run.pendingRewards_ = view.pendingRewardsForPlayer(run.localPlayerId_);
    run.activeShop_ = view.shopForPlayer(run.localPlayerId_);
    run.restActionTaken_ = run.hasPlayerTakenRestAction(run.localPlayerId_);
    run.eventResolved_ = run.hasPlayerResolvedEvent(run.localPlayerId_);
    run.eventSummary_ = run.eventSummaryForPlayer(run.localPlayerId_);
    run.shopRemovalsUsed_ = run.shopRemovalsUsedForPlayer(run.localPlayerId_);
    run.cardRarityPity_ = run.cardRarityPityForPlayer(run.localPlayerId_);
    run.potionDropChance_ = run.potionDropChanceForPlayer(run.localPlayerId_);

    // CombatEngine mirror reconstruction
    const bool hasCombat = doc.HasMember("hasCombat") && doc["hasCombat"].IsBool() && doc["hasCombat"].GetBool();
    if (!hasCombat || !doc.HasMember("combat") || !doc["combat"].IsObject()) {
        run.combat_.reset();
    } else {
        const auto& cv = doc["combat"];
        auto partyPtrs = run.partyPlayers();
        if (!run.combat_) {
            run.combat_ = std::make_unique<CombatEngine>(partyPtrs, run.bus_, run.rng_);
        }
        CombatEngine& ce = *run.combat_;
        ce.actions_.clear();
        ce.visualWaitTimer_ = 0.0f;
        if (cv.HasMember("turn") && cv["turn"].IsInt()) ce.turnNumber_ = cv["turn"].GetInt();
        if (cv.HasMember("elite") && cv["elite"].IsBool()) ce.isElite_ = cv["elite"].GetBool();
        if (cv.HasMember("boss") && cv["boss"].IsBool()) ce.isBoss_ = cv["boss"].GetBool();
        if (cv.HasMember("dmg") && cv["dmg"].IsInt()) ce.totalDamageDealt_ = cv["dmg"].GetInt();
        if (cv.HasMember("kills") && cv["kills"].IsInt()) ce.monstersKilled_ = cv["kills"].GetInt();
        if (cv.HasMember("cGen") && cv["cGen"].IsUint()) ce.cardIdGen_.reset(cv["cGen"].GetUint());
        if (cv.HasMember("mGen") && cv["mGen"].IsUint()) ce.monsterIdGen_.reset(cv["mGen"].GetUint());

        ce.turnBarrier_.readyByPlayer_.clear();
        if (cv.HasMember("barrier") && cv["barrier"].IsArray()) {
            for (const auto& pair : cv["barrier"].GetArray()) {
                if (pair.IsArray() && pair.Size() == 2 && pair[0].IsUint() && pair[1].IsBool()) {
                    ce.turnBarrier_.readyByPlayer_[pair[0].GetUint()] = pair[1].GetBool();
                }
            }
        }

        ce.slots_.clear();
        if (cv.HasMember("slots") && cv["slots"].IsArray()) {
            for (const auto& sv : cv["slots"].GetArray()) {
                if (!sv.IsObject()) continue;
                PlayerCombatSlot slot;
                const PlayerId slotPid(sv.HasMember("pid") && sv["pid"].IsUint() ? sv["pid"].GetUint() : 1U);
                slot.player = run.findPlayerById(slotPid);
                slot.offline = run.offline(slotPid);
                if (!slot.player) slot.player = &run.player_;
                if (sv.HasMember("draw")) readCardArray(sv["draw"], slot.drawPile);
                if (sv.HasMember("hand")) readCardArray(sv["hand"], slot.hand);
                if (sv.HasMember("disc")) readCardArray(sv["disc"], slot.discardPile);
                if (sv.HasMember("exh")) readCardArray(sv["exh"], slot.exhaustPile);
                if (sv.HasMember("dTurn") && sv["dTurn"].IsBool()) slot.discardedThisTurn = sv["dTurn"].GetBool();
                if (sv.HasMember("tEnd") && sv["tEnd"].IsBool()) slot.turnEnded = sv["tEnd"].GetBool();
                if (sv.HasMember("tForce") && sv["tForce"].IsBool()) slot.turnForcedEnded = sv["tForce"].GetBool();
                if (sv.HasMember("played") && sv["played"].IsInt()) slot.cardsPlayedThisTurn = sv["played"].GetInt();

                if (sv.HasMember("hasFlight") && sv["hasFlight"].IsBool() && sv["hasFlight"].GetBool() &&
                    sv.HasMember("flight") && sv["flight"].IsObject()) {
                    CardInstance fc;
                    readCardInstance(sv["flight"], fc);
                    slot.inFlightCard = std::move(fc);
                    if (sv.HasMember("fAtk") && sv["fAtk"].IsBool()) slot.inFlightIsAttack = sv["fAtk"].GetBool();
                    if (sv.HasMember("fPow") && sv["fPow"].IsBool()) slot.inFlightIsPower = sv["fPow"].GetBool();
                    if (sv.HasMember("fTm") && sv["fTm"].IsUint()) slot.inFlightTarget = MonsterInstanceId(sv["fTm"].GetUint());
                    if (sv.HasMember("fTa") && sv["fTa"].IsUint()) slot.inFlightTargetAlly = PlayerId(sv["fTa"].GetUint());
                }

                if (sv.HasMember("choice") && sv["choice"].IsObject()) {
                    const auto& chv = sv["choice"];
                    if (chv.HasMember("act") && chv["act"].IsBool() && chv["act"].GetBool()) {
                        slot.pendingChoice.active = true;
                        if (chv.HasMember("purp") && chv["purp"].IsInt()) slot.pendingChoice.purpose = static_cast<CardChoicePurpose>(chv["purp"].GetInt());
                        if (chv.HasMember("req") && chv["req"].IsInt()) slot.pendingChoice.minPick = chv["req"].GetInt();
                        slot.pendingChoice.maxPick = chv.HasMember("maxPick") && chv["maxPick"].IsInt() ? chv["maxPick"].GetInt() : slot.pendingChoice.minPick;
                        if (!PickRange{slot.pendingChoice.minPick,slot.pendingChoice.maxPick}.valid()) return false;
                        if (chv.HasMember("title") && chv["title"].IsString()) slot.pendingChoice.promptTitle = chv["title"].GetString();
                        if (chv.HasMember("cands")) readCardArray(chv["cands"], slot.pendingChoice.candidates);
                    }
                }
                ce.slots_.push_back(std::move(slot));
            }
        }

        ce.monsters_.clear();
        if (cv.HasMember("monsters") && cv["monsters"].IsArray()) {
            for (const auto& mv : cv["monsters"].GetArray()) {
                if (!mv.IsObject()) continue;
                Monster m;
                readMonster(mv, m);
                ce.monsters_.push_back(std::move(m));
            }
        }

        if (cv.HasMember("phase") && cv["phase"].IsInt()) {
            ce.forcePhase(static_cast<CombatPhase>(cv["phase"].GetInt()));
        }
    }

    if (doc.HasMember("phase") && doc["phase"].IsInt()) {
        run.setPhaseSilent(static_cast<RunPhase>(doc["phase"].GetInt()));
    }
    run.setStateVersion(env.stateVersion);
    run.setMapVersion(env.mapVersion);
    return true;
}

} // namespace spire
