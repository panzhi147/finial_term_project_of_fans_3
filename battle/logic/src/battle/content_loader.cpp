#include "catalog.hpp"
#include "core/model/DeveloperApi.h"
#include "core/model/Potion.h"
#include "core/model/MonsterAI.h"
#include <algorithm>
#include <filesystem>
#include <set>

namespace spire::battle {
namespace {
using detail::require;

template<class T, class Key>
const T& lookup(const std::vector<T>& rows, Key id, const char* type) {
    if (id>0 && id<=rows.size() && rows[id-1].id==id) return rows[id-1];
    auto it = std::find_if(rows.begin(), rows.end(), [id](const auto& x){ return x.id == id; });
    require(it != rows.end(), std::string("Unknown ") + type + " " + std::to_string(id));
    return *it;
}
template<class T>
std::uint16_t idOf(const std::vector<T>& rows, const std::string& slug) {
    for (const auto& row : rows) if (!slug.empty() && row.slug == slug) return row.id;
    return 0;
}
struct HeroRow {
    std::string id, name, heroClass, sprite;
    int maxHp{}, maxEnergy{};
    std::vector<std::string> deck, relics, potions;
};
struct EncounterRow {
    int id{}, act{};
    std::string room;
    std::vector<std::string> enemies;
};
RoomType room(const std::string& text) {
    if (text == "Normal") return RoomType::Normal;
    if (text == "Elite") return RoomType::Elite;
    if (text == "Boss") return RoomType::Boss;
    if (text == "Event") return RoomType::Event;
    throw std::invalid_argument("Unknown encounter room " + text);
}
void extraTables(const std::string& dir, const ::spire::ContentDatabase& db, ContentRegistry& out,
                 std::unordered_map<std::string, CharacterPreset>& presets) {
    GenericTable<std::string,HeroRow> heroes([](const auto& h){ return h.id; }, {
        makeField("id",&HeroRow::id,true), makeField("name",&HeroRow::name,true),
        makeField("heroClass",&HeroRow::heroClass,true), makeField("sprite",&HeroRow::sprite),
        makeField("maxHp",&HeroRow::maxHp,true), makeField("maxEnergy",&HeroRow::maxEnergy,true),
        makeField("startingDeck",&HeroRow::deck,true), makeField("startingRelics",&HeroRow::relics),
        makeField("startingPotions",&HeroRow::potions)
    });
    GenericTable<std::string,EncounterRow> rooms([](const auto& r){ return std::to_string(r.id); }, {
        makeField("id",&EncounterRow::id,true), makeField("act",&EncounterRow::act,true),
        makeField("room",&EncounterRow::room,true), makeField("enemies",&EncounterRow::enemies,true)
    });
    std::string err;
    if (!heroes.loadFromFile(dir+"/characters.json",&err)) throw std::invalid_argument("characters.json " + err);
    if (!rooms.loadFromFile(dir+"/encounters.json",&err)) throw std::invalid_argument("encounters.json " + err);
    // The engine already sorted and loaded the overlays for its five native tables.
    for (const auto& name : db.loadedModNames()) {
        std::ifstream file(std::filesystem::path(dir) / ".." / "mods" / name, std::ios::binary);
        std::ostringstream bytes;
        bytes << file.rdbuf();
        rapidjson::Document doc;
        doc.Parse(bytes.str().c_str());
        require(doc.IsObject(),"Cannot read overlay "+name);
        if (doc.HasMember("characters") && !heroes.loadFromJsonValue(doc["characters"],true,&err))
            throw std::invalid_argument(name+" characters "+err);
        if (doc.HasMember("encounters") && !rooms.loadFromJsonValue(doc["encounters"],true,&err))
            throw std::invalid_argument(name+" encounters "+err);
    }
    for (const auto& row : heroes.all()) {
        require(!row.id.empty() && row.maxHp>0 && row.maxEnergy>0 && !row.deck.empty(),"Invalid character "+row.id);
        detail::heroClass(row.heroClass);
        auto& hero=presets[row.id];
        hero.id=row.id;
        hero.nameKey="character."+row.id+".name";
        hero.name=row.name;
        hero.heroClass=row.heroClass;
        hero.sprite=row.sprite;
        hero.maxHp=row.maxHp;
        hero.maxEnergy=row.maxEnergy;
        for (const auto& id : row.deck) {
            auto card = db.findCard(id);
            require(card != nullptr,row.id+" unknown card "+id);
            hero.startingDeck.push_back(card->apiId);
        }
        for (const auto& id : row.relics) {
            auto relic = db.findRelic(id);
            require(relic != nullptr,row.id+" unknown relic "+id);
            hero.startingRelics.push_back(relic->apiId);
        }
        for (const auto& id : row.potions) {
            auto p = db.findPotion(id);
            require(p != nullptr,row.id+" unknown potion "+id);
            hero.startingPotions.push_back(p->apiId);
        }
    }
    for (const auto& row : rooms.all()) {
        require(row.id>0 && row.act>0 && row.act<=65535 && !row.enemies.empty(),"Invalid encounter "+std::to_string(row.id));
        EncounterDef enc;
        enc.id=row.id;
        enc.act=row.act;
        enc.room=room(row.room);
        for (const auto& id : row.enemies) {
            auto m=db.findMonster(id);
            require(m != nullptr,"Encounter "+std::to_string(row.id)+" unknown monster "+id);
            enc.enemies.push_back(m->apiId);
        }
        out.encounters.push_back(std::move(enc));
    }
    require(!presets.empty() && !out.encounters.empty(),"Empty character or encounter table");
}

std::uint16_t index(std::unordered_map<std::uint16_t,std::string>& map,int id,const std::string& key) {
    require(!key.empty() && id>0 && id<=65535, "Missing or invalid apiId for "+key);
    require(map.emplace(id,key).second, "Duplicate apiId "+std::to_string(id)+" for "+key);
    return static_cast<std::uint16_t>(id);
}
void validateEffects(const ::spire::ContentDatabase& db, const ::spire::CardDef& card, bool upgraded) {
    const auto& effects=upgraded ? card.upgradedEffects : card.customEffects;
    static const std::set<std::string> ops{
        "damage","damage_all","damage_random","block","draw","gain_energy","gain_stars","heal","summon_osty",
        "forge","add_temp_card","lose_hp","choose_discard","choose_exhaust","discard_random","exhaust_random",
        "upgrade_hand","apply_power_self","apply_power_target","apply_power_all"
    };
    for (const auto& ef : effects) {
        require(ops.count(ef.op), card.id+" unknown effect "+ef.op);
        if (ef.op=="add_temp_card") require(db.findCard(ef.param),card.id+" unknown generated card "+ef.param);
        if (ef.op.find("apply_power_")==0) {
            PowerId id;
            require(DeveloperApi::parsePowerId(ef.param,id),card.id+" unknown power "+ef.param);
        }
        require(validPickPair(ef.minPick,ef.maxPick) && validPickPair(ef.upgradedMinPick,ef.upgradedMaxPick),
                card.id+" invalid effect minPick/maxPick");
        if (ef.op=="choose_discard" || ef.op=="choose_exhaust") {
            const bool hasRange=ef.minPick || card.minPick;
            if (!upgraded)
                require(hasRange || (ef.useCardStat ? card.magic : ef.value)>0,card.id+" missing choice count");
            if (upgraded || card.upgradedEffects.empty())
                require(hasRange || ef.upgradedMinPick || card.upgradedMinPick ||
                        (ef.useCardStat ? card.upgradedMagic : ef.upgradedValue)>0,card.id+" missing upgraded choice count");
        }
    }
}

void project(detail::Catalog& cat, ContentRegistry& out) {
    const auto& db=cat.database;
    for (const auto& row : db.allCards()) {
        CardDef c;
        c.id=index(cat.cards,row.apiId,row.id);
        c.slug=row.id;
        c.cardClass=row.cardClass;
        c.multiplayerOnly=row.multiplayerOnly;
        c.name=row.name;
        c.key="card."+row.id+".name";
        c.description=row.desc;
        c.upgradedDescription=row.upgradedDesc;
        c.art=row.art;
        c.cost=row.cost;
        c.upgradedCost=row.upgradedCost;
        c.type=static_cast<CardType>(row.type);
        c.target=detail::publicTarget(row.target);
        c.rarity=row.rarity==CardRarity::Curse ? Rarity::Special : static_cast<Rarity>(row.rarity);
        c.exhaust=row.exhaust;
        c.upgradedExhaust=row.upgradedExhaust;
        c.ethereal=row.ethereal;
        c.innate=row.innate;
        c.retain=row.retain;
        c.xCost=row.xCost;
        c.starCost=row.starCost;
        c.upgradedStarCost=row.upgradedStarCost;
        require(validPickPair(row.minPick,row.maxPick) && validPickPair(row.upgradedMinPick,row.upgradedMaxPick),
                row.id+" invalid card minPick/maxPick");
        c.minPick=row.minPick;
        c.maxPick=row.maxPick;
        c.upgradedMinPick=row.upgradedMinPick;
        c.upgradedMaxPick=row.upgradedMaxPick;
        validateEffects(db,row,false);
        validateEffects(db,row,true);
        out.cards.push_back(std::move(c));
    }
    for (const auto& row : db.allMonsters()) {
        EnemyDef m;
        m.id=index(cat.enemies,row.apiId,row.id);
        m.slug=row.id;
        m.key="monster."+row.id+".name";
        m.name=row.name;
        m.sprite=row.sprite;
        m.minHp=row.minHp;
        m.maxHp=row.maxHp;
        require(m.minHp>0 && m.maxHp>=m.minHp, "Invalid monster HP "+row.id);
        if (row.aiMode!="builtin") {
            require(!row.moves.empty() && (row.aiMode=="weighted" || row.aiMode=="pattern" || row.aiMode=="cycle"),
                    "Invalid AI or missing moves "+row.id);
        }
        for (const auto& power : row.startPowers) {
            PowerId id;
            require(DeveloperApi::parsePowerId(power.power,id),row.id+" unknown start power "+power.power);
        }
        for (const auto& move : row.moves) {
            require(move.moveId>0 && move.moveId<=65535, "Invalid move "+row.id);
            if (!move.statusCardId.empty()) require(db.findCard(move.statusCardId),row.id+" unknown card "+move.statusCardId);
            for (auto& power : {move.buffPower,move.debuffPower}) {
                PowerId id;
                require(power.empty() || DeveloperApi::parsePowerId(power,id),row.id+" unknown status "+power);
            }
        }
        out.enemies.push_back(std::move(m));
    }
    for (const auto& row : db.allRelics()) {
        RelicDef r;
        r.id=index(cat.relics,row.apiId,row.id);
        r.slug=row.id;
        r.key="relic."+row.id+".name";
        r.name=row.name;
        r.icon=row.icon;
        r.description=row.desc;
        out.relics.push_back(std::move(r));
    }
    for (const auto& row : db.allPotions()) {
        PotionDef p;
        p.id=index(cat.potions,row.apiId,row.id);
        p.slug=row.id;
        p.key="potion."+row.id+".name";
        p.name=row.name;
        p.icon=row.icon;
        p.description=row.desc;
        p.target=detail::publicTarget(row.target);
        p.value=row.value;
        require(PotionExecutor::registry().contains(row.effect.empty()?row.id:row.effect),"Unknown potion effect "+row.id);
        out.potions.push_back(std::move(p));
    }
    for (int i=0; i<static_cast<int>(PowerId::Count); ++i) {
        auto id=static_cast<PowerId>(i);
        out.statuses.push_back({StatusId(i+1),"status."+DeveloperApi::powerIdKey(id)+".name",isDebuffPower(id)});
    }
    std::set<std::string> eventIds;
    for (const auto& row : db.allEvents()) {
        require(!row.id.empty() && eventIds.insert(row.id).second && !row.choices.empty() && !row.title.empty(),
                "Invalid or duplicate story event "+row.id);
        StoryEvent event{row.id,row.title,row.body,row.image,row.act,{}};
        std::set<std::string> ids;
        for (const auto& c : row.choices) {
            require(!c.id.empty() && ids.insert(c.id).second && !c.label.empty() && !c.effect.empty() && c.minGold>=0,
                    "Invalid choice in "+row.id);
            event.choices.push_back({c.id,c.label,c.effect,c.minGold});
        }
        out.events.push_back(std::move(event));
    }
}
} // namespace

const CardDef& ContentRegistry::card(CardId id) const { return lookup(cards,id,"card"); }
const PotionDef& ContentRegistry::potion(PotionId id) const { return lookup(potions,id,"potion"); }
const EnemyDef& ContentRegistry::enemy(EnemyDefId id) const { return lookup(enemies,id,"monster"); }
const RelicDef& ContentRegistry::relic(RelicId id) const { return lookup(relics,id,"relic"); }
const StatusDef& ContentRegistry::status(StatusId id) const { return lookup(statuses,id,"status"); }
const EnemyMoveDef& ContentRegistry::move(MoveId id) const { return lookup(enemyMoves,id,"move"); }
const EncounterDef& ContentRegistry::encounter(EncounterId id) const { return lookup(encounters,id,"encounter"); }
CardId ContentRegistry::cardId(const std::string& slug) const { return idOf(cards,slug); }
EnemyDefId ContentRegistry::enemyId(const std::string& slug) const { return idOf(enemies,slug); }
PotionId ContentRegistry::potionId(const std::string& slug) const { return idOf(potions,slug); }
RelicId ContentRegistry::relicId(const std::string& slug) const { return idOf(relics,slug); }
const StoryEvent* ContentRegistry::findEvent(const std::string& id) const {
    for (const auto& e : events) if (e.id==id) return &e;
    return nullptr;
}

bool ContentLoader::loadFromDirectory(const std::string& dir, ContentRegistry& registry,
        std::unordered_map<std::string,CharacterPreset>& characters, std::string* error) {
    if (error) error->clear();
    try {
        auto native=std::make_shared<detail::Catalog>();
        std::string message;
        if (!native->database.loadFromDirectory(dir,&message)) throw std::invalid_argument(message);
        ContentRegistry next;
        std::unordered_map<std::string,CharacterPreset> nextHeroes;
        project(*native,next);
        extraTables(dir,native->database,next,nextHeroes);
        next.catalog=std::move(native);
        registry=std::move(next);
        characters=std::move(nextHeroes);
        return true;
    } catch (const std::exception& ex) {
        if (error) *error=ex.what();
        return false;
    }
}

void ContentLoader::installCampaignContent(const ContentRegistry& source) {
    if (!source.catalog) throw std::invalid_argument("Missing campaign catalog");
    ::spire::ContentDatabase::instance() = source.catalog->database;
}

BattleSnapshot ContentLoader::buildSnapshotFromPreset(const CharacterPreset& preset, EntityId id) {
    PlayerSnapshot p;
    p.id=id;
    p.characterId=preset.id;
    if (!preset.heroClass.empty()) p.heroClass=preset.heroClass;
    p.hp=p.maxHp=preset.maxHp;
    p.maxEnergy=preset.maxEnergy;
    std::uint32_t uid=1;
    for (auto card : preset.startingDeck) p.deck.push_back({uid++,card});
    for (auto relic : preset.startingRelics) p.relics.push_back({relic,-1});
    for (auto potion : preset.startingPotions) p.potions.push_back({potion,false});
    return {{std::move(p)}};
}
} // namespace spire::battle
