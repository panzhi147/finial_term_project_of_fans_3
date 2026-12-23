# 交互层设计说明（cocos2d-x 3.17 · 鼠标与触摸交互）

> 适用项目：Slay the Tower（杀戮尖塔类卡牌冒险）
> 目标文档：`file/battle-interaction-layer-design.md`
> 交互层版本：v2
> 输入范围：鼠标左键点击/拖动/滚轮，以及单指触摸点击/滑动；不处理键盘、右键、中键、横向滚轮、多指手势。
> 相关文档：
> - [battle_service_api.hpp](../battle/integration/include/spire/battle/battle_service_api.hpp)
> - [battle_layer_api.hpp](../battle/integration/include/spire/battle/battle_layer_api.hpp)
> - [content_loader.hpp](../battle/integration/include/spire/battle/content_loader.hpp)
> - [battle-layer-api.md](battle-layer-api.md)
> - [battle-layer-behavior-guide.md](battle-layer-behavior-guide.md)
> - [battle-content.md](battle-content.md)
> - [team-responsibilities.md](team-responsibilities.md)
>
> 本版约定：
> - 删除独立 `battle_content_api.hpp` / `IContentCatalog` 契约，内容统一使用 `ContentLoader` / `ContentRegistry` / `battle-content.md`；
> - 牌堆查询已内置于 `spire_battle.lib`，不再使用 `battle-pile-query.patch`；
> - 交互层在拖动悬停时调用 `previewCard()`，并通过 `IBattleUiFeedback::setDragPreview()` 显示目标预览；
> - `submitChoice()` 的选项数量按 `[minPick, maxPick]` 区间校验，`picks` 还须去重且属于当前候选集。

---

## 0. 名词解释

| 名词 | 含义 |
| --- | --- |
| 交互层 | 接收玩家鼠标/触摸输入、维护界面交互状态、把玩家操作提交给战斗层或其他层的模块。 |
| 战斗层 | 通过 `BattleService` 对外提供战斗规则、卡牌结算、回合推进、事件队列的模块。 |
| 单局层 | 创建/销毁 `BattleService`、构建战斗快照、应用战斗结果、生成战后奖励、推进地图的模块。 |
| 渲染层 | 绘制战斗画面、卡牌、角色、动画、音效和交互视觉反馈的模块；自行调用 cocos2d-x。 |
| 全局层 | 主界面、成就、统计、引导、设置等跨局功能模块；不接触 `BattleService`。 |
| 地图层 | 地图节点、路线、节点按钮显示与命中的模块。 |
| 战斗服务（`BattleService`） | 战斗层唯一对外门面；交互层通过它查询状态、校验操作、预览目标效果、提交意图。 |
| 战斗视图（`BattleView`） | `view()` 返回的只读数据：`round`、`party`、`enemies`、`readyActors`、`encounter`；提交后旧引用失效。 |
| 角色视图（`BattleActorView`） | `id/characterId/hp/maxHp/energy/maxEnergy/block/alive/endedTurn/statuses/relics/potions/hand/drawPileCount/discardPileCount/exhaustPileCount/stars/forgeBonus/ostyHp/ostyMaxHp`。 |
| 敌人视图（`BattleEnemyView`） | `id/defId/hp/maxHp/block/alive/statuses/intentMove/intentName/intentHits/intentBlock/intentTarget/intentTargets/intentValue`。 |
| 卡牌视图（`BattleCardView`） | `uid/defId/upgraded/cost/type/target/previewDamage/previewBlock/nameKey/starCost/xCost/exhaust/ethereal/retain`。 |
| 牌堆查询（`BattleService::pile`） | `pile(actor, type)` 按角色和 `PileType` 返回指定牌堆的独立 `BattleCardView` 副本；仅查询，不改变牌序、随机数流或事件队列。 |
| 牌堆类型（`PileType`） | `Draw`（隐藏真实顺序）、`Discard`（按入堆顺序）、`Exhaust`（按入堆顺序）；手牌仍通过 `BattleActorView::hand` 读取。 |
| 目标预览（`previewCard`） | `previewCard(actor, uid, target)` 返回针对指定目标的手牌预览；不合法返回 `std::nullopt`；不扣费、不消耗随机数、不清空事件队列。 |
| 稳定点（`ServiceStatus`） | `AwaitAction`（等待角色行动）、`AwaitChoice`（等待回答选择）、`Finished`（战斗结束）。交互层只在稳定点操作。 |
| 动作选项（`ActionOption`） | `options(actor)` 返回的一项合法动作：`kind/actor/itemUid/defId/cost/starCost/xCost/needsTarget/targets/labelKey`。 |
| 意图（`IntentRequest`） | 交互层提交给战斗服务的一次操作：`kind/actor/itemUid/target`。 |
| 意图结果（`IntentResult`） | `check*/submit` 的返回值：`accepted` 与 `reason`。 |
| 拒绝原因（`RejectReason`） | `None/BattleFinished/ActorNotFound/ActorDead/ActorEndedTurn/ItemNotFound/NotEnoughEnergy/ForbiddenByRule/InvalidTarget/PotionConsumed/ChoiceMismatch/WrongPhase`。星辰不足、被动药水不可主动使用、禁打规则归入 `ForbiddenByRule`。 |
| 选中角色 | 玩家明确点选、准备用其手牌/能量行动的角色；保存在 `selectedActor_`。 |
| 鼠标停留角色（hover） | 鼠标移到角色/敌人上但未点击；只显示状态与可行动作，不改变选中角色。触摸改为点按显示。 |
| 点击拿起 / 再次点击放下 | 第一次点击卡牌或药水进入“已拿起”；第二次点击同一项取消，点击合法目标提交，点击空白取消。 |
| 拖动 | 按下后移动超过阈值（约 6 像素）再松开；卡牌拖到目标上提交，牌组窗口内拖动滚动。 |
| 选择请求（`ChoicePrompt`） | `BattleService` 停在 `AwaitChoice` 时给出的提示：`requestId/actor/promptKey/minPick/maxPick/options`。 |
| 牌组窗口 / 牌堆窗口 | 点击牌组或牌堆入口打开的窗口，显示当前牌组或指定牌堆；支持滚轮与触摸上下滑动；牌堆卡片仅供查看。 |
| 战利品窗口 | 战斗胜利后弹出的奖励选择窗口；交互层捕获点击，单局层负责奖励内容与入牌组。 |
| 非拥有指针 | 只借用对象、不负责创建和销毁的指针；调用方保证生命周期长于使用者。 |
| 跨层接口 | 交互层要求其他层实现的抽象类（纯虚函数集合）。 |
| 绑定 / 解绑（`bind/unbind`） | 交互层通过 `bind()` 保存非拥有接口指针；通过 `unbind()` 清空指针和本地状态。 |
| 输入感知模块 | 把鼠标左键/单指触摸原始事件统一转换成指针事件的模块，本文为 `BattleInputPerception`。 |
| 地图节点 | 地图上的可选房间/事件按钮，由地图层提供命中查询和点击回调。 |
| 渲染反馈 | 交互层通知渲染层显示的表现：角色状态面板、拖动预览、目标预览、目标高亮、拒绝提示、牌组窗口、战利品窗口。 |
| 内容层 | 通过 `ContentLoader` 从 `data/*.json` 加载、由 `ContentRegistry` 提供的只读内容目录。 |
| 角色预设（`CharacterPreset`） | `characters.json` 加载后的角色初始数据：`id/nameKey/maxHp/maxEnergy/startingDeck/startingRelics/startingPotions/name/sprite/heroClass`。 |
| 卡牌定义（`CardDef`） | `ContentRegistry` 中的卡牌静态定义：`id/key/cost/upgradedCost/type/target/rarity/slug/name/art/description/upgradedDescription` 及特性标志。 |

---

## 1. 文档目的

本文只描述**交互层**：

1. 交互层负责什么、不负责什么；
2. 交互层需要 cocos2d-x 3.17 的哪些能力；
3. 交互层需要其他层提供哪些接口，接口的格式、调用时机与实现要求；
4. 交互层内部有哪些函数、每个函数做什么、调用哪些其他函数；
5. 文件如何组织：单头文件 + 多 cpp 源文件；
6. 给出可落地的交互层代码示例与接入基线。

其他层可以自行调用 cocos2d-x 引擎完成渲染、场景切换、动画和网络，因此本文**不定义渲染/引擎包装接口**；只定义当前战斗层文档没有覆盖、交互层又必须依赖的跨层契约。

---

## 2. 交互层职责与边界

### 2.1 交互层负责

- 外部地图选择按钮：鼠标停留高亮、点击/触摸点击选择地图节点；
- 战斗内输入事件：鼠标左键或单指触摸的点击/拖动、药水、结束回合、牌组查看、选择弹窗、放弃战斗；
- 触摸感知模块：把触摸点击映射为鼠标点击，把触摸滑动映射为鼠标拖动；牌组窗口内触摸上下滑动映射为滚轮滚动；
- 战后战利品窗口：战斗胜利后进入战利品选择状态，捕获奖励卡/跳过按钮点击，并提交给单局层；
- 鼠标停留在角色上时，读取 `view()` 与 `options(actor)`，通知其他层显示角色状态与可行动作；
- 拖动卡牌并悬停合法目标时，调用 `previewCard(actor, uid, target)` 获取目标相关预览，通过 `IBattleUiFeedback::setDragPreview()` 交给渲染层显示；
- 维护本地交互状态：当前模式、选中角色、鼠标停留角色、选中卡牌/药水、拖动状态、目标预览、牌组窗口开关、选择请求缓存、战利品窗口开关；
- 调用 `BattleService` 的：
  - `status()`、`view()`、`options(actor)`、`pile(actor, type)`（或通过 `IDeckViewData` 适配器间接调用）；
  - `checkCard()`、`checkPotion()`、`check()`、`previewCard()`；
  - `submit()`、`pendingChoice()`、`submitChoice()`；
- 根据 `RejectReason` 给出反馈；
- 通过跨层接口通知单局层、地图层、全局层、渲染层。

### 2.2 交互层不负责

- 不修改战斗规则、不自己计算费用/目标/回合；
- 不直接修改 `view()` 返回的数据；
- 不调用 `pollEvents()`，该函数只由渲染层每帧调用一次；
- 不应用 `outcome().deltas`，由单局层应用；
- 不生成战利品列表、不决定可选奖励数量、不把奖励加入牌组，由单局层负责；
- 不发布成就/全局领域事件，由单局层在结算后发布；
- 不播放战斗事件动画、不绘制战斗实体；
- 不创建/销毁 `BattleService`，只使用非拥有指针；`BattleService` 由单局层通过 `tryCreate()` 创建；
- 不处理网络同步、角色归属校验、消息定序和传输，由联机模块负责；
- 不定义独立内容目录或占位 ID；内容定义统一来自 `ContentLoader` / `ContentRegistry` / `battle-content.md`；
- 不处理键盘、右键、中键、滚轮横向滚动、多指手势。

### 2.3 与其他层的边界

```
地图层/单局层 ──地图按钮布局/选择回调──▶ 交互层
渲染层        ──布局查询/交互反馈──────▶ 交互层
战斗层        ──BattleService──────────▶ 交互层
单局层        ──流程回调/牌组数据/战利品数据与选择回调──▶ 交互层
全局层        ◀──UI 级交互事件────────── 交互层

交互层 ──check*/previewCard/submit/choice──▶ BattleService
交互层 ──checkReward/selectReward/skipReward──▶ 单局层
渲染层 ──view()/pollEvents()───▶ BattleService
单局层 ──outcome()/deltas──────▶ BattleService
全局层 ──订阅单局层领域事件────▶ 不接触 BattleService
```

内容层由 `ContentLoader` 加载、`ContentRegistry` 持有，生命周期长于 `BattleService`、交互层和渲染层。

---

## 3. cocos2d-x 3.17 引擎功能与接入结构

### 3.1 引擎能力清单

| 用途 | 引擎能力 | 说明 |
| --- | --- | --- |
| 交互层节点 | `cocos2d::Layer` / `Node` | 交互层继承 `Layer`，可挂载自己的交互 UI |
| 鼠标事件 | `EventListenerMouse` | 注册 `onMouseDown / onMouseMove / onMouseUp / onMouseScroll`，归一化为指针事件 |
| 触摸事件 | `EventListenerTouchOneByOne` | 注册 `onTouchBegan / onTouchMoved / onTouchEnded / onTouchCancelled` |
| 鼠标按键判断 | `EventMouse::getMouseButton()` | 只处理 `MouseButton::BUTTON_LEFT` |
| 滚轮增量 | `EventMouse::getScrollY()` | 正数向上、负数向下；忽略 `getScrollX()` |
| 触摸坐标 | `EventTouch::getLocation()` | 转换为世界坐标后与鼠标坐标统一处理 |
| 触摸取消 | `EventTouch` 的 `CANCELED` 回调 | 映射为 `onPointerCancel`，取消当前拖动/滚动 |
| 触摸吞噬 | `EventListenerTouchOneByOne::setSwallowed(true)` | 防止触摸穿透到下层节点 |
| 事件注册 | `EventDispatcher::addEventListenerWithSceneGraphPriority()` | 在 `onEnter()` 注册，`onExit()` 注销 |
| 坐标转换 | `convertToNodeSpace()` / `convertToWorldSpace()` | 命中测试统一使用世界坐标 |
| 命中判断 | `Node::getBoundingBox().containsPoint()` | 用于交互层自己的按钮/遮罩；战斗实体命中由布局接口提供 |
| 每帧刷新 | `scheduleUpdate()` + `update(float dt)` | 刷新输入可用性、鼠标停留状态、按钮置灰 |
| 简单 UI | `Label` / `Sprite` / `ui::Layout` / `ui::Button` | 交互层自己的提示、弹窗、固定按钮 |
| 轻量动画 | `MoveTo` / `ScaleTo` / `FadeTo` / `Sequence` | 仅做交互反馈；战斗演出归渲染层 |
| 资源与本地化 | `FileUtils`、`Label`、本地化 key 查表 | 交互层不硬编码中文文本 |

### 3.2 输入感知模块 `BattleInputPerception`

**目的**：把鼠标左键与单指触摸归一化为同一套指针事件：

- 鼠标左键按下/抬起 = 触摸点击（位移不超过阈值）；
- 鼠标左键按下+移动+抬起 = 触摸滑动（位移超过阈值）；
- 鼠标滚轮 = 牌组窗口内触摸上下滑动；
- 触摸取消 = 取消当前拖动/滚动。

```cpp
namespace spire::battle::ui {

enum class InputSource : std::uint8_t {
    Mouse,  ///< 鼠标左键。
    Touch,  ///< 单指触摸。
};

/// 统一指针事件处理器，由交互层实现。
/// 鼠标左键和单指触摸都会转换为同一套按下/移动/抬起/取消事件；
/// 鼠标滚轮单独走 onWheel。
class IBattleInputHandler {
public:
    virtual ~IBattleInputHandler() = default;

    /// 指针按下。
    /// @param world  世界坐标。
    /// @param source 输入来源：鼠标左键或单指触摸。
    /// @note 鼠标左键按下与手指按下都走这里；右键/中键不触发。
    virtual void onPointerDown(const cocos2d::Vec2& world, InputSource source) = 0;

    /// 指针移动。
    /// @param world  世界坐标。
    /// @param source 输入来源。
    /// @note 鼠标移动即使未按下也会触发（用于鼠标停留）；
    ///       触摸只有手指按下时才会触发。
    virtual void onPointerMove(const cocos2d::Vec2& world, InputSource source) = 0;

    /// 指针抬起。
    /// @param world  世界坐标。
    /// @param source 输入来源。
    /// @note 鼠标左键抬起与手指抬起都走这里；
    ///       是否构成点击/拖动由交互层按 pressPos_ 距离阈值判断。
    virtual void onPointerUp(const cocos2d::Vec2& world, InputSource source) = 0;

    /// 指针取消。
    /// @param source 输入来源。
    /// @note 触摸被系统打断时触发；交互层应取消当前拖动/牌组滑动。
    virtual void onPointerCancel(InputSource source) = 0;

    /// 鼠标滚轮。
    /// @param deltaY 滚轮增量，来自 EventMouse::getScrollY()；正数向上，负数向下。
    /// @param world  鼠标世界坐标。
    /// @note 触摸没有滚轮；牌组窗口内触摸滑动由交互层调用 scrollDeck()。
    virtual void onWheel(float deltaY, const cocos2d::Vec2& world) = 0;
};

/// 输入感知模块：注册 EventListenerMouse 与 EventListenerTouchOneByOne，
/// 把鼠标/触摸原始事件转换为 IBattleInputHandler 的统一指针事件。
/// 只支持单指触摸；不处理多指缩放、旋转。
class BattleInputPerception {
public:
    /// 构造并绑定处理器。
    /// @param handler 交互层实现的事件处理器，非拥有。
    explicit BattleInputPerception(IBattleInputHandler* handler);

    /// 析构：不自动 detach，调用方应在 onExit() 显式调用。
    virtual ~BattleInputPerception() = default;

    /// 注册鼠标与触摸监听。
    /// @param owner 挂载节点，非拥有；用于场景图优先级注册。
    /// @note 应在交互层 onEnter 调用；重复 attach 应先 detach。
    void attach(cocos2d::Node* owner);

    /// 注销鼠标与触摸监听。
    /// @note 应在交互层 onExit 调用；不销毁 handler。
    void detach();

    /// 是否允许鼠标输入。
    /// @param enabled true 开启，false 忽略鼠标事件。
    void setMouseEnabled(bool enabled);

    /// 是否允许触摸输入。
    /// @param enabled true 开启，false 忽略触摸事件。
    void setTouchEnabled(bool enabled);

private:
    /// 鼠标按下：只处理左键，转换为 onPointerDown(Mouse)。
    void handleMouseDown(cocos2d::Event* event);

    /// 鼠标移动：转换为 onPointerMove(Mouse)。
    void handleMouseMove(cocos2d::Event* event);

    /// 鼠标抬起：只处理左键，转换为 onPointerUp(Mouse)。
    void handleMouseUp(cocos2d::Event* event);

    /// 鼠标滚轮：转换为 onWheel(getScrollY(), world)。
    void handleMouseScroll(cocos2d::Event* event);

    /// 触摸开始：只接受第一根手指，返回 true 捕获触摸，转换为 onPointerDown(Touch)。
    bool handleTouchBegan(cocos2d::Touch* touch, cocos2d::Event* event);

    /// 触摸移动：转换为 onPointerMove(Touch)。
    void handleTouchMoved(cocos2d::Touch* touch, cocos2d::Event* event);

    /// 触摸结束：转换为 onPointerUp(Touch)。
    void handleTouchEnded(cocos2d::Touch* touch, cocos2d::Event* event);

    /// 触摸取消：转换为 onPointerCancel(Touch)。
    void handleTouchCancelled(cocos2d::Touch* touch, cocos2d::Event* event);

private:
    IBattleInputHandler* handler_{nullptr};                  ///< 事件处理器，非拥有。
    cocos2d::EventListenerMouse* mouseListener_{nullptr};    ///< 鼠标监听器。
    cocos2d::EventListenerTouchOneByOne* touchListener_{nullptr}; ///< 触摸监听器。
    cocos2d::EventDispatcher* dispatcher_{nullptr};          ///< 注册监听时使用的分发器，非拥有。
    int activeTouchId_{-1};                                  ///< 当前活动手指 id，-1 表示无。
    bool mouseEnabled_{true};                                ///< 是否启用鼠标输入。
    bool touchEnabled_{true};                                ///< 是否启用触摸输入。
};

}  // namespace spire::battle::ui
```

#### 3.2.1 生命周期与触摸状态约束

| 函数/状态 | 约束 |
| --- | --- |
| `attach(owner)` | `handler_ == nullptr`、`owner == nullptr` 或监听器已存在时直接返回；取 `dispatcher_ = owner->getEventDispatcher()`，为空时直接返回；否则创建 `EventListenerMouse` 与 `EventListenerTouchOneByOne`，触摸监听设置 `setSwallowed(true)`，通过 `dispatcher_->addEventListenerWithSceneGraphPriority(listener, owner)` 注册 |
| `detach()` | 优先使用已保存的 `dispatcher_`；若为空则尝试 `Director::getInstance()->getEventDispatcher()`；分发器非空时移除鼠标/触摸监听器，随后将 `mouseListener_`、`touchListener_`、`dispatcher_` 置空，并将 `activeTouchId_` 重置为 `-1` |
| `setMouseEnabled(enabled)` | 仅更新 `mouseEnabled_`；鼠标事件回调首先检查该标志 |
| `setTouchEnabled(enabled)` | 仅更新 `touchEnabled_`；不主动补发进行中触摸的 `onPointerUp/onPointerCancel`；之后 `handleTouchEnded` 在禁用时不发 `onPointerUp`，`handleTouchCancelled` 不检查该标志仍会发 `onPointerCancel` |
| `handleMouseDown` | 仅处理 `EventMouse::MouseButton::BUTTON_LEFT`；转换为 `onPointerDown(world, Mouse)` |
| `handleMouseMove` | 转换为 `onPointerMove(world, Mouse)`；不要求鼠标按下 |
| `handleMouseUp` | 仅处理左键；转换为 `onPointerUp(world, Mouse)` |
| `handleMouseScroll` | 转换为 `onWheel(getScrollY(), world)`；忽略 `getScrollX()` |
| `handleTouchBegan` | 禁用触摸或 `handler_ == nullptr` 时返回 `false`；`activeTouchId_ != -1` 时返回 `true` 吞噬第二根手指但不产生事件；否则记录 `activeTouchId_ = touch->getID()`，调用 `onPointerDown(world, Touch)`，返回 `true` |
| `handleTouchMoved` | 禁用触摸或 `handler_ == nullptr` 时返回；仅处理 `touch->getID() == activeTouchId_`；调用 `onPointerMove(world, Touch)` |
| `handleTouchEnded` | `handler_ == nullptr` 或 id 不匹配时返回；先清空 `activeTouchId_ = -1`，再判断 `touchEnabled_`；启用时调用 `onPointerUp(world, Touch)` |
| `handleTouchCancelled` | `handler_ == nullptr` 或 id 不匹配时返回；清空 `activeTouchId_ = -1`；调用 `onPointerCancel(Touch)`；不检查 `touchEnabled_` |
| `Impl` 析构 | 确保 `inputPerception_->detach()`，避免未走 `onExit()` 时残留监听 |

### 3.3 鼠标与触摸映射规则

| 交互语义 | 鼠标 | 触摸 | 归一化事件 |
| --- | --- | --- | --- |
| 点击/选择 | 左键按下+抬起，位移 ≤ 阈值 | 单指按下+抬起，位移 ≤ 阈值 | `onPointerDown` → `onPointerUp` |
| 拖动/出牌 | 左键按下+移动 > 阈值+抬起 | 单指按下+滑动 > 阈值+抬起 | `onPointerDown` → `onPointerMove` → `onPointerUp` |
| 鼠标停留角色 | 未按键移动 | 无 hover；点按角色显示状态/动作 | `onPointerMove(Mouse)` / 点按角色 |
| 牌组滚动 | 滚轮，或左键在滚动区按下拖动 | 牌组窗口内单指上下滑动 | `onWheel` / `onPointerMove` 触发 `scrollDeck` |
| 取消 | 无 | `onTouchCancelled` | `onPointerCancel` |
| 右键/中键/多指 | 忽略 | 忽略第二根手指 | 不产生事件 |

阈值约定：

