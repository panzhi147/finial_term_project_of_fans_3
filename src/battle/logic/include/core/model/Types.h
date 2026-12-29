#pragma once

#include "core/generic/StrongId.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace spire {

struct CardTag {};
struct MonsterTag {};
struct RelicTag {};
struct MapNodeTag {};
struct PlayerTag {};

using CardInstanceId = StrongId<CardTag, std::uint32_t>;
using MonsterInstanceId = StrongId<MonsterTag, std::uint32_t>;
using RelicInstanceId = StrongId<RelicTag, std::uint32_t>;
using MapNodeId = StrongId<MapNodeTag, std::uint32_t>;
using PlayerId = StrongId<PlayerTag, std::uint32_t>;

enum class CharacterClass {
    Ironclad = 0,
    Silent,
    Necrobinder,
    Regent
};

inline const char* characterNameCn(CharacterClass c) noexcept {
    switch (c) {
        case CharacterClass::Ironclad:    return "铁甲战士";
        case CharacterClass::Silent:      return "静谧猎手";
        case CharacterClass::Necrobinder: return "亡灵契约师";
        case CharacterClass::Regent:      return "星穹摄政王";
    }
    return "铁甲战士";
}

inline const char* characterClassKey(CharacterClass c) noexcept {
    switch (c) {
        case CharacterClass::Ironclad:    return "Ironclad";
        case CharacterClass::Silent:      return "Silent";
        case CharacterClass::Necrobinder: return "Necrobinder";
        case CharacterClass::Regent:      return "Regent";
    }
    return "Ironclad";
}

inline const char* characterSpriteKey(CharacterClass c) noexcept {
    switch (c) {
        case CharacterClass::Ironclad:    return "hero_ironclad";
        case CharacterClass::Silent:      return "hero_silent";
        case CharacterClass::Necrobinder: return "hero_necrobinder";
        case CharacterClass::Regent:      return "hero_regent";
    }
    return "hero_ironclad";
}

inline int characterMaxHp(CharacterClass c) noexcept {
    switch (c) {
        case CharacterClass::Ironclad:    return 80;
        case CharacterClass::Silent:      return 70;
        case CharacterClass::Necrobinder: return 66;
        case CharacterClass::Regent:      return 75;
    }
    return 80;
}

inline const char* characterStarterRelic(CharacterClass c) noexcept {
    switch (c) {
        case CharacterClass::Ironclad:    return "burning_blood";
        case CharacterClass::Silent:      return "ring_of_the_snake";
        case CharacterClass::Necrobinder: return "bound_phylactery";
        case CharacterClass::Regent:      return "crown_of_stars";
    }
    return "burning_blood";
}

enum class CardType {
    Attack = 0,
    Skill,
    Power,
    Status,
    Curse
};

enum class CardRarity {
    Basic = 0,
    Common,
    Uncommon,
    Rare,
    Special,
    Curse
};

enum class TargetType {
    None = 0,
    SingleEnemy,
    AllEnemies,
    Self,
    SingleAlly,
    AllAllies
};

enum class RoomType {
    Monster = 0,
    Elite,
    Rest,
    Shop,
    Treasure,
    Event,
    Boss
};

enum class MonsterTier {
    Normal = 0,
    Elite,
    Boss
};

enum class IntentType {
    Attack = 0,
    AttackDefend,
    AttackDebuff,
    AttackBuff,
    Defend,
    DefendBuff,
    Buff,
    Debuff,
    StrongDebuff,
    Sleep,
    Escape,
    Unknown
};

