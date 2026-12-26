#pragma once

#include <cstdint>
#include <vector>

namespace spire::battle {

using EntityId = std::uint32_t;
using CardId = std::uint16_t;
using RelicId = std::uint16_t;
using PotionId = std::uint16_t;
using StatusId = std::uint16_t;
using EnemyDefId = std::uint16_t;
using MoveId = std::uint16_t;
using EncounterId = std::uint32_t;
using EffectTag = std::uint16_t;

constexpr EntityId kNoEntity = 0;
constexpr EncounterId kNoEncounter = 0;

enum class RoomType : std::uint8_t {
    Normal,
    Elite,
    Boss,
    Event,
    Rest,
    Shop,
    Treasure,
};

enum class CardType : std::uint8_t {
    Attack,
    Skill,
    Power,
    Status,
    Curse,
};

enum class TargetType : std::uint8_t {
    None,
    Self,
    SingleEnemy,
    AllEnemies,
    RandomEnemy,
    SingleAlly,
    AllAllies,
};

enum class Rarity : std::uint8_t {
    Basic,
    Common,
    Uncommon,
    Rare,
    Special,
};

struct CardInstance {
    std::uint32_t uid{0};
    CardId defId{0};
    bool upgraded{false};
    std::int8_t costDelta{0};
};

struct RelicInstance {
    RelicId defId{0};
    std::int32_t counter{0};
};

struct PotionInstance {
    PotionId defId{0};
    bool consumed{false};
};

struct PlayerSnapshot {
    EntityId id{kNoEntity};
    std::int32_t hp{0};
    std::int32_t maxHp{0};
    std::vector<CardInstance> deck;
    std::vector<RelicInstance> relics;
    std::vector<PotionInstance> potions;
};

struct BattleSnapshot {
    std::vector<PlayerSnapshot> party;
};

struct BattleConfig {
    std::uint64_t seed{0};
    std::uint16_t act{1};
    std::uint16_t floor{0};
    RoomType room{RoomType::Normal};
    EncounterId encounter{kNoEncounter};
    std::uint8_t ascension{0};
};

struct RunDelta {
    enum class Kind : std::uint8_t {
        Hp,
        MaxHp,
        Gold,
        AddCard,
        RemoveCard,
        UpgradeCard,
        ConsumePotion,
        AddRelic,
    };

    Kind kind{Kind::Hp};
    EntityId owner{kNoEntity};
    std::int32_t a{0};
    std::int32_t b{0};
    CardInstance card;
};

struct BattleStats {
    std::uint32_t rounds{0};
    std::uint32_t cardsPlayed{0};
    std::int64_t damageDealt{0};
    std::int64_t damageTaken{0};
};

class ContentRegistry;
class EffectLibrary;

}  // namespace spire::battle
