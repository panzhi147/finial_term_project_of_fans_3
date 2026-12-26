// battle/content/battle_content_api.hpp
#pragma once

#include "spire/battle/battle_service_api.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace spire::battle::content {

/// 角色定义 id；0 表示无效角色。
using CharacterId = std::uint16_t;

/// 无效角色 id。
constexpr CharacterId kNoCharacter = 0;

/// 占位角色 id（实际序号由内容表确定）。
inline constexpr CharacterId kCharacterIronclad = 1;
inline constexpr CharacterId kCharacterSilent = 2;

/// 占位卡牌 id（实际序号由内容表确定）。
inline constexpr CardId kCardStrike = 1;
inline constexpr CardId kCardDefend = 2;
inline constexpr CardId kCardBash = 3;
inline constexpr CardId kCardNeutralize = 4;
inline constexpr CardId kCardSurvivor = 5;
inline constexpr CardId kCardSwiftStrike = 6;
inline constexpr CardId kCardSlimed = 7;
inline constexpr CardId kCardRegret = 8;

/// 占位遗物 id（实际序号由内容表确定）。
inline constexpr RelicId kRelicBurningBlood = 1;
inline constexpr RelicId kRelicRingOfSnake = 2;

/// 占位药水 id（实际序号由内容表确定）。
inline constexpr PotionId kPotionFire = 1;
inline constexpr PotionId kPotionBlock = 2;
inline constexpr PotionId kPotionEnergy = 3;

/// 占位效果标签 id（实际序号由效果表确定）。
inline constexpr EffectTag kEffectDamage = 1;
inline constexpr EffectTag kEffectGainBlock = 2;
inline constexpr EffectTag kEffectApplyStatus = 3;

/// 占位状态 id（实际序号由内容表确定）。
inline constexpr StatusId kStatusVulnerable = 1;
inline constexpr StatusId kStatusWeak = 2;

/// 卡牌分类，用于区分通用卡牌、角色专属卡牌、特殊卡牌。
enum class CardCategory : std::uint8_t {
    General,            ///< 通用卡牌：所有角色都可获得/使用。
    CharacterSpecific,  ///< 角色专属卡牌：通过 owner 绑定到某个角色。
    Special,            ///< 特殊卡牌：事件、诅咒、任务等特殊来源，不进入常规角色卡池。
};

/// 卡牌效果项（只读数据）。
/// 战斗层根据 tag/a/b/status/aux 执行效果；交互层/渲染层只读取描述或做展示。
struct CardEffectView {
    EffectTag     tag{0};     ///< 效果标签，对应 EffectLibrary 中的实现。
    std::int32_t  a{0};       ///< 效果参数 a，含义由效果实现定义。
    std::int32_t  b{0};       ///< 效果参数 b，含义由效果实现定义。
    StatusId      status{0};  ///< 状态 id；无状态效果为 0。
    std::uint32_t aux{0};     ///< 辅助参数：卡牌 id/条件 id/子效果索引等。
};

/// 卡牌定义（只读展示数据）。
struct CardDefView {
    CardId       id{0};                    ///< 卡牌定义 id。
    CharacterId  owner{kNoCharacter};      ///< 所属角色；通用卡牌和特殊卡牌为 kNoCharacter。
    CardCategory category{CardCategory::General};  ///< 卡牌分类。
    CardType     type{CardType::Attack};   ///< 卡牌类型：攻击/技能/能力/状态/诅咒。
    TargetType   target{TargetType::None}; ///< 目标类型。
    Rarity       rarity{Rarity::Basic};    ///< 稀有度。
    std::int32_t baseCost{0};              ///< 基础费用；<0 表示不消耗能量/不可打出。
    std::int32_t upgradedCost{0};          ///< 升级后费用；<0 表示升级不改变费用。
    std::string  nameKey;                  ///< 本地化名称 key。
    std::string  descriptionKey;           ///< 未升级卡牌描述 key。
    std::string  upgradedDescriptionKey;   ///< 升级后卡牌描述 key。
    std::string  artKey;                   ///< 卡图资源 key。
    std::vector<CardEffectView> effects;          ///< 未升级效果列表。
    std::vector<CardEffectView> upgradedEffects;  ///< 升级后效果列表。
};

/// 角色定义（只读展示数据）。
struct CharacterDefView {
    CharacterId          id{kNoCharacter};  ///< 角色定义 id。
    std::string          nameKey;           ///< 本地化名称 key。
    std::string          descriptionKey;    ///< 本地化角色描述 key。
    std::string          portraitKey;       ///< 头像/立绘资源 key。
    std::int32_t         maxHp{0};          ///< 初始生命上限。
    std::vector<CardId>  startingDeck;      ///< 初始牌组（卡牌定义 id 列表）。
    std::vector<RelicId> startingRelics;    ///< 初始遗物列表。
    std::string          uniqueMechanicNameKey;  ///< 专属机制名称 key。
    std::string          uniqueMechanicDescKey;  ///< 专属机制说明 key。
};

/// 角色与卡牌内容目录，由内容层实现。
/// 进程级只读，生命周期长于 BattleService、交互层、渲染层。
class IContentCatalog {
public:
    virtual ~IContentCatalog() = default;

    /// 获取全部可玩角色 id。
    /// @return 角色 id 列表，顺序即角色选择界面展示顺序。
    virtual std::vector<CharacterId> playableCharacters() const = 0;

    /// 查询角色定义。
    /// @param id 角色 id。
    /// @return 角色定义常量引用；id 非法时 Debug 断言。
    virtual const CharacterDefView& character(CharacterId id) const = 0;

    /// 查询卡牌定义。
    /// @param id 卡牌 id。
    /// @return 卡牌定义常量引用；id 非法时 Debug 断言。
    virtual const CardDefView& card(CardId id) const = 0;

    /// 查找卡牌定义。
    /// @param id 卡牌 id。
    /// @return 找到返回指针；不存在返回 nullptr。
    /// @note 用于内容校验/容错；正常流程优先使用 card(id)。
    virtual const CardDefView* findCard(CardId id) const = 0;

    /// 获取全部通用卡牌 id。
    /// @return 通用卡牌 id 列表。
    virtual std::vector<CardId> getGeneralCards() const = 0;

    /// 获取指定角色的专属卡牌 id。
    /// @param character 角色 id。
    /// @return 该角色专属卡牌 id 列表。
    virtual std::vector<CardId> getCharacterCards(CharacterId character) const = 0;

    /// 获取全部特殊卡牌 id。
    /// @return 特殊卡牌 id 列表。
    virtual std::vector<CardId> getSpecialCards() const = 0;

    /// 获取指定角色可获得的全部卡牌 id。
    /// @param character      角色 id。
    /// @param includeGeneral true 时包含通用卡牌，false 时只返回角色专属卡牌。
    /// @return 卡牌 id 列表。
    virtual std::vector<CardId> getCardsForCharacter(CharacterId character,
                                                     bool includeGeneral) const = 0;
};

/// 获取进程级占位内容目录。
/// 仅包含少量占位定义，用于联调与序号占位，不包含正式数值与效果实现。
const IContentCatalog& placeholderContentCatalog();

}  // namespace spire::battle::content