- 点击与拖动共用 `kDragThreshold`（约 6 像素/逻辑点）；
- 按下后移动距离 ≤ 阈值再抬起 = 点击；
- 按下后移动距离 > 阈值 = 滑动/拖动；
- 触摸双击按两次普通点击处理。

### 3.4 文件组织：单头文件 + 多 cpp 源文件

```text
battle/interaction/
├── battle_interaction_api.hpp        // 交互层唯一对外头文件
├── battle_interaction_internal.hpp   // 仅交互层 .cpp 使用
├── battle_interaction_layer.cpp      // 公共方法转发到 Impl
├── battle_interaction_input.cpp      // 输入感知模块 + 指针事件编排
├── battle_interaction_actions.cpp    // 卡牌/药水/按钮/选择/战利品/拖动动作
└── battle_interaction_service.cpp    // BattleService 适配/提交/状态分发/拒绝处理
```

#### 3.4.1 `battle_interaction_api.hpp`（唯一对外头文件）

包含：

1. 战利品相关数据结构：`RewardKind`、`RewardView`、`RewardRejectReason`、`RewardResult`；以及 `InteractionMode`；
2. 其他层需要实现的接口：`IBattleLayoutQuery`、`IBattleUiFeedback`、`IDeckViewData`、`IBattleSessionFlow`、`IRewardSelectionHandler`、`IMapLayoutQuery`、`IMapSelectionHandler`、`IInteractionEventSink`、`IGameFlowHandler`、`IMapDataProvider`；
3. `BattleInteractionLayer` 公共声明（`init/bind/unbind/setMode/onEnter/onExit/update`）；
4. 所有接口函数的详细注释；
5. 固定按钮与选择弹窗的子节点命名约定注释。

其他层只需要：

```cpp
#include "battle_interaction_api.hpp"
```

交互层不暴露 `IContentCatalog` 或独立内容头文件；需要内容定义时使用 `ContentLoader` / `ContentRegistry`。

#### 3.4.2 约束

- 其他层不得 include `battle_interaction_internal.hpp`；
- 公共头不包含任何交互层私有状态、步骤函数、`BattleInputPerception`、`Impl` 定义；
- 所有函数实现都在 `.cpp`，公共头只保留声明和注释；
- 接口参数/返回值用到的结构体必须定义在公共头，且注释说明字段含义；
- 纯虚接口必须带虚析构和逐函数注释；
- 所有指针均为非拥有指针，生命周期由场景协调器保证；
- 不定义、不引用独立内容 API、占位 ID 或 `placeholderContentCatalog()`。

### 3.5 内容层接口：使用 `ContentLoader` / `ContentRegistry`

交互层不再定义独立的 `battle_content_api.hpp`、`IContentCatalog`、`CardDefView`、`CharacterDefView`、`CardCategory` 或占位 ID。内容统一来自：

- `battle/integration/include/spire/battle/content_loader.hpp`
- `battle/integration/include/spire/battle/battle_layer_api.hpp`
- `file/battle-content.md`

#### 3.5.1 加载入口

```cpp
namespace spire::battle {

/// 角色初始预设（从 characters.json 加载，不硬编码在 C++ 源码中）。
struct CharacterPreset {
    std::string id;                       ///< 角色字符串 ID。
    std::string nameKey;                  ///< 角色名称本地化 key。
    std::int32_t maxHp{80};               ///< 初始生命上限。
    std::int32_t maxEnergy{3};            ///< 每回合基础能量。
    std::vector<RelicId> startingRelics;  ///< 初始遗物列表。
    std::vector<CardId> startingDeck;     ///< 初始牌组（卡牌定义 id 列表）。
    std::vector<PotionId> startingPotions;///< 初始药水列表。
    std::string name, sprite, heroClass;  ///< 显示名、立绘资源 key、职业。
};

/// 外部数据加载器：从指定目录读取 cards.json / monsters.json / relics.json /
/// potions.json / events.json / encounters.json / characters.json。
class ContentLoader {
public:
    /// 从目录加载全部配置。
    /// @param dataDir     包含七张 JSON 表的真实文件系统目录。
    /// @param outRegistry 输出内容目录；成功时整体替换。
    /// @param outCharacters 输出角色预设表；成功时整体替换。
    /// @param outError    可选错误信息；失败时写入原因。
    /// @return 任一核心文件缺失或解析失败返回 false，原有内容保持不变。
    static bool loadFromDirectory(
        const std::string& dataDir,
        ContentRegistry& outRegistry,
        std::unordered_map<std::string, CharacterPreset>& outCharacters,
        std::string* outError = nullptr);

    /// 根据角色预设构建单人战前快照。
    /// @param preset   角色初始预设。
    /// @param entityId 分配给该角色的战斗内实体 id。
    /// @return 包含一名角色的 BattleSnapshot。
    /// @note 供单局层或测试使用；交互层不调用。
    static BattleSnapshot buildSnapshotFromPreset(
        const CharacterPreset& preset,
        EntityId entityId = 1);
};

}  // namespace spire::battle
```

使用约定：

- `loadFromDirectory()` 读取七张 JSON 表；失败返回 `false`，原有目录与角色预设保留；
- 加载成功后整体替换 `ContentRegistry` 与角色预设；进行中的 `BattleService` 继续使用创建时的内容版本；
- 单局层使用 `buildSnapshotFromPreset()` 或自行组装 `BattleSnapshot`；交互层不创建快照、不加载内容；
- 内容格式、扩展和限制见 `battle-content.md`。

#### 3.5.2 只读查询与边界

`ContentRegistry` 提供：

- `card(CardId)`、`relic(RelicId)`、`potion(PotionId)`、`status(StatusId)`、`enemy(EnemyDefId)`、`move(MoveId)`、`encounter(EncounterId)`；
- `cardId(slug)`、`enemyId(slug)`、`relicId(slug)`、`potionId(slug)`；
- `findEvent(id)`；
- 各内容只读列表。

`CardDef` 字段以 `battle_layer_api.hpp` 为准。交互层/渲染层可读取的展示字段包括：`id/key/cost/upgradedCost/type/target/rarity/slug/name/art/description/upgradedDescription/exhaust/upgradedExhaust/innate/ethereal/retain/xCost/starCost/upgradedStarCost`。

> 注意：通过 `ContentLoader::loadFromDirectory()` 从 JSON 加载时，`ContentRegistry::card(id)` 的 `effects/upgradedEffects` 当前不会自动填充 JSON 的 `customEffects/upgradedEffects`；这两个字段只对内存配置 `ContentRegistry` 路径有效。交互层/渲染层不得据此执行或推断卡牌效果；卡牌描述展示使用 `CardDef::description/upgradedDescription` 或本地化 key，效果执行、校验和数值计算归战斗层。当前不提供公开的结构化效果读取接口；若后续 UI 需要结构化效果参数，应新增专用只读内容接口，而不是依赖 `CardDef::effects/upgradedEffects`。

交互层边界：

- 只读 `ContentRegistry` / `CharacterPreset` 中的展示字段，不修改内容定义；
- 不执行卡牌效果，不解析 JSON 效果脚本；
- 展示卡牌名称、费用、类型、目标、升级标记、特性标志时，优先使用 `BattleCardView` 与 `ContentRegistry::card(defId)`；
- 展示卡牌效果文本时使用 `CardDef::description` / `CardDef::upgradedDescription`，升级描述为空时回退到基础描述；
- 不引用 `battle/content/battle_content_api.hpp` 的占位实现；该文件不属于当前接入包契约。

---

## 4. 交互层状态模型

`InteractionMode` 放在公共头 `battle_interaction_api.hpp`；`InputState` 和本地状态放在内部头 `battle_interaction_internal.hpp` 的 `BattleInteractionLayer::Impl` 中。

```cpp
enum class InteractionMode : std::uint8_t {
    None,    ///< 未绑定或已禁用
    Map,     ///< 地图选择界面
    Battle,  ///< 战斗界面
};

enum class InputState : std::uint8_t {
    Idle,          ///< 空闲
    CardSelected,  ///< 已点击拿起一张牌/药水，等待再次点击或拖动
    Dragging,      ///< 鼠标按下并移动，处于拖动中
    Choosing,      ///< 正在回答选择请求
    DeckOpen,      ///< 牌组查看窗口打开
    RewardOpen,    ///< 战后战利品窗口打开
    Finished,      ///< 战斗结束
};
```

`Impl` 本地状态：

| 成员 | 类型 | 含义 |
| --- | --- | --- |
| `mode_` | `InteractionMode` | 当前模式 |
| `inputState_` | `InputState` | 当前输入状态 |
| `selectedActor_` | `EntityId` | 当前选中角色 |
| `hoveredActor_` | `EntityId` | 当前鼠标停留角色，无则 `kNoEntity` |
| `dragKind_` | `ActionKind` | 当前拖动的是卡牌还是药水 |
| `dragActor_` | `EntityId` | 当前拖动动作的发起角色；提交时优先使用 |
| `dragItemUid_` | `std::uint32_t` | 卡牌 uid 或药水槽位 |
| `dragNeedsTarget_` | `bool` | 当前拿起的动作是否需要目标；无目标牌提交时强制 `kNoEntity` |
| `legalTargets_` | `std::vector<EntityId>` | 当前合法目标副本 |
| `pointerDown_` | `bool` | 鼠标左键或单指触摸是否按下 |
| `dragging_` | `bool` | 是否已超过拖动阈值进入拖动 |
| `pressPos_` | `cocos2d::Vec2` | 按下时的世界坐标，用于判断点击/拖动阈值 |
| `lastMouseWorld_` | `cocos2d::Vec2` | 最近一次指针世界坐标（鼠标或触摸） |
| `deckScrollActive_` | `bool` | 是否正在牌组窗口内触摸滑动滚动 |
| `lastDeckScrollY_` | `float` | 上一次触摸滑动的世界 Y 坐标 |
| `deckOpen_` | `bool` | 牌组窗口是否打开 |
| `choicePrompt_` | `ChoicePrompt` | 当前选择请求缓存 |
| `choicePicks_` | `std::vector<EntityId>` | 当前选择弹窗内已选候选 id 列表 |
| `choiceOpen_` | `bool` | 选择弹窗是否打开 |
| `rewardOpen_` | `bool` | 战后战利品窗口是否打开 |
| `rewards_` | `std::vector<RewardView>` | 当前战利品列表副本 |
| `hoveredRewardId_` | `std::uint32_t` | 当前鼠标停留战利品 id，无则 `0` |
| `hoveredMapNode_` | `std::uint32_t` | 当前鼠标停留地图节点 id |
| `inputEnabled_` | `bool` | 当前是否允许战斗输入 |
| `battleFinishedNotified_` | `bool` | 是否已向单局层发出 `notifyBattleFinished()` |
| `battleVictory_` | `bool` | 战斗结束前捕获的胜利结果 |
| `gameFlow_` | `IGameFlowHandler*` | 扩展预留的暂停/返回主界面流程回调，非拥有，可空 |

> 禁止保存 `BattleView&` 或 `BattleView` 内部元素的指针。`submit()/submitChoice()` 后引用立即失效；只保存 `uid`、`EntityId`、`ActionKind`、`ChoicePrompt` 副本等值数据。
>
> `service_` 在 `handleBattleFinished()` 调用 `notifyBattleFinished()` 之后、以及 `onAbandonClicked()` 调用 `requestAbandonBattle()` 之后会被置空；交互层不再对已结束/已放弃的战斗调用 `BattleService`。
>
> 当前牌组窗口通过 `IDeckViewData` 适配器获取列表，交互层本身不保存牌堆页签状态；若后续要求交互层直接调用 `pile()`，需要新增当前牌堆角色/类型字段并同步扩展本节。

---

## 5. 交互层对其他层的接口需求

> 本节接口声明、战利品数据结构以及 `BattleInteractionLayer` 公共声明统一放在唯一对外头文件 `battle_interaction_api.hpp` 中，使用 `#include "battle_interaction_api.hpp"`。`InputSource`、`InputState`、`BattleInputPerception`、`Impl` 和私有步骤函数放在内部头 `battle_interaction_internal.hpp`。内容接口统一使用 `ContentLoader` / `ContentRegistry`。

### 5.1 已有接口：`BattleService`

交互层直接使用 `battle_service_api.hpp`，不重复定义。

| 函数 | 交互层调用时机 | 说明 |
| --- | --- | --- |
| `tryCreate(...)` | 不调用 | 由单局层创建 `BattleService`；交互层只接收已构造好的非拥有指针 |
| `status()` | 每次提交后、每帧刷新 | 判断 `AwaitAction / AwaitChoice / Finished` |
| `view()` | 鼠标停留、刷新 UI 时 | 只读，不保存引用；读取 `party/enemies/readyActors/round/encounter` |
| `pile(actor, type)` | 打开/刷新牌堆窗口时 | 按角色返回指定牌堆的独立 `BattleCardView` 副本；未知角色、无效类型或空堆返回空数组；纯查询；`previewBlock/previewDamage` 为 `-1`。交互层可通过 `IDeckViewData` 适配器间接调用 |
| `options(actor)` | 点击/鼠标停留角色时 | 返回合法动作列表，包含 `kind/actor/itemUid/defId/cost/starCost/xCost/needsTarget/targets/labelKey`；`AwaitChoice`/`Finished`/角色不可行动时返回空数组；选项顺序不构成契约 |
| `checkCard(actor, uid)` | 鼠标按下卡牌时 | 只判断能否开始出牌，不校验目标 |
| `checkPotion(actor, slot)` | 鼠标按下药水时 | 只判断能否使用药水，不校验目标；槽位 0 有效 |
| `check(intent)` | 松手/第二次点击目标时 | 完整校验目标 |
| `previewCard(actor, uid, target)` | 拖动悬停合法目标、目标变化时 | 完整请求合法时返回针对该目标的手牌预览；无效返回 `std::nullopt`；不扣费、不消耗随机数、不清空事件队列 |
| `submit(intent)` | 校验通过后 | 提交并推进到下一稳定点；拒绝时状态不变 |
| `pendingChoice()` | `status()==AwaitChoice` 时 | 拉取选择请求副本 |
| `submitChoice(requestId, actor, picks)` | 玩家确认选择后 | 验证请求号、角色、数量、去重和候选范围；`picks.size()` 须在 `[minPick, maxPick]` 区间内；成功后推进 |
| `pollEvents()` | 不调用 | 只由渲染层每帧调用一次 |
| `finished()` / `outcome()` | `status()==Finished` 时 | 读取结算结果，不应用 deltas |
| `run()` | 不调用 | 构造、成功提交、成功回答选择会自动推进到稳定点 |

补充约定：

- `IntentRequest` 字段依次为 `kind`、`actor`、`itemUid`、`target`；
- `PlayCard` 的 `itemUid` 为手牌实例 `uid`；`UsePotion` 的 `itemUid` 为药水槽位下标（0 是有效槽位）；`EndTurn` 的 `itemUid=0`、`target=kNoEntity`；
- `SingleEnemy` 和 `SingleAlly` 需要目标；`None`、`Self`、`AllEnemies`、`RandomEnemy`、`AllAllies` 传 `kNoEntity`；
- `ActionOption` 的 `targets` 为空时不代表动作非法；无合法目标的动作可能不出现在 `options()` 中；
- X 费牌消耗当前剩余能量，星辰费用另计；查询成功不预留资源，提交时仍会重新校验；
- 星辰不足、被动药水不可主动使用、禁打规则返回 `ForbiddenByRule`；
- `AwaitChoice` 期间普通行动返回 `WrongPhase`；`Finished` 后返回 `BattleFinished`。

#### 5.1.1 接口返回约定（仅列出 integration 文档明确说明的行为）

| 接口 | 明确约定的返回/行为 | 来源 |
| --- | --- | --- |
| `BattleService::tryCreate(...)` | 构造失败返回空指针；非空的 `std::string* error` 接收原因 | `battle-layer-api.md` 第 2 节 |
| `BattleService::options(actor)` | 无权行动或暂停选择时返回空列表；选项顺序不构成契约 | `battle-layer-api.md` 第 2/4 节 |
| `BattleService::previewCard(actor, uid, target)` | 完整请求合法时返回针对目标的手牌预览；无效返回空值（`std::nullopt`）；不扣费、不消耗随机数、不清空事件队列 | `battle-layer-api.md` 第 2 节、`battle-layer-behavior-guide.md` 第 5.6 节 |
| `BattleService::pile(actor, type)` | 未知角色、无效 `PileType` 或空堆返回空数组；仅查询，不改变牌序、随机数流或事件队列 | `battle-layer-api.md` 第 5.1 节 |
| `BattleService::pendingChoice()` | 无待回答选择时返回 `std::nullopt` | `battle_service_api.hpp` 接口注释 |
| `BattleService::submit` / `submitChoice` | 拒绝时状态不变；`submit` 拒绝不消耗能量/物品，也不清空已排队事件 | `battle-layer-api.md` 第 2 节、`battle-layer-behavior-guide.md` 第 1.2 节 |
| `ContentLoader::loadFromDirectory(...)` | 任一核心文件缺失或解析失败返回 `false`，`error` 说明原因，原有目录与角色预设保留 | `battle-content.md` 第 1 节 |
| `ContentRegistry::cardId/enemyId/relicId/potionId(slug)` | 未知字符串 ID 返回 `0` | `battle-layer-api.md` 第 7 节 |
| `ContentRegistry::card/relic/potion/status/enemy/move/encounter(id)` | 找不到对应编号时抛出 `std::invalid_argument`（注意：`battle_layer_api.hpp` 注释可能仍写“触发断言”，以实现和 `battle-layer-api.md` 第 7 节为准） | `battle-layer-api.md` 第 7 节 |
| `ContentRegistry::findEvent(id)` | 找不到返回空指针 | `battle-layer-api.md` 第 7 节 |

> 说明：交互层内部依赖指针（`feedback_`、`layout_`、`deckData_`、`session_`、`rewardHandler_`、`mapLayout_`、`mapHandler_`、`events_`、`gameFlow_` 等）为空时的退化行为，integration 文档没有统一规定，因此本节不写入这些未明确约定的行为。

### 5.2 渲染层需要实现：`IBattleLayoutQuery`

完整接口以 `battle_interaction_api.hpp` 为准：

```cpp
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
    virtual std::optional<std::uint32_t> hitCard(const cocos2d::Vec2& world) const = 0;

    /// 命中测试：鼠标世界坐标落在哪个药水槽位上。
    /// @param world 鼠标世界坐标。
    /// @return 命中的药水槽位下标；未命中返回 std::nullopt。
    /// @note 只读；槽位下标可直接作为 UsePotion 的 itemUid。
    virtual std::optional<std::uint32_t> hitPotion(const cocos2d::Vec2& world) const = 0;

    /// 命中测试：鼠标世界坐标落在哪个战利品项上。
    /// @param world 鼠标世界坐标。
    /// @return 命中的奖励 id；未命中或战利品窗口未打开返回 std::nullopt。
    /// @note 只读；仅用于战后战利品窗口，不校验奖励当前是否可选。
    virtual std::optional<std::uint32_t> hitReward(const cocos2d::Vec2& world) const = 0;

    /// 命中测试：鼠标世界坐标是否落在牌组窗口滚动区域内。
    /// @param world 鼠标世界坐标。
    /// @return true 表示滚轮事件应作用于牌组窗口。
    /// @note 只在牌组窗口打开时可能返回 true；用于决定是否消费滚轮。
    virtual bool hitDeckScrollArea(const cocos2d::Vec2& world) const = 0;
};
```

要求：

- 坐标统一为世界坐标，与 `EventMouse` 转换后的坐标一致；
- 只返回命中结果，不修改任何状态；
- 渲染层布局刷新后，命中区域同步更新；
- 卡牌拖动中、手牌展开时，`hitCard()` 应返回当前可见卡牌区域。

### 5.3 渲染层需要实现：`IBattleUiFeedback`

在原有接口基础上增加 `setDragPreview()`，用于显示 `previewCard()` 返回的目标相关预览。完整接口以 `battle_interaction_api.hpp` 为准，新增方法如下：

```cpp
namespace spire::battle::ui {

/// 交互视觉反馈接口，由渲染层实现。
/// 交互层只决定“发生了什么”，渲染层自行使用 cocos 节点完成表现。
class IBattleUiFeedback {
public:
    virtual ~IBattleUiFeedback() = default;

    /// 更新鼠标停留角色。
    /// @param actor   鼠标停留的角色 id；移出时传 kNoEntity。
    /// @param options 该角色当前合法动作列表；actor 为 kNoEntity 时为空。
    /// @note 渲染层据此显示/隐藏角色状态与可行动作面板；
    ///       options 由交互层调用 BattleService::options(actor) 获得。
    virtual void setHoveredActor(EntityId actor,
                                 const std::vector<ActionOption>& options) = 0;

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
    virtual void beginDrag(ActionKind kind, EntityId actor, std::uint32_t itemUid,
                           const std::vector<EntityId>& legalTargets) = 0;

    /// 更新拖动位置与鼠标停留目标。
    /// @param world       当前鼠标世界坐标。
    /// @param hoverTarget 当前鼠标停留的 EntityId；无鼠标停留为 kNoEntity。
    /// @param legal       hoverTarget 是否在合法目标列表中。
    /// @note 只影响表现，不修改逻辑状态。
    virtual void moveDrag(const cocos2d::Vec2& world,
                          EntityId hoverTarget,
                          bool legal) = 0;

    /// 更新拖动目标预览。
    /// @param preview 目标相关预览；无合法预览、不需要目标或目标离开时传 std::nullopt。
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
    /// @param reason check()/checkCard()/checkPotion()/submit()/submitChoice() 的拒绝原因。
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

    /// 关闭牌组查看窗口。
    /// @note 渲染层负责隐藏牌组窗口并清理滚动状态。
    virtual void closeDeck() = 0;

    /// 按滚轮增量滚动牌组窗口。
    /// @param deltaY 滚轮增量，来自 EventMouse::getScrollY()；
    ///               正数向上滚，负数向下滚。
    /// @note 渲染层负责限制滚动范围；窗口未打开时忽略。
    virtual void scrollDeck(float deltaY) = 0;

    /// 显示选择请求弹窗。
    /// @param prompt 当前选择请求副本。
    /// @note 交互层负责提交选择答案；渲染层负责展示弹窗与候选高亮。
    ///       弹窗创建时所有候选默认未选中；交互层随后会调用 setChoiceSelection({})。
    virtual void showChoicePrompt(const ChoicePrompt& prompt) = 0;

    /// 更新选择弹窗中已选候选项集合。
    /// @param selectedOptionIds 当前已选候选的 ChoiceOption::id 列表，
    ///        对应交互层 choicePicks_ 的副本；没有已选项时传空数组。
    /// @note 渲染层据此更新 ChoiceOption_<id> 子节点的选中高亮；
    ///       必须按 ChoiceOption::id 匹配节点名，不能按选项下标匹配。
    ///       交互层在 showPendingChoice() 打开/刷新弹窗后、
    ///       onChoiceOptionClicked() 改变 choicePicks_ 后调用；
    ///       关闭/隐藏选择弹窗时传空数组清空选中态。
    ///       本回调只同步表现，不得修改交互层或战斗状态。
    virtual void setChoiceSelection(
        const std::vector<EntityId>& selectedOptionIds) = 0;

    /// 隐藏选择请求弹窗。
    /// @note 提交选择或战斗结束后调用；渲染层应销毁/隐藏选择节点并清空选中态。
    virtual void hideChoicePrompt() = 0;
};

}  // namespace spire::battle::ui
```

要求：

