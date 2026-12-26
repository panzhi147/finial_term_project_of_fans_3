#pragma once


#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace spire::battle {

// ============================================================================
//  1. 基础类型
// ============================================================================

/// 战斗内实体唯一标识：既可指角色，也可指敌人。
/// 玩家由调用方指定，敌人在开场或生成时分配。
using EntityId = std::uint32_t;

/// 卡牌定义 id：指向 ContentRegistry 中的某一项 CardDef。
using CardId = std::uint16_t;

/// 遗物定义 id：指向 ContentRegistry 中的某一项 RelicDef。
using RelicId = std::uint16_t;

/// 药水定义 id：指向 ContentRegistry 中的某一项 PotionDef。
using PotionId = std::uint16_t;

/// 状态定义 id：指向 ContentRegistry 中的某一项 StatusDef。
using StatusId = std::uint16_t;

/// 敌人定义 id：指向 ContentRegistry 中的某一项 EnemyDef。
using EnemyDefId = std::uint16_t;

/// 敌人招式 id：指向 ContentRegistry 中的某一项 EnemyMoveDef。
using MoveId = std::uint16_t;

/// 遭遇定义 id：指向 ContentRegistry 中的某一项 EncounterDef。
using EncounterId = std::uint32_t;

/// 效果标签：CardDef/RelicDef 等只记录该标签，
/// 内存定义由 EffectLibrary 映射到命名操作。
using EffectTag = std::uint16_t;

/// 无效实体 / 未指定目标时的占位值。
inline constexpr EntityId kNoEntity = 0;

/// 无效遭遇 / 未指定遭遇时的占位值。
inline constexpr EncounterId kNoEncounter = 0;

/// 房间类型：影响遭遇生成规则与战斗结束后的 Run 层处理。
enum class RoomType : std::uint8_t {
    Normal,    ///< 普通战斗：在同幕同房间类型内等概率选择。
    Elite,     ///< 精英战斗：固定/受限遭遇，奖励更高。
    Boss,      ///< Boss 战：固定遭遇。
    Event,     ///< 事件中的战斗。
    Rest,      ///< 休息点（通常不进入战斗，保留枚举值）。
    Shop,      ///< 商店（通常不进入战斗，保留枚举值）。
    Treasure,  ///< 宝箱（通常不进入战斗，保留枚举值）。
};

/// 以下 Phase、BattleStatus、EventType、EventPhase 保留早期类型兼容。实际服务请用 ServiceStatus 和 BattleEventType。
/// 战斗流程相位。一次完整循环：PlayerTurnStart → PlayerInput → PlayerTurnEnd
/// → EnemyTurn → 回到 PlayerTurnStart；BattleStart/BattleEnd 只在首尾出现。
enum class Phase : std::uint8_t {
    /// 战斗开始：按快照建队、生成敌人、洗每个角色的牌、生成首轮敌人意图。
    BattleStart,
    /// 玩家阶段开始：每个存活角色格挡清零、能量重置、抽牌，并派发 RoundStart。
    PlayerTurnStart,
    /// 玩家阶段输入：任意存活角色可提交意图；所有角色结束回合后离开该相位。
    PlayerInput,
    /// 玩家阶段结束：每个角色弃手牌、结算消耗，派发 PlayerTurnEnd，清结束标记。
    PlayerTurnEnd,
    /// 敌方阶段：按槽位顺序逐个执行敌人意图，执行完生成下一轮意图。
    EnemyTurn,
    /// 战斗结束：已判定胜负，等待调用方读取 BattleResult。
    BattleEnd,
};

/// Battle::step() 的返回值，告诉调用方当前应继续驱动、等待输入还是已结束。
enum class BattleStatus : std::uint8_t {
    /// 仍在推进：调用方可以立即再次 step()。
    Running,
    /// 等待任意角色提交意图（栈空、处于 PlayerInput、尚有角色未结束回合）。
    AwaitInput,
    /// 等待某个角色回答选择请求（栈顶为未回答的 Choice 帧）。
    AwaitChoice,
    /// 战斗已结束，结果已可读取；再次 step() 仍返回该值。
    Finished,
};

