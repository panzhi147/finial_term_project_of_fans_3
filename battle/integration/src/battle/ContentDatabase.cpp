#include "core/model/ContentDatabase.h"
#include "json/document.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace spire {

namespace {

bool parseIntentTypeStr(const std::string& s, IntentType& out) {
    if (s == "Attack")       { out = IntentType::Attack; return true; }
    if (s == "AttackDefend") { out = IntentType::AttackDefend; return true; }
    if (s == "AttackDebuff") { out = IntentType::AttackDebuff; return true; }
    if (s == "AttackBuff")   { out = IntentType::AttackBuff; return true; }
    if (s == "Defend")       { out = IntentType::Defend; return true; }
    if (s == "DefendBuff")   { out = IntentType::DefendBuff; return true; }
    if (s == "Buff")         { out = IntentType::Buff; return true; }
    if (s == "Debuff")       { out = IntentType::Debuff; return true; }
    if (s == "StrongDebuff") { out = IntentType::StrongDebuff; return true; }
    if (s == "Sleep")        { out = IntentType::Sleep; return true; }
    if (s == "Escape")       { out = IntentType::Escape; return true; }
    if (s == "Unknown")      { out = IntentType::Unknown; return true; }
    return false;
}

bool parseCardType(const std::string& s, CardType& out) {
    if (s == "Attack") { out = CardType::Attack; return true; }
    if (s == "Skill")  { out = CardType::Skill; return true; }
    if (s == "Power")  { out = CardType::Power; return true; }
    if (s == "Status") { out = CardType::Status; return true; }
    if (s == "Curse")  { out = CardType::Curse; return true; }
    return false;
}

bool parseCardRarity(const std::string& s, CardRarity& out) {
    if (s == "Basic")    { out = CardRarity::Basic; return true; }
    if (s == "Common")   { out = CardRarity::Common; return true; }
    if (s == "Uncommon") { out = CardRarity::Uncommon; return true; }
    if (s == "Rare")     { out = CardRarity::Rare; return true; }
    if (s == "Special")  { out = CardRarity::Special; return true; }
    if (s == "Curse")    { out = CardRarity::Curse; return true; }
    return false;
}

bool parseTargetType(const std::string& s, TargetType& out) {
    if (s == "None")        { out = TargetType::None; return true; }
    if (s == "SingleEnemy") { out = TargetType::SingleEnemy; return true; }
    if (s == "AllEnemies")  { out = TargetType::AllEnemies; return true; }
    if (s == "Self")        { out = TargetType::Self; return true; }
    if (s == "SingleAlly")  { out = TargetType::SingleAlly; return true; }
    if (s == "AllAllies")   { out = TargetType::AllAllies; return true; }
    if (s == "Passive")     { out = TargetType::None; return true; }
    return false;
}

bool parseMonsterTier(const std::string& s, MonsterTier& out) {
    if (s == "Normal") { out = MonsterTier::Normal; return true; }
    if (s == "Elite")  { out = MonsterTier::Elite; return true; }
    if (s == "Boss")   { out = MonsterTier::Boss; return true; }
    return false;
}

bool parseRelicTier(const std::string& s, RelicTier& out) {
    if (s == "Starter")  { out = RelicTier::Starter; return true; }
    if (s == "Common")   { out = RelicTier::Common; return true; }
    if (s == "Uncommon") { out = RelicTier::Uncommon; return true; }
    if (s == "Rare")     { out = RelicTier::Rare; return true; }
    if (s == "Shop")     { out = RelicTier::Shop; return true; }
    if (s == "Boss")     { out = RelicTier::Boss; return true; }
    if (s == "Special")  { out = RelicTier::Special; return true; }
    return false;
}

bool parsePotionRarity(const std::string& s, PotionRarity& out) {
    if (s == "Common")   { out = PotionRarity::Common; return true; }
    if (s == "Uncommon") { out = PotionRarity::Uncommon; return true; }
    if (s == "Rare")     { out = PotionRarity::Rare; return true; }
    return false;
}

std::string joinPath(const std::string& dir, const std::string& file) {
    if (dir.empty()) return file;
    const char back = dir.back();
    if (back == '/' || back == '\\') return dir + file;
    return dir + "/" + file;
}

std::string defaultModsDirFromDataDir(const std::string& dataDir) {
    namespace fs = std::filesystem;
    if (dataDir.empty()) return "";
    std::error_code ec;
    fs::path p = fs::path(dataDir).lexically_normal();
    if (p.filename().empty()) p = p.parent_path();
    fs::path mods = p.parent_path() / "mods";
    if (fs::exists(mods, ec) && fs::is_directory(mods, ec)) {
        return mods.string();
    }
    return "";
}

} // namespace