- `setDragPreview()` 收到 `std::nullopt` 时隐藏或清除当前预览；
- `setDragPreview()` 的预览值不能用于修改实际生命、格挡、能量或手牌；
- 当前交互层公共头已包含 `setDragPreview()` 声明，渲染层实现需同步补齐；
- `setChoiceSelection()` 必须与 `showChoicePrompt()` 配合使用：渲染层先按 `prompt.options` 创建/更新 `ChoiceOption_<id>` 节点并默认全部未选中，再按 `selectedOptionIds` 的成员关系设置选中高亮；
- `setChoiceSelection({})` 必须清除全部候选项高亮；`selectedOptionIds` 为空数组、乱序或包含重复 id 时渲染层都应能安全处理；
- `hideChoicePrompt()` 应同时清理选择节点和选中态，作为 `setChoiceSelection({})` 之外的兜底；
- 其他接口方法保持原注释与语义不变。

### 5.4 战斗层/单局层需要实现：`IDeckViewData`

```cpp
namespace spire::battle::ui {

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

}  // namespace spire::battle::ui
```

当前交互层实现约定：

- `onDeckToggleClicked()` 通过 `deckData_->getDeckCards()` 获取列表，再调用 `feedback_->openDeck(cards)`；
- 牌堆页签、当前角色、当前 `PileType` 由适配器保存，交互层不直接维护这些字段；
- 若后续改为交互层直接调用 `service_->pile()`，需同步扩展 `Impl` 字段和 `IBattleUiFeedback::openDeck()` 的参数约定；
- 牌堆卡片仅供查看，不能从此窗口发起 `PlayCard`。

#### 5.4.1 牌堆查询：`PileType` 与 `BattleService::pile()`

当前接入包的 `battle_service_api.hpp` 已内置：

```cpp
enum class PileType : std::uint8_t {
    Draw,     ///< 抽牌堆，隐藏真实抽牌顺序。
    Discard,  ///< 弃牌堆，按入堆顺序。
    Exhaust,  ///< 消耗牌堆，按入堆顺序。
};

class BattleService {
public:
    /// 按角色返回指定牌堆的独立副本，未知角色、无效类型或空堆返回空数组。
    /// 抽牌堆按 (defId, upgraded, uid) 升序展示，弃牌堆和消耗牌堆最早入堆的在前。
    /// 仅查询，不改动牌序、随机数流或事件队列。两个预览字段均为 -1。
    std::vector<BattleCardView> pile(EntityId actor, PileType type) const;
};
```

语义与交互层使用要求：

- `BattleCardView` 用于手牌和牌堆展示，字段包括 `uid/defId/upgraded/cost/type/target/previewDamage/previewBlock/nameKey/starCost/xCost/exhaust/ethereal/retain`；
- 牌堆查询结果的 `cost` 为有效升级费用或基础费用再加 `costDelta`；
- 排序规则：
  - `PileType::Draw`：按 `(defId, upgraded, uid)` 升序展示副本，不暴露真实抽牌顺序；
  - `PileType::Discard`：最早入堆的牌在前；
  - `PileType::Exhaust`：最早入堆的牌在前；
- 查询范围：`actor` 使用 `BattleActorView::id`，必须为非零有效角色；任一稳定点均可查询队伍中存在角色，包括已结束本阶段行动或已倒地的角色；未知角色、无效 `PileType`、空堆返回空数组；
- 纯查询：不改变牌序、随机数流或事件队列；交互层不得调用 `pollEvents()` 或通过牌堆查询推进战斗；
- 预览字段：牌堆查询不模拟出牌，`previewDamage` 与 `previewBlock` 均为 `-1`；UI 在预览为 `-1` 时不显示伤害或格挡预览；
- 牌堆窗口中的卡牌仅供查看，不能从此窗口发起 `PlayCard`；
- 牌堆数量从 `view().party[i]` 的 `drawPileCount/discardPileCount/exhaustPileCount` 读取；
- 当前接入包已包含 `pile()` 完整实现，不需要 `battle-pile-query.patch`，也不存在 `src/battle/pile_view.hpp` 内部头；
- 交互层通过 `IDeckViewData` 适配器间接使用 `pile()`；适配器内部保存当前角色与页签；
- 地图模式不调用 `pile()`；牌堆窗口只在 Battle 模式打开。

### 5.5 单局层需要实现：`IBattleSessionFlow`

```cpp
/// 单局层实现的战斗流程接口。
class IBattleSessionFlow {
public:
    virtual ~IBattleSessionFlow() = default;

    /// 请求放弃当前战斗。
    /// @note 单局层收到后销毁 BattleService；不产生 outcome，不发布结算事件。
    virtual void requestAbandonBattle() = 0;

    /// 通知战斗已结束。
    /// @note 单局层收到后读取 outcome()、应用 deltas 并发布领域事件；
    ///       交互层只负责展示结算 UI，不应用 deltas。
    virtual void notifyBattleFinished() = 0;
};
```

- `requestAbandonBattle()`：单局层收到后销毁 `BattleService`；不产生 `outcome`，不发布结算事件；
- `notifyBattleFinished()`：单局层收到后读取 `outcome()`、应用 `deltas` 并发布领域事件；交互层只负责展示结算 UI。

### 5.6 地图层/单局层需要实现：`IMapLayoutQuery` 与 `IMapSelectionHandler`

```cpp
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
```

### 5.7 全局层/引导/埋点需要实现：`IInteractionEventSink`

```cpp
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
```

只接收 UI 级事件，不传递 `BattleService`，不用于战斗结算；回调中不得修改战斗状态。

### 5.8 单局层需要实现：战利品选择

```cpp
/// 战利品类型。
enum class RewardKind : std::uint8_t {
    Card,    ///< 卡牌奖励。
    Relic,   ///< 遗物奖励。
    Potion,  ///< 药水奖励。
    Gold,    ///< 金币奖励。
};

/// 一项战利品的展示数据。
struct RewardView {
    std::uint32_t rewardId{0};   ///< 本次战利品窗口内的唯一 id，提交选择时使用。
    RewardKind    kind{RewardKind::Card}; ///< 奖励类型。
    std::uint16_t defId{0};      ///< CardId/RelicId/PotionId；Gold 时为 0。
    std::int32_t  amount{0};     ///< 金币数量；非金币为 0。
    std::string   nameKey;       ///< 本地化名称 key。
    std::string   descKey;       ///< 本地化描述 key。
};

/// 战利品选择拒绝原因。
enum class RewardRejectReason : std::uint8_t {
    None,             ///< 合法。
    RewardNotFound,   ///< rewardId 不在当前战利品列表中。
    AlreadyClaimed,   ///< 该奖励已被领取。
    RewardExpired,    ///< 战利品窗口已过期/战斗流程已推进。
    NotAllowed,       ///< 当前不允许选择该奖励。
    WrongPhase,       ///< 当前不是战利品选择阶段。
};

/// 战利品选择结果。
struct RewardResult {
    bool                accepted{false};                ///< 是否通过/已执行。
    RewardRejectReason  reason{RewardRejectReason::None}; ///< accepted=false 时有效。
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
    /// @note 单局层负责：把卡牌加入牌组、发放遗物/药水/金币、标记奖励已领取。
    virtual RewardResult selectReward(std::uint32_t rewardId) = 0;

    /// 跳过当前全部战利品。
    /// @return accepted=true 表示已跳过；false 表示当前不允许跳过。
    /// @note 单局层负责清空待选列表并推进到地图/下一场战斗。
    virtual RewardResult skipReward() = 0;
};
```

实现要求：

- 只有在 `BattleOutcome::victory == true` 时单局层才生成战利品；
- `selectReward()` / `skipReward()` 成功后，单局层应清空或标记本次待选列表，避免重复领取；
- 交互层在战利品窗口打开期间不调用 `BattleService` 的任何提交接口；
- `checkReward()` 必须与 `selectReward()` 使用同一套校验规则，且 `checkReward()` 不得有副作用；
- 若奖励因网络/延迟过期，`selectReward()` 返回 `RewardExpired`，交互层关闭窗口并刷新状态。

### 5.9 扩展预留接口

`IGameFlowHandler*` 作为 `BattleInteractionLayer::bind()` 的可选第 10 个参数（默认 `nullptr`）注入；`onPauseClicked()` 调用 `gameFlow_->onPauseRequested()`。`IMapDataProvider` 仍为预留接口，交互层当前未持有它。

```cpp
/// 暂停/返回主界面等流程回调，由全局层或单局层实现。
class IGameFlowHandler {
public:
    virtual ~IGameFlowHandler() = default;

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
```

### 5.10 各层对交互层的调用示例与说明

交互层对外只暴露 `BattleInteractionLayer` 的 `init/bind/unbind/setMode/onEnter/onExit/update`，其他层不直接访问 `Impl` 或内部状态。交互层通过 `bind()` 接收的非拥有接口回调其他层，调用方向如下：

| 调用方 | 对交互层的调用 | 交互层回调该层的接口 |
| --- | --- | --- |
| 战斗层（B-L） | 不直接调用交互层 | 交互层调用 `BattleService` 的 `status/view/options/pile/check*/previewCard/submit/pendingChoice/submitChoice` |
| 单局层（R-L/R-I） | `bind()` 注入 `BattleService`、`IDeckViewData`、`IBattleSessionFlow`、`IRewardSelectionHandler`；`setMode()`；退出时 `unbind()` | `IBattleSessionFlow::notifyBattleFinished/requestAbandonBattle`、`IRewardSelectionHandler::*`、`IDeckViewData::getDeckCards` |
| 渲染层（B-R/R-R） | `bind()` 注入 `IBattleLayoutQuery`、`IBattleUiFeedback`；提供固定按钮/选择节点 | `IBattleLayoutQuery::hit*`、`IBattleUiFeedback::*`（含 `setDragPreview`、`setChoiceSelection`） |
| 全局层（G-L/G-I） | `bind()` 注入 `IInteractionEventSink`、可选 `IGameFlowHandler` | `IInteractionEventSink::*`、`IGameFlowHandler::onPauseRequested` |
| 地图层 | `bind()` 注入 `IMapLayoutQuery`、`IMapSelectionHandler`；切换模式时 `setMode()` | `IMapLayoutQuery::hitMapNode`、`IMapSelectionHandler::onMapNodeClicked/onMapNodeHovered` |
| 场景协调器 | 创建/`init()`/`bind()`/`setMode()`/`onEnter()`/`update()`/`onExit()`/`unbind()`/销毁 | 统一装配各层依赖并保证生命周期 |

#### 5.10.1 单局层调用交互层

单局层负责创建和销毁 `BattleService`，把服务、牌组适配器、流程回调和战利品处理器注入交互层，并在战斗结束后应用 `outcome().deltas`。

```cpp
namespace game {

using namespace spire::battle;
using namespace spire::battle::ui;

class RunSession : public IBattleSessionFlow,
                   public IDeckViewData,
                   public IRewardSelectionHandler {
public:
    // IBattleSessionFlow
    void requestAbandonBattle() override {
        // 清理战斗回调；交互层随后会将 service_ 置空。
        // 按单局规则销毁 BattleService 并返回地图/结算流程。
    }

    void notifyBattleFinished() override {
        // 1. 读取 outcome()，按 owner 和 RunDelta::Kind 应用 deltas
        // 2. 发布领域事件/统计
        // 3. 若 victory，生成待选 RewardView 列表
    }

    // IDeckViewData
    std::vector<BattleCardView> getDeckCards() const override {
        // 适配器保存当前角色与页签，可内部调用 service.pile(actor, type)
        return {};
    }

    // IRewardSelectionHandler
    std::vector<RewardView> getPendingRewards() const override { return rewards_; }
    RewardResult checkReward(std::uint32_t id) const override { return {true, RewardRejectReason::None}; }
    RewardResult selectReward(std::uint32_t id) override { return {true, RewardRejectReason::None}; }
    RewardResult skipReward() override { return {true, RewardRejectReason::None}; }

private:
    std::vector<RewardView> rewards_;
};

void enterBattle(std::unique_ptr<BattleService> service,
                 IBattleLayoutQuery* layout,
                 IBattleUiFeedback* feedback,
                 IMapLayoutQuery* mapLayout,
                 IMapSelectionHandler* mapHandler,
                 IInteractionEventSink* events,
                 IGameFlowHandler* gameFlow,
                 RunSession& session,
                 BattleInteractionLayer* interaction) {
    interaction->bind(service.get(), layout, feedback,
                      &session,       // IDeckViewData
                      &session,       // IBattleSessionFlow
                      &session,       // IRewardSelectionHandler
                      mapLayout, mapHandler, events, gameFlow);
    interaction->setMode(InteractionMode::Battle);
}

}  // namespace game
```

说明：

- `BattleService` 必须由单局层通过 `tryCreate()` 创建并保证生命周期长于交互层；交互层只保存非拥有指针。
- `bind()` 必须在 `BattleService` 构造完成后调用；`setMode(Battle)` 进入战斗模式。
- 离开战斗时先 `interaction->unbind()`，再销毁 `BattleService` 和交互层节点。
- `notifyBattleFinished()` 由交互层调用一次；单局层在该回调内应用 `outcome().deltas` 并准备战利品列表。
- `requestAbandonBattle()` 由交互层在玩家放弃时调用；单局层按放弃流程处理，不读取未完成的 `outcome()`。

#### 5.10.2 渲染层调用交互层

渲染层实现 `IBattleLayoutQuery` 与 `IBattleUiFeedback`，向交互层提供命中区域和视觉反馈；固定按钮/选择节点由渲染层或场景协调器按约定名称创建。渲染层仍负责每帧消费 `BattleService::pollEvents()` 和读取 `view()`。

```cpp
namespace game {

using namespace spire::battle;
using namespace spire::battle::ui;

class BattleRenderer : public IBattleLayoutQuery,
                       public IBattleUiFeedback {
public:
    // IBattleLayoutQuery
    EntityId hitEntity(const cocos2d::Vec2& world) const override {
        return kNoEntity; // 根据当前布局返回命中的角色/敌人
    }
    std::optional<std::uint32_t> hitCard(const cocos2d::Vec2& world) const override {
        return std::nullopt; // 返回命中的手牌 uid
    }
    std::optional<std::uint32_t> hitPotion(const cocos2d::Vec2& world) const override {
        return std::nullopt; // 返回命中的药水槽位
    }
    std::optional<std::uint32_t> hitReward(const cocos2d::Vec2& world) const override {
        return std::nullopt; // 仅战利品窗口打开时有效
    }
    bool hitDeckScrollArea(const cocos2d::Vec2& world) const override {
        return false; // 牌组窗口滚动区域命中
    }

    // IBattleUiFeedback
    void setHoveredActor(EntityId actor,
                         const std::vector<ActionOption>& options) override {
        // 显示/隐藏角色状态与可行动作面板
    }
    void setSelectedActor(EntityId actor) override {
        // 更新选中框/高亮
    }
    void beginDrag(ActionKind kind, EntityId actor, std::uint32_t itemUid,
                   const std::vector<EntityId>& legalTargets) override {
        // 创建拖动预览并高亮合法目标
    }
    void moveDrag(const cocos2d::Vec2& world,
                  EntityId hoverTarget, bool legal) override {
        // 更新拖动位置和目标高亮
    }
    void setDragPreview(std::optional<BattleCardView> preview) override {
        // 显示/清除 previewCard() 返回的目标预览
    }
    void endDrag() override {
        // 销毁拖动预览、清除高亮和预览
    }
    void showReject(RejectReason reason) override {
        // 显示拒绝原因
    }
    void showRewardReject(RewardRejectReason reason) override {
        // 显示战利品选择拒绝原因
    }
    void showRewardWindow(const std::vector<RewardView>& rewards) override {
        // 显示战利品窗口
    }
    void hideRewardWindow() override {}
    void setHoveredReward(std::uint32_t rewardId) override {}
    void openDeck(const std::vector<BattleCardView>& cards) override {
        // 打开牌组/牌堆窗口，滚动到顶部
    }
    void closeDeck() override {}
    void scrollDeck(float deltaY) override {}
    void showChoicePrompt(const ChoicePrompt& prompt) override {
        // 按 prompt.options 创建 ChoiceOption_<id>，默认全部未选中
    }
    void setChoiceSelection(
        const std::vector<EntityId>& selectedOptionIds) override {
        // 按 selectedOptionIds 的成员关系设置各 ChoiceOption_<id> 的选中高亮
    }
    void hideChoicePrompt() override {
        // 隐藏/销毁选择弹窗节点并清空选中态
    }

    // 渲染层自己的每帧逻辑；不由交互层调用
    void tick(BattleService& service, float dt) {
        auto events = service.pollEvents(); // 渲染层唯一消费
        const BattleView& view = service.view();
        // 播放事件动画，按 view 校准显示
    }
};

}  // namespace game
```

说明：

- 渲染层不直接调用 `submit()`/`submitChoice()`；输入由交互层处理。
- `IBattleLayoutQuery` 只返回命中结果，不校验目标合法性；合法性由交互层调用 `BattleService` 判断。
- `IBattleUiFeedback::setDragPreview()` 只显示预览，不能据此扣费、扣血或修改实际状态。
- `IBattleUiFeedback::setChoiceSelection()` 只同步选择弹窗候选高亮，不能据此修改 `choicePicks_`、提交选择或修改战斗状态；渲染层按 `ChoiceOption::id` 匹配 `ChoiceOption_<id>`。
- 固定按钮和选择弹窗节点名称遵循 `EndTurnButton`、`DeckButton`、`AbandonButton`、`PauseButton`、`RewardSkipButton`、`ChoiceConfirmButton`、`ChoiceCancelButton`、`ChoiceOption_<id>`。
- 渲染层负责 `pollEvents()`，交互层禁止调用 `pollEvents()`。

#### 5.10.3 全局层调用交互层

全局层/引导/埋点实现 `IInteractionEventSink`，可选实现 `IGameFlowHandler`。全局层不接触 `BattleService`，只接收 UI 级事件和流程请求。

```cpp
namespace game {

using namespace spire::battle::ui;

class GlobalUiSink : public IInteractionEventSink,
                     public IGameFlowHandler {
public:
    // IInteractionEventSink
    void onActorHovered(EntityId actor) override {}
    void onActorSelected(EntityId actor) override {}
    void onIntentRejected(ActionKind kind, RejectReason reason) override {}
    void onChoicePromptShown(const ChoicePrompt& prompt) override {}
    void onDeckToggled(bool open) override {}
    void onRewardWindowShown() override {}
    void onRewardSelected(std::uint32_t rewardId) override {}
    void onRewardSkipped() override {}
    void onBattleExitRequested() override {}

    // IGameFlowHandler（可选）
    void onPauseRequested() override {
        // 显示暂停遮罩；交互层当前只转发请求
    }
    void onResumeRequested() override {}
    void onReturnToMenuRequested() override {}
    void onRestartRequested() override {}
};

void bindGlobal(BattleInteractionLayer* interaction,
                GlobalUiSink& sink) {
    // 在场景协调器完成 service/layout/feedback 等依赖绑定后：
    // interaction->bind(..., &sink /* events */, &sink /* gameFlow */);
}

}  // namespace game
```

说明：

- `IInteractionEventSink` 只用于引导、埋点、UI 统计；回调中不得修改战斗状态或单局数据。
- `IGameFlowHandler` 作为 `bind()` 第 10 个可选参数注入；不传时 `onPauseClicked()` 不执行任何操作。
- 全局层不直接调用交互层的 `submit()`/`submitChoice()`，也不读取 `BattleService`。

#### 5.10.4 地图层调用交互层

地图层实现 `IMapLayoutQuery` 与 `IMapSelectionHandler`；交互层在 `InteractionMode::Map` 下只处理地图节点命中/悬停/点击，不调用战斗 API。

```cpp
namespace game {

using namespace spire::battle::ui;

class MapController : public IMapLayoutQuery,
                      public IMapSelectionHandler {
public:
    std::uint32_t hitMapNode(const cocos2d::Vec2& world) const override {
        return 0; // 返回命中的地图节点 id；未命中返回 0
    }
    void onMapNodeClicked(std::uint32_t nodeId) override {
        // 决定进入战斗/商店/休息点/事件
    }
    void onMapNodeHovered(std::uint32_t nodeId) override {
        // 显示/隐藏地图节点提示或高亮
    }
};

void enterMap(BattleInteractionLayer* interaction,
              MapController& map) {
    // bind() 时传入 mapLayout/mapHandler：
    // interaction->bind(service, layout, feedback, deckData, session,
    //                   rewardHandler, &map, &map, events, gameFlow);
    interaction->setMode(InteractionMode::Map);
}

}  // namespace game
```

说明：

- 地图模式不要求 `BattleService` 非空，也不调用 `BattleService::options()/pile()` 等战斗接口。
- 点击地图节点后由地图层/单局层决定场景切换；交互层不直接切换场景。
- 切回战斗时调用 `interaction->setMode(InteractionMode::Battle)`。

#### 5.10.5 战斗层与交互层的关系

战斗层（B-L）不直接调用交互层；交互层通过 `BattleService` 调用战斗层，战斗层只负责返回稳定点、视图、校验结果、预览、事件和结算结果。

```cpp
// 交互层内部对战斗层的典型调用（不是由战斗层主动调用交互层）：
const auto status = service.status();                 // AwaitAction / AwaitChoice / Finished
const auto& view = service.view();                    // 只读视图，不长期保存
const auto options = service.options(actor);          // 合法动作列表
const auto preview = service.previewCard(actor, uid, target); // 目标预览
const auto check = service.check(intent);             // 完整校验
const auto result = service.submit(intent);           // 提交并推进
const auto choice = service.pendingChoice();          // AwaitChoice 时读取
const auto answer = service.submitChoice(requestId, actor, picks); // 回答选择
```

战斗层与交互层的边界：

- 交互层不修改 `view()` 返回的数据；
- 交互层不调用 `pollEvents()`，由渲染层统一消费；
- 交互层不应用 `outcome().deltas`，由单局层应用；
- 交互层不自行计算费用、目标合法性、伤害或胜负，最终裁定归战斗层。

#### 5.10.6 场景协调器完整装配示例

场景协调器负责创建交互层节点、装配各层依赖、控制模式切换和销毁顺序。

```cpp
namespace game {

using namespace spire::battle;
using namespace spire::battle::ui;

void attachBattleScene(SceneContext& ctx) {
    // 1. 单局层已创建 BattleService（tryCreate 成功）
    // 2. 创建交互层节点并初始化
    auto* interaction = new BattleInteractionLayer();
    interaction->init();

    // 3. 注入非拥有依赖；生命周期由场景协调器保证
    interaction->bind(ctx.service.get(),
                      ctx.renderer,        // IBattleLayoutQuery
                      ctx.renderer,        // IBattleUiFeedback
                      ctx.session,         // IDeckViewData
                      ctx.session,         // IBattleSessionFlow
                      ctx.session,         // IRewardSelectionHandler
                      ctx.map,             // IMapLayoutQuery
                      ctx.map,             // IMapSelectionHandler
                      ctx.globalSink,      // IInteractionEventSink
                      ctx.gameFlow);       // 可选 IGameFlowHandler

    // 4. 进入战斗模式
    interaction->setMode(InteractionMode::Battle);

    // 5. 最后加入场景；onEnter() 由引擎在加入场景后调用
    ctx.scene->addChild(interaction);
}

void detachBattleScene(SceneContext& ctx) {
    // 1. 先解除交互层依赖与输入监听
    ctx.interaction->unbind();
    // 2. 再销毁交互层节点
    ctx.interaction->removeFromParent();
    // 3. 最后销毁 BattleService
    ctx.service.reset();
}

}  // namespace game
```

装配顺序约束：