/// 战斗事件类型：事件是"已经发生/即将发生的事实"，触发器据此响应。
/// 每种事件都会依次经过 EventPhase 的 Before → Apply → After 三个阶段。
enum class EventType : std::uint16_t {
    /// 战斗开始：建队、生成敌人、洗牌、开场遗物触发。
    BattleStart,
    /// 新一轮玩家阶段开始：每个存活角色各派发一次（Event::source 为该角色）。
    RoundStart,
    /// 玩家阶段结束：每个存活角色各派发一次（Event::source 为该角色）。
    PlayerTurnEnd,
    /// 抽到一张牌进入手牌；Before 可修改抽牌数量，After 供"抽到某类牌"触发。
    /// 每次抽牌产生一个事件；抽牌堆为空时会先产生 DeckShuffled。
    CardDrawn,
    /// 弃牌堆洗回抽牌堆：Apply 执行重洗，After 供"洗牌时"触发。
    /// 只在抽牌过程中抽牌堆耗尽时产生；开场洗牌不算。
    DeckShuffled,
    /// 一张牌被打出；Before 可改费用或取消，Apply 扣能量并执行卡牌效果。
    CardPlayed,
    /// 一张牌被弃置（主动弃牌、回合结束弃牌等）。
    CardDiscarded,
    /// 一张牌被消耗（移入消耗堆）。
    CardExhausted,
    /// 伤害结算：Before 修正数值/取消，Apply 扣格挡与生命，After 反伤/死亡判定。
    Damage,
    /// 直接失去生命（无视格挡），例如中毒或自伤。
    HpLoss,
    /// 治疗：Before 修正治疗量，Apply 增加生命（不超过上限）。
    Heal,
    /// 获得格挡：Before 修正数值，Apply 增加格挡。
    BlockGain,
    /// 施加状态：Apply 增加层数；After 供"上状态时"触发。
    StatusApplied,
    /// 移除状态：Apply 移除层数；After 供"状态消失时"触发。
    StatusRemoved,
    /// 单位死亡：Apply 标记 alive=false；After 处理亡语、击杀统计、胜负检查。
    Death,
    /// 战斗结束：汇总 RunDelta 与统计，通知观察者。
    BattleEnded,
};

/// 事件所处阶段。
enum class EventPhase : std::uint8_t {
    /// 应用前：触发器可以修改 Event::amount，或置 canceled 取消本次事件。
    Before,
    /// 应用：由 Battle 内部的 switch 执行唯一一次状态变更，触发器不参与。
    Apply,
    /// 应用后：触发器只读，可压入派生事件或效果。
    After,
};

/// 卡牌大类：影响卡牌归类、遗物筛选与 UI 展示。
enum class CardType : std::uint8_t {
    Attack,   ///< 攻击牌，通常造成伤害。
    Skill,    ///< 技能牌，通常提供格挡/抽牌/状态。
    Power,    ///< 能力牌，打出后持续生效。
    Status,   ///< 状态牌（如伤口、眩晕），通常不可打出或打出后产生负面效果。
    Curse,    ///< 诅咒牌，通常不可移除或带有负面效果。
};

/// 目标选择方式：决定一张牌/一瓶药水需要什么目标，以及合法性校验规则。
enum class TargetType : std::uint8_t {
    None,          ///< 无目标（例如"抽 1 张牌"）。
    Self,          ///< 以使用者自己为目标。
    SingleEnemy,   ///< 单个敌人，需要目标。
    AllEnemies,    ///< 全体敌人，不需要目标。
    RandomEnemy,   ///< 随机敌人，不需要目标，由 rngEffect 决定。
    SingleAlly,    ///< 单个队友（含自己），需要目标。
    AllAllies,     ///< 全体队友，不需要目标。
};

/// 稀有度：仅用于内容生成/展示，不参与战斗结算。
enum class Rarity : std::uint8_t {
    Basic,     ///< 初始牌。
    Common,    ///< 普通。
    Uncommon,  ///< 罕见。
    Rare,      ///< 稀有。
    Special,   ///< 特殊（事件/诅咒等）。
};

// ============================================================================
//  2. 跨层契约
// ============================================================================

/// 一场战斗的只读输入配置，由 Run 层在进入战斗时提供。
struct BattleConfig {
    /// 主随机种子：决定洗牌、敌人意图、随机效果；同种子同输入可复现。
    std::uint64_t seed{0};
    /// 当前层数（第几幕），用于遭遇生成与难度。
    std::uint16_t act{1};
    /// 当前楼层，用于遭遇生成与奖励计算。
    std::uint16_t floor{0};
    /// 房间类型，用于遭遇生成。
    RoomType room{RoomType::Normal};
    /// 指定遭遇 id；为 kNoEncounter 时按 act 和 room 等概率选择。
    EncounterId encounter{kNoEncounter};
    /// 难度等级（如"进阶"层数），可影响敌人血量/行为。
    std::uint8_t ascension{0};
};

