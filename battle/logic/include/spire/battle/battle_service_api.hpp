// 战斗服务公共入口。逻辑线程同步提交，渲染层统一取走事件。
// 新输入使用 tryCreate 验证。构造成功后的正常拒绝通过 IntentResult 返回。
// C++17 / UTF-8。跨模块需使用同一版头文件并重新编译。
#pragma once

#include "battle_layer_api.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <functional>
namespace spire { struct GameCommand; struct NetVisualEvent; class RunState; class CombatEngine; }
namespace spire::battle {

// ============================================================================
//  1. 对外枚举
// ============================================================================

/// 战斗服务对外状态。外部只需关心这三种稳定点。
enum class ServiceStatus : std::uint8_t {
    AwaitAction,  ///< 等待某个角色行动：可调用 options()/submit()。
    AwaitChoice,  ///< 等待某个角色做选择：只能调用 pendingChoice()/submitChoice()。
    Finished,     ///< 已结束：可读取 outcome()。
};

/// 可浏览的战斗牌堆。手牌单独通过 BattleActorView::hand 读取。
enum class PileType : std::uint8_t {
    Draw,     ///< 抽牌堆，隐藏真实抽牌顺序。
    Discard,  ///< 弃牌堆，按入堆顺序。
    Exhaust,  ///< 消耗牌堆，按入堆顺序。
};

/// 交互层可以发起的动作种类。
enum class ActionKind : std::uint8_t {
    PlayCard,   ///< 打出一张手牌（itemUid = CardInstance::uid）。
    UsePotion,  ///< 使用一瓶药水（itemUid = 药水槽位下标）。
    EndTurn,    ///< 宣告该角色本阶段结束行动。
};

/// 意图被拒绝的原因；accepted=true 时恒为 None。
enum class RejectReason : std::uint8_t {
    None,              ///< 合法。
    BattleFinished,    ///< 战斗已结束。
    ActorNotFound,     ///< actor 不存在。
    ActorDead,         ///< actor 已倒地。
    ActorEndedTurn,    ///< 该角色本阶段已结束。
    ItemNotFound,      ///< 手牌/药水不存在。
    NotEnoughEnergy,   ///< 能量不足。
    ForbiddenByRule,   ///< 被状态/遗物/卡牌效果禁止打出。
    InvalidTarget,     ///< 目标不合法（已死亡/不存在/不符合目标类型）。
    PotionConsumed,    ///< 药水已消耗。
    ChoiceMismatch,    ///< 选择请求 id/角色/picks 不匹配。
    WrongPhase,        ///< 当前不是允许该动作的阶段。
};

// ============================================================================
//  2. 只读视图（渲染层 / 交互层展示用）
// ============================================================================

/// 状态的展示视图。
struct BattleStatusView {
    StatusId     id{0};      ///< 状态定义 id。
    std::int32_t stacks{0};  ///< 当前层数。
    std::string  nameKey;    ///< 本地化 key，UI 自行翻译。
};

/// 手牌和牌堆中卡牌的展示视图。
struct BattleCardView {
    std::uint32_t uid{0};                  ///< 卡牌实例 id，提交意图时使用。
    CardId        defId{0};                ///< 卡牌定义 id。
    bool          upgraded{false};         ///< 是否已升级。
    std::int32_t  cost{0};                 ///< 当前实际费用（含临时修正）。
    CardType      type{CardType::Attack};  ///< 卡牌大类。
    TargetType    target{TargetType::None};///< 目标类型。
    std::int32_t  previewDamage{-1};       ///< 实时计算后的预计伤害（-1 表示非伤害牌或未指定目标）。
    std::int32_t  previewBlock{-1};        ///< 实时计算后的预计格挡（-1 表示非格挡牌）。
    std::string   nameKey;                 ///< 本地化 key。
    int starCost{0};
    bool exhaust{false}, ethereal{false}, retain{false}, xCost{false};
};

/// 药水的展示视图。
struct BattlePotionView {
    std::uint32_t slot{0};      ///< 药水槽位下标，提交 UsePotion 时作为 itemUid。
    PotionId      defId{0};     ///< 药水定义 id。
    bool          consumed{false}; ///< 是否已消耗。
    std::string   nameKey;      ///< 本地化 key。
};

/// 角色的展示视图。
struct BattleActorView {
    EntityId     id{kNoEntity};  ///< 角色实体 id。
    std::int32_t hp{0};          ///< 当前生命。
    std::int32_t maxHp{0};       ///< 生命上限。
    std::int32_t block{0};       ///< 当前格挡。
    std::int32_t energy{0};      ///< 当前能量。
    bool         alive{true};    ///< 是否存活。
    bool         endedTurn{false}; ///< 是否已结束本阶段行动。
    std::vector<BattleStatusView> statuses; ///< 状态列表。
    std::vector<BattleCardView>   hand;     ///< 手牌。
    std::uint32_t                 drawPileCount{0};    ///< 抽牌堆张数。
    std::uint32_t                 discardPileCount{0}; ///< 弃牌堆张数。
    std::uint32_t                 exhaustPileCount{0}; ///< 消耗堆张数。
    std::vector<RelicId>          relics;   ///< 遗物 id 列表。
    std::vector<BattlePotionView> potions;  ///< 药水列表。
    std::int32_t maxEnergy{3}, stars{0}, forgeBonus{0}, ostyHp{0}, ostyMaxHp{0};
    std::string characterId{};
};

/// 敌人的展示视图。
struct BattleEnemyView {
    EntityId     id{kNoEntity};   ///< 敌人实体 id。
    EnemyDefId   defId{0};        ///< 敌人定义 id。
    std::int32_t hp{0};           ///< 当前生命。
    std::int32_t maxHp{0};        ///< 生命上限。
    std::int32_t block{0};        ///< 当前格挡。
    bool         alive{true};     ///< 是否存活。
    std::vector<BattleStatusView> statuses; ///< 状态列表。
    MoveId       intentMove{0};   ///< 下一招招式 id。
    EntityId     intentTarget{kNoEntity}; ///< 下一招目标。
    std::int32_t intentValue{0};  ///< 意图展示数值（如预计伤害）。
    std::string intentName{};
    int intentHits{0}, intentBlock{0};
    std::vector<EntityId> intentTargets{};
};

/// 整场战斗的只读视图快照。
struct BattleView {
    std::uint32_t round{0};                 ///< 当前轮数。
    std::vector<BattleActorView> party;     ///< 全队，顺序固定。
    std::vector<BattleEnemyView> enemies;   ///< 全部敌人，按槽位排序。
    std::vector<EntityId> readyActors;      ///< 当前还可行动的角色 id（alive 且未结束）。
    EncounterId encounter{kNoEncounter};
};

// ============================================================================
//  3. 交互层输入/输出
// ============================================================================

/// 一个当前合法的动作选项。由 options() 生成，交互层直接展示。
struct ActionOption {
    ActionKind   kind{ActionKind::EndTurn}; ///< 动作种类。
    EntityId     actor{kNoEntity};          ///< 发起角色。
    std::uint32_t itemUid{0};               ///< 卡牌 uid 或药水槽位；EndTurn 为 0。
    std::uint16_t defId{0};                 ///< CardId 或 PotionId；EndTurn 为 0。
    std::int32_t cost{0};                   ///< 卡牌费用；药水/结束回合为 0。
    bool         needsTarget{false};        ///< 是否需要选择目标。
    std::vector<EntityId> targets;          ///< 合法目标列表；不需要目标时为空。
    std::string  labelKey;                  ///< 本地化 key。
    int starCost{0};
    bool xCost{false};
};

/// 交互层提交给 Service 的意图（只含外部必要字段）。
struct IntentRequest {
    ActionKind    kind{ActionKind::EndTurn}; ///< 动作种类。
    EntityId      actor{kNoEntity};          ///< 发起角色。
    std::uint32_t itemUid{0};                ///< 卡牌 uid 或药水槽位；EndTurn 为 0。
    EntityId      target{kNoEntity};         ///< 目标实体；无目标填 kNoEntity。
};

/// 合法性检查 / 提交的统一结果。
struct IntentResult {
    bool         accepted{false};             ///< 是否通过。
    RejectReason reason{RejectReason::None};  ///< 拒绝原因；accepted 时恒为 None。
};

/// 选择项。
struct ChoiceOption {
    EntityId    id{kNoEntity}; ///< 候选实体 id（卡牌为 uid）。
    std::string labelKey;      ///< 本地化 key。
};

/// 待回答的选择请求。
struct ChoicePrompt {
    std::uint32_t requestId{0};  ///< 请求 id，提交答案时回传。
    EntityId      actor{kNoEntity}; ///< 应由哪个角色回答。
    std::string   promptKey;     ///< 本地化提示 key。
    std::int32_t  minPick{1};    ///< 至少选择个数。
    std::int32_t  maxPick{1};    ///< 至多选择个数。
    std::vector<ChoiceOption> options; ///< 候选列表。
};

// ============================================================================
//  4. 渲染层事件与结算结果
// ============================================================================

/// 对外事件类型：只保留表现层关心的语义，不暴露内部 Before/Apply/After 阶段。
enum class BattleEventType : std::uint8_t {
    BattleStarted, ///< 战斗开始（首个稳定点之前产生一次）。
    CardPlayed,    ///< 打出了一张牌。
    CardDrawn,     ///< 从抽牌堆抽一张进入手牌；每张一个事件，target=角色，amount=1。
    DeckShuffled,  ///< 弃牌堆洗回抽牌堆；target=角色，amount=本次移入的张数。
    CardDiscarded, ///< 弃置了一张牌。
    CardExhausted, ///< 消耗了一张牌。
    PotionUsed,    ///< 使用了一瓶药水。
    Damage,        ///< 造成了伤害。
    Heal,          ///< 进行了治疗。
    BlockGain,     ///< 获得了格挡。
    BlockCleared,  ///< 回合初格挡自然清零（壁垒等保留效果触发时不发此事件）。
    StatusApplied, ///< 施加/减少了状态。
    Death,         ///< 有单位死亡。
    EnemyActed,    ///< 敌人执行了一次行动。
    RoundStarted,  ///< 新一轮开始。
    PlayerTurnEnded, ///< 玩家阶段结束（所有角色结束回合）。
    BattleEnded,   ///< 战斗结束。
};

/// 对外事件：供渲染层/音效层排队播放。
struct BattleEvent {
    BattleEventType type{BattleEventType::Damage}; ///< 事件类型。
    EntityId  source{kNoEntity};     ///< 来源实体；kNoEntity 表示系统。
    EntityId  target{kNoEntity};     ///< 目标实体。
    std::int32_t amount{0};          ///< 数值（伤害/治疗/格挡/层数/重洗张数）。
    std::uint16_t payload{0};        ///< CardId / StatusId / MoveId / PotionId。
    bool      toPlayer{false};       ///< 目标是否属于玩家方，方便表现层区分。
    std::uint32_t cardUid{0};
    std::int32_t slot{-1};
    std::int32_t blocked{0};
};

/// 战斗结算结果，交给单局层应用。
struct BattleOutcome {
    bool         victory{false};        ///< 是否胜利。
    std::vector<RunDelta> deltas;       ///< 需要单局层应用的增量。
    BattleStats  stats;                 ///< 统计。
    std::uint64_t finalSeed{0};         ///< 结束时的随机状态（日志用）。
};

// ============================================================================
//  5. 门面：BattleService
// ============================================================================

/// 战斗服务：外部四层唯一入口。
/// 构造后立即推进到第一个稳定点（AwaitAction / AwaitChoice / Finished）。
class BattleService {
public:
    /// 创建并初始化一场战斗。
    /// @param snapshot 全队战前快照（按值拷贝）
    /// @param config   种子/层数/房间等配置
    /// @param content  只读内容目录，当前服务保留创建时的版本
    /// @param effects  内存配置的效果映射，创建时使用
    BattleService(BattleSnapshot snapshot, BattleConfig config,
                  const ContentRegistry& content, const EffectLibrary& effects);