1. 先加载内容并创建 `BattleService`；
2. 再创建 `BattleInteractionLayer` 并 `init()`；
3. `bind()` 注入所有非拥有依赖；
4. `setMode()` 选择 Map/Battle；
5. 节点加入场景后由引擎调用 `onEnter()` 注册输入监听；
6. 退出时先 `unbind()`，再移除节点，最后销毁 `BattleService`；
7. 所有 `BattleService` 调用与输入回调必须在同一逻辑/主线程。

> 说明：`bind()` 内部也会调用 `inputPerception_->attach(owner_)`，`onEnter()` 也会调用 `attach()`；`attach()` 在监听器已存在时直接返回，因此若节点已提前加入场景，重复 `attach()` 不会重复注册。但推荐按上述顺序先 `bind()`/`setMode()` 再 `addChild()`，避免 `onEnter()` 先于依赖注入执行。

---

## 6. 交互层类与函数详细说明

### 6.1 公共类声明

```cpp
namespace spire::battle::ui {

/// 战斗交互层。
/// 继承 cocos2d::Layer；输入感知模块、私有状态和步骤函数全部藏在 Impl 中。
/// 其他层只 include battle_interaction_api.hpp，通过 bind() 注入依赖。
/// 固定按钮与选择弹窗节点命中约定：交互层在自身节点下按名称查找子节点并
/// 以包围盒判断命中，名称分别为 "EndTurnButton"、"DeckButton"、
/// "AbandonButton"、"PauseButton"、"RewardSkipButton"、
/// "ChoiceConfirmButton"、"ChoiceCancelButton" 以及 "ChoiceOption_<id>"。
class BattleInteractionLayer : public cocos2d::Layer {
public:
    /// 构造：仅初始化指针，不创建节点。
    BattleInteractionLayer();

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

    /// 进入场景：通过输入感知模块注册鼠标/触摸监听。
    void onEnter() override;

    /// 离开场景：注销监听、清理状态。
    void onExit() override;

    /// 每帧刷新输入可用性与鼠标停留状态。
    void update(float dt) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace spire::battle::ui
```

固定按钮与选择弹窗节点名称约定：`EndTurnButton`、`DeckButton`、`AbandonButton`、`PauseButton`、`RewardSkipButton`、`ChoiceConfirmButton`、`ChoiceCancelButton`、`ChoiceOption_<id>`。这些节点由渲染层或场景协调器创建；节点不存在时对应按钮不可命中。

### 6.1.1 内部实现声明（`battle_interaction_internal.hpp`）

内部头包含 `InputSource`、`InputState`（见 §4）、`IBattleInputHandler`、`BattleInputPerception`（见 §3.2）以及 `BattleInteractionLayer::Impl`：

```cpp
namespace spire::battle::ui {

struct BattleInteractionLayer::Impl : public IBattleInputHandler {
    explicit Impl(BattleInteractionLayer* owner);
    ~Impl() override;

    // ---------- 生命周期 ----------
    bool init();
    void attach();
    void detach();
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
    void unbind();
    void setMode(InteractionMode mode);
    void update(float dt);

    // ---------- 输入入口（编排） ----------
    void onPointerDown(const cocos2d::Vec2& world, InputSource source) override;
    void onPointerMove(const cocos2d::Vec2& world, InputSource source) override;
    void onPointerUp(const cocos2d::Vec2& world, InputSource source) override;
    void onPointerCancel(InputSource source) override;
    void onWheel(float deltaY, const cocos2d::Vec2& world) override;

    // ---------- 编排步骤 ----------
    bool handleMapPointerDown(const cocos2d::Vec2& world);
    bool handleModalPointerDown(const cocos2d::Vec2& world);
    bool handleDeckPointerDown(const cocos2d::Vec2& world);
    bool handlePendingSelectionPointerDown(const cocos2d::Vec2& world);
    void handleBattleFirstPointerDown(const cocos2d::Vec2& world, InputSource source);
    void handleChoicePointerDown(const cocos2d::Vec2& world);
    bool tryPickCard(const cocos2d::Vec2& world);
    bool tryPickPotion(const cocos2d::Vec2& world);
    bool tryClickBattleButton(const cocos2d::Vec2& world);
    bool trySelectActor(const cocos2d::Vec2& world, InputSource source);

    // ---------- 地图与鼠标停留 ----------
    void updateMapHover(const cocos2d::Vec2& world);
    void handleMapClick(const cocos2d::Vec2& world);
    void updateActorHover(const cocos2d::Vec2& world);
    void clearActorHover();
    void onActorSelected(EntityId actor);

    // ---------- 战斗动作 ----------
    void onCardPressed(EntityId actor, std::uint32_t cardUid);
    void onPotionPressed(EntityId actor, std::uint32_t slot);
    void onEndTurnClicked(EntityId actor);
    void onDeckToggleClicked();
    void onChoiceConfirm();
    void onChoiceCancel();
    void onChoiceOptionClicked(EntityId optionId);
    void onAbandonClicked();
    void onPauseClicked();

    // ---------- 拖动 ----------
    void beginDrag(const ActionOption& option);
    void updateDrag(const cocos2d::Vec2& worldPos);
    void finishDrag(EntityId target);
    void cancelDrag();

    // ---------- 选择请求 / 战利品 / 牌组 ----------
    void showPendingChoice();
    void commitChoice(std::uint32_t requestId, EntityId actor,
                      const std::vector<EntityId>& picks);
    void showRewardWindow();
    void closeRewardWindow();
    void updateRewardHover(const cocos2d::Vec2& world);
    void onRewardClicked(std::uint32_t rewardId);
    void onRewardSkipClicked();
    void updateDeckScrollByPointer(const cocos2d::Vec2& world);

    // ---------- 服务适配 ----------
    std::vector<ActionOption> fetchOptions(EntityId actor) const;
    IntentResult canPickCard(EntityId actor, std::uint32_t cardUid) const;
    IntentResult canPickPotion(EntityId actor, std::uint32_t slot) const;
    IntentResult canSubmit(const IntentRequest& intent) const;
    void commitIntent(const IntentRequest& intent);
    void validateAndSubmitIntent(const IntentRequest& intent);
    void handlePostSubmitStatus();
    void handleBattleFinished();
    void handleReject(RejectReason reason);
    void refreshInputEnabled();
    void resetInteractionState();
    void syncFromService();
    void closeTransientWindows();

    // ---------- 内部辅助 ----------
    bool hasActiveDrag() const;
    bool isEndTurnButtonHit(const cocos2d::Vec2& world) const;
    bool isDeckButtonHit(const cocos2d::Vec2& world) const;
    bool isAbandonButtonHit(const cocos2d::Vec2& world) const;
    bool isPauseButtonHit(const cocos2d::Vec2& world) const;
    bool isRewardSkipButtonHit(const cocos2d::Vec2& world) const;

private:
    static constexpr float kDragThreshold = 6.0f;
    static constexpr float kTouchScrollScale = 1.0f;

    BattleInteractionLayer* owner_{nullptr};
    BattleService* service_{nullptr};
    IBattleLayoutQuery* layout_{nullptr};
    IBattleUiFeedback* feedback_{nullptr};
    IDeckViewData* deckData_{nullptr};
    IBattleSessionFlow* session_{nullptr};
    IRewardSelectionHandler* rewardHandler_{nullptr};
    IMapLayoutQuery* mapLayout_{nullptr};
    IMapSelectionHandler* mapHandler_{nullptr};
    IInteractionEventSink* events_{nullptr};
    IGameFlowHandler* gameFlow_{nullptr};

    InteractionMode mode_{InteractionMode::None};
    InputState inputState_{InputState::Idle};

    EntityId selectedActor_{kNoEntity};
    EntityId hoveredActor_{kNoEntity};

    ActionKind dragKind_{ActionKind::EndTurn};
    EntityId dragActor_{kNoEntity};
    std::uint32_t dragItemUid_{0};
    bool dragNeedsTarget_{false};
    std::vector<EntityId> legalTargets_;
    bool pointerDown_{false};
    bool dragging_{false};
    cocos2d::Vec2 pressPos_{cocos2d::Vec2::ZERO};
    cocos2d::Vec2 lastMouseWorld_{cocos2d::Vec2::ZERO};

    bool deckOpen_{false};
    bool deckScrollActive_{false};
    float lastDeckScrollY_{0.0f};
    ChoicePrompt choicePrompt_{};
    std::vector<EntityId> choicePicks_;
    bool choiceOpen_{false};
    bool rewardOpen_{false};
    std::vector<RewardView> rewards_;
    std::uint32_t hoveredRewardId_{0};

    std::uint32_t hoveredMapNode_{0};
    bool inputEnabled_{false};
    bool battleFinishedNotified_{false};
    bool battleVictory_{false};

    std::unique_ptr<BattleInputPerception> inputPerception_;
};

}  // namespace spire::battle::ui
```

### 6.1.2 固定按钮与选择节点命中算法

交互层不直接持有渲染节点，按钮和选择候选项由渲染层/场景协调器按名称创建在交互层节点下。命中判断统一使用：

```cpp
bool IsNodeHit(const cocos2d::Node* owner,
               const std::string& name,
               const cocos2d::Vec2& world) {
    if (owner == nullptr) return false;
    const cocos2d::Node* node = owner->getChildByName(name);
    if (node == nullptr || !node->isVisible()) return false;
    const cocos2d::Vec2 local = owner->convertToNodeSpace(world);
    return node->getBoundingBox().containsPoint(local);
}
```

规则：

- 必须先检查 `owner == nullptr`；
- 子节点不存在或不可见时不可命中；
- 世界坐标必须先转换到交互层节点空间，再与子节点包围盒比较；
- 固定按钮名称：`EndTurnButton`、`DeckButton`、`AbandonButton`、`PauseButton`、`RewardSkipButton`、`ChoiceConfirmButton`、`ChoiceCancelButton`；
- 选择候选项名称：`ChoiceOption_<id>`，其中 `<id>` 对应 `ChoiceOption::id`；遍历 `choicePrompt_.options` 生成候选节点名并逐个命中。

### 6.2 公共函数

| 函数 | 功能 | 调用的其他函数/接口 | 备注 |
| --- | --- | --- | --- |
| `init()` | 初始化节点、创建 `Impl` 和输入感知模块、调用 `scheduleUpdate()` | `Layer::init()`、`Impl::init()`、`scheduleUpdate()` | 不创建交互 UI，不访问 `BattleService` |
| `bind(...)` | 注入跨层依赖，保存非拥有指针 | `closeTransientWindows()`、`resetInteractionState()`、`inputPerception_->attach(owner_)`、`refreshInputEnabled()`、`syncFromService()` | 支持 9 参数或第 10 个 `IGameFlowHandler*` |
| `unbind()` | 解除依赖并清空本地状态 | `cancelDrag()`、`closeTransientWindows()`、`clearActorHover()`、`inputPerception_->detach()`、`resetInteractionState()` | `mode_` 置 `None` |
| `setMode(mode)` | 切换地图/战斗模式 | `closeTransientWindows()`、`resetInteractionState()`、`refreshInputEnabled()`、`syncFromService()` | 地图模式不调用战斗 API |
| `onEnter()` | 注册鼠标与触摸监听 | `Impl::attach()` | 统一为指针事件 |
| `onExit()` | 注销监听、清理交互状态 | `Impl::detach()` | 不销毁 `BattleService` |
| `update(dt)` | 每帧刷新输入可用性、同步稳定点、更新鼠标停留 | `refreshInputEnabled()`、`syncFromService()`、`fetchOptions()`、`feedback_->setHoveredActor()` | 先调用 `refreshInputEnabled()` 与 `syncFromService()`（`service_ == nullptr` 时安全）；随后仅在 Battle 模式且无弹窗/牌组/奖励窗口、存在停留角色且 `status()==AwaitAction` 时刷新停留面板 |
| `onPointerDown(world, source)` | 统一按下处理 | `handleMapPointerDown`、`handleModalPointerDown`、`handleDeckPointerDown`、`handlePendingSelectionPointerDown`、`handleBattleFirstPointerDown` | Map/奖励/选择/牌组优先拦截 |
| `onPointerMove(world, source)` | 统一移动处理 | `updateDrag`、`updateMapHover`、`updateActorHover`、`updateRewardHover`、`updateDeckScrollByPointer` | 鼠标移动可触发 hover；触摸仅按下时触发 |
| `onPointerUp(world, source)` | 统一抬起处理 | `finishDrag`、`cancelDrag` | 位移超过阈值才提交 |
| `onPointerCancel(source)` | 取消当前指针操作 | `cancelDrag()` | 清空拖动/滚动/预览 |
| `onWheel(deltaY, world)` | 鼠标滚轮处理 | `layout_->hitDeckScrollArea()`、`feedback_->scrollDeck()` | 仅牌组窗口打开且命中滚动区时生效 |

`bind()` 参数：`service/layout/feedback/deckData/session/rewardHandler/mapLayout/mapHandler/events/gameFlow`，全部非拥有；不调用 `submit()`、不创建 UI、不切换场景。

`unbind()`：取消拖动、关闭临时窗口、清理选中/停留、注销输入监听、清空指针和本地状态；调用方应先 `unbind()` 再销毁 `BattleService`。

### 6.3 指针与滚轮事件流程

#### `onPointerDown()`

1. 保存 `lastMouseWorld_ = world`；
2. 若 `mode_ == Map`：调用 `handleMapPointerDown(world)` → `handleMapClick(world)`，返回（不要求 `service_` 非空；即使 `mapLayout_/mapHandler_` 为空也会消费本次按下）；
3. 若 `mode_ != Battle`，返回；
4. 若 `rewardOpen_ || choiceOpen_`，调用 `handleModalPointerDown(world)`：
   - 战利品窗口：命中战利品项调用 `onRewardClicked()`；命中 `RewardSkipButton` 调用 `onRewardSkipClicked()`；
   - 选择弹窗：按子节点名命中 `ChoiceOption_<id>`、`ChoiceConfirmButton`、`ChoiceCancelButton`，分别调用 `onChoiceOptionClicked()`、`onChoiceConfirm()`、`onChoiceCancel()`；
   - 返回；
5. 若 `deckOpen_`，调用 `handleDeckPointerDown(world)`：
   - 命中 `hitDeckScrollArea(world)`：`deckScrollActive_ = true`、`lastDeckScrollY_ = world.y`、`pointerDown_ = true`、`pressPos_ = world`，返回；
   - 否则调用 `onDeckToggleClicked()`，返回；
6. 若 `service_ == nullptr`，返回；
7. 若 `!inputEnabled_`，返回；
8. 若 `hasActiveDrag()`（由 `inputState_ == CardSelected || Dragging` 判断，兼容药水槽位 0），调用 `handlePendingSelectionPointerDown(world)`：
   - 命中同一张牌/同一槽位：`cancelDrag()`；
   - 命中固定按钮：`cancelDrag()`；
   - 命中其他卡牌/药水：`cancelDrag()`；
   - 无目标牌（`dragNeedsTarget_ == false`）：只有命中真正空白（`hitEntity(world) == kNoEntity`）才 `finishDrag(kNoEntity)`；命中实体则 `cancelDrag()`；
   - 有目标牌命中实体：`finishDrag(target)`；
   - 其他位置：`cancelDrag()`；
   - 返回；
9. 否则调用 `handleBattleFirstPointerDown(world, source)`：
   - `tryPickCard(world)` 命中卡牌：`onCardPressed(selectedActor_, cardUid)`；
   - `tryPickPotion(world)` 命中药水：`onPotionPressed(selectedActor_, slot)`；
   - `tryClickBattleButton(world)` 按顺序命中结束回合、牌组、放弃、暂停按钮，分别调用 `onEndTurnClicked()`、`onDeckToggleClicked()`、`onAbandonClicked()`、`onPauseClicked()`；
   - `trySelectActor(world, source)` 命中实体时，只有该实体在 `service_->view().readyActors` 中才调用 `onActorSelected(actor)`；若 `source == Touch`，再调用 `updateActorHover(world)`；
   - 触摸点击空白：调用 `updateActorHover(world)` 清除鼠标停留面板。

#### `onPointerMove()`

1. 更新 `lastMouseWorld_`；
2. 若 `mode_ == Map`：仅 `source == Mouse` 时调用 `updateMapHover(world)`；返回；
3. 若 `mode_ != Battle`，返回；
4. 若 `rewardOpen_`：调用 `updateRewardHover(world)`；返回；
5. 若 `deckOpen_`：若 `deckScrollActive_ && pointerDown_`，调用 `updateDeckScrollByPointer(world)`；返回；
6. 若 `choiceOpen_`：返回；
7. 若 `hasActiveDrag()`：
   - 若 `pointerDown_` 且按下后移动距离超过 `kDragThreshold`，`dragging_ = true`、`inputState_ = Dragging`；
   - 调用 `updateDrag(world)`（内部按需调用 `previewCard()` 并更新 `setDragPreview()`）；
   - 返回；
8. 若 `source == Mouse`：调用 `updateActorHover(world)`。

#### `onPointerUp()`

1. 若 `deckOpen_ && deckScrollActive_`：`deckScrollActive_ = false`、`pointerDown_ = false`；返回；
2. 若 `mode_ == Battle && pointerDown_ && hasActiveDrag() && dragging_`：
   - 若 `dragNeedsTarget_ && layout_`，`target = layout_->hitEntity(world)`；否则 `target = kNoEntity`；
   - `finishDrag(target)`；
3. 若只是点击未拖动：保持 `CardSelected`，等待第二次点击或滑动；
4. `pointerDown_ = false`、`dragging_ = false`。

#### `onPointerCancel()`

```cpp
void BattleInteractionLayer::Impl::onPointerCancel(InputSource source) {
    cancelDrag();
    deckScrollActive_ = false;
    pointerDown_ = false;
    dragging_ = false;
}
```

不提交任何意图；不改变 `selectedActor_`；`cancelDrag()` 会清空拖动预览。

#### `onWheel()` 与 `updateDeckScrollByPointer()`

```cpp
void BattleInteractionLayer::Impl::onWheel(float deltaY, const cocos2d::Vec2& world) {
    if (!deckOpen_ || !layout_ || !feedback_) return;
    if (!layout_->hitDeckScrollArea(world)) return;
    feedback_->scrollDeck(deltaY);
}

void BattleInteractionLayer::Impl::updateDeckScrollByPointer(const cocos2d::Vec2& world) {
    if (!deckOpen_ || !deckScrollActive_ || !feedback_) return;
    const float deltaY = (lastDeckScrollY_ - world.y) * kTouchScrollScale;
    lastDeckScrollY_ = world.y;
    feedback_->scrollDeck(deltaY);
}
```

- 只读 `getScrollY()`；忽略 `getScrollX()`；
- 不触发任何 `BattleService` 调用；
- 触摸没有滚轮，牌组窗口内上下滑动走 `updateDeckScrollByPointer()`。

### 6.4 鼠标停留与地图函数

| 函数 | 功能 | 调用/依赖 | 说明 |
| --- | --- | --- | --- |
| `updateMapHover(world)` | 更新地图按钮鼠标停留 | `mapLayout_->hitMapNode()`、`mapHandler_->onMapNodeHovered()` | 只有停留节点变化时才回调 |
| `handleMapClick(world)` | 处理地图按钮点击 | `mapLayout_->hitMapNode()`、`mapHandler_->onMapNodeClicked()` | 未命中返回 |
| `updateActorHover(world)` | 更新战斗角色鼠标停留 | `layout_->hitEntity()`、`service_->options()`、`feedback_->setHoveredActor()`、`events_->onActorHovered()` | 停留变化时刷新状态/动作面板 |
| `clearActorHover()` | 清除鼠标停留角色 | `feedback_->setHoveredActor(kNoEntity, {})`、`events_->onActorHovered(kNoEntity)` | 已为 `kNoEntity` 时不重复回调 |
| `onActorSelected(actor)` | 选中角色 | `feedback_->setSelectedActor()`、`events_->onActorSelected()`；若当前停留角色就是该角色，刷新 `fetchOptions()` | 只改本地选中态，不提交动作 |

### 6.5 战斗动作函数

| 函数 | 功能 | 调用/依赖 | 说明 |
| --- | --- | --- | --- |
| `onCardPressed(actor, uid)` | 按下卡牌，尝试拿起 | 先设 `dragKind_ = PlayCard`；`canPickCard()` → `service_->checkCard()`；`fetchOptions()`；`beginDrag()`；失败 `handleReject()` | 不校验目标；`beginDrag()` 记录 `dragActor_`、`dragNeedsTarget_` |
| `onPotionPressed(actor, slot)` | 按下药水，尝试拿起 | 先设 `dragKind_ = UsePotion`；`canPickPotion()` → `service_->checkPotion()`；`beginDrag()`；失败 `handleReject()` | `slot` 是槽位下标，不是 `PotionId` |
| `onEndTurnClicked(actor)` | 结束当前角色回合 | 先设 `dragKind_ = EndTurn`；`IntentRequest{EndTurn, actor, 0, kNoEntity}` → `validateAndSubmitIntent()` → `canSubmit()` → `commitIntent()` | 同一玩家阶段内重复提交会返回 `ActorEndedTurn`；若已进入新一轮，同一请求可能作用于新回合 |
| `onDeckToggleClicked()` | 打开/关闭牌组/牌堆窗口 | `deckData_->getDeckCards()`；`feedback_->openDeck/closeDeck()`、`events_->onDeckToggled()` | 当前实现通过 `IDeckViewData` 适配器取列表；适配器内部可调用 `pile()`；打开/关闭时重置滚动状态；牌堆卡片仅供查看；`feedback_ == nullptr` 时仍维护 `deckOpen_` 状态并通知事件 |
| `onChoiceConfirm()` | 确认选择 | `commitChoice()` | 校验数量在 `[minPick, maxPick]` 内 |
| `onChoiceCancel()` | 取消选择 | `commitChoice()` 或 `handleReject()` | 仅当 `minPick == 0` 时按空选择提交；否则 `handleReject(ChoiceMismatch)` |
| `onChoiceOptionClicked(optionId)` | 切换选择候选 | 更新 `choicePicks_`；实际发生变化后调用 `feedback_->setChoiceSelection(choicePicks_)` | 校验 id 在 `choicePrompt_.options` 中；已选中则取消；遵守 `maxPick`，`maxPick==1` 时替换当前选择；id 不存在或 `maxPick<=0` 等未改变状态时不回调 |
| `onAbandonClicked()` | 放弃战斗 | `cancelDrag()`（有活动拖动时）、`closeTransientWindows()`、`setSelectedActor/onActorSelected(kNoEntity)`、`clearActorHover()`；关闭输入并置 `Idle`；随后 `events_->onBattleExitRequested()`、`session_->requestAbandonBattle()`；最后 `service_ = nullptr` | 交互层不销毁 `BattleService` |
| `onPauseClicked()` | 暂停战斗 | `gameFlow_->onPauseRequested()`（可选） | 当前只转发请求 |

`onCardPressed()` 流程：

```cpp
void BattleInteractionLayer::Impl::onCardPressed(EntityId actor, std::uint32_t cardUid) {
    if (service_ == nullptr) return;

    dragKind_ = ActionKind::PlayCard;
    IntentResult r = canPickCard(actor, cardUid);
    if (!r.accepted) {
        handleReject(r.reason);
        return;
    }

    for (const ActionOption& opt : fetchOptions(actor)) {
        if (opt.kind == ActionKind::PlayCard && opt.itemUid == cardUid) {
            beginDrag(opt);
            return;
        }
    }

    handleReject(RejectReason::ForbiddenByRule);
}
```

