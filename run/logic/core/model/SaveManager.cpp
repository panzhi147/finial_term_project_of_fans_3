#include "run/logic/core/model/CardPickJson.h"
#include "run/logic/core/model/SaveManager.h"
#include "json/document.h"
#include "json/prettywriter.h"
#include "json/stringbuffer.h"
#include <cstdio>
#include <fstream>
#include <sstream>

namespace spire {

namespace {

const char* runPhaseNameCn(RunPhase phase) noexcept {
    switch (phase) {
        case RunPhase::NeowBlessing:     return "涅奥的赐福";
        case RunPhase::MapScreen:        return "行进地图";
        case RunPhase::InCombat:         return "战斗中";
        case RunPhase::PostCombatReward: return "战利品界面";
        case RunPhase::RestSite:         return "篝火营地";
        case RunPhase::ShopScreen:       return "神秘商店";
        case RunPhase::TreasureRoom:     return "古代宝箱";
        case RunPhase::EventRoom:        return "未知事件";
        case RunPhase::Victory:          return "已胜利";
        case RunPhase::Defeat:           return "已阵亡";
        case RunPhase::MainMenu:         break;
    }
    return "冒险中";
}

} // namespace

/*
    serializeToJson 将单局存档编码为 JSON。
    -run   当前单局状态。
*/
std::string SaveManager::serializeToJson(const RunState& run) {
    rapidjson::StringBuffer sb;
    rapidjson::PrettyWriter<rapidjson::StringBuffer> w(sb);
    w.StartObject();

    w.Key("seed"); w.Uint64(run.rng().masterSeed());
    w.Key("act"); w.Int(run.currentAct());
    w.Key("pendingActTransition"); w.Bool(run.isPendingActTransition());
    w.Key("phase"); w.Int(static_cast<int>(run.phase()));
    w.Key("floor"); w.Int(run.currentFloor());
    w.Key("currentNodeId"); w.Uint(run.currentNodeId().value());
    w.Key("roomType"); w.Int(static_cast<int>(run.currentRoomType()));
    w.Key("shopRemovalsUsed"); w.Int(run.shopRemovalsUsed());
    w.Key("cardRarityPity"); w.Int(run.cardRarityPityOffset());
    w.Key("potionDropChance"); w.Int(run.potionDropChance());
    w.Key("normalFightCount"); w.Int(run.normalFightCount());
    w.Key("eliteFightCount"); w.Int(run.eliteFightCount());
    w.Key("usedNormalEncounters");
    w.StartArray();
    for (int id : run.usedNormalEncounters()) w.Int(id);
    w.EndArray();
    w.Key("usedEliteEncounters");
    w.StartArray();
    for (int id : run.usedEliteEncounters()) w.Int(id);
    w.EndArray();
    w.Key("restActionTaken"); w.Bool(run.isRestActionTaken());
    w.Key("treasureOpened"); w.Bool(run.isTreasureOpened());
    w.Key("eventResolved"); w.Bool(run.isEventResolved());
    w.Key("eventSummary"); w.String(run.eventSummary().c_str());
    w.Key("activeEventId"); w.String(run.activeEventId().c_str());

    w.Key("player");
    w.StartObject();
    w.Key("characterClass"); w.Int(static_cast<int>(run.player().characterClass));
    w.Key("hp"); w.Int(run.player().hp());
    w.Key("maxHp"); w.Int(run.player().maxHp());
    w.Key("gold"); w.Int(run.player().gold);
    w.Key("maxEnergy"); w.Int(run.player().maxEnergy);
    w.Key("maxPotionSlots"); w.Int(run.player().maxPotionSlots);

    w.Key("relics");
    w.StartArray();
    for (const auto& r : run.player().relics) {
        w.StartObject();
        w.Key("id"); w.String(r.defId.c_str());
        w.Key("counter"); w.Int(r.counter);
        w.EndObject();
    }
    w.EndArray();

    w.Key("potions");
    w.StartArray();
    for (const auto& p : run.player().potions) {
        w.String(p.defId.c_str());
    }
    w.EndArray();
    w.EndObject();

    w.Key("deck");
    w.StartArray();
    for (const auto& c : run.masterDeck()) {
        w.StartObject();
        w.Key("uid"); w.Uint(c.uid.value());
        w.Key("id"); w.String(c.defId.c_str());
        w.Key("upgraded"); w.Bool(c.upgraded);
        cardPickJson::write(w, c);
        w.EndObject();
    }
    w.EndArray();

    w.Key("map");
    w.StartObject();
    w.Key("act"); w.Int(run.map().actNumber);
    w.Key("boss"); w.String(run.map().actBossId.c_str());
    w.Key("nodes");
    w.StartArray();
    for (const auto& n : run.map().nodes) {
        w.StartObject();
        w.Key("id"); w.Uint(n.id.value());
        w.Key("floor"); w.Int(n.floor);
        w.Key("col"); w.Int(n.col);
        w.Key("jx"); w.Double(n.jitterX);
        w.Key("jy"); w.Double(n.jitterY);
        w.Key("type"); w.Int(static_cast<int>(n.type));
        w.Key("visited"); w.Bool(n.visited);
        w.Key("encId"); w.Int(n.encounterId);
        w.Key("next");
        w.StartArray();
        for (const auto& nxt : n.nextNodes) {
            w.Uint(nxt.value());
        }
        w.EndArray();
        w.EndObject();
    }
    w.EndArray();
    w.EndObject();

    // Pre-combat entry snapshot for authentic Turn-1 combat resume
    const auto& cs = run.combatSnapshot();
    w.Key("combatSnapshot");
    w.StartObject();
    w.Key("valid"); w.Bool(cs.valid);
    w.Key("hp"); w.Int(cs.hp);
    w.Key("maxHp"); w.Int(cs.maxHp);
    w.Key("gold"); w.Int(cs.gold);
    w.Key("isElite"); w.Bool(cs.isElite);
    w.Key("isBoss"); w.Bool(cs.isBoss);
    w.Key("relics");
    w.StartArray();
    for (const auto& r : cs.relics) {
        w.StartObject();
        w.Key("id"); w.String(r.defId.c_str());
        w.Key("counter"); w.Int(r.counter);
        w.EndObject();
    }
    w.EndArray();
    w.Key("potions");
    w.StartArray();
    for (const auto& p : cs.potions) {
        w.String(p.defId.c_str());
    }
    w.EndArray();
    w.Key("monsters");
    w.StartArray();
    for (const auto& m : cs.monsters) {
        w.StartObject();
        w.Key("id"); w.String(m.defId.c_str());
        w.Key("maxHp"); w.Int(m.maxHp);
        w.EndObject();
    }
    w.EndArray();
    w.EndObject();

    // Active Shop inventory
    const auto& shop = run.activeShop();
    w.Key("activeShop");
    w.StartObject();
    w.Key("removalUsed"); w.Bool(shop.removalUsedThisShop);
    w.Key("cards");
    w.StartArray();
    for (const auto& sc : shop.cards) {
        w.StartObject();
        w.Key("uid"); w.Uint(sc.card.uid.value());
        w.Key("id"); w.String(sc.card.defId.c_str());
        w.Key("upgraded"); w.Bool(sc.card.upgraded);
        cardPickJson::write(w, sc.card);
        w.Key("price"); w.Int(sc.price);
        w.Key("onSale"); w.Bool(sc.onSale);
        w.Key("sold"); w.Bool(sc.sold);
        w.EndObject();
    }
    w.EndArray();
    w.Key("relics");
    w.StartArray();
    for (const auto& sr : shop.relics) {
        w.StartObject();
        w.Key("id"); w.String(sr.relicId.c_str());
        w.Key("price"); w.Int(sr.price);
        w.Key("sold"); w.Bool(sr.sold);
        w.EndObject();
    }
    w.EndArray();
    w.Key("potions");
    w.StartArray();
    for (const auto& sp : shop.potions) {
        w.StartObject();
        w.Key("id"); w.String(sp.potionId.c_str());
        w.Key("price"); w.Int(sp.price);
        w.Key("sold"); w.Bool(sp.sold);
        w.EndObject();
    }
    w.EndArray();
    w.EndObject();

    // Pending Rewards (post-combat / treasure)
    const auto& rw = run.pendingRewards();
    w.Key("pendingRewards");
    w.StartObject();
    w.Key("gold"); w.Int(rw.gold);
    w.Key("potionId"); w.String(rw.potionId.c_str());
    w.Key("relicId"); w.String(rw.relicId.c_str());
    w.Key("extraRelicId"); w.String(rw.extraRelicId.c_str());
    w.Key("goldClaimed"); w.Bool(rw.goldClaimed);
    w.Key("potionClaimed"); w.Bool(rw.potionClaimed);
    w.Key("relicClaimed"); w.Bool(rw.relicClaimed);
    w.Key("extraRelicClaimed"); w.Bool(rw.extraRelicClaimed);
    w.Key("cardClaimed"); w.Bool(rw.cardClaimed);
    w.Key("cardChoices");
    w.StartArray();
    for (const auto& c : rw.cardChoices) {
        w.StartObject();
        w.Key("uid"); w.Uint(c.uid.value());
        w.Key("id"); w.String(c.defId.c_str());
        w.Key("upgraded"); w.Bool(c.upgraded);
        cardPickJson::write(w, c);
        w.EndObject();
    }
    w.EndArray();
    w.EndObject();

    w.Key("stats");
    w.StartObject();
    w.Key("cardsPlayed"); w.Int(run.stats().cardsPlayed);
    w.Key("goldEarned"); w.Int(run.stats().goldEarned);
    w.Key("monstersSlain"); w.Int(run.stats().monstersSlain);
    w.Key("elitesSlain"); w.Int(run.stats().elitesSlain);
    w.Key("totalDamageDealt"); w.Int(run.stats().totalDamageDealt);
    w.EndObject();

    w.Key("sessionMode"); w.Int(static_cast<int>(run.sessionMode()));
    if (!run.allies().empty()) {
        w.Key("allies");
        w.StartArray();
        const auto& allies = run.allies();
        const auto& allyDecks = run.allyDecks();
        for (std::size_t i = 0; i < allies.size(); ++i) {
            const auto& a = allies[i];
            w.StartObject();
            w.Key("uid"); w.Uint(a.uid.value());
            w.Key("name"); w.String(a.name().c_str());
            w.Key("characterClass"); w.Int(static_cast<int>(a.characterClass));
            w.Key("hp"); w.Int(a.hp());
            w.Key("maxHp"); w.Int(a.maxHp());
            w.Key("gold"); w.Int(a.gold);
            w.Key("maxEnergy"); w.Int(a.maxEnergy);
            w.Key("relics");
            w.StartArray();
            for (const auto& r : a.relics) {
                w.StartObject();
                w.Key("id"); w.String(r.defId.c_str());
                w.Key("counter"); w.Int(r.counter);
                w.EndObject();
            }
            w.EndArray();
            w.Key("potions");
            w.StartArray();
            for (const auto& pt : a.potions) w.String(pt.defId.c_str());
            w.EndArray();
            w.Key("deck");
            w.StartArray();
            if (i < allyDecks.size()) {
                for (const auto& c : allyDecks[i]) {
                    w.StartObject();
                    w.Key("uid"); w.Uint(c.uid.value());
                    w.Key("id"); w.String(c.defId.c_str());
                    w.Key("upgraded"); w.Bool(c.upgraded);
                    cardPickJson::write(w, c);
                    w.EndObject();
                }
            }
            w.EndArray();
            w.EndObject();
        }
        w.EndArray();
    }

    w.EndObject();
    return sb.GetString();
}

/*
    deserializeFromJson 解析 JSON 并恢复单局存档。
    -jsonText   待读取的 JSON 文本。
    -outRun     接收恢复的单局状态。
    -outError   可选输出，接收失败原因。
    返回 解析成功时为 true。
*/
bool SaveManager::deserializeFromJson(const std::string& jsonText, RunState& outRun, std::string* outError) {
    rapidjson::Document doc;
    doc.Parse(jsonText.c_str());
    if (doc.HasParseError() || !doc.IsObject() || !cardPickJson::validate(doc)) {
        if (outError) *outError = "Invalid save JSON";
        return false;
    }

    const std::uint64_t seed = doc.HasMember("seed") && doc["seed"].IsUint64() ? doc["seed"].GetUint64() : 20261208ULL;
    CharacterClass heroClass = CharacterClass::Ironclad;
    if (doc.HasMember("player") && doc["player"].IsObject()) {
        const auto& pl = doc["player"];
        if (pl.HasMember("characterClass") && pl["characterClass"].IsInt()) {
            const int rawCls = pl["characterClass"].GetInt();
            if (rawCls >= 0 && rawCls <= static_cast<int>(CharacterClass::Regent)) {
                heroClass = static_cast<CharacterClass>(rawCls);
            }
        }
    }
    outRun.startNewRun(seed, heroClass);
    if (doc.HasMember("act") && doc["act"].IsInt()) {
        outRun.setCurrentAct(doc["act"].GetInt());
    }
    if (doc.HasMember("pendingActTransition") && doc["pendingActTransition"].IsBool()) {
        outRun.setPendingActTransition(doc["pendingActTransition"].GetBool());
    }
    outRun.setCurrentFloor(doc.HasMember("floor") && doc["floor"].IsInt() ? doc["floor"].GetInt() : 0);
    outRun.setCurrentNodeId(MapNodeId(doc.HasMember("currentNodeId") && doc["currentNodeId"].IsUint() ? doc["currentNodeId"].GetUint() : 0));
    outRun.setCurrentRoomType(doc.HasMember("roomType") && doc["roomType"].IsInt()
                                  ? static_cast<RoomType>(doc["roomType"].GetInt())
                                  : RoomType::Monster);
    outRun.setShopRemovalsUsed(doc.HasMember("shopRemovalsUsed") && doc["shopRemovalsUsed"].IsInt() ? doc["shopRemovalsUsed"].GetInt() : 0);
    outRun.setCardRarityPity(doc.HasMember("cardRarityPity") && doc["cardRarityPity"].IsInt() ? doc["cardRarityPity"].GetInt() : -5);
    outRun.setPotionDropChance(doc.HasMember("potionDropChance") && doc["potionDropChance"].IsInt() ? doc["potionDropChance"].GetInt() : 40);
    outRun.setNormalFightCount(doc.HasMember("normalFightCount") && doc["normalFightCount"].IsInt() ? doc["normalFightCount"].GetInt() : 0);
    outRun.setEliteFightCount(doc.HasMember("eliteFightCount") && doc["eliteFightCount"].IsInt() ? doc["eliteFightCount"].GetInt() : 0);
    if (doc.HasMember("usedNormalEncounters") && doc["usedNormalEncounters"].IsArray()) {
        std::vector<int> v;
        for (const auto& x : doc["usedNormalEncounters"].GetArray()) {
            if (x.IsInt()) v.push_back(x.GetInt());
        }
        outRun.setUsedNormalEncounters(std::move(v));
    }
    if (doc.HasMember("usedEliteEncounters") && doc["usedEliteEncounters"].IsArray()) {
        std::vector<int> v;
        for (const auto& x : doc["usedEliteEncounters"].GetArray()) {
            if (x.IsInt()) v.push_back(x.GetInt());
        }
        outRun.setUsedEliteEncounters(std::move(v));
    }
    outRun.setRestActionTaken(doc.HasMember("restActionTaken") && doc["restActionTaken"].IsBool() ? doc["restActionTaken"].GetBool() : false);
    outRun.setTreasureOpened(doc.HasMember("treasureOpened") && doc["treasureOpened"].IsBool() ? doc["treasureOpened"].GetBool() : false);
    const bool evResolved = doc.HasMember("eventResolved") && doc["eventResolved"].IsBool() ? doc["eventResolved"].GetBool() : false;
    const std::string evSummary = doc.HasMember("eventSummary") && doc["eventSummary"].IsString() ? doc["eventSummary"].GetString() : "";
    outRun.setEventResolved(evResolved, evSummary);
    if (doc.HasMember("activeEventId") && doc["activeEventId"].IsString()) {
        outRun.setActiveEventId(doc["activeEventId"].GetString());
    } else {
        outRun.setActiveEventId("");
    }

    if (doc.HasMember("player") && doc["player"].IsObject()) {
        const auto& pl = doc["player"];
        const int hp = pl.HasMember("hp") && pl["hp"].IsInt() ? pl["hp"].GetInt() : 80;
        const int maxHp = pl.HasMember("maxHp") && pl["maxHp"].IsInt() ? pl["maxHp"].GetInt() : 80;
        outRun.player().initHp(hp, maxHp);
        outRun.player().gold = pl.HasMember("gold") && pl["gold"].IsInt() ? pl["gold"].GetInt() : 99;
        outRun.player().maxEnergy = pl.HasMember("maxEnergy") && pl["maxEnergy"].IsInt() ? pl["maxEnergy"].GetInt() : 3;
        outRun.player().maxPotionSlots = pl.HasMember("maxPotionSlots") && pl["maxPotionSlots"].IsInt() ? pl["maxPotionSlots"].GetInt() : 3;

        outRun.player().relics.clear();
        if (pl.HasMember("relics") && pl["relics"].IsArray()) {
            for (const auto& r : pl["relics"].GetArray()) {
                RelicInstance ri;
                if (r.HasMember("id") && r["id"].IsString()) ri.defId = r["id"].GetString();
                if (r.HasMember("counter") && r["counter"].IsInt()) ri.counter = r["counter"].GetInt();
                outRun.player().relics.push_back(std::move(ri));
            }
        }

        outRun.player().potions.clear();
        if (pl.HasMember("potions") && pl["potions"].IsArray()) {
            for (const auto& p : pl["potions"].GetArray()) {
                if (p.IsString()) outRun.player().potions.push_back(PotionInstance{p.GetString()});
            }
        }
    }

    if (doc.HasMember("deck") && doc["deck"].IsArray()) {
        outRun.masterDeck().clear();
        std::uint32_t maxUid = 1;
        for (const auto& c : doc["deck"].GetArray()) {
            CardInstance ci;
            if (c.HasMember("uid") && c["uid"].IsUint()) ci.uid = CardInstanceId(c["uid"].GetUint());
            if (c.HasMember("id") && c["id"].IsString()) ci.defId = c["id"].GetString();
            if (c.HasMember("upgraded") && c["upgraded"].IsBool()) ci.upgraded = c["upgraded"].GetBool();
            cardPickJson::read(c, ci);
            if (ci.uid.value() >= maxUid) maxUid = ci.uid.value() + 1;
            outRun.masterDeck().push_back(std::move(ci));
        }
        outRun.deckIdGen().reset(maxUid);
    }

    if (doc.HasMember("map") && doc["map"].IsObject()) {
        const auto& m = doc["map"];
        if (m.HasMember("act") && m["act"].IsInt()) outRun.map().actNumber = m["act"].GetInt();
        else outRun.map().actNumber = outRun.currentAct();
        if (m.HasMember("boss") && m["boss"].IsString()) outRun.map().actBossId = m["boss"].GetString();
        if (m.HasMember("nodes") && m["nodes"].IsArray()) {
            outRun.map().nodes.clear();
            for (const auto& n : m["nodes"].GetArray()) {
                MapNode mn;
                if (n.HasMember("id") && n["id"].IsUint()) mn.id = MapNodeId(n["id"].GetUint());
                if (n.HasMember("floor") && n["floor"].IsInt()) mn.floor = n["floor"].GetInt();
                if (n.HasMember("col") && n["col"].IsInt()) mn.col = n["col"].GetInt();
                if (n.HasMember("jx") && n["jx"].IsNumber()) mn.jitterX = static_cast<float>(n["jx"].GetDouble());
                if (n.HasMember("jy") && n["jy"].IsNumber()) mn.jitterY = static_cast<float>(n["jy"].GetDouble());
                if (n.HasMember("type") && n["type"].IsInt()) mn.type = static_cast<RoomType>(n["type"].GetInt());
                if (n.HasMember("visited") && n["visited"].IsBool()) mn.visited = n["visited"].GetBool();
                if (n.HasMember("encId") && n["encId"].IsInt()) mn.encounterId = n["encId"].GetInt();
                if (n.HasMember("next") && n["next"].IsArray()) {
                    for (const auto& nx : n["next"].GetArray()) {
                        if (nx.IsUint()) mn.nextNodes.push_back(MapNodeId(nx.GetUint()));
                    }
                }
                outRun.map().nodes.push_back(std::move(mn));
            }
        }
    }

    if (doc.HasMember("combatSnapshot") && doc["combatSnapshot"].IsObject()) {
        const auto& csObj = doc["combatSnapshot"];
        auto& cs = outRun.combatSnapshot();
        cs = CombatEntrySnapshot{};
        cs.valid = csObj.HasMember("valid") && csObj["valid"].IsBool() ? csObj["valid"].GetBool() : false;
        cs.hp = csObj.HasMember("hp") && csObj["hp"].IsInt() ? csObj["hp"].GetInt() : outRun.player().hp();
        cs.maxHp = csObj.HasMember("maxHp") && csObj["maxHp"].IsInt() ? csObj["maxHp"].GetInt() : outRun.player().maxHp();
        cs.gold = csObj.HasMember("gold") && csObj["gold"].IsInt() ? csObj["gold"].GetInt() : outRun.player().gold;
        cs.isElite = csObj.HasMember("isElite") && csObj["isElite"].IsBool() ? csObj["isElite"].GetBool() : false;
        cs.isBoss = csObj.HasMember("isBoss") && csObj["isBoss"].IsBool() ? csObj["isBoss"].GetBool() : false;
        if (csObj.HasMember("relics") && csObj["relics"].IsArray()) {
            for (const auto& r : csObj["relics"].GetArray()) {
                RelicInstance ri;
                if (r.HasMember("id") && r["id"].IsString()) ri.defId = r["id"].GetString();
                if (r.HasMember("counter") && r["counter"].IsInt()) ri.counter = r["counter"].GetInt();
                cs.relics.push_back(std::move(ri));
            }
        }
        if (csObj.HasMember("potions") && csObj["potions"].IsArray()) {
            for (const auto& p : csObj["potions"].GetArray()) {
                if (p.IsString()) cs.potions.push_back(PotionInstance{p.GetString()});
            }
        }
        if (csObj.HasMember("monsters") && csObj["monsters"].IsArray()) {
            for (const auto& m : csObj["monsters"].GetArray()) {
                SavedMonsterSpec spec;
                if (m.HasMember("id") && m["id"].IsString()) spec.defId = m["id"].GetString();
                if (m.HasMember("maxHp") && m["maxHp"].IsInt()) spec.maxHp = m["maxHp"].GetInt();
                cs.monsters.push_back(std::move(spec));
            }
        }
    }

    if (doc.HasMember("activeShop") && doc["activeShop"].IsObject()) {
        const auto& sObj = doc["activeShop"];
        auto& shop = outRun.activeShop();
        shop = ShopInventory{};
        shop.removalUsedThisShop = sObj.HasMember("removalUsed") && sObj["removalUsed"].IsBool()
                                       ? sObj["removalUsed"].GetBool()
                                       : false;
        if (sObj.HasMember("cards") && sObj["cards"].IsArray()) {
            for (const auto& scObj : sObj["cards"].GetArray()) {
                ShopCardEntry sc;
                if (scObj.HasMember("uid") && scObj["uid"].IsUint()) sc.card.uid = CardInstanceId(scObj["uid"].GetUint());
                if (scObj.HasMember("id") && scObj["id"].IsString()) sc.card.defId = scObj["id"].GetString();
                if (scObj.HasMember("upgraded") && scObj["upgraded"].IsBool()) sc.card.upgraded = scObj["upgraded"].GetBool();
                cardPickJson::read(scObj, sc.card);
                if (scObj.HasMember("price") && scObj["price"].IsInt()) sc.price = scObj["price"].GetInt();
                if (scObj.HasMember("onSale") && scObj["onSale"].IsBool()) sc.onSale = scObj["onSale"].GetBool();
                if (scObj.HasMember("sold") && scObj["sold"].IsBool()) sc.sold = scObj["sold"].GetBool();
                if (outRun.canReceiveOfferedCard(outRun.localPlayerId(), sc.card.defId))
                    shop.cards.push_back(std::move(sc));
            }
        }
        if (sObj.HasMember("relics") && sObj["relics"].IsArray()) {
            for (const auto& srObj : sObj["relics"].GetArray()) {
                ShopRelicEntry sr;
                if (srObj.HasMember("id") && srObj["id"].IsString()) sr.relicId = srObj["id"].GetString();
                if (srObj.HasMember("price") && srObj["price"].IsInt()) sr.price = srObj["price"].GetInt();
                if (srObj.HasMember("sold") && srObj["sold"].IsBool()) sr.sold = srObj["sold"].GetBool();
                shop.relics.push_back(std::move(sr));
            }
        }
        if (sObj.HasMember("potions") && sObj["potions"].IsArray()) {
            for (const auto& spObj : sObj["potions"].GetArray()) {
                ShopPotionEntry sp;
                if (spObj.HasMember("id") && spObj["id"].IsString()) sp.potionId = spObj["id"].GetString();
                if (spObj.HasMember("price") && spObj["price"].IsInt()) sp.price = spObj["price"].GetInt();
                if (spObj.HasMember("sold") && spObj["sold"].IsBool()) sp.sold = spObj["sold"].GetBool();
                shop.potions.push_back(std::move(sp));
            }
        }
    }

    if (doc.HasMember("pendingRewards") && doc["pendingRewards"].IsObject()) {
        const auto& rObj = doc["pendingRewards"];
        auto& rw = outRun.pendingRewards();
        rw = CombatRewards{};
        rw.gold = rObj.HasMember("gold") && rObj["gold"].IsInt() ? rObj["gold"].GetInt() : 0;
        if (rObj.HasMember("potionId") && rObj["potionId"].IsString()) rw.potionId = rObj["potionId"].GetString();
        if (rObj.HasMember("relicId") && rObj["relicId"].IsString()) rw.relicId = rObj["relicId"].GetString();
        if (rObj.HasMember("extraRelicId") && rObj["extraRelicId"].IsString()) rw.extraRelicId = rObj["extraRelicId"].GetString();
        rw.goldClaimed = rObj.HasMember("goldClaimed") && rObj["goldClaimed"].IsBool() ? rObj["goldClaimed"].GetBool() : false;
        rw.potionClaimed = rObj.HasMember("potionClaimed") && rObj["potionClaimed"].IsBool() ? rObj["potionClaimed"].GetBool() : false;
        rw.relicClaimed = rObj.HasMember("relicClaimed") && rObj["relicClaimed"].IsBool() ? rObj["relicClaimed"].GetBool() : false;
        rw.extraRelicClaimed = rObj.HasMember("extraRelicClaimed") && rObj["extraRelicClaimed"].IsBool() ? rObj["extraRelicClaimed"].GetBool() : rw.extraRelicId.empty();
        rw.cardClaimed = rObj.HasMember("cardClaimed") && rObj["cardClaimed"].IsBool() ? rObj["cardClaimed"].GetBool() : false;
        if (rObj.HasMember("cardChoices") && rObj["cardChoices"].IsArray()) {
            for (const auto& cObj : rObj["cardChoices"].GetArray()) {
                CardInstance ci;
                if (cObj.HasMember("uid") && cObj["uid"].IsUint()) ci.uid = CardInstanceId(cObj["uid"].GetUint());
                if (cObj.HasMember("id") && cObj["id"].IsString()) ci.defId = cObj["id"].GetString();
                if (cObj.HasMember("upgraded") && cObj["upgraded"].IsBool()) ci.upgraded = cObj["upgraded"].GetBool();
                cardPickJson::read(cObj, ci);
                if (outRun.canReceiveOfferedCard(outRun.localPlayerId(), ci.defId))
                    rw.cardChoices.push_back(std::move(ci));
            }
        }
    }

    if (doc.HasMember("stats") && doc["stats"].IsObject()) {
        const auto& st = doc["stats"];
        outRun.stats().cardsPlayed = st.HasMember("cardsPlayed") && st["cardsPlayed"].IsInt() ? st["cardsPlayed"].GetInt() : 0;
        outRun.stats().goldEarned = st.HasMember("goldEarned") && st["goldEarned"].IsInt() ? st["goldEarned"].GetInt() : 0;
        if (st.HasMember("monstersSlain") && st["monstersSlain"].IsInt()) outRun.stats().monstersSlain = st["monstersSlain"].GetInt();
        if (st.HasMember("elitesSlain") && st["elitesSlain"].IsInt()) outRun.stats().elitesSlain = st["elitesSlain"].GetInt();
        if (st.HasMember("totalDamageDealt") && st["totalDamageDealt"].IsInt()) outRun.stats().totalDamageDealt = st["totalDamageDealt"].GetInt();
    }

    if (doc.HasMember("sessionMode") && doc["sessionMode"].IsInt()) {
        outRun.setSessionMode(static_cast<SessionMode>(doc["sessionMode"].GetInt()));
    }
    if (doc.HasMember("allies") && doc["allies"].IsArray()) {
        outRun.allies().clear();
        outRun.allyDecks().clear();
        std::uint32_t maxCardUid = 1;
        for (const auto& mc : outRun.masterDeck()) {
            if (mc.uid.value() >= maxCardUid) maxCardUid = mc.uid.value() + 1;
        }
        for (const auto& aObj : doc["allies"].GetArray()) {
            if (!aObj.IsObject()) continue;
            Player ally;
            if (aObj.HasMember("uid") && aObj["uid"].IsUint()) ally.uid = PlayerId(aObj["uid"].GetUint());
            if (aObj.HasMember("name") && aObj["name"].IsString()) ally.setName(aObj["name"].GetString());
            if (aObj.HasMember("characterClass") && aObj["characterClass"].IsInt()) {
                ally.characterClass = static_cast<CharacterClass>(aObj["characterClass"].GetInt());
            }
            const int hp = aObj.HasMember("hp") && aObj["hp"].IsInt() ? aObj["hp"].GetInt() : characterMaxHp(ally.characterClass);
            const int mhp = aObj.HasMember("maxHp") && aObj["maxHp"].IsInt() ? aObj["maxHp"].GetInt() : characterMaxHp(ally.characterClass);
            ally.initHp(hp, mhp);
            if (aObj.HasMember("gold") && aObj["gold"].IsInt()) ally.gold = aObj["gold"].GetInt();
            if (aObj.HasMember("maxEnergy") && aObj["maxEnergy"].IsInt()) ally.maxEnergy = aObj["maxEnergy"].GetInt();
            if (aObj.HasMember("relics") && aObj["relics"].IsArray()) {
                for (const auto& r : aObj["relics"].GetArray()) {
                    RelicInstance ri;
                    if (r.HasMember("id") && r["id"].IsString()) ri.defId = r["id"].GetString();
                    if (r.HasMember("counter") && r["counter"].IsInt()) ri.counter = r["counter"].GetInt();
                    ally.relics.push_back(std::move(ri));
                }
            }
            if (aObj.HasMember("potions") && aObj["potions"].IsArray()) {
                for (const auto& pt : aObj["potions"].GetArray()) {
                    if (pt.IsString()) ally.potions.push_back(PotionInstance{pt.GetString()});
                }
            }
            std::vector<CardInstance> deck;
            if (aObj.HasMember("deck") && aObj["deck"].IsArray()) {
                for (const auto& c : aObj["deck"].GetArray()) {
                    CardInstance ci;
                    if (c.HasMember("uid") && c["uid"].IsUint()) ci.uid = CardInstanceId(c["uid"].GetUint());
                    if (c.HasMember("id") && c["id"].IsString()) ci.defId = c["id"].GetString();
                    if (c.HasMember("upgraded") && c["upgraded"].IsBool()) ci.upgraded = c["upgraded"].GetBool();
                    cardPickJson::read(c, ci);
                    if (ci.uid.value() >= maxCardUid) maxCardUid = ci.uid.value() + 1;
                    deck.push_back(std::move(ci));
                }
            }
            outRun.allies().push_back(std::move(ally));
            outRun.allyDecks().push_back(std::move(deck));
        }
        outRun.deckIdGen().reset(maxCardUid);
    }

    const RunPhase savedPhase = (doc.HasMember("phase") && doc["phase"].IsInt())
                                    ? static_cast<RunPhase>(doc["phase"].GetInt())
                                    : (outRun.currentFloor() == 0 ? RunPhase::NeowBlessing : RunPhase::MapScreen);
    outRun.setPhase(savedPhase);
    return true;
}

/*
    saveToFile 将单局存档写入指定文件。
    -run        当前单局状态。
    -filePath   文件路径。
    返回 写入成功时为 true。
*/
bool SaveManager::saveToFile(const RunState& run, const std::string& filePath) {
    std::ofstream ofs(filePath, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs << serializeToJson(run);
    return ofs.good();
}

/*
    loadFromFile 读取并解析单局存档。
    -outRun     接收恢复的单局状态。
    -filePath   文件路径。
    -outError   可选输出，接收失败原因。
    返回 加载成功时为 true。
*/
bool SaveManager::loadFromFile(RunState& outRun, const std::string& filePath, std::string* outError) {
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs) {
        if (outError) *outError = "Save file not found";
        return false;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return deserializeFromJson(ss.str(), outRun, outError);
}

/*
    hasSaveFile 检查存档文件能否打开。
    -filePath   文件路径。
    返回 可读取时为 true，未验证存档内容。
*/
bool SaveManager::hasSaveFile(const std::string& filePath) {
    std::ifstream ifs(filePath, std::ios::binary);
    return ifs.good();
}

/*
    deleteSaveFile 删除指定存档。
    -filePath   文件路径。
*/
void SaveManager::deleteSaveFile(const std::string& filePath) {
    std::remove(filePath.c_str());
}

/*
    peekSavedRunSummary 读取存档摘要供继续游戏页面显示。
    -filePath   文件路径。
*/
std::string SaveManager::peekSavedRunSummary(const std::string& filePath) {
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs) return "";
    std::ostringstream ss;
    ss << ifs.rdbuf();
    rapidjson::Document doc;
    doc.Parse(ss.str().c_str());
    if (doc.HasParseError() || !doc.IsObject()) return "";

    CharacterClass cls = CharacterClass::Ironclad;
    if (doc.HasMember("player") && doc["player"].IsObject() &&
        doc["player"].HasMember("characterClass") && doc["player"]["characterClass"].IsInt()) {
        cls = static_cast<CharacterClass>(doc["player"]["characterClass"].GetInt());
    }
    const int act = doc.HasMember("act") && doc["act"].IsInt() ? doc["act"].GetInt() : 1;
    const int floor = doc.HasMember("floor") && doc["floor"].IsInt() ? doc["floor"].GetInt() : 0;
    const RunPhase phase = (doc.HasMember("phase") && doc["phase"].IsInt())
                               ? static_cast<RunPhase>(doc["phase"].GetInt())
                               : (floor == 0 ? RunPhase::NeowBlessing : RunPhase::MapScreen);

    return std::string(characterNameCn(cls)) + " · " + actNameCn(act) + " · 第 " + std::to_string(floor) + " 层 · " + runPhaseNameCn(phase);
}

} // namespace spire