template <>
struct JsonTraits<std::array<int, 3>> {
    static bool read(const rapidjson::Value& v, std::array<int, 3>& out) {
        if (!v.IsArray() || v.Size() < 3) return false;
        for (rapidjson::SizeType i = 0; i < 3; ++i) {
            if (!v[i].IsInt()) return false;
            out[i] = std::clamp(v[i].GetInt(), 0, 255);
        }
        return true;
    }
};

template <>
struct JsonTraits<std::optional<int>> {
    static bool read(const rapidjson::Value& v, std::optional<int>& out) {
        if (!v.IsInt()) return false;
        out = v.GetInt();
        return true;
    }
};

template <>
struct JsonTraits<CardEffectOp> {
    static bool read(const rapidjson::Value& v, CardEffectOp& out) {
        if (!v.IsObject() || !v.HasMember("op") || !v["op"].IsString()) return false;
        out = CardEffectOp{};
        out.op = v["op"].GetString();
        auto readBound = [&](const char* key, std::optional<int>& bound) {
            return !v.HasMember(key) || JsonTraits<std::optional<int>>::read(v[key], bound);
        };
        if (!readBound("minPick", out.minPick) || !readBound("maxPick", out.maxPick) ||
            !readBound("upgradedMinPick", out.upgradedMinPick) ||
            !readBound("upgradedMaxPick", out.upgradedMaxPick)) return false;
        if (v.HasMember("value") && v["value"].IsInt()) out.value = v["value"].GetInt();
        if (v.HasMember("upgradedValue") && v["upgradedValue"].IsInt()) {
            out.upgradedValue = v["upgradedValue"].GetInt();
        } else {
            out.upgradedValue = out.value;
        }
        if (v.HasMember("hits") && v["hits"].IsInt()) out.hits = std::max(1, v["hits"].GetInt());
        if (v.HasMember("upgradedHits") && v["upgradedHits"].IsInt()) {
            out.upgradedHits = std::max(1, v["upgradedHits"].GetInt());
        } else {
            out.upgradedHits = out.hits;
        }
        if (v.HasMember("param") && v["param"].IsString()) out.param = v["param"].GetString();
        if (v.HasMember("dest") && v["dest"].IsString()) out.dest = v["dest"].GetString();
        if (v.HasMember("useCardStat") && v["useCardStat"].IsBool()) out.useCardStat = v["useCardStat"].GetBool();
        return true;
    }
};

template <>
struct JsonTraits<MonsterStartPowerSpec> {
    static bool read(const rapidjson::Value& v, MonsterStartPowerSpec& out) {
        if (!v.IsObject() || !v.HasMember("power") || !v["power"].IsString()) return false;
        out = MonsterStartPowerSpec{};
        out.power = v["power"].GetString();
        if (v.HasMember("amount") && v["amount"].IsInt()) out.amount = v["amount"].GetInt();
        return true;
    }
};