`onPotionPressed()` 同理，先设 `dragKind_ = ActionKind::UsePotion`，再调用 `canPickPotion()` 并查找 `ActionKind::UsePotion && itemUid == slot`。

`onAbandonClicked()` 流程：

```cpp
void BattleInteractionLayer::Impl::onAbandonClicked() {
    if (hasActiveDrag()) cancelDrag();
    closeTransientWindows();
    if (selectedActor_ != kNoEntity) {
        selectedActor_ = kNoEntity;
        if (feedback_) feedback_->setSelectedActor(kNoEntity);
        if (events_) events_->onActorSelected(kNoEntity);
    }
    clearActorHover();
    inputEnabled_ = false;
    inputState_ = InputState::Idle;
    if (events_) events_->onBattleExitRequested();
    if (session_) session_->requestAbandonBattle();
    service_ = nullptr;
}
```

约定：

- 放弃前先清理当前拖动、临时窗口、选中角色与鼠标停留，避免单局层销毁 `BattleService` 后残留交互状态或悬空回调；
- `closeTransientWindows()` 若关闭已打开的牌组窗口，会触发 `events_->onDeckToggled(false)`；
- 输入在通知退出请求前关闭并置 `Idle`；`service_ = nullptr` 在通知事件与 `requestAbandonBattle()` 之后执行；之后交互层不再调用 `BattleService`。

### 6.6 拖动函数

| 函数 | 功能 | 调用/依赖 | 说明 |
| --- | --- | --- | --- |
| `beginDrag(option)` | 进入拖动/选中状态 | `feedback_->beginDrag()`；保存 `dragKind_/dragActor_/dragItemUid_/dragNeedsTarget_/legalTargets_`；设置 `inputState_=CardSelected` | 不提交意图 |
| `updateDrag(worldPos)` | 更新拖动位置、目标与预览 | `layout_->hitEntity()`；判断目标是否在 `legalTargets_`；`feedback_->moveDrag()`；按需 `service_->previewCard()`；`feedback_->setDragPreview()` | 无目标时 `hoverTarget=kNoEntity`、`legal=false`、预览为 `nullopt` |
| `finishDrag(target)` | 结束拖动并提交 | `canSubmit()` 失败 → `handleReject()` + `cancelDrag()` 返回；`service_->submit()` 失败 → 清理状态、同步 `selectedActor_`、`handleReject()` 后返回；成功 → 清理状态、同步 `selectedActor_`、`refreshInputEnabled()`、`handlePostSubmitStatus()` | 使用 `dragActor_`；无目标牌强制 `target=kNoEntity`；`service_ == nullptr` 时 `cancelDrag()`；提交失败时保留 `dragKind_` 供 `handleReject` 使用；仅成功分支调用 `handlePostSubmitStatus()` |
| `cancelDrag()` | 取消拖动 | `feedback_->endDrag()`、`feedback_->setDragPreview(std::nullopt)`；清空 `dragKind_/dragActor_/dragItemUid_/dragNeedsTarget_/legalTargets_`、`pointerDown_/dragging_` | 不调用任何战斗 API；`inputState_` 从 `CardSelected/Dragging` 回到 `Idle` |

`updateDrag()` 与 `previewCard`：

```cpp
void BattleInteractionLayer::Impl::updateDrag(const cocos2d::Vec2& worldPos) {
    EntityId hoverTarget = kNoEntity;
    bool legal = false;
    std::optional<BattleCardView> preview;

    if (layout_ && dragNeedsTarget_) {
        hoverTarget = layout_->hitEntity(worldPos);
        legal = hoverTarget != kNoEntity &&
                std::find(legalTargets_.begin(), legalTargets_.end(),
                          hoverTarget) != legalTargets_.end();
        if (legal && dragKind_ == ActionKind::PlayCard && service_ != nullptr) {
            const EntityId actor =
                dragActor_ != kNoEntity ? dragActor_ : selectedActor_;
            preview = service_->previewCard(actor, dragItemUid_, hoverTarget);
        }
    }

    if (feedback_) {
        feedback_->moveDrag(worldPos, hoverTarget, legal);
        feedback_->setDragPreview(preview);
    }
}
```

约定：

- 仅对需要目标且当前悬停合法的 `PlayCard` 调用 `previewCard()`；
- `UsePotion`、无目标牌、无合法目标、目标离开时 `preview` 为 `std::nullopt`；
- `previewCard()` 返回 `std::nullopt` 时同样传 `std::nullopt`，渲染层撤下旧预览；
- 预览仅用于显示，不能据此扣费、扣血或移动卡牌。

`finishDrag()` 与 `cancelDrag()`：

```cpp
void BattleInteractionLayer::Impl::finishDrag(EntityId target) {
    if (service_ == nullptr) {
        cancelDrag();
        return;
    }

    if (!dragNeedsTarget_) target = kNoEntity;

    const EntityId actor =
        dragActor_ != kNoEntity ? dragActor_ : selectedActor_;
    const IntentRequest req{dragKind_, actor, dragItemUid_, target};
    const IntentResult checkResult = canSubmit(req);
    if (!checkResult.accepted) {
        handleReject(checkResult.reason);
        cancelDrag();
        return;
    }

    const IntentResult submitResult = service_->submit(req);
    if (!submitResult.accepted) {
        const ActionKind rejectedKind = dragKind_;
        const EntityId displayed = selectedActor_;
        resetInteractionState();
        selectedActor_ = actor;
        refreshInputEnabled();
        if (service_->status() != ServiceStatus::Finished) {
            if (selectedActor_ == actor) {
                if (selectedActor_ != displayed) {
                    if (feedback_) feedback_->setSelectedActor(selectedActor_);
                    if (events_) events_->onActorSelected(selectedActor_);
                }
            } else if (selectedActor_ != displayed) {
                if (events_) events_->onActorSelected(selectedActor_);
            }
        } else {
            selectedActor_ = displayed;
        }
        dragKind_ = rejectedKind;
        handleReject(submitResult.reason);
        dragKind_ = ActionKind::EndTurn;
        return;
    }

    const EntityId displayed = selectedActor_;
    resetInteractionState();
    selectedActor_ = actor;
    refreshInputEnabled();
    if (service_->status() == ServiceStatus::Finished) {
        selectedActor_ = displayed;
    } else if (selectedActor_ == actor) {
        if (selectedActor_ != displayed) {
            if (feedback_) feedback_->setSelectedActor(selectedActor_);
            if (events_) events_->onActorSelected(selectedActor_);
        }
    } else if (selectedActor_ != displayed) {
        if (events_) events_->onActorSelected(selectedActor_);
    }
    handlePostSubmitStatus();
}

void BattleInteractionLayer::Impl::cancelDrag() {
    if (feedback_) {
        feedback_->endDrag();
        feedback_->setDragPreview(std::nullopt);
    }

    dragItemUid_ = 0;
    dragKind_ = ActionKind::EndTurn;
    dragActor_ = kNoEntity;
    dragNeedsTarget_ = false;
    legalTargets_.clear();
    pointerDown_ = false;
    dragging_ = false;
    if (inputState_ == InputState::CardSelected ||
        inputState_ == InputState::Dragging) {
        inputState_ = InputState::Idle;
    }
}
```

`finishDrag()` 的选中角色同步约定：

- 提交前保存当前展示的 `selectedActor_`（`displayed`）；`resetInteractionState()` 会把本地选中清空，之后重新写入 `actor` 并调用 `refreshInputEnabled()`；
- 若提交后 `status() == Finished`，恢复 `selectedActor_ = displayed`，由 `handlePostSubmitStatus()` / `handleBattleFinished()` 统一清理选中角色；
- 若提交后仍可行动且 `refreshInputEnabled()` 保留/自动选中了 `actor`，仅当选中值相对 `displayed` 变化时通知 `feedback_->setSelectedActor()` 与 `events_->onActorSelected()`；
- 若 `refreshInputEnabled()` 因当前角色不可行动而改选了其他角色，则只按需通知 `events_->onActorSelected()`；
- 提交被 `submit()` 拒绝时同样执行上述选中同步，但先保存 `rejectedKind = dragKind_`，在 `handleReject()` 期间保持原动作种类，随后恢复 `dragKind_ = ActionKind::EndTurn`；
- `service_ == nullptr` 时不再直接返回，而是 `cancelDrag()` 清理拖动状态与预览。

无目标牌与点击拿起：

- `ActionOption.needsTarget == false` 时，`dragNeedsTarget_ = false`，`finishDrag()` 强制 `target = kNoEntity`；
- 第一次点击卡牌/药水：`onPointerDown` → `onCardPressed`/`onPotionPressed` → `beginDrag`，进入 `CardSelected`；
- 第二次点击同一项：`hasActiveDrag()` 检测到 → `cancelDrag()`；
- 有目标牌第二次点击合法目标：`finishDrag(target)`；点击空白：`cancelDrag()`；
- 无目标牌第二次点击真正空白：`finishDrag(kNoEntity)`；点击实体/按钮/其他牌/药水：`cancelDrag()`；
- 第一次按下后移动超过阈值再松开：`onPointerUp` 直接 `finishDrag(target)`；
- 药水槽位 0 通过 `hasActiveDrag()` 判断，不依赖 `dragItemUid_ != 0`。

### 6.7 选择请求函数

| 函数 | 功能 | 调用/依赖 | 说明 |
| --- | --- | --- | --- |
| `showPendingChoice()` | 拉取并展示选择请求 | `cancelDrag()`（有活动拖动时）；`service_->pendingChoice()`；`feedback_->setChoiceSelection({})` + `feedback_->hideChoicePrompt()`（旧弹窗存在时）；`feedback_->showChoicePrompt()`；`feedback_->setChoiceSelection({})`（新弹窗）；`events_->onChoicePromptShown()`；设置 `choiceOpen_=true`、`inputState_=Choosing`、`inputEnabled_=false`；清空 `choicePicks_` | 仅在 `AwaitChoice` 调用；状态不符或 `pendingChoice()` 无值时会取消拖动、清空选中态并关闭已打开的旧选择弹窗，再重置 `inputState_=Idle`、保持输入关闭 |
| `commitChoice(...)` | 提交选择答案 | `service_->submitChoice()`；关闭时 `feedback_->setChoiceSelection({})` → `feedback_->hideChoicePrompt()`；失败 `handleReject()` | `requestId/actor` 必须与 prompt 一致；`picks.size()` 须在 `[minPick, maxPick]` 内；成功、`ChoiceMismatch` 或状态离开 `AwaitChoice` 时清空 `choicePrompt_/choicePicks_`；失败但仍在 `AwaitChoice` 时保留弹窗和选中态 |
| `onChoiceOptionClicked(optionId)` | 切换选择弹窗候选 | 更新 `choicePicks_`；变化后调用 `feedback_->setChoiceSelection(choicePicks_)` | 校验候选在 `choicePrompt_.options` 中；再次点击已选项取消选择；遵守 `maxPick`，`maxPick==1` 时替换当前选择；未改变 `choicePicks_` 时不回调 |
| `onChoiceCancel()` | 取消选择 | `commitChoice()` 或 `handleReject()` | `minPick==0` 提交空选择；否则当前实现调用 `handleReject(ChoiceMismatch)` |
| `handleChoicePointerDown(world)` | 选择弹窗内点击 | 按子节点名命中 | 命中 `ChoiceOption_<id>` 调 `onChoiceOptionClicked()`；`ChoiceConfirmButton` 调 `onChoiceConfirm()`；`ChoiceCancelButton` 调 `onChoiceCancel()` |

补充：

- `ChoicePrompt` 的 `requestId` 每次请求不同；`actor` 是应回答的角色；
- `ChoiceOption::id` 是候选实例编号（卡牌为 `uid`），`labelKey` 用于显示；
- `picks` 必须去重、属于当前候选集、数量满足 `[minPick, maxPick]`；
- 拒绝的回答保留原请求，不自动重发；成功后可能出现下一次选择；
- 当前设计没有独立取消选择接口；`minPick > 0` 时取消只给出 `ChoiceMismatch` 反馈。

`showPendingChoice()` 实现：

```cpp
void BattleInteractionLayer::Impl::showPendingChoice() {
    if (hasActiveDrag()) cancelDrag();
    if (service_ == nullptr ||
        service_->status() != ServiceStatus::AwaitChoice) {
        if (choiceOpen_) {
            if (feedback_) {
                feedback_->setChoiceSelection({});
                feedback_->hideChoicePrompt();
            }
            choiceOpen_ = false;
            choicePrompt_ = ChoicePrompt{};
            choicePicks_.clear();
        }
        inputState_ = InputState::Idle;
        inputEnabled_ = false;
        return;
    }

    const auto prompt = service_->pendingChoice();
    if (!prompt.has_value()) {
        if (choiceOpen_) {
            if (feedback_) {
                feedback_->setChoiceSelection({});
                feedback_->hideChoicePrompt();
            }
            choiceOpen_ = false;
            choicePrompt_ = ChoicePrompt{};
            choicePicks_.clear();
        }
        inputState_ = InputState::Idle;
        inputEnabled_ = false;
        return;
    }

    choicePrompt_ = *prompt;
    choicePicks_.clear();
    choiceOpen_ = true;
    inputState_ = InputState::Choosing;
    inputEnabled_ = false;

    if (feedback_) {
        feedback_->showChoicePrompt(choicePrompt_);
        feedback_->setChoiceSelection({});
    }
    if (events_) events_->onChoicePromptShown(choicePrompt_);
}
```

`commitChoice()` 实现保持当前源码语义：数量校验按 `[minPick, maxPick]` 区间；`ChoiceMismatch` 时先调用 `feedback_->setChoiceSelection({})` 清空选中态，再关闭并清空当前弹窗，随后重新 `showPendingChoice()`（新弹窗会调用 `showChoicePrompt()` + `setChoiceSelection({})`），若仍未打开弹窗则 `inputState_ = Idle`、`refreshInputEnabled()`、`syncFromService()`；其他拒绝且状态离开 `AwaitChoice` 时同样先 `setChoiceSelection({})` 再关闭弹窗并清理 `choicePrompt_/choicePicks_`；其他拒绝但仍在 `AwaitChoice` 时保留弹窗与当前选中态；成功后先 `setChoiceSelection({})` 再关闭弹窗、清空提示、`refreshInputEnabled()` 并 `handlePostSubmitStatus()`。

#### 6.7.1 选择请求边界条件汇总

| 场景 | 行为 |
| --- | --- |
| `showPendingChoice()` 且存在活动拖动 | 先 `cancelDrag()`，清理拖动状态与目标预览 |
| `showPendingChoice()` 且状态不是 `AwaitChoice` | 若有旧弹窗则先 `setChoiceSelection({})` 再 `hideChoicePrompt()` 并清空 `choicePrompt_/choicePicks_`；`inputState_ = Idle`、`inputEnabled_ = false`，不弹窗 |
| `showPendingChoice()` 且 `pendingChoice()` 无值 | 若有旧弹窗则先 `setChoiceSelection({})` 再 `hideChoicePrompt()` 并清空 `choicePrompt_/choicePicks_`；`inputState_ = Idle`、`inputEnabled_ = false`，不弹窗 |
| `showPendingChoice()` 且有提示 | 保存 `choicePrompt_`，清空 `choicePicks_`，`choiceOpen_ = true`、`inputState_ = Choosing`、`inputEnabled_ = false`，调用 `showChoicePrompt`、`setChoiceSelection({})` 和 `onChoicePromptShown` |
| `onChoiceConfirm()` 数量不在 `[minPick, maxPick]` | 调用 `handleReject(ChoiceMismatch)`，不提交 |
| `onChoiceOptionClicked()` 的 id 不在当前 `options` | 忽略，不改变 `choicePicks_`，不调用 `setChoiceSelection()` |
| `onChoiceOptionClicked()` 点击已选项 | 从 `choicePicks_` 移除该 id，并调用 `setChoiceSelection(choicePicks_)` |
| `onChoiceOptionClicked()` 当前数量小于 `maxPick` | 加入该 id，并调用 `setChoiceSelection(choicePicks_)` |
| `onChoiceOptionClicked()` 当前已满且 `maxPick == 1` | 用该 id 替换当前选择，并调用 `setChoiceSelection(choicePicks_)` |
| `onChoiceOptionClicked()` 当前已满且 `maxPick != 1` | 不改变 `choicePicks_`，不调用 `setChoiceSelection()` |
| `onChoiceOptionClicked()` 且 `maxPick <= 0` | 不加入任何候选，不调用 `setChoiceSelection()` |
| `onChoiceCancel()` 且 `minPick == 0` | 以空列表调用 `commitChoice()` |
| `onChoiceCancel()` 且 `minPick > 0` | 调用 `handleReject(ChoiceMismatch)`，不提交 |
| `commitChoice()` 返回 `ChoiceMismatch` | 先 `setChoiceSelection({})` 再关闭旧弹窗并重新 `showPendingChoice()`；若新状态未打开弹窗则恢复 `Idle` 并 `refreshInputEnabled()`/`syncFromService()` |
| `commitChoice()` 失败且状态已离开 `AwaitChoice` | 先 `setChoiceSelection({})` 再关闭弹窗、清空 `choicePrompt_/choicePicks_`、`inputState_ = Idle`、`refreshInputEnabled()`、`syncFromService()` |
| `commitChoice()` 成功 | 先 `setChoiceSelection({})` 再关闭弹窗、清空 `choicePrompt_/choicePicks_`、`inputState_ = Idle`、`refreshInputEnabled()`、`handlePostSubmitStatus()` |

#### 6.7.2 选择候选选中态反馈 `setChoiceSelection()`

**目的**：`onChoiceOptionClicked()` 修改 `choicePicks_` 后，渲染层必须能立即知道哪些候选项被选中，从而更新 `ChoiceOption_<id>` 节点的高亮。为此 `IBattleUiFeedback` 增加：

```cpp
virtual void setChoiceSelection(
    const std::vector<EntityId>& selectedOptionIds) = 0;
```

**数据语义**：

- `selectedOptionIds` 是交互层 `choicePicks_` 的一份副本，不是引用；交互层不保存渲染层数据；
- 元素是 `ChoiceOption::id`（卡牌选择时通常为卡牌 `uid`），不是 `choicePrompt_.options` 的下标；
- 正常情况下 `selectedOptionIds` 去重且属于当前 `choicePrompt_.options`；空数组表示没有选中任何候选项；
- 渲染层必须按 `ChoiceOption::id` 匹配子节点名 `ChoiceOption_<id>`，不得按选项顺序/下标匹配；
- 渲染层应遍历当前 `prompt.options` 或已创建的候选节点，用“`id` 是否在 `selectedOptionIds` 中”决定选中态；这样 `maxPick == 1` 替换选择时，旧候选项会自动取消高亮，新候选项自动高亮；
- 渲染层收到空数组时必须清除全部候选项高亮；对重复 id 或未知 id 应做容错忽略；
- `setChoiceSelection()` 只用于表现，不得修改交互层 `choicePicks_`，不得调用 `BattleService` 或提交任何动作。

**调用时机**：

| 时机 | 交互层行为 | 渲染层预期 |
| --- | --- | --- |
| `showPendingChoice()` 成功展示新弹窗 | `choicePicks_.clear()`；`showChoicePrompt(choicePrompt_)` 后调用 `setChoiceSelection({})` | 创建/刷新 `ChoiceOption_<id>` 节点，默认全部未选中 |
| `showPendingChoice()` 关闭旧弹窗（状态不符、无 `pendingChoice()`、`ChoiceMismatch` 重拉前） | 先调用 `setChoiceSelection({})`，再 `hideChoicePrompt()`，并清空 `choicePrompt_/choicePicks_` | 清除旧选中高亮并隐藏/销毁旧弹窗 |
| `onChoiceOptionClicked()` 点击已选项 | 从 `choicePicks_` 移除该 id 后调用 `setChoiceSelection(choicePicks_)` | 取消该候选高亮；若列表变空则全部取消 |
| `onChoiceOptionClicked()` 点击新项且未超过 `maxPick` | `choicePicks_.push_back(optionId)` 后调用 `setChoiceSelection(choicePicks_)` | 新增该候选高亮 |
| `onChoiceOptionClicked()` 已满且 `maxPick == 1` | `choicePicks_.assign(1, optionId)` 后调用 `setChoiceSelection(choicePicks_)` | 旧候选项取消高亮，新候选项高亮 |
| `onChoiceOptionClicked()` id 不在 `options`、已满且 `maxPick != 1`、或 `maxPick <= 0` | 不改变 `choicePicks_`，不调用 `setChoiceSelection()` | 保持原高亮 |
| `onChoiceConfirm()` 数量不在 `[minPick, maxPick]` | `handleReject(ChoiceMismatch)`，不关闭弹窗、不改变 `choicePicks_`，不调用 `setChoiceSelection()` | 保持原高亮 |
| `onChoiceCancel()` 且 `minPick > 0` | `handleReject(ChoiceMismatch)`，不关闭弹窗、不改变 `choicePicks_`，不调用 `setChoiceSelection()` | 保持原高亮 |
| `onChoiceCancel()` 且 `minPick == 0` | 以空列表调用 `commitChoice()`；仅当提交导致关闭弹窗或重拉 prompt 时才清空选中态 | 按 `commitChoice()` 结果处理 |
| `commitChoice()` 成功 | 清空 `choicePicks_`；`setChoiceSelection({})` 后 `hideChoicePrompt()` | 清除高亮并隐藏弹窗 |
| `commitChoice()` 返回 `ChoiceMismatch` | 清空旧 `choicePicks_`；`setChoiceSelection({})` 后 `hideChoicePrompt()`，再 `showPendingChoice()`（新弹窗会再调用 `showChoicePrompt` + `setChoiceSelection({})`） | 旧高亮清除；新弹窗默认未选中 |
| `commitChoice()` 其他失败且状态已离开 `AwaitChoice` | 清空 `choicePrompt_/choicePicks_`；`setChoiceSelection({})` 后 `hideChoicePrompt()` | 清除高亮并隐藏弹窗 |
| `commitChoice()` 其他失败但仍在 `AwaitChoice` | 保留弹窗和 `choicePicks_`，不调用 `setChoiceSelection()` | 保持原高亮 |
| `syncFromService()` 发现状态回到 `AwaitAction` 且旧弹窗打开 | 清空 `choicePrompt_/choicePicks_`；`setChoiceSelection({})` 后 `hideChoicePrompt()` | 清除高亮并隐藏弹窗 |
| `closeTransientWindows()` / `resetInteractionState()` / `handleBattleFinished()` / `onAbandonClicked()` / `detach()` / `unbind()` / `setMode()` 关闭选择弹窗 | 均先 `setChoiceSelection({})` 再 `hideChoicePrompt()`（若 `feedback_` 非空） | 清除高亮并隐藏/销毁弹窗 |

**`onChoiceOptionClicked()` 建议实现**：

```cpp
void BattleInteractionLayer::Impl::onChoiceOptionClicked(EntityId optionId) {
    if (!choiceOpen_) return;

    const bool exists = std::any_of(
        choicePrompt_.options.begin(), choicePrompt_.options.end(),
        [optionId](const ChoiceOption& opt) { return opt.id == optionId; });
    if (!exists) return;

    auto it = std::find(choicePicks_.begin(), choicePicks_.end(), optionId);
    if (it != choicePicks_.end()) {
        choicePicks_.erase(it);
        if (feedback_) feedback_->setChoiceSelection(choicePicks_);
        return;
    }

    if (choicePrompt_.maxPick <= 0) return;

    if (static_cast<std::int32_t>(choicePicks_.size()) <
        choicePrompt_.maxPick) {
        choicePicks_.push_back(optionId);
    } else if (choicePrompt_.maxPick == 1) {
        choicePicks_.assign(1, optionId);
    } else {
        return;
    }

    if (feedback_) feedback_->setChoiceSelection(choicePicks_);
}
```