    /// 面向外部输入的安全构造入口。出错时返回空指针并写入错误原因。
    static std::unique_ptr<BattleService> tryCreate(BattleSnapshot, BattleConfig,
        const ContentRegistry&, const EffectLibrary&, std::string* error = nullptr) noexcept;

    /// 析构。
    ~BattleService();

    /// 禁止拷贝（内部持有战斗状态与缓存视图）。
    BattleService(const BattleService&) = delete;
    BattleService& operator=(const BattleService&) = delete;

    /// 从当前稳定点继续推进，直到下一个稳定点。
    /// 通常不需要手动调用：submit()/submitChoice() 成功后会内部调用。
    /// @return 新的稳定点状态。
    ServiceStatus run();

    /// 当前稳定点状态。
    ServiceStatus status() const;

    /// 只读视图快照；每次 run() 后刷新。
    /// 渲染层可直接读取，不要长期持有引用。
    const BattleView& view() const;

    /// 选择目标后的只读预览。请求当前不可执行时返回空值。
    std::optional<BattleCardView> previewCard(EntityId actor, std::uint32_t uid, EntityId target) const;

    /// 按角色返回指定牌堆的独立副本，未知角色、无效类型或空堆返回空数组。
    /// 抽牌堆按 (defId, upgraded, uid) 升序展示，弃牌堆和消耗牌堆最早入堆的在前。
    /// 仅查询，不改动牌序、随机数流或事件队列。两个预览字段均为 -1。
    std::vector<BattleCardView> pile(EntityId actor, PileType type) const;