enum class PowerId {
    Strength = 0,
    Dexterity,
    Vulnerable,
    Weak,
    Frail,
    Ritual,
    Enrage,
    Metallicize,
    Barricade,
    DemonForm,
    SharpHide,
    CurlUp,
    Artifact,
    FlameBarrier,
    FeelNoPain,
    Combust,
    DarkEmbrace,
    LoseStrengthEot,
    NoDraw,
    SporeCloud,
    ModeShift,
    Sleeping,
    Poison,
    Accuracy,
    NoxiousFumes,
    InfiniteBlades,
    Blur,
    NextTurnBlock,
    NextTurnEnergy,
    NextTurnDraw,
    AfterImage,
    ThousandCuts,
    Envenom,
    GainStrengthEot,
    Doom,
    Thorns,
    Plow,
    Ringing,
    SteamEruption,
    Reanimate,
    ChildOfStars,
    SeekingEdge,
    Haunt,
    LichForm,
    Furnace,
    Genesis,
    NextTurnStars,
    SadisticNature,
    StarEmperor,
    Tank,
    BeaconOfHope,
    Flanking,
    PlatedArmor,
    Curiosity,
    TimeWarp,
    Unawakened,
    Fading,
    Explosive,
    Hex,
    Intangible,
    Count
};

enum class RelicTier {
    Starter = 0,
    Common,
    Uncommon,
    Rare,
    Shop,
    Boss,
    Special
};

enum class PotionRarity {
    Common = 0,
    Uncommon,
    Rare
};

enum class DamageType {
    Normal = 0, // Affected by Strength/Weak/Vulnerable/Block
    Thorns,     // Blocked by Block, NOT affected by Strength/Weak/Vulnerable
    HpLoss      // Direct HP loss, bypasses Block & modifiers
};

enum class CombatPhase {
    Init = 0,
    PlayerTurnStart,
    PlayerInput,
    ResolvingActions,
    WaitingForCardChoice,
    PlayerTurnEnd,
    EnemyTurn,
    Victory,
    Defeat
};

struct PickRange {
    int minPick;
    int maxPick;

    bool valid() const noexcept { return minPick >= 0 && minPick <= maxPick; }
    bool accepts(std::size_t count) const noexcept {
        return valid() && count >= static_cast<std::size_t>(minPick)
                       && count <= static_cast<std::size_t>(maxPick);
    }
};

// Both absent means inherit. An explicit zero is a real bound.
inline bool validPickPair(std::optional<int> low, std::optional<int> high) noexcept {
    return (!low && !high) || (low && high && PickRange{*low, *high}.valid());
}

enum class CardChoicePurpose {
    DiscardFromHand = 0,
    ExhaustFromHand,
    UpgradeInHand,
    PutHandOnDrawTop,
    PutDiscardOnDrawTop
};

enum class RunPhase {
    MainMenu = 0,
    NeowBlessing,
    MapScreen,
    InCombat,
    PostCombatReward,
    RestSite,
    ShopScreen,
    TreasureRoom,
    EventRoom,
    Victory,
    Defeat
};

inline const char* cardTypeNameCn(CardType t) noexcept {
    switch (t) {
        case CardType::Attack: return "攻击";
        case CardType::Skill:  return "技能";
        case CardType::Power:  return "能力";
        case CardType::Status: return "状态";
        case CardType::Curse:  return "诅咒";
    }
    return "未知";
}

inline const char* cardRarityNameCn(CardRarity r) noexcept {
    switch (r) {
        case CardRarity::Basic:    return "基础";
        case CardRarity::Common:   return "普通";
        case CardRarity::Uncommon: return "罕见";
        case CardRarity::Rare:     return "稀有";
        case CardRarity::Special:  return "特殊";
        case CardRarity::Curse:    return "诅咒";
    }
    return "未知";
}

inline const char* roomTypeNameCn(RoomType r) noexcept {
    switch (r) {
        case RoomType::Monster:  return "普通战斗";
        case RoomType::Elite:    return "精英战斗";
        case RoomType::Rest:     return "篝火营地";
        case RoomType::Shop:     return "神秘商人";
        case RoomType::Treasure: return "宝箱";
        case RoomType::Event:    return "未知事件";
        case RoomType::Boss:     return "首领";
    }
    return "未知";
}

inline const char* actNameCn(int act) noexcept {
    switch (act) {
        case 1: return "第一幕 · 塔底";
        case 2: return "第二幕 · 城市";
        case 3: return "第三幕 · 终幕";
        default: break;
    }
    return "高塔深处";
}

