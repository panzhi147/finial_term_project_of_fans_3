#pragma once

#include "spire/battle/battle_service_api.hpp"

#include "2d/CCLayer.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace spire::battle::ui {

/// 交互模式。
/// 位于公共头，因为 setMode() 参数需要它。
enum class InteractionMode : std::uint8_t {
    None,    ///< 未绑定或已禁用。
    Map,     ///< 地图选择界面。
    Battle,  ///< 战斗界面。
};

/// 战利品类型。
enum class RewardKind : std::uint8_t {
    Card,    ///< 卡牌奖励。
    Relic,   ///< 遗物奖励。
    Potion,  ///< 药水奖励。
    Gold,    ///< 金币奖励。
};

/// 一项战利品的展示数据。
struct RewardView {
    std::uint32_t rewardId{0};  ///< 本次战利品窗口内的唯一 id，提交选择时使用。
    RewardKind    kind{RewardKind::Card};  ///< 奖励类型。
    std::uint16_t defId{0};     ///< CardId/RelicId/PotionId；Gold 时为 0。
    std::int32_t  amount{0};    ///< 金币数量；非金币为 0。
    std::string   nameKey;      ///< 本地化名称 key。
    std::string   descKey;      ///< 本地化描述 key。
};

/// 战利品选择拒绝原因。
enum class RewardRejectReason : std::uint8_t {
    None,            ///< 合法。
    RewardNotFound,  ///< rewardId 不在当前战利品列表中。
    AlreadyClaimed,  ///< 该奖励已被领取。
    RewardExpired,   ///< 战利品窗口已过期/战斗流程已推进。
    NotAllowed,      ///< 当前不允许选择该奖励。
    WrongPhase,      ///< 当前不是战利品选择阶段。
};

/// 战利品选择结果。
struct RewardResult {
    bool               accepted{false};  ///< 是否通过/已执行。
    RewardRejectReason reason{RewardRejectReason::None};  ///< accepted=false 时有效。
};

/// 战斗布局查询接口，由渲染层实现。
/// 交互层只查询命中区域，不直接持有渲染节点。
class IBattleLayoutQuery {
public:
    virtual ~IBattleLayoutQuery() = default;

    /// 命中测试：鼠标世界坐标落在哪个角色或敌人身上。
    /// @param world 鼠标世界坐标。
    /// @return 命中的 EntityId；未命中返回 kNoEntity。
    /// @note 只读；用于鼠标停留查看角色状态、拖拽选目标，不校验目标合法性。
    virtual EntityId hitEntity(const cocos2d::Vec2& world) const = 0;

    /// 命中测试：鼠标世界坐标落在哪张手牌上。
    /// @param world 鼠标世界坐标。
    /// @return 命中的卡牌实例 uid；未命中返回 std::nullopt。
    /// @note 只读；用于鼠标按下选牌，不判断该牌当前能否打出。
    virtual std::optional<std::uint32_t> hitCard(
        const cocos2d::Vec2& world) const = 0;

    /// 命中测试：鼠标世界坐标落在哪个药水槽位上。
    /// @param world 鼠标世界坐标。
    /// @return 命中的药水槽位下标；未命中返回 std::nullopt。
    /// @note 只读；槽位下标可直接作为 UsePotion 的 itemUid。
    virtual std::optional<std::uint32_t> hitPotion(
        const cocos2d::Vec2& world) const = 0;

    /// 命中测试：鼠标世界坐标落在哪个战利品项上。
    /// @param world 鼠标世界坐标。
    /// @return 命中的奖励 id；未命中或战利品窗口未打开返回 std::nullopt。
    /// @note 只读；仅用于战后战利品窗口，不校验奖励当前是否可选。
    virtual std::optional<std::uint32_t> hitReward(
        const cocos2d::Vec2& world) const = 0;

    /// 命中可查看的战斗牌堆。未命中或没有此控件时返回空值。
    virtual std::optional<PileType> hitPile(const cocos2d::Vec2&) const { return {}; }

    /// 命中测试：鼠标世界坐标是否落在牌组窗口滚动区域内。
    /// @param world 鼠标世界坐标。
    /// @return true 表示滚轮事件应作用于牌组窗口。
    /// @note 只在牌组窗口打开时可能返回 true；用于决定是否消费滚轮。
    virtual bool hitDeckScrollArea(const cocos2d::Vec2& world) const = 0;
};

