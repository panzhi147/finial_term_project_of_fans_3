#pragma once

#include "core/generic/DataTable.h"
#include "core/model/Types.h"
#include <array>
#include <functional>
#include <string>
#include <vector>

namespace spire {

struct CardEffectOp {
    std::string op;
    int value = 0;
    int upgradedValue = 0;
    int hits = 1;
    int upgradedHits = 1;
    std::string param;
    std::string dest = "Discard";
    bool useCardStat = false;
    std::optional<int> minPick{}, maxPick{};
    std::optional<int> upgradedMinPick{}, upgradedMaxPick{};
};

struct MonsterStartPowerSpec {
    std::string power;
    int amount = 1;
};

struct MonsterMoveSpec {
    int moveId = 1;
    std::string name = "攻击";
    IntentType intent = IntentType::Attack;
    int damage = 0;
    int hits = 1;
    int block = 0;
    std::string debuffPower;
    int debuffAmount = 0;
    std::string buffPower;
    int buffAmount = 0;
    std::string statusCardId;
    int statusCount = 0;
    int weight = 100;
    int maxConsecutive = 2;
    bool buffAllMonsters = false;
    bool blockAllMonsters = false;
    int healAllies = 0;
};

struct RelicTriggerSpec {
    std::string hook; // onObtain | onCombatStart | onTurnStart | onTurnEnd | onVictory
    std::string op;
    int value = 0;
    std::string param;
    int triggerTurn = 0;
};

struct CardDef {
    int apiId = 0;
    std::string id;
    std::string cardClass = "Ironclad";
    std::string name;
    CardType type = CardType::Attack;
    CardRarity rarity = CardRarity::Common;
    TargetType target = TargetType::SingleEnemy;
    int cost = 1;
    int upgradedCost = 1;
    int starCost = 0;
    int upgradedStarCost = 0;
    int damage = 0;
    int upgradedDamage = 0;
    int block = 0;
    int upgradedBlock = 0;
    int magic = 0;
    int upgradedMagic = 0;
    bool exhaust = false;
    bool upgradedExhaust = false;
    bool ethereal = false;
    bool innate = false;
    bool retain = false;
    bool xCost = false;
    bool multiplayerOnly = false;
    std::string art;
    std::string desc;
    std::string upgradedDesc;
    std::vector<CardEffectOp> customEffects;
    std::vector<CardEffectOp> upgradedEffects;
    std::optional<int> minPick{}, maxPick{};
    std::optional<int> upgradedMinPick{}, upgradedMaxPick{};
};

struct MonsterDef {
    int apiId = 0;
    std::string id;
    std::string name;
    MonsterTier tier = MonsterTier::Normal;
    int minHp = 20;
    int maxHp = 20;
    std::string sprite;
    float scale = 1.0f;
    int act = 1;
    std::array<int, 3> tint{255, 255, 255};
    std::string aiMode = "builtin";
    std::vector<MonsterStartPowerSpec> startPowers;
    std::vector<MonsterMoveSpec> moves;
};

struct RelicDef {
    int apiId = 0;
    std::string id;
    std::string name;
    RelicTier tier = RelicTier::Common;
    std::string relicClass = "All";
    bool multiplayerOnly = false;
    std::string icon;
    std::string desc;
    std::vector<RelicTriggerSpec> triggers;
};

struct PotionDef {
    int apiId = 0;
    std::string id;
    std::string name;
    std::string effect;
    PotionRarity rarity = PotionRarity::Common;
    TargetType target = TargetType::Self;
    std::string icon;
    int value = 0;
    std::string desc;
};

struct EventChoiceDef {
    std::string id;
    std::string label;
    std::string effect;
    int minGold = 0;
};

struct EventDef {
    std::string id;
    std::string title;
    std::string body;
    std::string image;
    int act = 0; // 0 = any act
    std::vector<EventChoiceDef> choices;
};

/**
 * @brief Central read-only database loading all JSON definitions and mod overlays via GenericTable<K, R>.
 */
class ContentDatabase {
public:
    using TextReaderFn = std::function<bool(const std::string& relativePath, std::string& outText)>;

    static ContentDatabase& instance();

    // Bind lookups performed by the original engine to this match, including nested calls.
    class Scope {
        ContentDatabase* previous_;
    public:
        explicit Scope(ContentDatabase& db);
        ~Scope();
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
    };
    ContentDatabase();
    void upsertPotion(PotionDef def) { potions_.upsert(std::move(def)); }

    bool loadFromDirectory(const std::string& dataDir, std::string* outError = nullptr);
    bool loadFromReader(TextReaderFn reader, const std::string& externalModsDir = "", std::string* outError = nullptr);
    bool reload(std::string* outError = nullptr);
    bool loadModFile(const std::string& modJsonPath, std::string* outError = nullptr);
    int loadModsFromDirectory(const std::string& modsDir,
                              std::vector<std::string>* outLoadedMods = nullptr,
                              std::string* outError = nullptr);

    void upsertCard(CardDef def);
    void upsertMonster(MonsterDef def);
    void upsertRelic(RelicDef def);
    void upsertEvent(EventDef def);

    const std::string& dataDir() const noexcept { return dataDir_; }
    const std::vector<std::string>& loadedModNames() const noexcept { return loadedMods_; }
    bool isLoaded() const noexcept { return loaded_; }
    std::string contentFingerprint() const;

    const CardDef* findCard(const std::string& id) const;
    const MonsterDef* findMonster(const std::string& id) const;
    const RelicDef* findRelic(const std::string& id) const;
    const PotionDef* findPotion(const std::string& id) const;
    const EventDef* findEvent(const std::string& id) const;

    const std::vector<CardDef>& allCards() const noexcept { return cards_.all(); }
    const std::vector<MonsterDef>& allMonsters() const noexcept { return monsters_.all(); }
    const std::vector<RelicDef>& allRelics() const noexcept { return relics_.all(); }
    const std::vector<PotionDef>& allPotions() const noexcept { return potions_.all(); }
    const std::vector<EventDef>& allEvents() const noexcept { return events_; }

    std::vector<const CardDef*> cardsByRarity(CardRarity rarity,
                                              CharacterClass heroClass = CharacterClass::Ironclad,
                                              bool poolOnly = true,
                                              bool includeMultiplayer = false) const;
    std::vector<const CardDef*> colorlessCardsByRarity(CardRarity rarity,
                                                       bool includeMultiplayer = false) const;
    std::vector<const RelicDef*> relicsByTier(RelicTier tier,
                                                CharacterClass heroClass = CharacterClass::Ironclad,
                                                bool includeMultiplayer = false) const;

private:

    bool loadEventsFile(const std::string& path, std::string* outError, bool upsertMode = false);
    bool loadEventsJsonString(const std::string& jsonText, std::string* outError, bool upsertMode = false);

    GenericTable<std::string, CardDef> cards_;
    GenericTable<std::string, MonsterDef> monsters_;
    GenericTable<std::string, RelicDef> relics_;
    GenericTable<std::string, PotionDef> potions_;
    std::vector<EventDef> events_;
    std::string dataDir_;
    std::string externalModsDir_;
    TextReaderFn reader_;
    std::vector<std::string> loadedMods_;
    bool loaded_ = false;
};

} // namespace spire