    /// 列出某角色当前所有合法动作（含 EndTurn）。
    /// actor 不存在/已倒地/已结束/战斗结束时返回空数组。
    std::vector<ActionOption> options(EntityId actor) const;

    /// 纯校验：不改变任何状态，判断该意图此刻是否可执行。
    /// 交互层可用于按钮置灰、悬停提示。
    IntentResult check(const IntentRequest& intent) const;

    /// 只校验"能否开始打出某张手牌"，不校验目标。
    /// 覆盖：当前相位、角色存活/未结束、牌在手中、费用、状态/遗物/效果的禁打规则。
    /// 用于拖拽前判断这张牌能否被拿起；选好目标后再用 check() 做最终校验。
    IntentResult checkCard(EntityId actor, std::uint32_t cardUid) const;

    /// 只校验"能否使用某瓶药水"，不校验目标。
    /// 覆盖：当前相位、角色存活/未结束、药水存在且未消耗、使用规则。
    /// 用于药水拖拽前判断；选好目标后再用 check() 做最终校验。
    IntentResult checkPotion(EntityId actor, std::uint32_t slot) const;

    /// 提交意图：先校验，合法则入队并推进到下一个稳定点。
    /// 返回 accepted=true 表示已执行（或停在选择点）；false 时状态不变。
    IntentResult submit(const IntentRequest& intent);