/// 交互视觉反馈接口，由渲染层实现。
/// 交互层只决定“发生了什么”，渲染层自行使用 cocos 节点完成表现。
class IBattleUiFeedback {
public:
    virtual ~IBattleUiFeedback() = default;

    virtual std::string displayText(const std::string& key) const { return key; }
    virtual std::string entityName(EntityId id) const { return std::to_string(id); }

    /// 更新鼠标停留角色。
    /// @param actor   鼠标停留的角色 id；移出时传 kNoEntity。
    /// @param options 该角色当前合法动作列表；actor 为 kNoEntity 时为空。
    /// @note 渲染层据此显示/隐藏角色状态与可行动作面板；
    ///       options 由交互层调用 BattleService::options(actor) 获得。
    virtual void setHoveredActor(
        EntityId actor, const std::vector<ActionOption>& options) = 0;

    /// 更新选中角色。
    /// @param actor 当前选中角色；无选中传 kNoEntity。
    /// @note 渲染层据此显示选中框或高亮。
    virtual void setSelectedActor(EntityId actor) = 0;

    /// 开始拖动卡牌或药水。
    /// @param kind         动作种类：PlayCard 或 UsePotion。
    /// @param actor        发起角色 id。
    /// @param itemUid      卡牌 uid 或药水槽位下标。
    /// @param legalTargets 合法目标列表，来自 options(actor) 对应选项的 targets。
    /// @note 渲染层负责创建拖动预览并高亮 legalTargets。
    virtual void beginDrag(ActionKind kind, EntityId actor,
                           std::uint32_t itemUid,
                           const std::vector<EntityId>& legalTargets) = 0;

    /// 更新拖动位置与鼠标停留目标。
    /// @param world       当前鼠标世界坐标。
    /// @param hoverTarget 当前鼠标停留的 EntityId；无鼠标停留为 kNoEntity。
    /// @param legal       hoverTarget 是否在合法目标列表中。
    /// @note 只影响表现，不修改逻辑状态。
    virtual void moveDrag(const cocos2d::Vec2& world, EntityId hoverTarget,
                          bool legal) = 0;

    /// 更新拖动目标预览。
    /// @param preview 目标相关预览；无合法预览、不需要目标或目标离开时传
    ///                std::nullopt。
    /// @note 交互层在拖动需要目标的 PlayCard 并命中合法目标时调用
    ///       BattleService::previewCard(actor, uid, target) 获取；
    ///       预览仅用于显示，不扣费、不改变实际生命/状态。
    ///       取消拖动、结束拖动、onExit、unbind 时应清空预览。
    virtual void setDragPreview(std::optional<BattleCardView> preview) = 0;

    /// 结束拖动。
    /// @note 渲染层应销毁拖动预览、清除目标高亮并清空目标预览；
    ///       鼠标抬起、取消拖动、onExit、unbind 时都要调用。
    virtual void endDrag() = 0;

    /// 显示拒绝反馈。
    /// @param reason check()/checkCard()/checkPotion()/submit()/submitChoice()
    ///               的拒绝原因。
    /// @note 渲染层负责提示文案或置灰闪烁；交互层不直接操作渲染节点。
    virtual void showReject(RejectReason reason) = 0;

    /// 显示战利品选择拒绝反馈。
    /// @param reason 战利品检查/提交的拒绝原因。
    /// @note RewardRejectReason 定义见 battle_interaction_api.hpp。
    virtual void showRewardReject(RewardRejectReason reason) = 0;

    /// 显示战利品选择窗口。
    /// @param rewards 当前战利品列表，由交互层从 IRewardSelectionHandler 获取。
    /// @note 渲染层负责显示窗口、卡牌/遗物图标、遮罩与鼠标停留表现。
    virtual void showRewardWindow(const std::vector<RewardView>& rewards) = 0;

    /// 隐藏战利品选择窗口。
    /// @note 选择成功、跳过后调用；渲染层清理窗口节点。
    virtual void hideRewardWindow() = 0;

    /// 更新鼠标停留的战利品项。
    /// @param rewardId 鼠标停留的奖励 id；移出时传 0。
    /// @note 渲染层据此显示鼠标停留高亮/描述。
    virtual void setHoveredReward(std::uint32_t rewardId) = 0;