/// 一张卡的运行时实例：只存"这张卡和定义不同"的部分，定义本身在 ContentRegistry。
struct CardInstance {
    /// 本角色内唯一的实例编号，配合 actor 定位卡牌。
    std::uint32_t uid{0};
    /// 指向 CardDef。
    CardId defId{0};
    /// 是否已升级；升级后使用 CardDef::upgradedEffects / upgradedCost。
    bool upgraded{false};
    /// 本场战斗内的临时费用修正（可为负），与定义费用相加得到实际费用。
    std::int8_t costDelta{0};
    /// 可选的实例选择数量覆盖。两项同时留空时沿用卡牌效果，填写时满足 0 <= minPick <= maxPick。
    std::optional<std::int32_t> minPick{}, maxPick{};
};

/// 一件遗物的运行时实例。
struct RelicInstance {
    /// 指向 RelicDef。
    RelicId defId{0};
    /// 通用计数器：用于"每场战斗一次""每回合一次"等触发限制，由触发器自行解释。
    std::int32_t counter{0};
};

/// 一瓶药水的运行时实例。
struct PotionInstance {
    /// 指向 PotionDef。
    PotionId defId{0};
    /// 是否已消耗；消耗后不可再次使用，战斗结束时通过 RunDelta 同步。
    bool consumed{false};
};

/// 单个角色的战前快照，由 Run 层提供。
struct PlayerSnapshot {
    /// 角色在 Run 层的稳定 id；战斗内直接沿用，便于 RunDelta 回写。
    EntityId id{kNoEntity};
    /// 进入战斗时的生命值。
    std::int32_t hp{0};
    /// 生命上限（用于治疗封顶与展示）。
    std::int32_t maxHp{0};
    /// 牌组：战斗开始时复制进抽牌堆并洗牌。
    std::vector<CardInstance> deck;
    /// 遗物列表：战斗开始时注册为触发器。
    std::vector<RelicInstance> relics;
    /// 药水列表：战斗内可使用，消耗情况通过 RunDelta 回传。
    std::vector<PotionInstance> potions;
    std::string characterId{};
    std::int32_t maxEnergy{3};
    std::string heroClass{"Ironclad"};
    std::int32_t gold{99};
};

/// 全队战前快照。
struct BattleSnapshot {
    /// 队伍成员，数组顺序即固定的展示顺序与遍历顺序；不能为空。
    std::vector<PlayerSnapshot> party;
};

/// 战斗希望对 Run 层做的修改，由 Run 层在战斗结束后解释执行。
/// 战斗层不持有、也不直接修改 Run 状态。
struct RunDelta {
    /// 增量类型，决定 a/b/card 字段的解释方式。
    enum class Kind : std::uint8_t {
        Hp,             ///< 角色生命变化；a = 变化后的生命值。
        MaxHp,          ///< 生命上限变化；a = 新的上限。
        Gold,           ///< 金币变化；a = 变化量（可正可负）。
        AddCard,        ///< 向角色牌组加入 card。
        RemoveCard,     ///< 从角色牌组移除 card（按 card.uid 或 defId 匹配由 Run 层决定）。
        UpgradeCard,    ///< 升级 card 指定的牌。
        ConsumePotion,  ///< 消耗一瓶药水；a = PotionId。
        AddRelic,       ///< 获得一件遗物；a = RelicId。
        GainPotion,     ///< a 为药水定义编号，b 为槽位。
        RelicCounter,   ///< a 为遗物定义编号，b 为新计数。
    };

    /// 增量类型。
    Kind kind{RunDelta::Kind::Hp};
    /// 受影响的角色 id；必须对应快照中的某个角色。
    EntityId owner{kNoEntity};
    /// 主参数，含义由 kind 决定（见 Kind 注释）。
    std::int32_t a{0};
    /// 次参数：数量/索引等，含义由 kind 决定；无意义时为 0。
    std::int32_t b{0};
    /// 卡牌类增量的载荷；非卡牌类增量时各字段为 0。
    CardInstance card{};
};