inline const char* powerNameCn(PowerId p) noexcept {
    switch (p) {
        case PowerId::Strength:        return "力量";
        case PowerId::Dexterity:       return "敏捷";
        case PowerId::Vulnerable:      return "易伤";
        case PowerId::Weak:            return "虚弱";
        case PowerId::Frail:           return "脆弱";
        case PowerId::Ritual:          return "仪式";
        case PowerId::Enrage:          return "激怒";
        case PowerId::Metallicize:     return "金属化";
        case PowerId::Barricade:       return "壁垒";
        case PowerId::DemonForm:       return "恶魔形态";
        case PowerId::SharpHide:       return "尖刺护壳";
        case PowerId::CurlUp:          return "蜷缩";
        case PowerId::Artifact:        return "人工制品";
        case PowerId::FlameBarrier:    return "火焰屏障";
        case PowerId::FeelNoPain:      return "无惧疼痛";
        case PowerId::Combust:         return "自燃";
        case PowerId::DarkEmbrace:     return "黑暗之拥";
        case PowerId::LoseStrengthEot: return "临时力量";
        case PowerId::NoDraw:          return "无法抽牌";
        case PowerId::SporeCloud:      return "孢子云";
        case PowerId::ModeShift:       return "模式切换";
        case PowerId::Sleeping:        return "沉睡";
        case PowerId::Poison:          return "中毒";
        case PowerId::Accuracy:        return "精准";
        case PowerId::NoxiousFumes:    return "毒雾";
        case PowerId::InfiniteBlades:  return "无限刀刃";
        case PowerId::Blur:            return "残影";
        case PowerId::NextTurnBlock:   return "下回合格挡";
        case PowerId::NextTurnEnergy:  return "下回合能量";
        case PowerId::NextTurnDraw:    return "下回合抽牌";
        case PowerId::AfterImage:      return "余像";
        case PowerId::ThousandCuts:    return "凌迟";
        case PowerId::Envenom:         return "涂毒";
        case PowerId::GainStrengthEot: return "力量恢复";
        case PowerId::Doom:            return "厄运";
        case PowerId::Thorns:          return "荆棘";
        case PowerId::Plow:            return "破阵蓄势";
        case PowerId::Ringing:         return "耳鸣";
        case PowerId::SteamEruption:   return "蒸汽蓄压";
        case PowerId::Reanimate:       return "亡灵复生";
        case PowerId::ChildOfStars:    return "星辰之子";
        case PowerId::SeekingEdge:     return "寻刃圣谕";
        case PowerId::Haunt:           return "幽魂萦绕";
        case PowerId::LichForm:        return "巫妖形态";
        case PowerId::Furnace:         return "星火熔炉";
        case PowerId::Genesis:         return "创星纪元";
        case PowerId::NextTurnStars:   return "下回合星辰";
        case PowerId::SadisticNature:  return "残虐天性";
        case PowerId::StarEmperor:     return "星皇降临";
        case PowerId::Tank:            return "钢铁守护";
        case PowerId::BeaconOfHope:    return "希望灯塔";
        case PowerId::Flanking:        return "侧翼夹击";
        case PowerId::PlatedArmor:     return "多层护甲";
        case PowerId::Curiosity:       return "好奇";
        case PowerId::TimeWarp:        return "时间扭曲";
        case PowerId::Unawakened:      return "未觉醒";
        case PowerId::Fading:          return "消逝";
        case PowerId::Explosive:       return "自爆倒计时";
        case PowerId::Hex:             return "妖术诅咒";
        case PowerId::Intangible:      return "无实体";
        case PowerId::Count:           break;
    }
    return "状态";
}