    /// 打开牌组查看窗口。
    /// @param cards 当前牌组卡牌列表，由交互层从 IDeckViewData 获取。
    /// @note 渲染层负责显示牌组窗口并将滚动位置重置到顶部。
    virtual void openDeck(const std::vector<BattleCardView>& cards) = 0;

    /// 显示战斗牌堆的副本。返回值表示是否成功打开查看窗口。
    virtual bool presentPile(EntityId, PileType, const std::vector<BattleCardView>&) { return false; }
    /// 处理牌组内的排序和预览控件。返回 true 时保留窗口。
    virtual bool deckClick(cocos2d::Vec2) { return false; }
    /// 触屏点击查看提示/卡牌放大。返回 true 表示已消费点击。
    virtual bool inspectAt(const cocos2d::Vec2&) { return false; }
    /// 清除当前提示/查看状态。
    virtual void clearInspect() {}

    /// 关闭牌组查看窗口并清理滚动状态。
    virtual void closeDeck() = 0;

    /// 按滚轮增量滚动牌组窗口。
    /// @param deltaY 滚轮增量，来自 EventMouse::getScrollY()；
    ///               正数向上滚，负数向下滚。
    /// @note 渲染层负责限制滚动范围；窗口未打开时忽略。
    virtual void scrollDeck(float deltaY) = 0;

    /// 显示选择请求弹窗。
    /// @param prompt 当前选择请求副本。
    /// @note 交互层负责提交选择答案；渲染层负责展示弹窗与候选高亮。
    virtual void showChoicePrompt(const ChoicePrompt& prompt) = 0;

    /// Highlight ChoiceOption_<id> by option ID. Empty clears all highlights.
    /// Copy IDs if needed after return. hideChoicePrompt also clears highlights.
    virtual void setChoiceSelection(const std::vector<EntityId>& selectedOptionIds) = 0;

    /// 隐藏选择请求弹窗。
    /// @note 提交选择或战斗结束后调用。
    virtual void hideChoicePrompt() = 0;
};

/// 牌组查看数据提供者，由战斗层或单局层实现。
class IDeckViewData {
public:
    virtual ~IDeckViewData() = default;

    /// 获取当前用于牌组/牌堆窗口展示的卡牌列表。
    /// @return 卡牌视图列表，顺序即展示顺序。
    /// @note 只读；打开窗口、切换角色/牌堆页签或战斗推进后重新调用。
    ///       当前交互层实现只调用本函数；若展示战斗内单个牌堆，由适配器
    ///       保存当前角色与 PileType，并在内部调用 BattleService::pile() 后返回结果。
    virtual std::vector<BattleCardView> getDeckCards() const = 0;
};

/// 单局层实现的战斗流程接口。
class IBattleSessionFlow {
public:
    virtual ~IBattleSessionFlow() = default;
    virtual bool networked() const { return false; }

    /// 请求放弃当前战斗。
    /// @note 单局层收到后销毁 BattleService；不产生 outcome，不发布结算事件。
    virtual void requestAbandonBattle() = 0;

    /// 通知战斗已结束。
    /// @note 单局层收到后读取 outcome()、应用 deltas 并发布领域事件；
    ///       交互层只负责展示结算 UI，不应用 deltas。
    virtual void notifyBattleFinished() = 0;
};

/// 外部地图按钮布局查询接口，由地图层实现。
class IMapLayoutQuery {
public:
    virtual ~IMapLayoutQuery() = default;

    /// 命中测试：鼠标世界坐标落在哪个地图选择按钮上。
    /// @param world 鼠标世界坐标。
    /// @return 命中的地图节点 id；未命中返回 0。
    /// @note 只读；仅在地图选择界面显示时有效。
    virtual std::uint32_t hitMapNode(const cocos2d::Vec2& world) const = 0;
};

/// 地图选择回调接口，由地图层或单局层实现。
class IMapSelectionHandler {
public:
    virtual ~IMapSelectionHandler() = default;

    /// 地图选择按钮被点击。
    /// @param nodeId 命中的地图节点 id，非 0。
    /// @note 由实现方决定进入战斗、商店、休息点或事件等流程。
    virtual void onMapNodeClicked(std::uint32_t nodeId) = 0;