template <>
struct JsonTraits<MonsterMoveSpec> {
    static bool read(const rapidjson::Value& v, MonsterMoveSpec& out) {
        if (!v.IsObject()) return false;
        out = MonsterMoveSpec{};
        if (v.HasMember("moveId") && v["moveId"].IsInt()) out.moveId = v["moveId"].GetInt();
        if (v.HasMember("name") && v["name"].IsString()) out.name = v["name"].GetString();
        if (v.HasMember("intent") && v["intent"].IsString()) {
            IntentType it{};
            if (!parseIntentTypeStr(v["intent"].GetString(), it)) return false;
            out.intent = it;
        }
        if (v.HasMember("damage") && v["damage"].IsInt()) out.damage = v["damage"].GetInt();
        if (v.HasMember("hits") && v["hits"].IsInt()) out.hits = std::max(0, v["hits"].GetInt());
        if (v.HasMember("block") && v["block"].IsInt()) out.block = v["block"].GetInt();
        if (v.HasMember("debuffPower") && v["debuffPower"].IsString()) out.debuffPower = v["debuffPower"].GetString();
        if (v.HasMember("debuffAmount") && v["debuffAmount"].IsInt()) out.debuffAmount = v["debuffAmount"].GetInt();
        if (v.HasMember("buffPower") && v["buffPower"].IsString()) out.buffPower = v["buffPower"].GetString();
        if (v.HasMember("buffAmount") && v["buffAmount"].IsInt()) out.buffAmount = v["buffAmount"].GetInt();
        if (v.HasMember("statusCardId") && v["statusCardId"].IsString()) out.statusCardId = v["statusCardId"].GetString();
        if (v.HasMember("statusCount") && v["statusCount"].IsInt()) out.statusCount = v["statusCount"].GetInt();
        if (v.HasMember("weight") && v["weight"].IsInt()) out.weight = std::max(1, v["weight"].GetInt());
        if (v.HasMember("maxConsecutive") && v["maxConsecutive"].IsInt()) out.maxConsecutive = std::max(1, v["maxConsecutive"].GetInt());
        if (v.HasMember("buffAllMonsters") && v["buffAllMonsters"].IsBool()) out.buffAllMonsters = v["buffAllMonsters"].GetBool();
        if (v.HasMember("blockAllMonsters") && v["blockAllMonsters"].IsBool()) out.blockAllMonsters = v["blockAllMonsters"].GetBool();
        if (v.HasMember("healAllies") && v["healAllies"].IsInt()) out.healAllies = v["healAllies"].GetInt();
        return true;
    }
};

template <>
struct JsonTraits<RelicTriggerSpec> {
    static bool read(const rapidjson::Value& v, RelicTriggerSpec& out) {
        if (!v.IsObject() || !v.HasMember("hook") || !v["hook"].IsString() ||
            !v.HasMember("op") || !v["op"].IsString()) {
            return false;
        }
        out = RelicTriggerSpec{};
        out.hook = v["hook"].GetString();
        out.op = v["op"].GetString();
        if (v.HasMember("value") && v["value"].IsInt()) out.value = v["value"].GetInt();
        if (v.HasMember("param") && v["param"].IsString()) out.param = v["param"].GetString();
        if (v.HasMember("triggerTurn") && v["triggerTurn"].IsInt()) out.triggerTurn = v["triggerTurn"].GetInt();
        return true;
    }
};

namespace { thread_local ContentDatabase* activeDatabase = nullptr; }
ContentDatabase::Scope::Scope(ContentDatabase& db) : previous_(activeDatabase) { activeDatabase = &db; }
ContentDatabase::Scope::~Scope() { activeDatabase = previous_; }

ContentDatabase& ContentDatabase::instance() {
    if (activeDatabase) return *activeDatabase;
    static ContentDatabase db;
    return db;
}