    /// 当前待回答的选择；无选择时返回 nullopt。
    std::optional<ChoicePrompt> pendingChoice() const;

    /// 提交选择答案。
    /// @param requestId 必须与 pendingChoice() 的 requestId 一致
    /// @param actor     必须与请求的 actor 一致
    /// @param picks     本次候选中互不重复的 id，数量在闭区间 [minPick, maxPick] 内。
    ///                  minPick 为 0 时可提交空列表。数量或候选无效返回 ChoiceMismatch，保留原请求。
    /// @return accepted=true 表示已受理并推进；false 时状态不变。
    IntentResult submitChoice(std::uint32_t requestId, EntityId actor,
                              const std::vector<EntityId>& picks);

    /// 取出自上次调用以来产生的事件（取走后清空）。
    /// 渲染层每帧调用一次即可。
    std::vector<BattleEvent> pollEvents();

    /// 是否已结束。
    bool finished() const;

    /// 结算结果；仅在 finished() 为 true 后有效。
    const BattleOutcome& outcome() const;

private:
    // The campaign creates the service before startCombat and releases it before the engine.
    friend class ::spire::RunState;
    BattleService(::spire::CombatEngine& live, const ContentRegistry& content, bool network = false);
    void syncNetwork(::spire::CombatEngine*, EntityId local,
                     std::function<bool(const ::spire::GameCommand&)> send, bool victory);
    void appendNetworkEvents(const std::vector<::spire::NetVisualEvent>& batch);
    /// 隐藏内部 Battle / 视图刷新 / 事件转换等实现。
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace spire::battle