    /// 鼠标停留到地图选择按钮。
    /// @param nodeId 命中的地图节点 id；移出时传 0。
    /// @note 用于地图层显示节点提示/高亮。
    virtual void onMapNodeHovered(std::uint32_t nodeId) = 0;
};

/// 交互事件接收接口，由全局层、引导层或埋点模块实现。
/// 只接收 UI 级事件，不传递 BattleService，不用于战斗结算。
class IInteractionEventSink {
public:
    virtual ~IInteractionEventSink() = default;

    /// 鼠标停留角色发生变化。
    /// @param actor 当前鼠标停留角色 id；移出时传 kNoEntity。
    /// @note 可用于新手引导或埋点；不得在回调中修改战斗状态。
    virtual void onActorHovered(EntityId actor) = 0;

    /// 玩家选中了某个角色。
    /// @param actor 被选中的角色 id。
    /// @note 只反映 UI 选中态变化，不代表已提交任何动作。
    virtual void onActorSelected(EntityId actor) = 0;

    /// 一次意图提交被拒绝。
    /// @param kind   被拒绝的动作种类。
    /// @param reason 拒绝原因，可用于引导提示或埋点统计。
    /// @note 交互层不自动重试，由玩家重新操作。
    virtual void onIntentRejected(ActionKind kind, RejectReason reason) = 0;

    /// 选择请求弹窗已展示。
    /// @param prompt 当前待回答的选择请求副本。
    /// @note 用于新手引导定位弹窗；不得修改战斗状态。
    virtual void onChoicePromptShown(const ChoicePrompt& prompt) = 0;

    /// 牌组窗口开关状态变化。
    /// @param open true 表示已打开，false 表示已关闭。
    /// @note 可用于引导或埋点。
    virtual void onDeckToggled(bool open) = 0;

    /// 战利品窗口已展示。
    /// @note 用于引导或埋点；不得修改 Run 或战斗状态。
    virtual void onRewardWindowShown() = 0;

    /// 玩家选择了一项战利品。
    /// @param rewardId 被选中的奖励 id。
    /// @note 单局层已通过 IRewardSelectionHandler 应用奖励；本回调只用于 UI 级事件。
    virtual void onRewardSelected(std::uint32_t rewardId) = 0;

    /// 玩家跳过了战利品。
    virtual void onRewardSkipped() = 0;

    /// 玩家请求退出/放弃战斗。
    /// @note 交互层只发出请求，实际销毁 BattleService 由单局层处理。
    virtual void onBattleExitRequested() = 0;
};

/// 战利品选择接口，由单局层实现。
/// 交互层只负责展示与捕获输入；奖励生成、校验、应用到 Run 由单局层完成。
class IRewardSelectionHandler {
public:
    virtual ~IRewardSelectionHandler() = default;

    /// 获取当前待选战利品列表。
    /// @return 战利品视图列表；没有待选奖励时返回空数组。
    /// @note 只读；交互层在打开战利品窗口时调用一次，并保存副本用于展示。
    virtual std::vector<RewardView> getPendingRewards() const = 0;

    /// 校验某项战利品当前是否可选。
    /// @param rewardId 奖励 id，来自 getPendingRewards()。
    /// @return accepted=false 时 reason 有效；不修改任何状态。
    /// @note 纯检查；交互层在玩家点击奖励时先调用本函数。
    virtual RewardResult checkReward(std::uint32_t rewardId) const = 0;

    /// 提交选择某项战利品。
    /// @param rewardId 奖励 id，来自 getPendingRewards()。
    /// @return accepted=true 表示已受理并应用到 Run；
    ///         false 时状态不变，reason 给出原因。
    /// @note 单局层负责把卡牌加入牌组、发放遗物/药水/金币、标记奖励已领取。
    virtual RewardResult selectReward(std::uint32_t rewardId) = 0;

    /// 跳过当前全部战利品。
    /// @return accepted=true 表示已跳过；false 表示当前不允许跳过。
    /// @note 单局层负责清空待选列表并推进到地图/下一场战斗。
    virtual RewardResult skipReward() = 0;
};

/// 暂停/返回主界面等流程回调，由全局层或单局层实现。
class IGameFlowHandler {
public:
    virtual ~IGameFlowHandler() = default;