**关闭弹窗的统一写法**：建议交互层在关闭选择弹窗的公共路径中使用同一顺序，避免渲染层残留高亮：

```cpp
if (choiceOpen_) {
    if (feedback_) {
        feedback_->setChoiceSelection({});
        feedback_->hideChoicePrompt();
    }
    choiceOpen_ = false;
    choicePrompt_ = ChoicePrompt{};
    choicePicks_.clear();
}
```

`showPendingChoice()` 成功打开新弹窗的顺序为：

```cpp
choicePrompt_ = *prompt;
choicePicks_.clear();
choiceOpen_ = true;
inputState_ = InputState::Choosing;
inputEnabled_ = false;

if (feedback_) {
    feedback_->showChoicePrompt(choicePrompt_);
    feedback_->setChoiceSelection({});
}
if (events_) events_->onChoicePromptShown(choicePrompt_);
```

**渲染层实现要求**：

1. `showChoicePrompt(prompt)` 根据 `prompt.options` 创建/更新 `ChoiceOption_<id>` 节点，并把所有候选初始化为未选中；
2. `setChoiceSelection(selectedOptionIds)` 遍历当前候选节点，将 `id` 在 `selectedOptionIds` 中的节点设为选中，其余设为未选中；空数组全部取消；
3. `hideChoicePrompt()` 销毁或隐藏选择节点，并清理内部选中态；
4. `ChoiceOption_<id>` 的 `<id>` 必须使用 `ChoiceOption::id`（例如卡牌 `uid`），不能使用选项下标；
5. 该回调只做 UI 高亮，不修改 `choicePicks_`、不调用 `BattleService`、不提交选择；
6. 若渲染层在 `showChoicePrompt()` 中先创建节点、随后收到 `setChoiceSelection({})`，应能正确处理；如果旧渲染层尚未实现该方法，需要补齐 `IBattleUiFeedback::setChoiceSelection()` 覆盖，否则会编译失败。

### 6.8 状态与服务适配函数

| 函数 | 功能 | 调用/依赖 | 说明 |
| --- | --- | --- | --- |
| `refreshInputEnabled()` | 根据稳定点刷新输入开关 | `service_->status()`；`view().readyActors` | `AwaitAction` 且 `readyActors` 非空时开启；若 `selectedActor_` 不在 `readyActors` 则自动选中第一个可行动角色并通知 `feedback_->setSelectedActor()`；`AwaitAction` 但 `readyActors` 为空时关闭输入，并在 `selectedActor_ != kNoEntity` 时清空选中并通知 `feedback_->setSelectedActor(kNoEntity)`（不调用 `events_->onActorSelected`）；`AwaitChoice/Finished` 关闭 |
| `resetInteractionState()` | 清空本地交互状态 | `cancelDrag()`；`clearActorHover()`；仅当 `mapHandler_` 非空且 `hoveredMapNode_ != 0` 时通知 `mapHandler_->onMapNodeHovered(0)`；若选择/战利品窗口打开则 `setChoiceSelection({})` + `hideChoicePrompt()` / `setHoveredReward(0)` + `hideRewardWindow()` | 不关闭牌组窗口；清空 `selectedActor_/hoveredActor_/choiceOpen_/choicePrompt_/choicePicks_/rewardOpen_/rewards_/hoveredRewardId_` 及牌组滚动状态；`inputEnabled_=false`、`inputState_=Idle` |
| `syncFromService()` | 同步当前稳定点 | `service_->status()`；`showPendingChoice()`；`handleBattleFinished()`；`refreshInputEnabled()` | 仅在 `mode_ == Battle` 且 `service_ != nullptr` 时执行；`AwaitAction` 且存在过期选择弹窗时先 `setChoiceSelection({})` 再 `hideChoicePrompt()`、清空状态并调用 `refreshInputEnabled()` |
| `closeTransientWindows()` | 统一关闭临时窗口 | `feedback_->closeDeck`；选择弹窗打开时 `setChoiceSelection({})` + `hideChoicePrompt()`；`hideRewardWindow()`；`feedback_->setHoveredReward(0)`（战利品窗口打开且 `hoveredRewardId_ != 0` 时）；`events_->onDeckToggled(false)`（仅牌组实际打开时） | 清理 `deckOpen_/choiceOpen_/rewardOpen_`、`choicePrompt_/choicePicks_/rewards_/hoveredRewardId_` 及滚动状态 |
| `fetchOptions(actor)` | 获取角色合法动作 | `service_->options(actor)` | 返回副本；actor 不可操作返回空 |
| `canPickCard(actor, uid)` | 校验卡牌能否拿起 | `service_->checkCard(actor, uid)` | 纯检查，无副作用 |
| `canPickPotion(actor, slot)` | 校验药水能否使用 | `service_->checkPotion(actor, slot)` | 纯检查，无副作用 |
| `canSubmit(intent)` | 校验完整意图 | `service_->check(intent)` | 纯检查，无副作用 |
| `commitIntent(intent)` | 提交意图并处理稳定点 | `service_->submit(intent)`；`refreshInputEnabled()`；`handlePostSubmitStatus()` | 成功后保存 `selectedActor_ = intent.actor` 再刷新 |
| `validateAndSubmitIntent(intent)` | 先校验再提交 | `canSubmit()` → `commitIntent()` | 用于结束回合等直接按钮操作 |
| `handlePostSubmitStatus()` | 提交后按稳定点分发 | `service_->status()`；`showPendingChoice()`；`handleBattleFinished()` | `AwaitChoice`→弹选择；`Finished`→战斗结束；`AwaitAction`→保持 |
| `handleBattleFinished()` | 战斗结束统一处理 | 先读 `outcome().victory`；`session_->notifyBattleFinished()`；`showRewardWindow()` | 置 `battleFinishedNotified_/battleVictory_`、关闭输入；仅在存在活动拖动时 `cancelDrag()`；`pointerDown_/dragging_` 无条件重置；置 `inputState_=Finished`、清理选中/停留、`closeTransientWindows()`；通知后将 `service_` 置空；仅胜利弹战利品 |
| `handleReject(reason)` | 统一拒绝处理 | `feedback_->showReject()`；`events_->onIntentRejected()`；必要时 `refreshInputEnabled()` | 不自动重试；刷新列表包含 `BattleFinished/WrongPhase/ActorNotFound/ActorDead/ActorEndedTurn/ItemNotFound/PotionConsumed` |

`handleReject()`：

- 调用 `feedback_->showReject(reason)`；
- 调用 `events_->onIntentRejected(dragKind_, reason)`（若有事件接收者）；
- 对于 `BattleFinished/WrongPhase/ItemNotFound/PotionConsumed/ActorDead/ActorEndedTurn/ActorNotFound`，调用 `refreshInputEnabled()`；
- 不自动重试提交；
- `ChoiceMismatch` 由 `commitChoice()` 重新拉取 prompt；
- 星辰不足、被动药水不可主动使用、禁打规则以 `ForbiddenByRule` 显示说明。

`resetInteractionState()`：

```cpp
void BattleInteractionLayer::Impl::resetInteractionState() {
    cancelDrag();
    selectedActor_ = kNoEntity;
    clearActorHover();
    if (mapHandler_ && hoveredMapNode_ != 0) {
        mapHandler_->onMapNodeHovered(0);
    }
    hoveredMapNode_ = 0;
    if (choiceOpen_) {
        if (feedback_) feedback_->hideChoicePrompt();
    }
    if (rewardOpen_) {
        if (hoveredRewardId_ != 0 && feedback_) {
            feedback_->setHoveredReward(0);
        }
        if (feedback_) feedback_->hideRewardWindow();
    }
    choiceOpen_ = false;
    choicePrompt_ = ChoicePrompt{};
    choicePicks_.clear();
    rewardOpen_ = false;
    rewards_.clear();
    hoveredRewardId_ = 0;
    deckScrollActive_ = false;
    lastDeckScrollY_ = 0.0f;
    inputEnabled_ = false;
    inputState_ = InputState::Idle;
}
```

约定：

- `resetInteractionState()` 不关闭牌组窗口（`deckOpen_` 保留，由 `closeTransientWindows()` 或牌组按钮负责）；
- 若选择弹窗或战利品窗口处于打开状态，会调用 `hideChoicePrompt()` / `setHoveredReward(0)` / `hideRewardWindow()` 清理表现并重置对应状态；
- 清空 `selectedActor_` 时本函数不额外调用 `setSelectedActor(kNoEntity)` / `onActorSelected(kNoEntity)`；`bind/unbind/setMode` 等调用方在调用前自行通知。

`handleBattleFinished()`：

```cpp
void BattleInteractionLayer::Impl::handleBattleFinished() {
    if (service_ == nullptr || battleFinishedNotified_) return;
    if (service_->status() != ServiceStatus::Finished) return;

    const bool victory = service_->outcome().victory;
    battleFinishedNotified_ = true;
    battleVictory_ = victory;
    inputEnabled_ = false;
    if (hasActiveDrag()) cancelDrag();
    pointerDown_ = false;
    dragging_ = false;
    inputState_ = InputState::Finished;

    if (selectedActor_ != kNoEntity) {
        selectedActor_ = kNoEntity;
        if (feedback_) feedback_->setSelectedActor(kNoEntity);
        if (events_) events_->onActorSelected(kNoEntity);
    }
    clearActorHover();
    closeTransientWindows();

    if (session_) session_->notifyBattleFinished();
    service_ = nullptr;
    if (victory) showRewardWindow();
}
```

### 6.9 战利品选择函数

| 函数 | 功能 | 调用/依赖 | 说明 |
| --- | --- | --- | --- |
| `showRewardWindow()` | 打开战后战利品窗口 | `rewardHandler_->getPendingRewards()`；`feedback_->showRewardWindow()`；`events_->onRewardWindowShown()` | 要求 `battleFinishedNotified_ && battleVictory_` 且未打开；不直接访问 `service_`；`feedback_ == nullptr` 时仍维护 `rewardOpen_` 状态并通知事件 |
| `closeRewardWindow()` | 关闭战利品窗口 | `feedback_->setHoveredReward(0)`（若有停留）；`feedback_->hideRewardWindow()`；`refreshInputEnabled()` | 清空 `rewards_/hoveredRewardId_`；`inputState_` 在已结束战斗时为 `Finished`，否则为 `Idle` |
| `updateRewardHover(world)` | 更新战利品鼠标停留 | `layout_->hitReward(world)`；`feedback_->setHoveredReward()` | 只有停留 id 变化时才回调 |
| `onRewardClicked(rewardId)` | 点击某项战利品 | `rewardHandler_->checkReward()`；`rewardHandler_->selectReward()`；`feedback_->showRewardReject()`；`events_->onRewardSelected()`；`closeRewardWindow()` | 先 check 后 select；成功后关闭窗口；`RewardExpired` 时显示拒绝并关闭窗口 |
| `onRewardSkipClicked()` | 点击跳过战利品 | `rewardHandler_->skipReward()`；`feedback_->showRewardReject()`；`events_->onRewardSkipped()`；`closeRewardWindow()` | 跳过失败保持窗口打开并提示；`RewardExpired` 时关闭窗口 |

#### 6.9.1 战利品边界条件汇总

| 场景 | 行为 |
| --- | --- |
| `showRewardWindow()` 不满足 `battleFinishedNotified_ && battleVictory_` | 不弹窗 |
| `showRewardWindow()` 已在 `rewardOpen_` 状态 | 不重复弹窗 |
| `getPendingRewards()` 返回空列表 | 不弹窗，不进入 `RewardOpen` |
| `getPendingRewards()` 非空 | 保存 `rewards_`，`rewardOpen_ = true`、`inputState_ = RewardOpen`、`inputEnabled_ = false`，调用 `showRewardWindow` 和 `onRewardWindowShown` |
| `onRewardClicked()` 的 `checkReward()` 失败 | 调用 `showRewardReject(reason)`，保持窗口打开；`RewardExpired` 时关闭窗口 |
| `onRewardClicked()` 的 `selectReward()` 失败 | 调用 `showRewardReject(reason)`，保持窗口打开；`RewardExpired` 时关闭窗口 |
| `onRewardClicked()` 成功 | 关闭窗口，再调用 `onRewardSelected(rewardId)` |
| `onRewardSkipClicked()` 的 `skipReward()` 失败 | 调用 `showRewardReject(reason)`，保持窗口打开；`RewardExpired` 时关闭窗口 |
| `onRewardSkipClicked()` 成功 | 关闭窗口，再调用 `onRewardSkipped()` |
| `closeRewardWindow()` 且存在鼠标停留奖励 | 先调用 `setHoveredReward(0)` |
| `closeRewardWindow()` 完成 | 清空 `rewards_/hoveredRewardId_`，调用 `hideRewardWindow()`；`inputState_` 在已结束战斗时为 `Finished`，否则为 `Idle`；调用 `refreshInputEnabled()` |
| `updateRewardHover()` 且停留 id 未变化 | 不重复调用 `setHoveredReward()` |

战利品窗口与战斗结束的衔接：

1. 读取 `victory = service_->outcome().victory` 保存到 `battleVictory_`；
2. 设置 `battleFinishedNotified_ = true`、`battleVictory_ = victory`、`inputEnabled_ = false`；
3. 若 `hasActiveDrag()` 则 `cancelDrag()`；随后无条件 `pointerDown_ = false`、`dragging_ = false`、`inputState_ = Finished`；
4. 清除 `selectedActor_`/`hoveredActor_` 并通知 `feedback_`/`events_`；
5. `closeTransientWindows()` 关闭可能打开的牌组/选择/战利品窗口；
6. 调用 `session_->notifyBattleFinished()`（单局层应用 deltas、生成奖励）；
7. 将 `service_ = nullptr`；
8. 若 `victory == true`，调用 `showRewardWindow()`。

`showRewardWindow()` 为私有函数，当前没有公开延迟触发入口；若需要等 `BattleEnded` 动画结束后再弹窗，只能新增公共触发接口，不能依赖 `setMode/update` 同步（`service_` 已置空且 `setMode()` 会重置结束标记）。

---

## 7. 典型流程

### 7.1 地图选择

```
onPointerMove(Mouse) 或 触摸点按前
  → IMapLayoutQuery::hitMapNode(world)
  → 命中变化 → IMapSelectionHandler::onMapNodeHovered(nodeId)

onPointerDown(左键/触摸)
  → handleMapPointerDown(world)
  → handleMapClick(world)
  → IMapLayoutQuery::hitMapNode(world)
  → 命中非 0 → IMapSelectionHandler::onMapNodeClicked(nodeId)
  → 地图层/单局层决定进入战斗/商店/事件
```

Map 模式不要求 `service_` 非空，也不调用 `BattleService`。

### 7.2 拖拽出牌（有目标）

```
1. onPointerDown 命中卡牌
2. onCardPressed(actor, cardUid)
3. service.checkCard(actor, cardUid)
4. options(actor) 找到 PlayCard 选项
5. beginDrag(option)
   → feedback.beginDrag(...)
6. onPointerMove
   → layout.hitEntity(world)
   → feedback.moveDrag(world, hover, legal)
   → 若 legal 且 PlayCard：service.previewCard(actor, uid, hover)
   → feedback.setDragPreview(preview)
7. onPointerUp 且移动超过阈值
   → finishDrag(target)
   → service.check(intent)
   → service.submit(intent)
   → resetInteractionState()/恢复 selectedActor_/refreshInputEnabled()
   → handlePostSubmitStatus()
   → status()==AwaitChoice → showPendingChoice()
   → status()==Finished   → handleBattleFinished()
                           → 读取 outcome().victory 保存到 battleVictory_
                           → session.notifyBattleFinished()
                           → service_=nullptr
                           → victory ? showRewardWindow() : 失败结算
```

### 7.3 点击拿起、再次点击放下

```
第一次 onPointerDown 命中卡牌
  → onCardPressed → beginDrag
  → 进入 CardSelected

第二次 onPointerDown 命中同一张牌/同一药水槽位
  → hasActiveDrag() 为真
  → cancelDrag()
  → feedback.endDrag() + feedback.setDragPreview(nullopt)
  → 回到 Idle

第二次 onPointerDown 命中合法目标（有目标牌）
  → finishDrag(target) → check/submit

第二次 onPointerDown 命中空白（有目标牌）
  → cancelDrag()
```

### 7.4 无目标牌

```
onCardPressed → beginDrag(option{needsTarget=false})
第二次点击真正空白（hitEntity==kNoEntity）或拖出后松手
  → finishDrag(kNoEntity)
  → check(IntentRequest{PlayCard, actor, uid, kNoEntity})
  → submit

第二次点击实体/按钮/其他卡牌/药水
  → cancelDrag()
```

### 7.5 药水

```
onPointerDown 命中药水槽位
  → onPotionPressed(actor, slot)
  → checkPotion(actor, slot)
  → options(actor) 找 UsePotion && itemUid == slot
  → beginDrag(option)
  → finishDrag(target)
  → check/submit
```

药水拖拽不调用 `previewCard()`，`setDragPreview()` 保持 `std::nullopt`。

### 7.6 结束回合

```
onPointerDown 命中结束回合按钮
  → onEndTurnClicked(actor)
  → dragKind_=EndTurn
  → canSubmit(IntentRequest{EndTurn, actor, 0, kNoEntity})
  → commitIntent(req)
  → 若所有角色结束，BattleService 内部执行敌方回合
  → status() 回到 AwaitAction/AwaitChoice/Finished
```

### 7.7 选择请求

```
submit() 后 status()==AwaitChoice（或 bind/setMode/update 的 syncFromService 发现 AwaitChoice）
  → showPendingChoice()
  → service.pendingChoice()
  → feedback.showChoicePrompt(prompt)
  → feedback.setChoiceSelection({})（新弹窗默认未选中）
  → 玩家点击 ChoiceOption_<id> → onChoiceOptionClicked() 更新 choicePicks_
       → 若 choicePicks_ 实际变化：feedback.setChoiceSelection(choicePicks_)
       → 若未变化（id 不存在、已满且 maxPick!=1、maxPick<=0）：不回调
  → 玩家点击 ChoiceConfirmButton → onChoiceConfirm() 校验数量在 [minPick, maxPick]
  → commitChoice(requestId, actor, picks)
  → service.submitChoice(...)
  → 成功 → feedback.setChoiceSelection({}) → hideChoicePrompt() → refreshInputEnabled() → handlePostSubmitStatus()
  → 失败 ChoiceMismatch → feedback.setChoiceSelection({}) → hideChoicePrompt() → 重新 showPendingChoice()（新弹窗再 showChoicePrompt + setChoiceSelection({})）；若状态已离开 AwaitChoice 则 syncFromService()
  → 失败但仍在 AwaitChoice → 保留弹窗与当前选中高亮，不调用 setChoiceSelection()
  → ChoiceCancelButton：minPick==0 提交空选择，否则 handleReject(ChoiceMismatch)
  → 隐藏弹窗的公共路径（closeTransientWindows/resetInteractionState/syncFromService）统一先 setChoiceSelection({}) 再 hideChoicePrompt()
```

`picks` 数量按 `[minPick, maxPick]` 区间校验，并须去重且属于当前候选集。

### 7.8 牌组/牌堆查看与滚轮

```
显示入口
  → 从 view().party[i] 读取 drawPileCount / discardPileCount / exhaustPileCount
  → 点击时记录角色 EntityId 与 PileType（由 IDeckViewData 适配器保存）

点击牌组/牌堆按钮
  → onDeckToggleClicked()
  → 若打开：
       通过 IDeckViewData::getDeckCards() 获取列表
       （适配器内部可按当前角色/页签调用 service.pile(actor, PileType::Draw/Discard/Exhaust)）
       feedback.openDeck(cards)
       events.onDeckToggled(true)
       deckOpen_=true；重置 deckScrollActive_/lastDeckScrollY_
  → 若关闭：feedback.closeDeck()
            events.onDeckToggled(false)
            deckOpen_=false；重置 deckScrollActive_/lastDeckScrollY_

牌堆窗口打开期间
  → 当前交互层实现仅在 onDeckToggleClicked() 打开时调用一次 getDeckCards()
  → 切换角色/页签或战斗推进后的刷新由 IDeckViewData 适配器或渲染层负责
    （可重新提供数据并调用 openDeck；交互层不维护当前角色/页签字段）
  → 仅滚动：复用当前副本，不重复查询
  → 空堆显示空状态；当前交互层未实现角色离开 view().party 的自动检测/关闭，
    需由适配器/渲染层或后续扩展处理
  → 牌堆卡片仅供查看，不能从此窗口发起 PlayCard

牌组/牌堆打开时鼠标滚轮 onWheel
  → layout.hitDeckScrollArea(world)
  → feedback.scrollDeck(deltaY)

牌组/牌堆打开时鼠标左键/触摸滑动 onPointerDown/Move/Up
  → layout.hitDeckScrollArea(world)
  → deckScrollActive_=true、lastDeckScrollY_=world.y
  → onPointerMove → updateDeckScrollByPointer(world)
       → feedback.scrollDeck((lastDeckScrollY_ - world.y) * kTouchScrollScale)
  → onPointerUp → deckScrollActive_=false
```

牌堆展示规则：

- 抽牌堆使用 `PileType::Draw` 的展示顺序，提示“已隐藏抽牌顺序”，不标记下一张牌；
- 弃牌堆使用 `PileType::Discard`，最早弃置的牌在前；
- 消耗牌堆使用 `PileType::Exhaust`，最早进入消耗牌堆的牌在前；
- 同名牌按 `uid` 区分；卡图和名称按 `defId`、`nameKey` 查找，升级标记取 `upgraded`；
- 牌堆查询结果的 `previewBlock/previewDamage` 为 `-1` 时不显示伤害/格挡预览；
- 牌堆窗口打开期间若处于 `AwaitChoice`，关闭/返回后仍回到原选择流程，不结束回合、不回答选择、不取消待选请求；
- 当前交互层通过 `IDeckViewData` 适配器取数据，不直接保存牌堆页签状态；不引用 `battle-pile-query.patch` 或 `src/battle/pile_view.hpp`；
- 牌堆窗口刷新/离队检测当前不是交互层内建能力：`onDeckToggleClicked()` 只在打开时取一次列表，后续刷新与空堆/离队处理由适配器或渲染层负责。

### 7.9 鼠标停留角色查看状态/动作

```
onPointerMove（未拖动）
  → layout.hitEntity(world)
  → 鼠标停留角色变化
  → service.options(actor)
  → feedback.setHoveredActor(actor, options)
  → events.onActorHovered(actor)
```

### 7.10 拒绝处理

```
checkCard/checkPotion/check/submit/submitChoice 返回 accepted=false
  → handleReject(reason)
  → feedback.showReject(reason)
  → events.onIntentRejected(kind, reason)
  → 必要时 refreshInputEnabled()
```

### 7.11 战后战利品选择