/// 战斗统计，供结算界面、成就与平衡分析使用。
struct BattleStats {
    /// 进行的完整轮数（玩家阶段 + 敌方阶段算一轮）。
    std::uint32_t rounds{0};
    /// 全队累计打出的卡牌数量。
    std::uint32_t cardsPlayed{0};
    /// 全队累计造成的伤害（含被格挡部分，按实际结算前的数值统计规则由实现决定）。
    std::int64_t damageDealt{0};
    /// 全队累计承受的伤害。
    std::int64_t damageTaken{0};
};

/// 战斗结束后返回给 Run 层的结果。
struct BattleResult {
    /// 是否胜利；true 表示敌人全灭，false 表示全队倒地或主动放弃。
    bool victory{false};
    /// 需要 Run 层应用的全部增量，按产生顺序排列。
    std::vector<RunDelta> deltas;
    /// 战斗统计。
    BattleStats stats;
    /// 战斗结束时的 RNG 状态，便于日志与问题复现。
    std::uint64_t finalSeed{0};
};

// ============================================================================
//  3. 内容定义（只读数据，进程级共享）
// ============================================================================

/// 一条效果 = 标签 + 参数。内存定义通过 EffectLibrary 映射为行动。
/// 卡牌、遗物、药水、敌人招式都只组合 EffectSpec，不写各自的行为类。
struct EffectSpec {
    /// 效果编号，参见 EffectLibrary::Op。
    EffectTag tag{0};
    /// 主参数，含义由具体效果类定义（通常是伤害/格挡/层数）。
    std::int32_t a{0};
    /// 次参数，含义由具体效果类定义（通常是次数/目标模式/概率）。
    std::int32_t b{0};
    /// 状态 id：仅当效果与状态相关时使用。
    StatusId status{0};
    /// 辅助参数：卡牌 id、条件 id、子效果索引等，由效果类自行解释。
    std::uint32_t aux{0};
    /// ChooseDiscard / ChooseExhaust 的闭区间。两项均省略时兼容原有固定数量 a。
    std::optional<std::int32_t> minPick{}, maxPick{};
};

/// 卡牌静态定义，进程级只读。
struct CardDef {
    /// 卡牌定义 id。
    CardId id{0};
    /// 本地化 key（不存中文文本），UI 层负责翻译。
    std::string key;
    /// 基础费用；打出时还需叠加 CardInstance::costDelta。
    std::int32_t cost{0};
    /// 升级后的费用；< 0 表示升级不改变费用。
    std::int32_t upgradedCost{-1};
    /// 卡牌大类。
    CardType type{CardType::Attack};
    /// 目标类型，决定出牌时是否需要目标以及目标合法性。
    TargetType target{TargetType::SingleEnemy};
    /// 稀有度（仅展示/生成用）。
    Rarity rarity{Rarity::Common};
    /// 未升级时的效果列表，按顺序执行。
    std::vector<EffectSpec> effects;
    /// 升级后的效果列表；为空表示沿用 effects。
    std::vector<EffectSpec> upgradedEffects;
    std::string slug{}, name{}, art{}, description{}, upgradedDescription{};
    bool exhaust{false}, upgradedExhaust{false}, innate{false}, ethereal{false}, retain{false}, xCost{false};
    int starCost{0}, upgradedStarCost{0};
    /// 原生选牌效果的默认范围，升级范围留空时沿用基础范围。
    std::optional<std::int32_t> minPick{}, maxPick{};
    std::optional<std::int32_t> upgradedMinPick{}, upgradedMaxPick{};
    /// 单局候选牌的归属与联机限制，来自 cards.json。
    std::string cardClass;
    bool multiplayerOnly{false};
};

/// 遗物静态定义：把"监听哪个事件、触发哪些效果"写成数据。
struct RelicDef {
    /// 遗物定义 id。
    RelicId id{0};
    /// 本地化 key。
    std::string key;
    /// 触发器列表：事件类型 -> 触发时要执行的效果。
    /// 旧版监听器声明仅保留数据布局。新内容使用 JSON triggers。
    std::vector<std::pair<EventType, std::vector<EffectSpec>>> triggers;
    std::string slug{}, name{}, icon{}, description{};
};