    /// 查看本幕路线。战斗中只允许浏览。
    virtual void onRouteRequested() {}

    /// 请求暂停当前战斗。
    virtual void onPauseRequested() = 0;

    /// 请求继续战斗。
    virtual void onResumeRequested() = 0;

    /// 请求返回主界面。
    /// @note 实现方负责销毁 BattleService、切换场景、清理 Run。
    virtual void onReturnToMenuRequested() = 0;

    /// 请求重新开始当前战斗。
    virtual void onRestartRequested() = 0;
};

/// 地图数据提供者，由地图层/单局层实现。
class IMapDataProvider {
public:
    virtual ~IMapDataProvider() = default;

    /// 获取当前可选地图节点列表。
    /// @return 节点 id 列表；顺序用于展示。
    virtual std::vector<std::uint32_t> getSelectableMapNodes() const = 0;

    /// 获取指定地图节点的本地化名称 key。
    /// @param nodeId 地图节点 id。
    /// @return 本地化 key。
    virtual std::string getMapNodeNameKey(std::uint32_t nodeId) const = 0;
};

/// 战斗交互层。
/// 继承 cocos2d::Layer；输入感知模块、私有状态和步骤函数全部藏在 Impl 中。
/// 其他层只 include battle_interaction_api.hpp，通过 bind() 注入依赖。
/// 固定按钮与选择弹窗节点命中约定：交互层在自身节点下按名称查找子节点并
/// 以包围盒判断命中，名称分别为 "EndTurnButton"、"DeckButton"、
/// "AbandonButton"、"PauseButton"、"RewardSkipButton"、
/// "ChoiceConfirmButton"、"ChoiceCancelButton" 以及 "ChoiceOption_<id>"。
/// 这些子节点由渲染层或场景协调器创建；节点不存在时对应按钮不可命中。
class BattleInteractionLayer : public cocos2d::Layer {
public:
    /// 构造：仅初始化指针，不创建节点。
    BattleInteractionLayer();

    /// Cocos autoreleased factory for scene assembly.
    static BattleInteractionLayer* create();

    /// 析构：释放 Impl；定义在 .cpp 中以隐藏 Impl 完整类型。
    ~BattleInteractionLayer() override;

    /// 初始化节点、创建 Impl 和输入感知模块。
    bool init() override;

    /// 注入跨层依赖（全部非拥有）。
    /// @param service       战斗服务，非拥有；由单局层创建。
    /// @param layout        战斗布局命中查询。
    /// @param feedback      交互视觉反馈。
    /// @param deckData      牌组/牌堆数据适配器。
    /// @param session       单局层流程回调。
    /// @param rewardHandler 战利品选择接口；无战利品流程时可传 nullptr。
    /// @param mapLayout     地图按钮命中查询；非地图界面可为 nullptr。
    /// @param mapHandler    地图选择回调；非地图界面可为 nullptr。
    /// @param events        UI 级交互事件接收者。
    /// @param gameFlow      扩展预留的流程回调，可传 nullptr。
    void bind(BattleService* service,
              IBattleLayoutQuery* layout,
              IBattleUiFeedback* feedback,
              IDeckViewData* deckData,
              IBattleSessionFlow* session,
              IRewardSelectionHandler* rewardHandler,
              IMapLayoutQuery* mapLayout,
              IMapSelectionHandler* mapHandler,
              IInteractionEventSink* events,
              IGameFlowHandler* gameFlow = nullptr);

    /// 解除全部依赖并清理交互状态。
    void unbind();

    /// 切换地图/战斗模式。
    void setMode(InteractionMode mode);

    /// 暂停时释放当前按键和触摸状态，保留牌堆和选牌窗口。
    void setInputSuspended(bool suspended);

    /// 返回键处理：优先取消当前选牌或关闭牌堆/牌组窗口，返回 true 表示已消费。
    bool handleBackAction();

    /// 进入场景：通过输入感知模块注册鼠标/触摸监听。
    void onEnter() override;

    /// Migrate listeners before Node releases the previous dispatcher.
    void setEventDispatcher(cocos2d::EventDispatcher* dispatcher) override;

    /// 离开场景：注销监听、清理状态。
    void onExit() override;

    /// 每帧刷新输入可用性与鼠标停留状态。
    void update(float dt) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace spire::battle::ui