ContentDatabase::ContentDatabase()
    : cards_(
          [](const CardDef& c) { return c.id; },
          {
              makeField("id", &CardDef::id, true),
              makeField("apiId", &CardDef::apiId),
              makeField("cardClass", &CardDef::cardClass, false),
              makeField("name", &CardDef::name, true),
              makeEnumField("type", &CardDef::type, parseCardType, true),
              makeEnumField("rarity", &CardDef::rarity, parseCardRarity, true),
              makeEnumField("target", &CardDef::target, parseTargetType, true),
              makeField("cost", &CardDef::cost, true),
              makeField("upgradedCost", &CardDef::upgradedCost, false),
              makeField("starCost", &CardDef::starCost, false),
              makeField("upgradedStarCost", &CardDef::upgradedStarCost, false),
              makeField("damage", &CardDef::damage, false),
              makeField("upgradedDamage", &CardDef::upgradedDamage, false),
              makeField("block", &CardDef::block, false),
              makeField("upgradedBlock", &CardDef::upgradedBlock, false),
              makeField("magic", &CardDef::magic, false),
              makeField("upgradedMagic", &CardDef::upgradedMagic, false),
              makeField("minPick", &CardDef::minPick),
              makeField("maxPick", &CardDef::maxPick),
              makeField("upgradedMinPick", &CardDef::upgradedMinPick),
              makeField("upgradedMaxPick", &CardDef::upgradedMaxPick),
              makeField("exhaust", &CardDef::exhaust, false),
              makeField("upgradedExhaust", &CardDef::upgradedExhaust, false),
              makeField("ethereal", &CardDef::ethereal, false),
              makeField("innate", &CardDef::innate, false),
              makeField("retain", &CardDef::retain, false),
              makeField("xCost", &CardDef::xCost, false),
              makeField("multiplayerOnly", &CardDef::multiplayerOnly, false),
              makeField("art", &CardDef::art, false),
              makeField("desc", &CardDef::desc, true),
              makeField("upgradedDesc", &CardDef::upgradedDesc, false),
              makeField("effects", &CardDef::customEffects, false),
              makeField("upgradedEffects", &CardDef::upgradedEffects, false)
          }),
      monsters_(
          [](const MonsterDef& m) { return m.id; },
          {
              makeField("id", &MonsterDef::id, true),
              makeField("apiId", &MonsterDef::apiId),
              makeField("name", &MonsterDef::name, true),
              makeEnumField("tier", &MonsterDef::tier, parseMonsterTier, true),
              makeField("minHp", &MonsterDef::minHp, true),
              makeField("maxHp", &MonsterDef::maxHp, true),
              makeField("sprite", &MonsterDef::sprite, true),
              makeField("scale", &MonsterDef::scale, false),
              makeField("act", &MonsterDef::act, false),
              makeField("tint", &MonsterDef::tint, false),
              makeField("aiMode", &MonsterDef::aiMode, false),
              makeField("startPowers", &MonsterDef::startPowers, false),
              makeField("moves", &MonsterDef::moves, false)
          }),
      relics_(
          [](const RelicDef& r) { return r.id; },
          {
              makeField("id", &RelicDef::id, true),
              makeField("apiId", &RelicDef::apiId),
              makeField("name", &RelicDef::name, true),
              makeEnumField("tier", &RelicDef::tier, parseRelicTier, true),
              makeField("relicClass", &RelicDef::relicClass, false),
              makeField("multiplayerOnly", &RelicDef::multiplayerOnly, false),
              makeField("icon", &RelicDef::icon, true),
              makeField("desc", &RelicDef::desc, true),
              makeField("triggers", &RelicDef::triggers, false)
          }),
      potions_(
          [](const PotionDef& p) { return p.id; },
          {
              makeField("id", &PotionDef::id, true),
              makeField("apiId", &PotionDef::apiId),
              makeField("name", &PotionDef::name, true),
              makeEnumField("rarity", &PotionDef::rarity, parsePotionRarity, true),
              makeEnumField("target", &PotionDef::target, parseTargetType, true),
              makeField("icon", &PotionDef::icon, true),
              makeField("value", &PotionDef::value, false),
              makeField("effect", &PotionDef::effect),
              makeField("desc", &PotionDef::desc, true)
          }) {}

bool ContentDatabase::loadFromDirectory(const std::string& dataDir, std::string* outError) {
    dataDir_ = dataDir;
    loadedMods_.clear();
    if (!cards_.loadFromFile(joinPath(dataDir, "cards.json"), outError)) return false;
    if (!monsters_.loadFromFile(joinPath(dataDir, "monsters.json"), outError)) return false;
    if (!relics_.loadFromFile(joinPath(dataDir, "relics.json"), outError)) return false;
    if (!potions_.loadFromFile(joinPath(dataDir, "potions.json"), outError)) return false;
    if (!loadEventsFile(joinPath(dataDir, "events.json"), outError, false)) return false;

    const std::string modsDir = defaultModsDirFromDataDir(dataDir);
    if (!modsDir.empty()) {
        std::string modErr;
        loadModsFromDirectory(modsDir, &loadedMods_, &modErr);
        if (!modErr.empty()) { if (outError) *outError = modErr; return false; }
    }
    loaded_ = true;
    return true;
}

bool ContentDatabase::reload(std::string* outError) {
    if (dataDir_.empty()) {
        if (outError) *outError = "ContentDatabase dataDir not initialized";
        return false;
    }
    const std::string dirCopy = dataDir_;
    return loadFromDirectory(dirCopy, outError);
}