```
submit()/submitChoice() 后 status()==Finished（或 syncFromService 发现 Finished）
  → handleBattleFinished()
       → 先读取 outcome().victory 保存到 battleVictory_
       → battleFinishedNotified_=true、battleVictory_=victory、inputEnabled_=false
       → 若 hasActiveDrag() 则 cancelDrag()
       → pointerDown_=false、dragging_=false、inputState_=Finished
       → 清除 selectedActor_/hoveredActor_ 并通知 feedback/events
       → closeTransientWindows()
       → session.notifyBattleFinished()
            → 单局层应用 outcome().deltas
            → 单局层发布领域事件
            → 若胜利，单局层生成待选奖励列表
       → service_=nullptr
  → 若 victory==true：
       showRewardWindow()
         → 检查 battleFinishedNotified_/battleVictory_
         → rewardHandler.getPendingRewards()
         → 列表为空：不弹窗
         → 列表非空：
              rewardOpen_=true、inputState_=RewardOpen、inputEnabled_=false
              feedback.showRewardWindow(rewards)
              events.onRewardWindowShown()

onPointerMove（rewardOpen_）
  → layout.hitReward(world)
  → 鼠标停留变化 → feedback.setHoveredReward(rewardId)

onPointerDown（rewardOpen_，service_ 可为空）
  → 命中战利品项 → onRewardClicked(rewardId)
       → rewardHandler.checkReward(rewardId)
       → 失败：feedback.showRewardReject(reason)，窗口保持打开；RewardExpired 时关闭窗口
       → rewardHandler.selectReward(rewardId)
       → 失败：feedback.showRewardReject(reason)，窗口保持打开；RewardExpired 时关闭窗口
       → 成功：closeRewardWindow()、events.onRewardSelected(rewardId)
  → 命中 RewardSkipButton → onRewardSkipClicked()
       → rewardHandler.skipReward()
       → 失败：feedback.showRewardReject(reason)；RewardExpired 时关闭窗口
       → 成功：closeRewardWindow()、events.onRewardSkipped()

closeRewardWindow()
  → 若 hoveredRewardId_!=0：feedback.setHoveredReward(0)
  → feedback.hideRewardWindow()
  → rewardOpen_=false、rewards_.clear()、hoveredRewardId_=0
  → inputState_=battleFinishedNotified_?Finished:Idle、refreshInputEnabled()
```

### 7.12 初始稳定点同步

```
bind()/setMode(Battle)/update()
  → syncFromService()（仅 mode_==Battle 且 service_!=nullptr）
  → status()==AwaitChoice 且 !choiceOpen_ → showPendingChoice()
  → status()==Finished 且 !battleFinishedNotified_ → handleBattleFinished()
  → status()==AwaitAction 且 choiceOpen_ → 隐藏过期选择弹窗、清空状态、恢复 Idle 并 refreshInputEnabled()
```

### 7.13 离开场景/解绑

```
onExit()/unbind()
  → closeTransientWindows()：关闭牌组/选择/战利品并清理状态
  → 清除选中角色/鼠标停留/地图停留并通知 feedback/events/mapHandler
  → resetInteractionState()
  → cancelDrag() 清空拖动预览
  → inputPerception_->detach() 注销鼠标/触摸监听
  → unbind 额外清空所有跨层指针、mode_=None
  → 之后才允许单局层销毁 BattleService
```

---

## 8. 实现示例与源码基线

原第 8 节的旧版基线代码已整体删除，避免与当前 `battle/QA/*.cpp` 实现重复并产生冲突。实现以以下文件为准（`battle/interaction/` 为同步后的接入目录，内容与 `battle/QA/` 保持一致）：

- `battle/QA/battle_interaction_api.hpp`
- `battle/QA/battle_interaction_internal.hpp`
- `battle/QA/battle_interaction_layer.cpp`
- `battle/QA/battle_interaction_input.cpp`
- `battle/QA/battle_interaction_actions.cpp`
- `battle/QA/battle_interaction_service.cpp`

> 注意：以上仅指 6 个交互层文件与 `battle/interaction/` 保持一致。`battle/QA/` 中附带的 `battle_layer_api.hpp`、`battle_service_api.hpp`、`content_loader.hpp` 可能是旧版，正式接入应以 `battle/integration/include/spire/battle/`（与 `battle/logic/include/spire/battle/` 一致）为准。

### 8.1 接入 include 示例

```cpp
#include "battle_interaction_api.hpp"       // 交互层公共头，位于 battle/QA 或 battle/interaction
#include "spire/battle/battle_service_api.hpp"
#include "spire/battle/battle_layer_api.hpp"
#include "spire/battle/content_loader.hpp"
```

要求：

- 不使用 `battle_content_api.hpp`；
- 正式接入使用真实 Cocos2d-x 头文件；测试桩只用于本地测试；
- 若交互层源码使用扁平 include（`#include "battle_service_api.hpp"` / `"battle_layer_api.hpp"` / `"content_loader.hpp"`），需将 `battle/integration/include/spire/battle` 加入头文件搜索路径，或统一改为 `spire/battle/...` 路径。`battle_interaction_api.hpp` 自身当前使用扁平 include，接入时需保证 `battle_interaction_api.hpp` 所在目录也在搜索路径中。

### 8.2 `setDragPreview()` 最小示例

```cpp
class RendererFeedback : public spire::battle::ui::IBattleUiFeedback {
public:
    /// 更新拖动位置与目标高亮。
    void moveDrag(const cocos2d::Vec2& world,
                  EntityId hoverTarget,
                  bool legal) override {
        // 更新拖动位置与目标高亮
    }

    /// 显示或清除 previewCard() 返回的目标预览。
    /// @param preview 无合法预览或目标离开时为 std::nullopt。
    void setDragPreview(std::optional<BattleCardView> preview) override {
        if (!preview.has_value()) {
            hidePreview();
            return;
        }
        showPreview(*preview);
    }

    // 其余接口按 battle_interaction_api.hpp 注释实现
};
```

### 8.3 实现约束

- `updateDrag()` 仅在 `dragKind_ == ActionKind::PlayCard`、`dragNeedsTarget_` 为真且悬停目标合法时调用 `service_->previewCard()`；
- `previewCard()` 返回 `std::nullopt` 时必须调用 `feedback_->setDragPreview(std::nullopt)`；
- `cancelDrag()`、`endDrag`、`onExit()`、`unbind()` 都必须清除拖动预览；
- 旧版代码中 `dragItemUid_ != 0` 的判断已全部改为 `hasActiveDrag()`，以兼容药水槽位 0；
- Map 模式、战利品窗口允许 `service_ == nullptr`；
- `onAbandonClicked()` 先清理拖动、临时窗口、选中角色和鼠标停留，关闭输入并置 `Idle`，再通知退出请求，最后将 `service_` 置空；
- `submitChoice()` 数量校验使用 `[minPick, maxPick]` 区间。

---

## 9. 函数调用关系总表

| 交互层函数 | 调用的其他层接口 | 调用的交互层函数 | 其他层应完成的动作 |
| --- | --- | --- | --- |
| `init()` | 创建 `BattleInputPerception` | `Impl::init()`、`scheduleUpdate()` | — |
| `bind()` | 保存所有接口指针（含 `rewardHandler_`、可选 `gameFlow_`） | `closeTransientWindows()`、`resetInteractionState()`、`inputPerception_->attach(owner_)`、`refreshInputEnabled()`、`syncFromService()` | — |
| `unbind()` | `feedback_->closeDeck/hideChoicePrompt/hideRewardWindow`、`inputPerception_->detach()` | `cancelDrag()`、`closeTransientWindows()`、`clearActorHover()`、`resetInteractionState()` | 清理牌组/选择弹窗/战利品窗口表现、选中/停留、输入监听；`mode_=None` |
| `setMode()` | 通知 `feedback_`/`events_`/`mapHandler_` | `closeTransientWindows()`、`resetInteractionState()`、`refreshInputEnabled()`、`syncFromService()` | 离开战斗模式时关闭全部临时窗口并清理选中/停留 |
| `onEnter()` | `Impl::attach()` | `inputPerception_->attach(owner_)` | 注册鼠标+触摸监听 |
| `onExit()` | `Impl::detach()`、`feedback_`/`events_`/`mapHandler_` | `closeTransientWindows()`、`resetInteractionState()`、`cancelDrag()` | 注销监听并清理窗口/选中/停留/预览 |
| `update()` | `service_->status()/view()`、`service_->options()`、`feedback_->setHoveredActor()` | `refreshInputEnabled()`、`syncFromService()`、`fetchOptions()` | 先刷新输入与稳定点（`service_ == nullptr` 安全）；仅在 Battle 模式、存在停留角色、无弹窗/牌组/奖励窗口且 `status()==AwaitAction` 时刷新停留面板 |
| `onPointerDown(world, source)` | `layout_->hit*`、`service_->check*`、`feedback_->beginDrag`、`mapLayout_->hitMapNode` | `handleMapPointerDown()`、`handleModalPointerDown()`、`handleDeckPointerDown()`、`handlePendingSelectionPointerDown()`、`handleBattleFirstPointerDown()` | 鼠标/触摸统一按下处理；Map 与战利品窗口不依赖 `service_` |
| `onPointerMove(world, source)` | `layout_->hitEntity/hitReward`、`feedback_->moveDrag/setDragPreview/setHoveredActor/setHoveredReward`、`mapLayout_->hitMapNode` | `updateDrag()`、`updateActorHover()`、`updateMapHover()`、`updateRewardHover()`、`updateDeckScrollByPointer()` | 鼠标移动更新停留；触摸滑动更新拖动/牌组滚动 |
| `onPointerUp(world, source)` | `layout_->hitEntity`（仅需要目标时） | `finishDrag()` | 超过阈值才提交 |
| `onPointerCancel(source)` | 无 | `cancelDrag()` | 清理拖动/滚动/预览 |
| `onWheel(deltaY, world)` | `layout_->hitDeckScrollArea`、`feedback_->scrollDeck` | — | 滚轮滚动牌组窗口 |
| `onCardPressed()` | `service_->checkCard`、`service_->options`、`feedback_->beginDrag` | `fetchOptions()`、`beginDrag()`、`handleReject()` | 高亮合法目标 |
| `onPotionPressed()` | `service_->checkPotion`、`service_->options`、`feedback_->beginDrag` | `fetchOptions()`、`beginDrag()`、`handleReject()` | 高亮合法目标 |
| `updateDrag()` | `layout_->hitEntity`、`service_->previewCard`、`feedback_->moveDrag`、`feedback_->setDragPreview` | — | 更新拖动位置、目标高亮和目标预览 |
| `finishDrag()` | `service_->check`、`service_->submit`、`feedback_->endDrag`、`feedback_->setDragPreview`、`feedback_->setSelectedActor`、`events_->onActorSelected` | `canSubmit()`、`cancelDrag()`、`resetInteractionState()`、`refreshInputEnabled()`、`handlePostSubmitStatus()`、`handleReject()` | 使用 `dragActor_`；无目标牌强制 `kNoEntity`；`service_ == nullptr` 时取消拖动；`canSubmit`/`submit` 失败分支清理后返回，仅成功分支调用 `handlePostSubmitStatus()`；按稳定点同步/恢复选中角色并通知；清除预览 |
| `cancelDrag()` | `feedback_->endDrag`、`feedback_->setDragPreview(nullopt)` | — | 清除拖动预览/高亮及 `dragActor_/dragNeedsTarget_` |
| `onDeckToggleClicked()` | `deckData_->getDeckCards`、`feedback_->openDeck/closeDeck`、`events_->onDeckToggled` | — | 显示/隐藏牌组窗口；适配器内部可调用 `pile()`；无反馈时仍更新状态与事件 |
| `onChoiceConfirm()` | `service_->submitChoice`、`feedback_->hideChoicePrompt` | `commitChoice()`、`handleReject()` | 校验 `[minPick,maxPick]`；隐藏弹窗、继续流程 |
| `onChoiceOptionClicked()` | `feedback_->setChoiceSelection(choicePicks_)`（仅 `choicePicks_` 实际变化时） | — | 更新 `choicePicks_` 并同步候选选中高亮；渲染层按 `ChoiceOption::id` 匹配 `ChoiceOption_<id>` 节点 |
| `onChoiceCancel()` | `service_->submitChoice` 或 `feedback_->showReject` | `commitChoice()`、`handleReject()` | `minPick==0` 提交空选择；否则拒绝反馈 |
| `onAbandonClicked()` | `events_->onBattleExitRequested`、`session_->requestAbandonBattle`、`feedback_->setSelectedActor/endDrag/setDragPreview`、`events_->onActorSelected/onDeckToggled` | `cancelDrag()`、`closeTransientWindows()`、`clearActorHover()` | 单局层销毁 `BattleService`；交互层先清理拖动/窗口/选中/停留，关闭输入并置 `Idle`，再请求放弃，最后将 `service_` 置空 |
| `onPauseClicked()` | `gameFlow_->onPauseRequested`（可选） | — | 当前仅转发 |
| `handlePostSubmitStatus()` | `service_->status`、`service_->pendingChoice`、`service_->outcome` | `showPendingChoice()`、`handleBattleFinished()` | 统一处理提交后的稳定点 |
| `handleBattleFinished()` | `service_->outcome().victory`、`session_->notifyBattleFinished` | `cancelDrag()`（仅活动拖动时）、`clearActorHover()`、`closeTransientWindows()`、`showRewardWindow()` | 先读结果再通知；`pointerDown_/dragging_` 无条件重置；通知后 `service_=nullptr` |
| `syncFromService()` | `service_->status` | `showPendingChoice()`、`handleBattleFinished()`、`refreshInputEnabled()` | 仅 Battle 模式；同步稳定点；`AwaitAction` 清理过期选择弹窗时先 `setChoiceSelection({})` 再 `hideChoicePrompt()` 后刷新输入 |
| `resetInteractionState()` | `feedback_->setChoiceSelection/hideChoicePrompt/hideRewardWindow/setHoveredReward`、`mapHandler_->onMapNodeHovered` | `cancelDrag()`、`clearActorHover()` | 不关闭牌组窗口；`mapHandler_->onMapNodeHovered(0)` 仅当 `mapHandler_` 非空且 `hoveredMapNode_ != 0`；清理选择/战利品窗口与奖励状态、选中/停留、滚动与输入状态 |
| `closeTransientWindows()` | `feedback_->closeDeck/setChoiceSelection/hideChoicePrompt/hideRewardWindow/setHoveredReward`、`events_->onDeckToggled` | — | 统一关闭临时窗口并清理状态；选择弹窗打开时先 `setChoiceSelection({})` 再 `hideChoicePrompt()`；战利品窗口打开且 `hoveredRewardId_ != 0` 时先清除停留 |
| `showRewardWindow()` | `rewardHandler_->getPendingRewards`、`feedback_->showRewardWindow`、`events_->onRewardWindowShown` | — | 检查 `battleFinishedNotified_/battleVictory_`；不访问 `service_`；无反馈时仍更新状态与事件 |
| `updateRewardHover()` | `layout_->hitReward`、`feedback_->setHoveredReward` | — | 更新战利品鼠标停留高亮 |
| `onRewardClicked()` | `rewardHandler_->checkReward/selectReward`、`feedback_->showRewardReject`、`events_->onRewardSelected` | `closeRewardWindow()` | 单局层校验并应用奖励到 Run；`RewardExpired` 时关闭窗口 |
| `onRewardSkipClicked()` | `rewardHandler_->skipReward`、`feedback_->showRewardReject`、`events_->onRewardSkipped` | `closeRewardWindow()` | 单局层清空待选奖励并推进流程；`RewardExpired` 时关闭窗口 |
| `closeRewardWindow()` | `feedback_->setHoveredReward(0)`（若有停留）、`feedback_->hideRewardWindow` | `refreshInputEnabled()` | 隐藏战利品窗口；`inputState_` 在已结束时为 `Finished`，否则 `Idle` |
| `handleReject()` | `feedback_->showReject`、`events_->onIntentRejected` | `refreshInputEnabled()` | 显示拒绝提示；`BattleFinished/WrongPhase` 也会刷新输入状态 |
| `hasActiveDrag()` | — | — | 以 `inputState_` 判断是否已拿起，兼容药水槽位 0 |
| `clearActorHover()` | `feedback_->setHoveredActor`、`events_->onActorHovered` | — | 清除停留角色并通知 |
| `isEndTurnButtonHit()` / `isDeckButtonHit()` / `isAbandonButtonHit()` / `isPauseButtonHit()` / `isRewardSkipButtonHit()` | 按交互层子节点名称和包围盒命中 | — | 渲染层/场景协调器创建对应节点 |

---

## 10. 实现约束与注意事项

1. **线程**：所有鼠标/触摸回调、`update()`、`BattleService` 调用都在 cocos 主线程；不要开子线程直接调用 `BattleService`。
2. **`view()` 生命周期**：`submit()/submitChoice()` 后引用失效；交互层只保存 `uid/EntityId/ActionKind` 等值。
3. **`pollEvents()`**：只由渲染层每帧调用一次，交互层不得调用。
4. **事件顺序**：指针回调里 `submit()` 后，渲染层在下一帧 `tick()` 中通过 `view()/pollEvents()` 补齐表现；不要用动画状态反推逻辑。
5. **输入屏蔽**：`AwaitChoice` 时必须屏蔽卡牌/药水/结束回合输入；`Finished` 后关闭战斗输入；`bind/setMode/update` 通过 `syncFromService()` 同步初始或外部推进的稳定点。
6. **输入归一化**：鼠标左键和单指触摸都经 `BattleInputPerception` 转为 `onPointerDown/Move/Up`；右键/中键、第二根手指在感知模块内忽略；第二根手指当前返回 `true` 以吞噬触摸，避免穿透。
7. **拖动阈值**：按下后移动超过约 6 像素才视为拖动/滑动；未移动则保持“点击拿起”，等待第二次点击。
8. **重复点击**：第二次点击/点按同一张牌/同一药水槽位 = 放下；有目标牌点击合法目标 = 提交、点击空白 = 放下；无目标牌点击真正空白 = 提交 `kNoEntity`，点击实体/按钮/其他牌 = 放下；药水槽位 0 由 `hasActiveDrag()` 状态判断，不依赖 `dragItemUid_ != 0`。
9. **无目标牌**：`dragNeedsTarget_ == false` 时 `finishDrag()` 强制 `target = kNoEntity`；不要传敌人 id。
10. **`checkCard` 与 `check` 分工**：`checkCard` 只判断能否拿起；目标合法性由 `check(intent)` 判断。
11. **`checkPotion`**：`itemUid` 是药水槽位下标，不是 `PotionId`；槽位 0 有效。
12. **选择请求**：`requestId` 与 `actor` 必须原样来自 `pendingChoice()`；当前设计不支持取消选择，`minPick > 0` 时必须选够；当前实现对 `minPick > 0` 的取消调用 `handleReject(ChoiceMismatch)`；`submitChoice()` 的 `picks.size()` 按 `[minPick, maxPick]` 区间校验，并须去重、属于当前候选集。
13. **拒绝处理**：不自动重试；`ChoiceMismatch` 重新拉取 prompt；`ItemNotFound/PotionConsumed/ActorNotFound/ActorDead/ActorEndedTurn/BattleFinished/WrongPhase` 刷新 UI。
14. **`onExit/unbind`**：必须 `inputPerception_->detach()`、取消拖动、通过 `closeTransientWindows()` 关闭牌组/选择/战利品窗口、清理选中/停留状态，避免悬空回调；`unbind()` 还会把 `mode_` 置 `None`。
15. **按钮实现**：固定按钮与选择弹窗通过交互层子节点名称命中（`EndTurnButton`、`DeckButton`、`AbandonButton`、`PauseButton`、`RewardSkipButton`、`ChoiceConfirmButton`、`ChoiceCancelButton`、`ChoiceOption_<id>`），由渲染层或场景协调器创建；节点不存在时对应按钮不可命中。卡牌/角色/药水不要用 `ui::Button`，统一走指针事件命中。
16. **牌组滚动**：鼠标滚轮走 `onWheel()`；鼠标左键在滚动区按下拖动与触摸上下滑动都走 `updateDeckScrollByPointer()`（实现未按 `InputSource` 区分）；两者都调用 `IBattleUiFeedback::scrollDeck(deltaY)`，不依赖 `ui::ScrollView` 的触摸滑动。
17. **生命周期**：`ContentRegistry/EffectLibrary` > `BattleService` > 交互层；`unbind()` 后不得再使用任何依赖指针。
18. **触摸取消**：`onPointerCancel()` 只取消当前拖动/牌组滑动，不提交意图，不改 `selectedActor_`；触摸被禁用时 `handleTouchEnded` 会清理 `activeTouchId_` 且不补发 `onPointerUp`，但 `handleTouchCancelled` 不检查 `touchEnabled_`，仍会补发 `onPointerCancel`。
19. **触摸鼠标停留**：触摸没有 hover；点按可行动角色调用 `onActorSelected()` + `updateActorHover(world)` 显示状态/动作面板，点按敌人/不可行动角色只更新停留面板、不改变选中角色；点按空白清除鼠标停留。
20. **战利品触发时机**：只在 `status()==Finished && outcome().victory==true` 时由 `handleBattleFinished()` 调用 `showRewardWindow()`；失败不弹战利品。
21. **战利品归属**：奖励生成、校验、加入牌组/发放遗物/金币、跳过推进均由单局层完成；交互层只捕获点击并调用 `checkReward/selectReward/skipReward`。
22. **战利品模态**：`rewardOpen_` 期间屏蔽卡牌/药水/结束回合输入，不调用任何 `BattleService` 提交接口；`onPointerDown` 只处理战利品项和跳过按钮；`service_` 在战斗结束后可能为空，战利品窗口不依赖 `service_`。
23. **防重复**：`showRewardWindow()` 用 `rewardOpen_` 防重复弹出；`battleFinishedNotified_` 防重复通知；`battleVictory_` 保存结束前读取的胜利结果。
24. **先读结果再通知**：若单局层在 `notifyBattleFinished()` 中销毁 `BattleService`，交互层必须先读取 `outcome().victory`，再调用通知；当前实现通知后立即将 `service_` 置空。
25. **奖励校验**：`checkReward()` 无副作用，`selectReward()/skipReward()` 可能改变 Run 状态；失败时窗口保持打开并显示 `RewardRejectReason`；`RewardExpired` 时关闭窗口。
26. **清理**：`onExit/unbind/setMode` 通过 `closeTransientWindows()` 关闭牌组/选择/战利品窗口，清空 `rewards_/hoveredRewardId_/choicePrompt_/choicePicks_` 并清理选中/停留；`setMode` 与 `detach` 也会清理选中角色和地图停留。
27. **`bind()` 参数**：支持 9 个参数或第 10 个可选 `IGameFlowHandler*`；第 10 个参数用于暂停扩展，默认 `nullptr`；`bind()` 会清理旧临时状态、重新挂载输入监听并同步稳定点。
28. **选中角色**：`trySelectActor()` 只接受 `view().readyActors` 中的实体；`refreshInputEnabled()` 在 `readyActors` 非空但选中角色不可行动时自动选中第一个可行动角色，在 `readyActors` 为空时关闭输入、清空 `selectedActor_` 并通知 `feedback_->setSelectedActor(kNoEntity)`（不通知 `events_->onActorSelected`）；`finishDrag()` 成功和 `submit()` 被拒绝时都会按当前稳定点同步/恢复选中角色，仅选中值变化时通知 `setSelectedActor/onActorSelected`。
29. **`service_` 生命周期**：`handleBattleFinished()` 通知单局层后、`onAbandonClicked()` 请求放弃后，交互层将 `service_` 置空，之后不再调用 `BattleService`。
30. **战利品延迟弹窗缺口**：`showRewardWindow()` 目前为私有函数，场景协调器无法在演出结束后外部调用；由于 `handleBattleFinished()` 已置空 `service_`，`syncFromService()`/`update()` 不会推进，`setMode()` 又会重置结束标记，延迟弹窗只能通过新增公共触发接口实现。
31. **内容层**：内容定义统一来自 `ContentLoader` / `ContentRegistry` / `battle-content.md`；交互层不定义占位 ID，不引用 `battle_content_api.hpp`。
32. **牌堆查询纯读**：`BattleService::pile(actor, type)` 仅查询，不改变牌序、随机数流或事件队列；交互层不得调用 `pollEvents()` 或通过牌堆查询推进战斗。
33. **牌堆查询范围**：`actor` 使用 `BattleActorView::id`，必须为非零有效角色；任一稳定点均可查询队伍中存在的角色，包括已结束本阶段行动或已倒地的角色；未知角色、无效 `PileType`、空堆返回空数组；手牌仍通过 `BattleActorView::hand` 读取。
34. **牌堆顺序**：抽牌堆按 `(defId, upgraded, uid)` 升序展示，隐藏真实抽牌顺序，不标记下一张牌；弃牌堆/消耗牌堆最早入堆在前；交互层不得自行重排抽牌堆或推测真实抽牌顺序。
35. **牌堆预览字段**：牌堆查询不模拟出牌，`BattleCardView.previewDamage/previewBlock` 均为 `-1`；UI 在 `-1` 时不显示伤害/格挡预览。
36. **牌堆窗口数据来源**：当前交互层通过 `IDeckViewData::getDeckCards()` 获取列表；适配器内部保存当前角色/页签并可调用 `BattleService::pile()`；交互层不得 include 内部 `src/battle/pile_view.hpp`。
37. **牌堆窗口刷新与只读**：当前交互层只在 `onDeckToggleClicked()` 打开窗口时调用一次 `getDeckCards()`；切换角色/牌堆或战斗推进后的刷新由 `IDeckViewData` 适配器或渲染层负责（可重新提供数据并调用 `openDeck`），交互层不维护当前角色/页签字段，也未实现角色离开 `view().party` 的自动检测/关闭；仅滚动时复用现有副本；空堆显示空状态；牌堆卡片仅供查看，不能从此窗口发起 `PlayCard`。
38. **牌堆计数**：只显示张数的界面继续使用 `view().party[i]` 的 `drawPileCount/discardPileCount/exhaustPileCount`；查看牌堆详情再查询牌堆数据，无需单独维护牌堆镜像。
39. **地图模式**：地图模式不调用 `BattleService::pile()`；牌堆窗口只在 Battle 模式打开。
40. **`previewCard` 使用**：仅对需要目标且悬停合法的 `PlayCard` 调用；无效返回 `std::nullopt`；不扣费、不消耗随机数、不清空事件；`cancelDrag/onExit/unbind` 清空预览。
41. **`starCost/xCost`**：`ActionOption` 与 `BattleCardView` 均带 `starCost/xCost`；X 费牌消耗当前剩余能量，星辰费用另计；星辰不足返回 `ForbiddenByRule`；查询成功不预留资源，提交时仍会重新校验。
42. **被动药水**：不可主动使用的药水返回 `ForbiddenByRule`，交互层应按拒绝反馈处理，不自行隐藏或伪造成功。
43. **合作 PvE 边界**：当前范围为合作 PvE；角色归属校验、消息定序和传输由联机模块负责；交互层只负责本地 UI 输入与意图提交，`readyActors` 只表示本地可行动条件。
44. **`tryCreate`**：由单局层使用；交互层不创建、不销毁 `BattleService`；构造失败由单局层显示错误，不进入交互层。