/// 药水静态定义。
struct PotionDef {
    /// 药水定义 id。
    PotionId id{0};
    /// 本地化 key。
    std::string key;
    /// 使用药水需要的目标类型。
    TargetType target{TargetType::None};
    /// 使用后执行的效果列表。
    std::vector<EffectSpec> effects;
    std::string slug{}, name{}, icon{}, description{};
    int value{0};
};

/// 状态静态定义。
struct StatusDef {
    /// 状态定义 id。
    StatusId id{0};
    /// 本地化 key。
    std::string key;
    /// 是否为负面状态（影响驱散/展示）。
    bool debuff{false};
    /// 每轮结束时层数衰减量；0 表示不自动衰减。
    std::int32_t decayPerTurn{0};
};

/// 敌人静态定义。
struct EnemyDef {
    /// 敌人定义 id。
    EnemyDefId id{0};
    /// 本地化 key。
    std::string key;
    /// 生成时的最小生命。
    std::int32_t minHp{1};
    /// 生成时的最大生命；与 minHp 一起由 rngEnemy 决定实际值。
    std::int32_t maxHp{1};
    /// 招式循环表：敌人按顺序取用，用完回到开头（具体推进规则由 Battle 实现）。
    std::vector<MoveId> pattern;
    std::string slug{}, name{}, sprite{};
};

/// 敌人招式定义：一次行动要执行的效果序列。
struct EnemyMoveDef {
    /// 招式 id。
    MoveId id{0};
    /// 本地化 key（用于意图提示）。
    std::string key;
    /// 执行时依次应用的效果。
    std::vector<EffectSpec> effects;
};

/// 遭遇定义：一组敌人的组合。
struct EncounterDef {
    /// 遭遇 id。
    EncounterId id{kNoEncounter};
    /// 所属层数。
    std::uint16_t act{1};
    /// 适用房间类型。
    RoomType room{RoomType::Normal};
    /// 敌人列表；顺序即槽位顺序。
    std::vector<EnemyDefId> enemies;
};

/// 单局剧情选项。effect 的解释由单局层负责。

struct StoryOption {
    std::string id, label, effect;
    int minGold{};
};

struct StoryEvent {
    std::string id, title, body, image;
    int act{};
    std::vector<StoryOption> choices;
};

namespace detail { struct Catalog; }

/// 加载后按不可变目录使用。替换内容请重新加载整套数据。
class ContentRegistry {
public:
    /// 查询卡牌定义；id 必须合法，否则触发断言。
    const CardDef& card(CardId id) const;
    /// 查询遗物定义；id 必须合法。
    const RelicDef& relic(RelicId id) const;
    /// 查询药水定义；id 必须合法。
    const PotionDef& potion(PotionId id) const;
    /// 查询状态定义；id 必须合法。
    const StatusDef& status(StatusId id) const;
    /// 查询敌人定义；id 必须合法。
    const EnemyDef& enemy(EnemyDefId id) const;
    /// 查询敌人招式定义；id 必须合法。
    const EnemyMoveDef& move(MoveId id) const;
    /// 查询遭遇定义；id 必须合法。
    const EncounterDef& encounter(EncounterId id) const;

    std::vector<CardDef>      cards;
    std::vector<RelicDef>     relics;
    std::vector<PotionDef>    potions;
    std::vector<StatusDef>    statuses;
    std::vector<EnemyDef>     enemies;
    std::vector<EnemyMoveDef> enemyMoves;
    std::vector<EncounterDef> encounters;
    std::vector<StoryEvent> events;
    const StoryEvent* findEvent(const std::string& id) const;
    CardId cardId(const std::string& slug) const;
    EnemyDefId enemyId(const std::string& slug) const;
    RelicId relicId(const std::string& slug) const;
    PotionId potionId(const std::string& slug) const;
    std::shared_ptr<const detail::Catalog> catalog;

};

// 旧内存配置的效果编号映射。JSON 内容直接使用原引擎的命名操作。
class EffectLibrary {
public:
    enum class Op : EffectTag { Damage=1, Block, Status, Draw, GainEnergy, ChooseDiscard, Heal, ChooseExhaust };
    void bind(EffectTag tag, Op op) { aliases_.emplace_back(tag,op); }
    Op resolve(EffectTag tag) const {
        for (auto it=aliases_.rbegin(); it!=aliases_.rend(); ++it)
            if (it->first==tag) return it->second;
        return static_cast<Op>(tag);
    }
private:
    std::vector<std::pair<EffectTag,Op>> aliases_;
};
} // namespace spire::battle