bool ContentDatabase::loadModFile(const std::string& modJsonPath, std::string* outError) {
    std::ifstream ifs(modJsonPath, std::ios::binary);
    if (!ifs) {
        if (outError) *outError = "Cannot open mod file: " + modJsonPath;
        return false;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    rapidjson::Document doc;
    doc.Parse(ss.str().c_str());
    if (doc.HasParseError() || !doc.IsObject()) {
        if (outError) *outError = "Invalid mod JSON root object: " + modJsonPath;
        return false;
    }

    if (doc.HasMember("cards")) {
        if (!cards_.loadFromJsonValue(doc["cards"], true, outError)) return false;
    }
    if (doc.HasMember("monsters")) {
        if (!monsters_.loadFromJsonValue(doc["monsters"], true, outError)) return false;
    }
    if (doc.HasMember("relics")) {
        if (!relics_.loadFromJsonValue(doc["relics"], true, outError)) return false;
    }
    if (doc.HasMember("potions")) {
        if (!potions_.loadFromJsonValue(doc["potions"], true, outError)) return false;
    }
    if (doc.HasMember("events")) {
        if (!doc["events"].IsArray()) { if (outError) *outError="Expected events array"; return false; }
        for (const auto& item : doc["events"].GetArray()) {
            if (!item.IsObject()) { if (outError) *outError = "Invalid event"; return false; }
            EventDef ev;
            if (item.HasMember("id") && item["id"].IsString()) ev.id = item["id"].GetString();
            if (item.HasMember("title") && item["title"].IsString()) ev.title = item["title"].GetString();
            if (item.HasMember("body") && item["body"].IsString()) ev.body = item["body"].GetString();
            if (item.HasMember("image") && item["image"].IsString()) ev.image = item["image"].GetString();
            if (item.HasMember("act") && item["act"].IsInt()) ev.act = item["act"].GetInt();
            if (item.HasMember("choices") && item["choices"].IsArray()) {
                for (const auto& ch : item["choices"].GetArray()) {
                    if (!ch.IsObject()) { if (outError) *outError = "Invalid event option"; return false; }
                    EventChoiceDef c;
                    if (ch.HasMember("id") && ch["id"].IsString()) c.id = ch["id"].GetString();
                    if (ch.HasMember("label") && ch["label"].IsString()) c.label = ch["label"].GetString();
                    if (ch.HasMember("effect") && ch["effect"].IsString()) c.effect = ch["effect"].GetString();
                    if (ch.HasMember("minGold") && ch["minGold"].IsInt()) c.minGold = ch["minGold"].GetInt();
                    ev.choices.push_back(std::move(c));
                }
            }
            if (ev.id.empty()) { if (outError) *outError="Missing event id"; return false; }
            upsertEvent(std::move(ev));
        }
    }
    return true;
}

int ContentDatabase::loadModsFromDirectory(const std::string& modsDir,
                                           std::vector<std::string>* outLoadedMods,
                                           std::string* outError) {
    namespace fs = std::filesystem;
    if (outLoadedMods) outLoadedMods->clear();
    std::error_code ec;
    if (modsDir.empty() || !fs::exists(modsDir, ec) || !fs::is_directory(modsDir, ec)) {
        return 0;
    }
    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(modsDir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        const auto ext = entry.path().extension().string();
        if (ext == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    int count = 0;
    for (const auto& p : files) {
        std::string err;
        if (loadModFile(p.string(), &err)) {
            ++count;
            if (outLoadedMods) outLoadedMods->push_back(p.filename().string());
        } else if (outError) {
            *outError += err + "\n";
        }
    }
    return count;
}

void ContentDatabase::upsertCard(CardDef def) { cards_.upsert(std::move(def)); }
void ContentDatabase::upsertMonster(MonsterDef def) { monsters_.upsert(std::move(def)); }
void ContentDatabase::upsertRelic(RelicDef def) { relics_.upsert(std::move(def)); }

void ContentDatabase::upsertEvent(EventDef def) {
    for (auto& e : events_) {
        if (e.id == def.id) {
            e = std::move(def);
            return;
        }
    }
    events_.push_back(std::move(def));
}

bool ContentDatabase::loadEventsFile(const std::string& path, std::string* outError, bool upsertMode) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) {
        if (outError) *outError = "Cannot open events file: " + path;
        return false;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    rapidjson::Document doc;
    doc.Parse(ss.str().c_str());
    if (doc.HasParseError() || !doc.IsArray()) {
        if (outError) *outError = "Invalid events.json array";
        return false;
    }
    if (!upsertMode) {
        events_.clear();
    }
    for (const auto& item : doc.GetArray()) {
        if (!item.IsObject()) { if (outError) *outError = "Invalid event"; return false; }
        EventDef ev;
        if (item.HasMember("id") && item["id"].IsString()) ev.id = item["id"].GetString();
        if (item.HasMember("title") && item["title"].IsString()) ev.title = item["title"].GetString();
        if (item.HasMember("body") && item["body"].IsString()) ev.body = item["body"].GetString();
        if (item.HasMember("image") && item["image"].IsString()) ev.image = item["image"].GetString();
        if (item.HasMember("act") && item["act"].IsInt()) ev.act = item["act"].GetInt();
        if (item.HasMember("choices") && item["choices"].IsArray()) {
            for (const auto& ch : item["choices"].GetArray()) {
                if (!ch.IsObject()) { if (outError) *outError = "Invalid event option"; return false; }
                EventChoiceDef c;
                if (ch.HasMember("id") && ch["id"].IsString()) c.id = ch["id"].GetString();
                if (ch.HasMember("label") && ch["label"].IsString()) c.label = ch["label"].GetString();
                if (ch.HasMember("effect") && ch["effect"].IsString()) c.effect = ch["effect"].GetString();
                if (ch.HasMember("minGold") && ch["minGold"].IsInt()) c.minGold = ch["minGold"].GetInt();
                ev.choices.push_back(std::move(c));
            }
        }
        if (upsertMode) {
            upsertEvent(std::move(ev));
        } else {
            events_.push_back(std::move(ev));
        }
    }
    return true;
}

const CardDef* ContentDatabase::findCard(const std::string& id) const { return cards_.find(id); }
const MonsterDef* ContentDatabase::findMonster(const std::string& id) const { return monsters_.find(id); }
const RelicDef* ContentDatabase::findRelic(const std::string& id) const { return relics_.find(id); }
const PotionDef* ContentDatabase::findPotion(const std::string& id) const { return potions_.find(id); }

const EventDef* ContentDatabase::findEvent(const std::string& id) const {
    for (const auto& ev : events_) {
        if (ev.id == id) return &ev;
    }
    return nullptr;
}

std::vector<const CardDef*> ContentDatabase::cardsByRarity(CardRarity rarity,
                                                           CharacterClass heroClass,
                                                           bool poolOnly,
                                                           bool includeMultiplayer) const {
    const char* clsKey = characterClassKey(heroClass);
    std::vector<const CardDef*> out;
    for (const auto& c : cards_.all()) {
        if (c.rarity != rarity) continue;
        if (!includeMultiplayer && c.multiplayerOnly) continue;
        if (poolOnly && (c.type == CardType::Status || c.type == CardType::Curse || c.rarity == CardRarity::Special)) {
            continue;
        }
        if (c.cardClass != clsKey) continue;
        out.push_back(&c);
    }
    return out;
}

std::vector<const CardDef*> ContentDatabase::colorlessCardsByRarity(CardRarity rarity, bool includeMultiplayer) const {
    std::vector<const CardDef*> out;
    for (const auto& c : cards_.all()) {
        if (!includeMultiplayer && c.multiplayerOnly) continue;
        if (c.cardClass == "Colorless" && c.rarity == rarity) {
            out.push_back(&c);
        }
    }
    return out;
}

std::vector<const RelicDef*> ContentDatabase::relicsByTier(RelicTier tier,
                                                             CharacterClass heroClass,
                                                             bool includeMultiplayer) const {
    const char* clsKey = characterClassKey(heroClass);
    std::vector<const RelicDef*> out;
    for (const auto& r : relics_.all()) {
        if (r.tier != tier) continue;
        if (!includeMultiplayer && r.multiplayerOnly) continue;
        if (r.relicClass != "All" && r.relicClass != clsKey) continue;
        out.push_back(&r);
    }
    return out;
}

} // namespace spire