inline const char* powerIconKey(PowerId p) noexcept {
    switch (p) {
        case PowerId::Strength:        return "power_strength";
        case PowerId::Dexterity:       return "power_dexterity";
        case PowerId::Vulnerable:      return "power_vulnerable";
        case PowerId::Weak:            return "power_weak";
        case PowerId::Frail:           return "power_frail";
        case PowerId::Ritual:          return "power_ritual";
        case PowerId::Enrage:          return "power_enrage";
        case PowerId::Metallicize:     return "power_metallicize";
        case PowerId::Barricade:       return "power_barricade";
        case PowerId::DemonForm:       return "power_demon_form";
        case PowerId::SharpHide:       return "power_sharp_hide";
        case PowerId::CurlUp:          return "power_curl_up";
        case PowerId::Artifact:        return "power_artifact";
        case PowerId::FlameBarrier:    return "power_flame_barrier";
        case PowerId::FeelNoPain:      return "power_feel_no_pain";
        case PowerId::Combust:         return "power_combust";
        case PowerId::DarkEmbrace:     return "power_dark_embrace";
        case PowerId::LoseStrengthEot: return "power_rage";
        case PowerId::NoDraw:          return "power_no_draw";
        case PowerId::SporeCloud:      return "power_spore_cloud";
        case PowerId::ModeShift:       return "power_mode_shift";
        case PowerId::Sleeping:        return "power_no_draw";
        case PowerId::Poison:          return "power_poison";
        case PowerId::Accuracy:        return "power_accuracy";
        case PowerId::NoxiousFumes:    return "power_noxious_fumes";
        case PowerId::InfiniteBlades:  return "power_infinite_blades";
        case PowerId::Blur:            return "power_blur";
        case PowerId::NextTurnBlock:   return "power_next_turn_block";
        case PowerId::NextTurnEnergy:  return "power_next_turn_energy";
        case PowerId::NextTurnDraw:    return "power_next_turn_draw";
        case PowerId::AfterImage:      return "power_after_image";
        case PowerId::ThousandCuts:    return "power_thousand_cuts";
        case PowerId::Envenom:         return "power_envenom";
        case PowerId::GainStrengthEot: return "power_gain_str_eot";
        case PowerId::Doom:            return "power_doom";
        case PowerId::Thorns:          return "power_thorns";
        case PowerId::Plow:            return "power_plow";
        case PowerId::Ringing:         return "power_ringing";
        case PowerId::SteamEruption:   return "power_steam_eruption";
        case PowerId::Reanimate:       return "power_reanimate";
        case PowerId::ChildOfStars:    return "power_child_of_stars";
        case PowerId::SeekingEdge:     return "power_seeking_edge";
        case PowerId::Haunt:           return "power_reanimate";
        case PowerId::LichForm:        return "power_doom";
        case PowerId::Furnace:         return "power_combust";
        case PowerId::Genesis:         return "power_child_of_stars";
        case PowerId::NextTurnStars:   return "power_next_turn_energy";
        case PowerId::SadisticNature:  return "power_enrage";
        case PowerId::StarEmperor:     return "power_seeking_edge";
        case PowerId::Tank:            return "power_barricade";
        case PowerId::BeaconOfHope:    return "power_blur";
        case PowerId::Flanking:        return "power_vulnerable";
        case PowerId::PlatedArmor:     return "power_metallicize";
        case PowerId::Curiosity:       return "power_enrage";
        case PowerId::TimeWarp:        return "power_ringing";
        case PowerId::Unawakened:      return "power_reanimate";
        case PowerId::Fading:          return "power_doom";
        case PowerId::Explosive:       return "power_combust";
        case PowerId::Hex:             return "power_ringing";
        case PowerId::Intangible:      return "power_blur";
        case PowerId::Count:           break;
    }
    return "power_strength";
}

inline bool isDebuffPower(PowerId p) noexcept {
    return p == PowerId::Vulnerable || p == PowerId::Weak || p == PowerId::Frail ||
           p == PowerId::NoDraw || p == PowerId::LoseStrengthEot || p == PowerId::Poison ||
           p == PowerId::Doom || p == PowerId::Ringing || p == PowerId::Hex ||
           p == PowerId::Flanking;
}

} // namespace spire