---

## 11. 当前文档缺口与后续扩展

| 缺口 | 影响 | 建议 |
| --- | --- | --- |
| 主界面/角色选择/返回主界面/重开 | 交互层只覆盖战斗与地图 | 由独立菜单层/全局场景流程实现，交互层提供 `IGameFlowHandler` 回调 |
| 内容层资源目录 | 内容接口已由 `ContentLoader` / `ContentRegistry` 提供；宿主仍需准备可访问的 `data/*.json` 目录并处理加载失败 | 维护 `data/*.json` 与 `battle-content.md`；宿主调用 `loadFromDirectory()`，失败时显示 `error` 并保留旧内容 |
| 战后战利品生成与 Run 应用 | 交互层已定义 `IRewardSelectionHandler` 契约，但单局层尚未实现 | 单局层在 `notifyBattleFinished()` 后生成 `RewardView`，实现 `getPendingRewards/checkReward/selectReward/skipReward` |
| 地图数据与分支路线 | 只有地图按钮命中与回调 | 增加 `IMapDataProvider` 提供可选节点与显示数据 |
| 战斗日志 | `pollEvents()` 取走即清空 | 由战斗层或单局层单独记录日志，不能与渲染层争抢 `pollEvents()` |
| 牌堆窗口页签 | 当前由 `IDeckViewData` 适配器保存当前角色/页签；交互层无直接 `pile()` 状态 | 若需交互层直接调用 `pile()`，需新增当前角色/页签字段并扩展 `openDeck` 约定 |
| 卡牌效果描述 | `BattleCardView` 只有 `nameKey`，描述需通过 `ContentRegistry::card(defId)` 的 `description/upgradedDescription` 查询 | 交互/渲染层补充从 `ContentRegistry` 读取描述/数值并处理升级描述为空时回退基础描述；若需视图直接携带描述，可扩展 `BattleCardView` |
| 双人局域网联机 | 文档只有架构说明 | 增加房间/准备/意图同步/断线重连接口；交互层通过意图网关提交 |
| 遗物同触发时机结算规则 | 触发器已存在，规则未文档化 | 战斗层文档明确同优先级多个效果的结算顺序 |
| 暂停 | 只有逻辑不推进的特性 | 已支持通过 `bind()` 可选第 10 个参数注入 `IGameFlowHandler*`，`onPauseClicked()` 调用 `onPauseRequested()`；仍缺暂停遮罩、暂停期间输入门控与恢复入口 |
| 选择弹窗选中态反馈 | 已通过 `IBattleUiFeedback::setChoiceSelection(const std::vector<EntityId>&)` 补齐；交互层在 `showPendingChoice()`、`onChoiceOptionClicked()`、`commitChoice()`、`syncFromService()`、`closeTransientWindows()`、`resetInteractionState()` 中同步 `choicePicks_` | 渲染层按 §6.7.2 实现 `setChoiceSelection()`：按 `ChoiceOption::id` 匹配 `ChoiceOption_<id>` 节点并更新高亮；`hideChoicePrompt()` 清空兜底；空数组清除全部高亮 |
| 战利品延迟弹窗 | `showRewardWindow()` 私有且只由 `handleBattleFinished()` 调用 | 增加公共触发接口（如 `showPendingRewardWindow()`）；`service_` 已置空，不能依赖 `setMode/update` 同步 |
| 固定按钮节点约定 | 交互层不创建按钮节点，依赖渲染层/场景协调器按名称创建；节点缺失时按钮不可命中 | 在场景装配阶段创建约定子节点，或后续提供布局查询接口 |
| `setDragPreview` 实现同步 | `IBattleUiFeedback::setDragPreview()` 已同步到交互层公共头与实现；渲染层仍需实现预览显示/清除 | 渲染层按接口注释实现 `setDragPreview()`，无预览时隐藏旧预览 |

---

## 12. 接入检查表

- [ ] `BattleInputPerception` 注册 `EventListenerMouse` 的 down/move/up/scroll 与 `EventListenerTouchOneByOne` 的 began/moved/ended/cancelled；`attach()` 保存 `owner->getEventDispatcher()`，`detach()` 优先使用该分发器并在为空时回退 `Director`；
- [ ] 鼠标只处理左键；触摸只接受第一根手指；右键/中键/多指忽略；
- [ ] 触摸点击与鼠标点击共用 `onPointerDown/Up`，触摸滑动与鼠标拖动共用 `onPointerMove/Up`；
- [ ] 鼠标左键在牌组滚动区拖动与触摸滑动牌组窗口均通过 `updateDeckScrollByPointer()` 调用 `scrollDeck()`，与鼠标滚轮方向一致；
- [ ] 触摸取消走 `onPointerCancel()`，取消拖动/滚动且不提交意图；触摸被禁用时 `onPointerUp` 不补发，但 `onPointerCancel` 仍会发出；
- [ ] `onEnter()` attach 感知模块，`onExit()` detach；
- [ ] `bind()` 只保存非拥有指针（支持 9 参数或可选第 10 个 `IGameFlowHandler*`），清理旧临时状态/选中/停留并同步稳定点；
- [ ] `unbind()` 清理状态、关闭临时窗口、注销输入监听并将 `mode_` 置 `None`；
- [ ] 每次提交后重新 `refreshInputEnabled()`，并通过 `handlePostSubmitStatus()` 处理稳定点；
- [ ] `bind/setMode/update` 通过 `syncFromService()` 覆盖初始/外部 `AwaitChoice/Finished`；
- [ ] `AwaitChoice` 时只处理选择弹窗，屏蔽其他输入；选择弹窗通过 `ChoiceOption_<id>`/确认/取消节点命中；
- [ ] 卡牌：`checkCard` → `check` → `submit`；拖动悬停合法目标时调用 `previewCard` 并更新 `setDragPreview`；
- [ ] 药水：`checkPotion` → `check` → `submit`；
- [ ] 无目标牌使用 `kNoEntity`；第二次点击仅真正空白提交，点击实体/按钮/其他牌取消；
- [ ] 药水槽位 0 通过 `hasActiveDrag()` 判断，不依赖 `dragItemUid_ != 0`；
- [ ] 不保存 `view()` 引用；
- [ ] 不调用 `pollEvents()`；
- [ ] 不应用 `outcome.deltas`；
- [ ] 牌组滚轮只在牌组打开且命中滚动区域时转发；
- [ ] 拒绝操作不消耗能量/卡牌，并给出 `RejectReason` 反馈；`ForbiddenByRule` 覆盖星辰不足、被动药水、禁打规则；
- [ ] 地图模式不调用战斗 API，且 `onPointerDown/onPointerMove` 在 Map 模式不要求 `service_` 非空；
- [ ] 战利品仅在 `Finished && outcome().victory` 时由 `handleBattleFinished()` 触发；
- [ ] `handleBattleFinished()` 先读 `outcome().victory` 再 `notifyBattleFinished()`，仅在有活动拖动时 `cancelDrag()`，并始终重置 `pointerDown_/dragging_`，通知后将 `service_` 置空；`battleFinishedNotified_` 防重复；
- [ ] `onAbandonClicked()` 先取消拖动、关闭临时窗口、清理选中/停留，关闭输入并置 `Idle`，再通知退出请求并将 `service_` 置空；
- [ ] `showRewardWindow()` 检查 `battleFinishedNotified_/battleVictory_`，不访问 `service_`；
- [ ] 战利品窗口打开期间屏蔽战斗输入，不调用 `BattleService` 提交；
- [ ] 战利品选择先 `checkReward` 再 `selectReward`，跳过走 `skipReward`；`RewardExpired` 时关闭窗口；
- [ ] `selectReward/skipReward` 成功后才关闭窗口并通知 `IInteractionEventSink`；
- [ ] `unbind/onExit/setMode` 通过 `closeTransientWindows()` 清理牌组/选择/战利品窗口与本地状态，并通知选中/停留清理；
- [ ] 单局层负责奖励生成、校验、加入牌组/发放奖励与推进流程；
- [ ] 固定按钮/选择节点名称符合约定并在交互层下创建，否则对应按钮不可命中；
- [ ] 内容定义通过 `ContentLoader` / `ContentRegistry` / `battle-content.md` 查询，交互层不直接修改内容目录；
- [ ] 交互层不引用 `battle_content_api.hpp`、不定义占位 ID；
- [ ] 内容生命周期长于所有使用它的层，非法 id 按内容层约定处理；
- [ ] 牌堆计数从 `view().party[i]` 的 `drawPileCount/discardPileCount/exhaustPileCount` 读取；牌堆详情通过 `BattleService::pile(actor, PileType)` 获取独立副本（可由 `IDeckViewData` 适配器内部调用）；
- [ ] 牌堆查询使用 `BattleActorView::id` 作为 actor；任一稳定点可查询队伍中存在角色（含已结束/已倒地）；未知角色/无效 `PileType`/空堆返回空数组；
- [ ] 抽牌堆按 `(defId, upgraded, uid)` 升序展示且隐藏真实抽牌顺序；弃牌堆/消耗牌堆最早入堆在前；
- [ ] 牌堆查询结果 `previewDamage/previewBlock == -1` 时不显示伤害/格挡预览；
- [ ] 牌堆窗口只读，不能发起 `PlayCard`；当前交互层仅打开时取一次列表，页签/战斗推进后的刷新与离队检测由适配器/渲染层负责；不 include 内部 `src/battle/pile_view.hpp`；
- [ ] 地图模式不调用 `BattleService::pile()`；牌堆查询不改变牌序、随机数流或事件队列；
- [ ] `submitChoice()` 的 `picks.size()` 在 `[minPick, maxPick]` 区间内，且 `picks` 去重、属于当前候选集；
- [ ] `ActionOption` / `BattleCardView` 的 `starCost/xCost` 已展示；X 费牌和星辰费用规则按战斗层返回处理；
- [ ] `IBattleUiFeedback::setDragPreview()` 已声明并在渲染层实现显示/清除；
- [ ] `IBattleUiFeedback::setChoiceSelection()` 已声明并在渲染层实现：按 `ChoiceOption::id` 更新 `ChoiceOption_<id>` 高亮，空数组清除全部高亮，`hideChoicePrompt()` 清理选中态兜底；
- [ ] 交互层在 `showPendingChoice()` 成功打开弹窗后调用 `setChoiceSelection({})`；在 `onChoiceOptionClicked()` 实际改变 `choicePicks_` 后调用 `setChoiceSelection(choicePicks_)`；关闭选择弹窗的统一路径先 `setChoiceSelection({})` 再 `hideChoicePrompt()`。

---

## 13. 当前实现基线与文档修订

### 13.1 对外 API 增量

1. `BattleInteractionLayer::bind()` 第 10 个参数为可选 `IGameFlowHandler* gameFlow = nullptr`；原 9 参数调用保持兼容；
2. 公共头固定按钮与选择弹窗子节点命名约定：`EndTurnButton`、`DeckButton`、`AbandonButton`、`PauseButton`、`RewardSkipButton`、`ChoiceConfirmButton`、`ChoiceCancelButton`、`ChoiceOption_<id>`；
3. 公共头包含 `IMapDataProvider` 声明（预留，当前交互层未持有）；
4. `IBattleUiFeedback` 已包含 `setDragPreview(std::optional<BattleCardView> preview)`，用于显示 `previewCard()` 结果；
5. 内容接口不再使用独立 `battle_content_api.hpp` / `IContentCatalog` / 占位 ID；统一使用 `ContentLoader` / `ContentRegistry` / `battle-content.md`；
6. `IBattleUiFeedback` 新增 `setChoiceSelection(const std::vector<EntityId>& selectedOptionIds)`，用于同步选择弹窗候选选中态；渲染层必须补齐实现。

### 13.2 内部状态与函数增量

`Impl` 与输入感知模块已有/需保持：

- `~Impl()`：析构时确保 `inputPerception_->detach()`；
- `BattleInputPerception` 持有 `dispatcher_`：注册监听时保存的非拥有 `cocos2d::EventDispatcher*`，用于 `detach()` 时准确注销监听（不属于 `Impl`）；
- `dragActor_`、`dragNeedsTarget_`：记录拖动发起角色与是否需要目标；
- `dragging_`：记录是否超过拖动阈值；
- `choicePicks_`：记录选择弹窗内已选候选；
- `battleFinishedNotified_`、`battleVictory_`：防重复通知并保存结束前读取的胜利结果；
- `gameFlow_`：暂停扩展回调，非拥有；
- `handleChoicePointerDown()`、`onChoiceOptionClicked()`：选择弹窗候选/确认/取消点击处理；
- `setChoiceSelection()` 同步：`showPendingChoice()` 打开/刷新弹窗后传空数组；`onChoiceOptionClicked()` 实际改变 `choicePicks_` 后传 `choicePicks_` 副本；`commitChoice()`、`syncFromService()`、`closeTransientWindows()`、`resetInteractionState()` 关闭/隐藏弹窗前先传空数组；
- `syncFromService()`：在 `bind/setMode/update` 中同步 `AwaitChoice/Finished/AwaitAction`；
- `closeTransientWindows()`：统一关闭牌组/选择/战利品窗口并清理状态；
- `hasActiveDrag()` 与按钮命中辅助函数：`isEndTurnButtonHit()`、`isDeckButtonHit()`、`isAbandonButtonHit()`、`isPauseButtonHit()`、`isRewardSkipButtonHit()`。

### 13.3 行为修订与影响

1. **`service_` 生命周期**：`handleBattleFinished()` 在 `notifyBattleFinished()` 后、`onAbandonClicked()` 在 `requestAbandonBattle()` 后将 `service_` 置空；`handleBattleFinished()` 仅在存在活动拖动时 `cancelDrag()`，并始终重置 `pointerDown_/dragging_`；`onAbandonClicked()` 在此之前还会取消活动拖动、关闭临时窗口、清理选中/停留并关闭输入置 `Idle`；之后交互层不再调用 `BattleService`；
2. **战利品守卫**：`showRewardWindow()` 检查 `battleFinishedNotified_ && battleVictory_`，不访问 `service_`；`RewardExpired` 时显示拒绝并关闭窗口；
3. **初始状态同步**：`bind()`、`setMode()`、`update()` 调用 `syncFromService()`；仅 `mode_ == Battle` 时执行；
4. **输入编排顺序**：`onPointerDown()` 先处理 Map、奖励/选择弹窗、牌组，再检查 `service_`/`inputEnabled_`；Map 与战利品窗口不依赖 `service_` 非空；
5. **选中角色**：`trySelectActor()` 只接受 `view().readyActors` 中的实体；`refreshInputEnabled()` 在 `readyActors` 非空但选中角色不可行动时自动选中第一个可行动角色，在 `readyActors` 为空时关闭输入、清空 `selectedActor_` 并通知 `feedback_->setSelectedActor(kNoEntity)`（不调用 `events_->onActorSelected`）；`finishDrag()` 在提交成功/失败后按稳定点恢复或同步 `selectedActor_`，仅在选中值变化时通知 `setSelectedActor/onActorSelected`，`Finished` 时恢复提交前展示值由结束流程统一清理；
6. **无目标牌与药水槽位 0**：`hasActiveDrag()` 用 `inputState_` 判断是否已拿起，兼容药水槽位 0；无目标牌只有点击真正空白（或拖出松手）才 `finishDrag(kNoEntity)`，点击实体/按钮/其他牌会取消；
7. **拖动提交与预览**：`finishDrag()` 使用 `dragActor_`，`service_ == nullptr` 时调用 `cancelDrag()`；提交失败时保留 `dragKind_` 供 `handleReject()` 使用并在之后恢复为 `EndTurn`；`updateDrag()` 在需要目标且悬停合法时调用 `previewCard()` 并更新 `setDragPreview()`；取消/结束/退出时清空预览；
8. **选择请求**：`showPendingChoice()` 先取消活动拖动，状态不符或 `pendingChoice()` 无值时关闭并清空旧弹窗；有提示时清空 `choicePicks_` 并关闭输入；`onChoiceConfirm()` 校验数量在 `[minPick, maxPick]`；`onChoiceCancel()` 在 `minPick > 0` 时调用 `handleReject(ChoiceMismatch)`；`commitChoice()` 处理 `ChoiceMismatch` 重新拉取、状态离开 `AwaitChoice` 的清理，并在成功/失败清理时清空 `choicePrompt_`；候选选中态通过 `IBattleUiFeedback::setChoiceSelection()` 同步：`showPendingChoice()` 打开新弹窗后传空数组，`onChoiceOptionClicked()` 实际改变 `choicePicks_` 后传 `choicePicks_` 副本，关闭/隐藏弹窗前传空数组；
9. **`submitChoice` 区间校验**：数量校验为 `picks.size() < minPick || picks.size() > maxPick` 时拒绝；同时校验请求号、角色、候选范围和去重；
10. **拒绝处理**：`handleReject()` 的刷新列表包含 `BattleFinished/WrongPhase/ActorNotFound/ActorDead/ActorEndedTurn/ItemNotFound/PotionConsumed`；星辰不足、被动药水、禁打规则归入 `ForbiddenByRule`；
11. **生命周期清理**：`detach()`、`unbind()`、`setMode()` 统一调用 `closeTransientWindows()` 并清理选中/停留/地图停留；`unbind()` 注销输入监听、将 `mode_` 置 `None`；`bind()` 会重新挂载输入监听并重置状态；`resetInteractionState()` 会关闭已打开的选择/战利品窗口并清空奖励状态，但不关闭牌组窗口；
12. **`update()` 停留刷新**：先调用 `refreshInputEnabled()`/`syncFromService()`（`service_ == nullptr` 安全），仅在 Battle 模式、存在停留角色、`status()==AwaitAction` 且未打开奖励/选择/牌组窗口时刷新鼠标停留面板；
13. **输入感知**：`attach()` 保存 `owner->getEventDispatcher()`，分发器为空时直接返回；`detach()` 优先使用保存的 `dispatcher_`，为空时回退 `Director`，随后清空监听器/分发器与 `activeTouchId_`；第二根手指返回 `true` 以吞噬触摸，避免穿透；触摸结束时先清 `activeTouchId_` 再判断 `touchEnabled_`，触摸被禁用时不会补发 `onPointerUp`，但 `handleTouchCancelled` 不检查 `touchEnabled_`，仍会补发 `onPointerCancel`；
14. **内容目录**：不再使用占位内容 API；内容加载与查询统一走 `ContentLoader` / `ContentRegistry` / `battle-content.md`；
15. **牌堆查询基线**：`PileType` 与 `BattleService::pile()` 已内置于 `spire_battle.lib`，无需 `battle-pile-query.patch`，不存在 `src/battle/pile_view.hpp`；交互层通过 `IDeckViewData` 适配器使用。

### 13.4 其他层接入影响

- **场景协调器**：在交互层下创建约定名称的按钮/选择节点；`bind()` 可传 9 参数或额外传 `IGameFlowHandler*`；
- **渲染层**：`IBattleLayoutQuery` 接口未变；`IBattleUiFeedback` 已包含 `setDragPreview()`，渲染层需实现显示/清除；`IBattleUiFeedback` 新增 `setChoiceSelection()`，渲染层需按 §6.7.2 实现候选选中高亮，并在 `hideChoicePrompt()` 中清理选中态；
- **单局层**：`notifyBattleFinished()`/`requestAbandonBattle()` 可在交互层置空 `service_` 后安全销毁 `BattleService`；仍需在 `notifyBattleFinished()` 中应用 `outcome().deltas` 并生成奖励；
- **全局层**：`IInteractionEventSink` 接口未变；`onDeckToggled(false)` 现在也会在 `closeTransientWindows()` 强制关闭牌组时触发；
- **内容层**：使用 `ContentLoader` 加载 `data/*.json`，使用 `ContentRegistry` 查询；不再实现 `IContentCatalog` / 占位 ID。

### 13.5 仍未解决/需后续扩展

- 暂停：只转发 `onPauseRequested()`，缺少暂停期间输入门控和恢复入口；
- 战利品延迟弹窗：`showRewardWindow()` 仍为私有，无公共延迟触发接口；
- 固定按钮节点：交互层不创建节点，依赖外部按名称注入；
- 牌堆窗口直接调用 `pile()`：当前通过 `IDeckViewData` 适配器间接使用，若改为交互层直接调用需扩展状态与 `openDeck` 约定。
