# 交互层设计说明（cocos2d-x 3.17 · 鼠标与触摸交互）

> 当前实现以 [QA 交互接口](../src/battle/interaction/battle_interaction_api.hpp) 为准。单人和联机都由 [CombatScene](../src/battle/interaction/scenes/CombatScene.cpp) 装配。房间奖励与地图选路交由 [单局交互](../src/run/interaction/) 处理。

> 适用项目：Slay the Tower（杀戮尖塔类卡牌冒险）
> 交互层版本：v1
> 输入范围：鼠标左键点击/拖动/滚轮，以及单指触摸点击/滑动；不处理键盘、右键、中键、横向滚轮、多指手势。
> 相关文档：[battle_service_api.hpp](../compat/include/battle_service_api.hpp)、[九层接入说明](INTEGRATION-CHECKLIST.md)、[battle-layer-behavior-guide.md](battle-layer-behavior-guide.md)

---

## 0. 名词解释

为避免跨层沟通歧义，本文统一使用以下名称：

| 名词 | 含义 |
| --- | --- |
| 交互层 | 负责接收玩家鼠标/触摸输入、维护界面交互状态、把玩家操作提交给战斗层或其他层的模块；本文的主角。 |
| 战斗层 | 通过 `BattleService` 对外提供战斗规则、卡牌结算、回合推进、事件队列的模块。 |
| 单局层 | 负责一局冒险流程的模块：创建/销毁 `BattleService`、构建战斗快照、应用战斗结果、生成战后奖励、推进地图。 |
| 渲染层 | 负责绘制战斗画面、卡牌、角色、动画、音效和交互视觉反馈的模块；自己调用 cocos2d-x 引擎。 |
| 全局层 | 负责主界面、成就、统计、引导、设置等跨局功能的模块；不接触 `BattleService`。 |
| 地图层 | 负责地图节点、路线、节点按钮显示与命中的模块。 |
| 战斗服务（`BattleService`） | 战斗层唯一对外门面；交互层通过它查询状态、校验操作、提交意图。 |
| 战斗视图（`BattleView`） | `BattleService::view()` 返回的只读数据，包含轮数、队伍、敌人、可行动角色等；提交后旧引用失效，不能长期保存。 |
| 稳定点（`ServiceStatus`） | 战斗服务停下来的状态：`AwaitAction`（等待角色行动）、`AwaitChoice`（等待回答选择）、`Finished`（战斗结束）。交互层只在稳定点操作。 |
| 动作选项（`ActionOption`） | `BattleService::options(actor)` 返回的一项合法动作，包含动作种类、卡牌/药水 id、是否需要目标、合法目标列表。 |
| 意图（`IntentRequest`） | 交互层准备提交给战斗服务的一次操作：出牌、喝药或结束回合。 |
| 意图结果（`IntentResult`） | `check*/submit` 的返回值，包含 `accepted`（是否通过）和 `reason`（拒绝原因）。 |
| 拒绝原因（`RejectReason`） | 操作被拒绝的原因，例如能量不足、目标非法、牌不在手中。 |
| 选中角色 | 玩家明确点选、准备用其手牌/能量行动的角色；保存在 `selectedActor_`，用于组 `IntentRequest.actor`。 |
| 鼠标停留角色（hover） | 鼠标指针移到某个角色/敌人身上但未点击；只用于显示该角色状态和可行动作，不改变选中角色。触摸没有鼠标停留，改为点按角色显示。 |
| 点击拿起 / 再次点击放下 | 第一次点击卡牌或药水后进入“已拿起”状态；第二次点击同一项则取消，点击合法目标则提交，点击空白则取消。 |
| 拖动 | 按下后移动超过阈值（约 6 像素）再松开；拖动卡牌到目标上提交，拖动牌组窗口内容则滚动。 |
| 选择请求（`ChoicePrompt`） | 战斗效果要求玩家选择若干卡牌/目标时，`BattleService` 停在 `AwaitChoice` 并给出的选择提示。 |
| 牌组窗口 | 点击牌组按钮后打开的窗口，显示当前牌组卡牌；支持鼠标滚轮和触摸上下滑动滚动。 |
| 战利品窗口 | 战斗胜利后弹出的奖励选择窗口；交互层负责捕获点击，单局层负责奖励内容与入牌组。 |
| 非拥有指针 | 只借用对象、不负责创建和销毁的指针；调用方必须保证对象生命周期长于使用者。 |
| 跨层接口 | 交互层要求其他层实现的抽象类（纯虚函数集合），用于在不知道对方实现细节的情况下调用对方。 |
| 绑定 / 解绑（`bind/unbind`） | 交互层通过 `bind()` 保存其他层提供的非拥有接口指针；通过 `unbind()` 清空指针和本地状态。 |
| 输入感知模块 | 把鼠标左键/单指触摸原始事件统一转换成“指针按下/移动/抬起/取消/滚轮”的模块，本文为 `BattleInputPerception`。 |
| 地图节点 | 地图上的一个可选房间/事件按钮，由地图层提供命中查询和点击回调。 |
| 渲染反馈 | 交互层通知渲染层显示的表现，例如角色状态面板、拖动预览、目标高亮、拒绝提示、牌组窗口、战利品窗口。 |
| 内容目录（`IContentCatalog`） | 内容层提供的只读查询接口，用于按 id 查询角色定义、卡牌定义、卡牌分类和卡牌效果。 |
| 角色定义（`CharacterDefView`） | 一个可玩角色的静态数据：名称 key、生命上限、初始牌组、初始遗物、专属机制说明等。 |
| 卡牌定义（`CardDefView`） | 一张卡牌的静态数据：所属角色、分类、类型、目标类型、稀有度、费用、名称/描述 key、效果参数。 |
| 通用卡牌 | `CardCategory::General`，不绑定具体角色、所有角色都可获得的卡牌。 |
| 角色专属卡牌 | `CardCategory::CharacterSpecific`，通过 `owner` 字段绑定到某个角色。 |
| 特殊卡牌 | `CardCategory::Special`，事件/诅咒/任务等特殊来源卡牌，不进入常规角色卡池。 |
| 卡牌效果项（`CardEffectView`） | 卡牌上的一条效果参数：效果标签 `tag` 与参数 `a/b/status/aux`，供战斗层执行或内容校验；交互层/渲染层只读展示。 |

---

## 1. 文档目的

本文只描述**交互层**：

1. 交互层负责什么、不负责什么；
2. 交互层需要 cocos2d-x 3.17 的哪些能力；
3. 交互层需要其他层提供哪些接口，接口的格式、调用时机与实现要求；
4. 交互层内部有哪些函数、每个函数做什么、调用哪些其他函数；
5. 文件如何组织：单头文件 + 多 cpp 源文件；
6. 给出可落地的交互层代码示例。

其他层可以自行调用 cocos2d-x 引擎完成渲染、场景切换、动画和网络，因此本文**不定义渲染/引擎包装接口**；只定义当前战斗层文档没有覆盖、交互层又必须依赖的跨层契约。

---

## 2. 交互层职责与边界

### 2.1 交互层负责

- 外部地图选择按钮：鼠标停留高亮、点击/触摸点击选择地图节点；
- 战斗内输入事件：鼠标左键或单指触摸的点击/拖动、药水、结束回合、牌组查看、选择弹窗、放弃战斗；
- 触摸感知模块：把触摸点击映射为鼠标点击，把触摸滑动映射为鼠标拖动；牌组窗口内触摸上下滑动映射为滚轮滚动；
- 战后战利品窗口：战斗胜利后进入战利品选择状态，捕获奖励卡/跳过按钮点击，并提交给单局层；
- 鼠标停留在角色上时，读取 `view()` 与 `options(actor)`，通知其他层显示角色状态与可行动作；
- 维护本地交互状态：当前模式、选中角色、鼠标停留角色、选中卡牌/药水、拖动状态、牌组窗口开关、选择请求缓存、战利品窗口开关；
- 调用 `BattleService` 的：
  - `status()`、`view()`、`options(actor)`；
  - `checkCard()`、`checkPotion()`、`check()`；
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
- 不创建/销毁 `BattleService`，只使用非拥有指针；
- 不处理键盘、右键、中键、滚轮横向滚动、多指手势。

### 2.3 与其他层的边界

```
地图层/单局层 ──地图按钮布局/选择回调──▶ 交互层
渲染层        ──布局查询/交互反馈──────▶ 交互层
战斗层        ──BattleService──────────▶ 交互层
单局层        ──流程回调/牌组数据/战利品数据与选择回调──▶ 交互层
全局层        ◀──UI 级交互事件────────── 交互层

交互层 ──check*/submit/choice──▶ BattleService
交互层 ──checkReward/selectReward/skipReward──▶ 单局层
渲染层 ──view()/pollEvents()───▶ BattleService
单局层 ──outcome()/deltas──────▶ BattleService
全局层 ──订阅单局层领域事件────▶ 不接触 BattleService
```

---

## 3. cocos2d-x 3.17 引擎功能清单

| 用途 | 引擎能力 | 说明 |
| --- | --- | --- |
| 交互层节点 | `cocos2d::Layer` / `Node` | 交互层继承 `Layer`，可挂载自己的交互 UI |
| 鼠标事件 | `EventListenerMouse` | 注册 `onMouseDown / onMouseMove / onMouseUp / onMouseScroll`，再归一化为指针事件 |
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
| 延迟/节流 | `scheduleOnce()` / `Scheduler` | 可选，用于点击提示或防止连点 |
| 简单 UI | `Label` / `Sprite` / `ui::Layout` / `ui::Button` | 交互层自己的提示、弹窗、固定按钮 |
| 轻量动画 | `MoveTo` / `ScaleTo` / `FadeTo` / `Sequence` | 仅做交互反馈；战斗演出归渲染层 |
| 资源与本地化 | `FileUtils`、`Label`、本地化 key 查表 | 交互层不硬编码中文文本 |

> 注意：`ui::Button` 内部走触摸事件（桌面端由 GLView 转换鼠标事件）。如果项目要求统一输入感知，固定按钮也应通过 `BattleInputPerception` 的指针事件命中测试；卡牌、角色、药水不使用 `ui::Button`。

### 3.1 输入感知模块 `BattleInputPerception`

**目的**：把鼠标左键与单指触摸归一化为同一套指针事件，使交互层其余逻辑完全不变：
- 鼠标左键按下/抬起 = 触摸点击（按下到抬起位移不超过阈值）；
- 鼠标左键按下+移动+抬起 = 触摸滑动（位移超过阈值）；
- 鼠标滚轮 = 牌组窗口内触摸上下滑动；
- 触摸取消 = 取消当前拖动/滚动。

```cpp
namespace spire::battle::ui {

/// 输入来源。
enum class InputSource : std::uint8_t {
    Mouse,  ///< 鼠标左键。
    Touch,  ///< 单指触摸。
};

/// 统一指针事件处理器，由交互层实现。
/// 鼠标左键和触摸都转换成同一套按下/移动/抬起/取消事件；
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
    /// @note 触摸被系统打断时触发；鼠标一般不会触发；
    ///       交互层应取消当前拖动/牌组滑动。
    virtual void onPointerCancel(InputSource source) = 0;

    /// 鼠标滚轮。
    /// @param deltaY 滚轮增量，来自 EventMouse::getScrollY()；
    ///               正数向上，负数向下。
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
    /// @note 应在交互层 onEnter() 调用；重复 attach 应先 detach。
    void attach(cocos2d::Node* owner);

    /// 注销鼠标与触摸监听。
    /// @note 应在交互层 onExit() 调用；不销毁 handler。
    void detach();

    /// 是否允许鼠标输入。
    /// @param enabled true 开启，false 忽略鼠标事件。
    virtual void setMouseEnabled(bool enabled);

    /// 是否允许触摸输入。
    /// @param enabled true 开启，false 忽略触摸事件。
    virtual void setTouchEnabled(bool enabled);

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
    int activeTouchId_{-1};                                  ///< 当前活动手指 id，-1 表示无。
    bool mouseEnabled_{true};                                ///< 是否启用鼠标输入。
    bool touchEnabled_{true};                                ///< 是否启用触摸输入。
};

}  // namespace spire::battle::ui
```

### 3.2 鼠标与触摸映射规则

| 交互语义 | 鼠标 | 触摸 | 归一化事件 |
| --- | --- | --- | --- |
| 点击/选择 | 左键按下+抬起，位移 ≤ 阈值 | 单指按下+抬起，位移 ≤ 阈值 | `onPointerDown` → `onPointerUp`（未进入拖动） |
| 拖动/出牌 | 左键按下+移动 > 阈值+抬起 | 单指按下+滑动 > 阈值+抬起 | `onPointerDown` → `onPointerMove` → `onPointerUp` |
| 鼠标停留角色 | 未按键移动 | 无鼠标停留；点按角色显示状态/动作 | `onPointerMove(Mouse)` / 点按角色 |
| 牌组滚动 | 滚轮 | 牌组窗口内单指上下滑动 | `onWheel` / `onPointerMove` 触发 `scrollDeck` |
| 取消 | 无 | `onTouchCancelled` | `onPointerCancel` |
| 右键/中键/多指 | 忽略 | 忽略第二根手指 | 不产生事件 |

**阈值约定**：

- 点击与拖动共用同一阈值 `kDragThreshold`（约 6 像素/逻辑点）；
- 按下后移动距离 ≤ 阈值再抬起 = 点击；
- 按下后移动距离 > 阈值 = 滑动/拖动；
- 触摸双击不特殊处理，按两次普通点击处理（例如点击拿起、再次点击放下）。

### 3.3 文件组织：单头文件 + 多 cpp 源文件

为方便其他层调用，交互层对外只提供一个头文件 `battle_interaction_api.hpp`；所有函数实现放到 `.cpp`，其他层不需要看到私有状态和输入感知模块。

```text
src/battle/interaction/
├── battle_interaction_api.hpp        // 交互层唯一对外头文件：其他层只 include 这个
├── battle_interaction_internal.hpp   // 仅交互层 .cpp 使用：InputSource/InputState/Impl 声明
├── battle_interaction_layer.cpp      // BattleInteractionLayer 公共方法转发到 Impl
├── battle_interaction_input.cpp      // 输入感知模块 + 指针事件入口/编排/地图/牌组滚动
├── battle_interaction_actions.cpp    // 卡牌/药水/按钮/选择请求/战利品/拖动等动作
└── battle_interaction_service.cpp    // BattleService 适配/提交/状态分发/拒绝处理

src/shared/content/
├── battle_content_api.hpp            // 角色与卡牌内容目录的唯一对外头文件（只读查询）
└── battle_content.cpp                // 旧占位内容目录。正式数据由 ContentLoader 加载
```

`battle_content_api.hpp` 是独立的内容目录头文件，不属于交互层内部实现；交互层、渲染层、单局层、全局层都可以只读 include 它，用来查询角色与卡牌效果。

#### 3.3.1 `battle_interaction_api.hpp`（唯一对外头文件）

包含：

1. 战利品相关数据结构：`RewardKind`、`RewardView`、`RewardRejectReason`、`RewardResult`；以及 `InteractionMode`；
2. 其他层需要实现的接口：`IBattleLayoutQuery`、`IBattleUiFeedback`、`IDeckViewData`、`IBattleSessionFlow`、`IRewardSelectionHandler`、`IMapLayoutQuery`、`IMapSelectionHandler`、`IInteractionEventSink`、`IGameFlowHandler`；
3. 交互层公共类 `BattleInteractionLayer` 的公共声明（只暴露 `init/bind/unbind/setMode/onEnter/onExit/update`）；
4. 所有接口函数的详细注释。

其他层只需要：

```cpp
#include "src/battle/interaction/battle_interaction_api.hpp"
```

即可看到“我要实现哪些接口”和“我怎么通过 `bind()` 交给交互层”。

#### 3.3.2 `battle_interaction_internal.hpp`（内部头文件）

只被交互层的 `.cpp` include，其他层不需要看到，包含：

- `InputSource`、`InputState`、`InteractionMode` 等内部枚举；
- `IBattleInputHandler`、`BattleInputPerception` 声明；
- `BattleInteractionLayer::Impl` 的声明、全部私有状态和步骤函数声明；
- 私有步骤函数的注释。

#### 3.3.3 `BattleInteractionLayer` 公共类声明

公共头只放 PIMPL 桥接，不暴露私有步骤函数和成员：

```cpp
namespace spire::battle::ui {

/// 战斗交互层。
/// 其他层只 include battle_interaction_api.hpp，通过 bind() 注入依赖。
class BattleInteractionLayer : public cocos2d::Layer {
public:
    /// 构造：仅初始化指针，不创建节点。
    BattleInteractionLayer();

    /// 析构：释放 Impl；定义在 .cpp 中以隐藏 Impl 完整类型。
    ~BattleInteractionLayer() override;

    /// 初始化节点与输入感知模块。
    bool init() override;

    /// 注入跨层依赖（全部非拥有）。
    void bind(BattleService* service,
              IBattleLayoutQuery* layout,
              IBattleUiFeedback* feedback,
              IDeckViewData* deckData,
              IBattleSessionFlow* session,
              IRewardSelectionHandler* rewardHandler,
              IMapLayoutQuery* mapLayout,
              IMapSelectionHandler* mapHandler,
              IInteractionEventSink* events);

    /// 解除全部依赖并清理交互状态。
    void unbind();

    /// 切换地图/战斗模式。
    void setMode(InteractionMode mode);

    /// 进入场景：注册鼠标/触摸监听。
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

#### 3.3.4 源文件职责

| 源文件 | 内容 |
| --- | --- |
| `battle_interaction_layer.cpp` | `BattleInteractionLayer::init/bind/unbind/setMode/onEnter/onExit/update`，全部转发给 `impl_`；不写业务细节 |
| `battle_interaction_input.cpp` | `BattleInputPerception` 实现；`Impl::onPointerDown/Move/Up/Cancel/onWheel` 编排；地图点击/鼠标停留/牌组滑动 |
| `battle_interaction_actions.cpp` | `onCardPressed/onPotionPressed/onEndTurnClicked/onDeckToggleClicked/onChoiceConfirm/onRewardClicked/onRewardSkipClicked/onAbandonClicked/onPauseClicked`、拖动函数 |
| `battle_interaction_service.cpp` | `fetchOptions/canPickCard/canPickPotion/canSubmit/commitIntent/validateAndSubmitIntent/handlePostSubmitStatus/handleBattleFinished/handleReject/refreshInputEnabled/resetInteractionState` |

#### 3.3.5 `BattleInteractionLayer` 公共方法桥接示例

```cpp
#include "battle_interaction_internal.hpp"

namespace spire::battle::ui {

BattleInteractionLayer::BattleInteractionLayer() = default;
BattleInteractionLayer::~BattleInteractionLayer() = default;

bool BattleInteractionLayer::init() {
    if (!Layer::init()) return false;
    impl_ = std::make_unique<Impl>(this);
    return impl_->init();
}

void BattleInteractionLayer::bind(BattleService* service,
                                  IBattleLayoutQuery* layout,
                                  IBattleUiFeedback* feedback,
                                  IDeckViewData* deckData,
                                  IBattleSessionFlow* session,
                                  IRewardSelectionHandler* rewardHandler,
                                  IMapLayoutQuery* mapLayout,
                                  IMapSelectionHandler* mapHandler,
                                  IInteractionEventSink* events) {
    impl_->bind(service, layout, feedback, deckData, session,
                rewardHandler, mapLayout, mapHandler, events);
}

void BattleInteractionLayer::unbind() {
    if (impl_) impl_->unbind();
}

void BattleInteractionLayer::setMode(InteractionMode mode) {
    if (impl_) impl_->setMode(mode);
}

void BattleInteractionLayer::onEnter() {
    Layer::onEnter();
    if (impl_) impl_->attach();
}

void BattleInteractionLayer::onExit() {
    if (impl_) impl_->detach();
    Layer::onExit();
}

void BattleInteractionLayer::update(float dt) {
    if (impl_) impl_->update(dt);
}

}  // namespace spire::battle::ui
```

#### 3.3.6 其他层调用示例

```cpp
#include "src/battle/interaction/battle_interaction_api.hpp"

// 渲染层实现命中查询和视觉反馈
class BattleRenderer : public spire::battle::ui::IBattleLayoutQuery,
                       public spire::battle::ui::IBattleUiFeedback {
public:
    // 按头文件注释实现接口
};

// 单局层实现牌组数据、流程回调、战利品选择
class RunBattleSession : public spire::battle::ui::IDeckViewData,
                         public spire::battle::ui::IBattleSessionFlow,
                         public spire::battle::ui::IRewardSelectionHandler {
public:
    // 按头文件注释实现接口
};

// 场景协调器组装
auto interaction = new spire::battle::ui::BattleInteractionLayer();
interaction->init();
interaction->bind(service, renderer, renderer, runSession,
                  runSession, runSession, mapLayer, mapLayer, globalSink);
interaction->setMode(spire::battle::ui::InteractionMode::Battle);
```

#### 3.3.7 约束

- 其他层不得 include `battle_interaction_internal.hpp`；
- 公共头不包含任何交互层私有状态、步骤函数、`BattleInputPerception`、`Impl` 定义；
- 所有函数实现都在 `.cpp`，公共头只保留声明和注释；
- 接口参数/返回值用到的结构体必须定义在公共头，且注释说明字段含义；
- 纯虚接口必须带虚析构和逐函数注释；
- 所有指针均为非拥有指针，生命周期由场景协调器保证。

### 3.4 角色与卡牌内容头文件 `battle_content_api.hpp`

用于存放角色定义、卡牌定义、卡牌分类（通用/角色专属/特殊）和卡牌效果参数。该头文件由内容层实现，交互层、渲染层、单局层、全局层只读使用；它不属于交互层私有头文件，也不依赖 cocos2d-x。

```cpp
// compat/include/battle/content/battle_content_api.hpp
#pragma once

#include "battle_service_api.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace spire::battle::content {

/// 角色定义 id；0 表示无效角色。
using CharacterId = std::uint16_t;

/// 无效角色 id。
constexpr CharacterId kNoCharacter = 0;

/// 卡牌分类，用于区分通用卡牌、角色专属卡牌、特殊卡牌。
enum class CardCategory : std::uint8_t {
    General,           ///< 通用卡牌：所有角色都可获得/使用。
    CharacterSpecific, ///< 角色专属卡牌：通过 owner 绑定到某个角色。
    Special,           ///< 特殊卡牌：事件、诅咒、任务等特殊来源，不进入常规角色卡池。
};

/// 卡牌效果项（只读数据）。
/// 战斗层根据 tag/a/b/status/aux 执行效果；交互层/渲染层只读取描述或做展示。
struct CardEffectView {
    EffectTag    tag{0};      ///< 效果标签，对应 EffectLibrary 中的实现。
    std::int32_t a{0};        ///< 效果参数 a，含义由效果实现定义。
    std::int32_t b{0};        ///< 效果参数 b，含义由效果实现定义。
    StatusId     status{0};   ///< 状态 id；无状态效果为 0。
    std::uint32_t aux{0};     ///< 辅助参数：卡牌 id/条件 id/子效果索引等。
};

/// 卡牌定义（只读展示数据）。
struct CardDefView {
    CardId       id{0};                        ///< 卡牌定义 id。
    CharacterId  owner{kNoCharacter};          ///< 所属角色；通用卡牌和特殊卡牌为 kNoCharacter。
    CardCategory category{CardCategory::General}; ///< 卡牌分类。
    CardType     type{CardType::Attack};       ///< 卡牌类型：攻击/技能/能力/状态/诅咒。
    TargetType   target{TargetType::None};     ///< 目标类型。
    Rarity       rarity{Rarity::Basic};        ///< 稀有度。
    std::int32_t baseCost{0};                  ///< 基础费用；<0 表示不消耗能量/不可打出。
    std::int32_t upgradedCost{0};              ///< 升级后费用；<0 表示升级不改变费用。
    std::string  nameKey;                      ///< 本地化名称 key。
    std::string  descriptionKey;               ///< 未升级卡牌描述 key。
    std::string  upgradedDescriptionKey;       ///< 升级后卡牌描述 key。
    std::string  artKey;                       ///< 卡图资源 key。
    std::vector<CardEffectView> effects;       ///< 未升级效果列表。
    std::vector<CardEffectView> upgradedEffects; ///< 升级后效果列表。
};

/// 角色定义（只读展示数据）。
struct CharacterDefView {
    CharacterId  id{kNoCharacter};       ///< 角色定义 id。
    std::string  nameKey;                ///< 本地化名称 key。
    std::string  descriptionKey;         ///< 本地化角色描述 key。
    std::string  portraitKey;            ///< 头像/立绘资源 key。
    std::int32_t maxHp{0};               ///< 初始生命上限。
    std::vector<CardId>  startingDeck;   ///< 初始牌组（卡牌定义 id 列表）。
    std::vector<RelicId> startingRelics; ///< 初始遗物列表。
    std::string  uniqueMechanicNameKey;  ///< 专属机制名称 key。
    std::string  uniqueMechanicDescKey;  ///< 专属机制说明 key。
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

}  // namespace spire::battle::content
```

**使用约定**：

- `battle_content_api.hpp` 是内容层对外只读目录，不包含任何实现代码；
- 交互层不强制依赖它；需要显示卡牌分类、角色归属或效果文本时，可增加可选的非拥有指针 `IContentCatalog*`，查询 `card(defId)` / `character(owner)`；
- 渲染层可用 `artKey/portraitKey` 加载资源，用 `nameKey/descriptionKey` 查本地化文本；
- 单局层用 `startingDeck/startingRelics` 构建 `PlayerSnapshot`，用 `getCardsForCharacter()` 生成奖励卡池；
- 战斗层仍通过自己的 `ContentRegistry` / `EffectLibrary` 执行效果；`CardEffectView` 只是只读数据视图，不能被交互层修改或直接执行；
- 卡牌 id、角色 id 非法属于内容配置错误，Debug 断言，Release 不得静默越界。

---

## 4. 交互层状态模型

> 文件归属：`InteractionMode` 放在唯一对外头文件 `battle_interaction_api.hpp`（因为 `setMode()` 参数需要）；`InputState` 和下面所有本地状态成员放在内部头文件 `battle_interaction_internal.hpp` 的 `BattleInteractionLayer::Impl` 中，不对外暴露。

```cpp
// battle_interaction_api.hpp（公共头）
enum class InteractionMode : std::uint8_t {
    None,    ///< 未绑定或已禁用
    Map,     ///< 地图选择界面
    Battle,  ///< 战斗界面
};

// battle_interaction_internal.hpp（内部头，仅交互层 cpp 使用）
enum class InputState : std::uint8_t {
    Idle,          ///< 空闲
    CardSelected,  ///< 已点击拿起一张牌，等待再次点击或拖动
    Dragging,      ///< 鼠标按下并移动，处于拖动中
    Choosing,      ///< 正在回答选择请求
    DeckOpen,      ///< 牌组查看窗口打开
    RewardOpen,    ///< 战后战利品窗口打开
    Finished,      ///< 战斗结束
};
```

交互层在 `Impl` 中保存的本地状态：

| 成员 | 类型 | 含义 |
| --- | --- | --- |
| `mode_` | `InteractionMode` | 当前模式 |
| `inputState_` | `InputState` | 当前输入状态 |
| `selectedActor_` | `EntityId` | 当前选中角色 |
| `hoveredActor_` | `EntityId` | 当前鼠标停留角色，无则 `kNoEntity` |
| `dragKind_` | `ActionKind` | 当前拖动的是卡牌还是药水 |
| `dragItemUid_` | `std::uint32_t` | 卡牌 uid 或药水槽位 |
| `legalTargets_` | `std::vector<EntityId>` | 当前合法目标副本 |
| `pointerDown_` | `bool` | 鼠标左键或单指触摸是否按下 |
| `pressPos_` | `cocos2d::Vec2` | 按下时的世界坐标，用于判断点击/拖动阈值 |
| `lastMouseWorld_` | `cocos2d::Vec2` | 最近一次指针世界坐标（鼠标或触摸） |
| `deckScrollActive_` | `bool` | 是否正在牌组窗口内触摸滑动滚动 |
| `lastDeckScrollY_` | `float` | 上一次触摸滑动的世界 Y 坐标，用于计算滚动增量 |
| `deckOpen_` | `bool` | 牌组窗口是否打开 |
| `choicePrompt_` | `ChoicePrompt` | 当前选择请求缓存 |
| `choiceOpen_` | `bool` | 选择弹窗是否打开 |
| `rewardOpen_` | `bool` | 战后战利品窗口是否打开 |
| `rewards_` | `std::vector<RewardView>` | 当前战利品列表副本 |
| `hoveredRewardId_` | `std::uint32_t` | 当前鼠标停留战利品 id，无则 `0` |
| `hoveredMapNode_` | `std::uint32_t` | 当前鼠标停留地图节点 id |
| `inputEnabled_` | `bool` | 当前是否允许战斗输入 |

> 禁止保存 `BattleView&` 或 `BattleView` 内部元素的指针。`submit()/submitChoice()` 后引用立即失效；只保存 `uid`、`EntityId`、`ActionKind`、`ChoicePrompt` 副本等值数据。

---

## 5. 交互层对其他层的接口需求

> 文件组织约定：本节 5.2~5.9 的所有接口声明、战利品数据结构，以及 6.1 的 `BattleInteractionLayer` 公共声明，统一放在**唯一对外头文件** `battle_interaction_api.hpp` 中；其他层只需要 `#include "src/battle/interaction/battle_interaction_api.hpp"`。角色/卡牌定义与效果目录单独放在内容头文件 `battle_content_api.hpp`（见 3.4），需要查询卡牌分类或效果文本的层按需 include。`InputSource`、`InputState`、`BattleInputPerception`、`Impl` 和私有步骤函数放在内部头文件 `battle_interaction_internal.hpp`，不对外暴露。

### 5.1 已有接口：`BattleService`

交互层直接使用 `battle_service_api.hpp`，不重复定义。调用范围如下：

| 函数 | 交互层调用时机 | 说明 |
| --- | --- | --- |
| `status()` | 每次提交后、每帧刷新 | 判断 `AwaitAction / AwaitChoice / Finished` |
| `view()` | 鼠标停留、刷新 UI 时 | 只读，不保存引用 |
| `options(actor)` | 点击/鼠标停留角色时 | 获取合法动作与 `targets` |
| `checkCard(actor, uid)` | 鼠标按下卡牌时 | 判断能否拿起 |
| `checkPotion(actor, slot)` | 鼠标按下药水时 | 判断能否使用 |
| `check(intent)` | 松手/第二次点击目标时 | 完整校验目标 |
| `submit(intent)` | 校验通过后 | 提交并推进到下一稳定点 |
| `pendingChoice()` | `status()==AwaitChoice` 时 | 拉取选择请求 |
| `submitChoice(...)` | 玩家确认选择后 | 提交选择答案 |
| `finished()` / `outcome()` | `status()==Finished` 时 | 展示结算，不应用 deltas |

### 5.2 渲染层需要实现：`IBattleLayoutQuery`

**需求原因**：交互层需要知道鼠标落在哪个角色/卡牌/药水/滚动区域上，但节点位置由渲染层布局决定。当前文档只规定渲染层绘制 `view()`，没有布局查询接口，因此补此契约。

```cpp
namespace spire::battle::ui {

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

}  // namespace spire::battle::ui
```

**实现要求**：

- 坐标统一为世界坐标，与 `EventMouse` 转换后的坐标一致；
- 只返回命中结果，不修改任何状态；
- 渲染层布局刷新后，命中区域同步更新；
- 卡牌拖动中、手牌展开时，`hitCard()` 应返回当前可见卡牌区域。

### 5.3 渲染层需要实现：`IBattleUiFeedback`

**需求原因**：当前文档只定义渲染层播放 `BattleEvent` 动画，没有定义交互反馈（鼠标停留面板、拖动预览、目标高亮、拒绝提示、牌组窗口）。这些表现需要渲染层完成。

```cpp
namespace spire::battle::ui {

/// 交互视觉反馈接口，由渲染层实现。
/// 交互层只决定“发生了什么”，渲染层自行使用 cocos 节点完成表现。
class IBattleUiFeedback {
public:
    virtual ~IBattleUiFeedback() = default;

    /// 更新鼠标停留角色。
    /// @param actor   鼠标鼠标停留的角色 id；移出时传 kNoEntity。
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

    /// 结束拖动。
    /// @note 渲染层应销毁拖动预览并清除目标高亮；
    ///       鼠标抬起、取消拖动、onExit、unbind 时都要调用。
    virtual void endDrag() = 0;

    /// 显示拒绝反馈。
    /// @param reason check()/checkCard()/checkPotion()/submit()/submitChoice() 的拒绝原因。
    /// @note 渲染层负责提示文案或置灰闪烁；交互层不直接操作渲染节点。
    virtual void showReject(RejectReason reason) = 0;

    /// 显示战利品选择拒绝反馈。
    /// @param reason 战利品检查/提交的拒绝原因。
    /// @note RewardRejectReason 定义见 5.8。
    virtual void showRewardReject(RewardRejectReason reason) = 0;

    /// 显示战利品选择窗口。
    /// @param rewards 当前战利品列表，由交互层从 IRewardSelectionHandler 获取。
    /// @note 渲染层负责显示窗口、卡牌/遗物图标、遮罩与鼠标停留表现；
    ///       RewardView 定义见 5.8。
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
    virtual void showChoicePrompt(const ChoicePrompt& prompt) = 0;

    /// 隐藏选择请求弹窗。
    /// @note 提交选择或战斗结束后调用。
    virtual void hideChoicePrompt() = 0;
};

}  // namespace spire::battle::ui
```

### 5.4 战斗层/单局层需要实现：`IDeckViewData`

**需求原因**：`BattleView` 只有手牌，没有抽牌堆/弃牌堆/消耗堆数据。牌组查看窗口需要卡牌列表，当前文档没有对应 API。

```cpp
namespace spire::battle::ui {

/// 牌组查看数据提供者，由战斗层或单局层实现。
class IDeckViewData {
public:
    virtual ~IDeckViewData() = default;

    /// 获取当前用于牌组窗口展示的卡牌列表。
    /// @return 卡牌视图列表，顺序即展示顺序。
    /// @note 只读；每次打开牌组窗口时调用一次即可。
    ///       若需要区分抽牌堆/弃牌堆/消耗堆，由实现方决定返回顺序或扩展条目。
    virtual std::vector<BattleCardView> getDeckCards() const = 0;
};

}  // namespace spire::battle::ui
```

### 5.5 单局层需要实现：`IBattleSessionFlow`

**需求原因**：交互层不能创建/销毁 `BattleService`，也不能应用 `outcome().deltas`；当前文档没有定义交互层如何通知单局层“放弃战斗”或“战斗结束”。

```cpp
namespace spire::battle::ui {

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

}  // namespace spire::battle::ui
```

### 5.6 地图层/单局层需要实现：`IMapLayoutQuery` 与 `IMapSelectionHandler`

**需求原因**：外部地图选择按钮的创建与显示由地图层完成；当前文档没有地图节点 API，交互层需要命中查询与点击/鼠标停留回调。

```cpp
namespace spire::battle::ui {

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

    /// 鼠标鼠标停留到地图选择按钮。
    /// @param nodeId 命中的地图节点 id；移出时传 0。
    /// @note 用于地图层显示节点提示/高亮。
    virtual void onMapNodeHovered(std::uint32_t nodeId) = 0;
};

}  // namespace spire::battle::ui
```

### 5.7 全局层/引导/埋点需要实现：`IInteractionEventSink`

**需求原因**：全局层不接触 `BattleService`，但新手引导、埋点、UI 统计需要知道玩家鼠标停留、选中、拒绝、打开牌组等交互事件。当前文档只定义了结算后的领域事件，没有 UI 级事件。

```cpp
namespace spire::battle::ui {

/// 交互事件接收接口，由全局层、引导层或埋点模块实现。
/// 只接收 UI 级事件，不传递 BattleService，不用于战斗结算。
class IInteractionEventSink {
public:
    virtual ~IInteractionEventSink() = default;

    /// 鼠标鼠标停留角色发生变化。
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

}  // namespace spire::battle::ui
```

### 5.8 单局层需要实现：战利品选择

**需求原因**：战斗层 `BattleOutcome` 只提供 `victory/deltas/stats/finalSeed`，不生成战利品，也不负责选牌入牌组。战斗胜利后需要弹出战利品窗口时，交互层需要单局层提供：
- 当前待选战利品列表；
- 某项战利品是否可选的检查；
- 提交选择/跳过并应用到 Run 的结果。

战利品属于单局层流程，不通过 `BattleService::submit()` 提交。

```cpp
namespace spire::battle::ui {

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
    ///       每次战斗胜利后由单局层生成新列表。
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
    ///       交互层不直接修改 Run。
    virtual RewardResult selectReward(std::uint32_t rewardId) = 0;

    /// 跳过当前全部战利品。
    /// @return accepted=true 表示已跳过；false 表示当前不允许跳过。
    /// @note 单局层负责清空待选列表并推进到地图/下一场战斗。
    virtual RewardResult skipReward() = 0;
};

}  // namespace spire::battle::ui
```

**实现要求**：

- 只有在 `BattleOutcome::victory == true` 时单局层才生成战利品；
- `selectReward()` / `skipReward()` 成功后，单局层应清空或标记本次待选列表，避免重复领取；
- 交互层在战利品窗口打开期间不调用 `BattleService` 的任何提交接口；
- `checkReward()` 必须与 `selectReward()` 使用同一套校验规则，且 `checkReward()` 不得有副作用；
- 如果同一奖励可能因网络/延迟过期，`selectReward()` 返回 `RewardExpired`，交互层关闭窗口并刷新状态；
- `RewardView` 只携带展示所需数据，交互层不解析 `defId` 的业务含义。

### 5.9 扩展预留接口（当前文档缺口）

以下接口对应主界面、暂停/返回主界面、地图数据等当前战斗文档未覆盖的流程。若项目要实现完整一局，需要由其他层实现。

```cpp
namespace spire::battle::ui {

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

}  // namespace spire::battle::ui
```

---

## 6. 交互层类与函数详细说明

### 6.1 公共类声明（`battle_interaction_api.hpp`）

公共头只声明其他层需要的入口，不暴露私有状态、步骤函数和输入感知模块：

```cpp
namespace spire::battle::ui {

/// 交互模式。
/// 位于公共头，因为 setMode() 参数需要它。
enum class InteractionMode : std::uint8_t {
    None,    ///< 未绑定或已禁用。
    Map,     ///< 地图选择界面。
    Battle,  ///< 战斗界面。
};

/// 战斗交互层。
/// 继承 cocos2d::Layer；输入感知模块、私有状态和步骤函数全部藏在 Impl 中。
/// 其他层只 include battle_interaction_api.hpp，通过 bind() 注入依赖。
class BattleInteractionLayer : public cocos2d::Layer {
public:
    /// 构造：仅初始化指针，不创建节点。
    BattleInteractionLayer();

    /// 析构：释放 Impl；定义在 .cpp 中以隐藏 Impl 完整类型。
    ~BattleInteractionLayer() override;

    /// 初始化节点、创建 Impl 和输入感知模块。
    bool init() override;

    /// 注入跨层依赖（全部非拥有）。
    void bind(BattleService* service,
              IBattleLayoutQuery* layout,
              IBattleUiFeedback* feedback,
              IDeckViewData* deckData,
              IBattleSessionFlow* session,
              IRewardSelectionHandler* rewardHandler,
              IMapLayoutQuery* mapLayout,
              IMapSelectionHandler* mapHandler,
              IInteractionEventSink* events);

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

### 6.1.1 内部实现声明（`battle_interaction_internal.hpp`）

以下内容只放在内部头文件，由交互层 `.cpp` include；其他层不得 include：

```cpp
namespace spire::battle::ui {

/// 输入来源。
enum class InputSource : std::uint8_t {
    Mouse,  ///< 鼠标左键。
    Touch,  ///< 单指触摸。
};

/// 输入状态机。
enum class InputState : std::uint8_t {
    Idle,          ///< 空闲。
    CardSelected,  ///< 已点击拿起一张牌/药水，等待再次点击或拖动。
    Dragging,      ///< 鼠标按下/手指按下并移动，处于拖动中。
    Choosing,      ///< 正在回答选择请求。
    DeckOpen,      ///< 牌组窗口打开。
    RewardOpen,    ///< 战利品窗口打开。
    Finished,      ///< 战斗结束。
};

/// 统一指针事件处理器，由 BattleInteractionLayer::Impl 实现。
class IBattleInputHandler {
public:
    virtual ~IBattleInputHandler() = default;

    /// 指针按下：鼠标左键或单指触摸。
    virtual void onPointerDown(const cocos2d::Vec2& world, InputSource source) = 0;

    /// 指针移动：鼠标移动或手指滑动。
    virtual void onPointerMove(const cocos2d::Vec2& world, InputSource source) = 0;

    /// 指针抬起：鼠标左键或手指抬起。
    virtual void onPointerUp(const cocos2d::Vec2& world, InputSource source) = 0;

    /// 指针取消：触摸被系统打断。
    virtual void onPointerCancel(InputSource source) = 0;

    /// 鼠标滚轮。
    virtual void onWheel(float deltaY, const cocos2d::Vec2& world) = 0;
};

/// 输入感知模块：注册 EventListenerMouse 与 EventListenerTouchOneByOne。
class BattleInputPerception {
public:
    /// 绑定事件处理器，非拥有。
    explicit BattleInputPerception(IBattleInputHandler* handler);
    virtual ~BattleInputPerception() = default;

    /// 注册鼠标/触摸监听。
    void attach(cocos2d::Node* owner);

    /// 注销监听。
    void detach();

    /// 是否启用鼠标输入。
    void setMouseEnabled(bool enabled);

    /// 是否启用触摸输入。
    void setTouchEnabled(bool enabled);

private:
    void handleMouseDown(cocos2d::Event* event);
    void handleMouseMove(cocos2d::Event* event);
    void handleMouseUp(cocos2d::Event* event);
    void handleMouseScroll(cocos2d::Event* event);
    bool handleTouchBegan(cocos2d::Touch* touch, cocos2d::Event* event);
    void handleTouchMoved(cocos2d::Touch* touch, cocos2d::Event* event);
    void handleTouchEnded(cocos2d::Touch* touch, cocos2d::Event* event);
    void handleTouchCancelled(cocos2d::Touch* touch, cocos2d::Event* event);

private:
    IBattleInputHandler* handler_{nullptr};
    cocos2d::EventListenerMouse* mouseListener_{nullptr};
    cocos2d::EventListenerTouchOneByOne* touchListener_{nullptr};
    int activeTouchId_{-1};
    bool mouseEnabled_{true};
    bool touchEnabled_{true};
};

/// BattleInteractionLayer 的私有实现。
/// 实现 IBattleInputHandler，内部持有 BattleInputPerception；
/// 所有流程步骤函数都在这里声明，不在公共头暴露。
struct BattleInteractionLayer::Impl : public IBattleInputHandler {
    /// 构造：保存所属交互层节点指针（非拥有）。
    explicit Impl(BattleInteractionLayer* owner);

    // ---------- 生命周期 ----------
    /// 创建输入感知模块并调用 scheduleUpdate。
    bool init();
    /// 注册鼠标/触摸监听。
    void attach();
    /// 注销鼠标/触摸监听。
    void detach();
    /// 保存其他层注入的非拥有接口指针。
    void bind(BattleService* service,
              IBattleLayoutQuery* layout,
              IBattleUiFeedback* feedback,
              IDeckViewData* deckData,
              IBattleSessionFlow* session,
              IRewardSelectionHandler* rewardHandler,
              IMapLayoutQuery* mapLayout,
              IMapSelectionHandler* mapHandler,
              IInteractionEventSink* events);
    /// 清空依赖指针和本地状态。
    void unbind();
    /// 切换地图/战斗模式。
    void setMode(InteractionMode mode);
    /// 每帧刷新输入可用性和鼠标停留状态。
    void update(float dt);

    // ---------- 输入入口（编排） ----------
    void onPointerDown(const cocos2d::Vec2& world, InputSource source) override;
    void onPointerMove(const cocos2d::Vec2& world, InputSource source) override;
    void onPointerUp(const cocos2d::Vec2& world, InputSource source) override;
    void onPointerCancel(InputSource source) override;
    void onWheel(float deltaY, const cocos2d::Vec2& world) override;

    // ---------- 编排步骤（返回 bool 表示该事件是否已被处理） ----------
    bool handleMapPointerDown(const cocos2d::Vec2& world);
    bool handleModalPointerDown(const cocos2d::Vec2& world);
    bool handleDeckPointerDown(const cocos2d::Vec2& world);
    bool handlePendingSelectionPointerDown(const cocos2d::Vec2& world);
    void handleBattleFirstPointerDown(const cocos2d::Vec2& world, InputSource source);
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
    void onAbandonClicked();
    void onPauseClicked();

    // ---------- 拖动 ----------
    void beginDrag(const ActionOption& option);
    void updateDrag(const cocos2d::Vec2& worldPos);
    void finishDrag(EntityId target);
    void cancelDrag();

    // ---------- 选择请求 / 战利品 / 牌组 ----------
    void showPendingChoice();
    void commitChoice(std::uint32_t requestId,
                      EntityId actor,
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

private:
    /// 点击/拖动判定阈值（逻辑像素）。
    static constexpr float kDragThreshold = 6.0f;
    /// 触摸牌组滑动增量缩放系数。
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

    InteractionMode mode_{InteractionMode::None};
    InputState inputState_{InputState::Idle};

    EntityId selectedActor_{kNoEntity};
    EntityId hoveredActor_{kNoEntity};

    ActionKind dragKind_{ActionKind::EndTurn};
    std::uint32_t dragItemUid_{0};
    std::vector<EntityId> legalTargets_;
    bool pointerDown_{false};
    bool dragging_{false};
    cocos2d::Vec2 pressPos_{cocos2d::Vec2::ZERO};
    cocos2d::Vec2 lastMouseWorld_{cocos2d::Vec2::ZERO};

    bool deckOpen_{false};
    bool deckScrollActive_{false};
    float lastDeckScrollY_{0.0f};
    ChoicePrompt choicePrompt_{};
    bool choiceOpen_{false};
    bool rewardOpen_{false};
    std::vector<RewardView> rewards_;
    std::uint32_t hoveredRewardId_{0};

    std::uint32_t hoveredMapNode_{0};
    bool inputEnabled_{false};

    /// 鼠标/触摸输入感知模块，生命周期随 Impl。
    std::unique_ptr<BattleInputPerception> inputPerception_;
};

}  // namespace spire::battle::ui
```

### 6.2 公共函数

| 函数 | 功能 | 触发时机 | 调用的其他函数/接口 | 备注 |
| --- | --- | --- | --- | --- |
| `init()` | 初始化节点、创建交互 UI、调用 `scheduleUpdate()` | 场景创建时 | `Layer::init()`、`scheduleUpdate()` | 不访问 `BattleService` |
| `bind(...)` | 注入跨层依赖，保存非拥有指针 | `BattleService` 构造完成后 | 无 | 不创建对象、不提交意图 |
| `unbind()` | 解除依赖并清空本地状态 | 场景销毁/退出战斗前 | `cancelDrag()`、`feedback_->closeDeck()`、`feedback_->hideChoicePrompt()`、`feedback_->hideRewardWindow()` | 之后禁止调用 `BattleService` |
| `setMode(mode)` | 切换地图/战斗模式 | 场景切换或界面切换时 | `resetInteractionState()`、`refreshInputEnabled()` | 地图模式不调用战斗 API；离开战斗模式时关闭战利品窗口 |
| `onEnter()` | 注册鼠标与触摸监听 | 节点进入场景 | `inputPerception_->attach(this)` | 通过输入感知模块统一为指针事件 |
| `onExit()` | 注销监听、清理交互状态 | 节点离开场景 | `inputPerception_->detach()`、`cancelDrag()` | 不销毁 `BattleService` |
| `update(dt)` | 每帧刷新输入可用性与鼠标停留状态 | 每帧 | `refreshInputEnabled()`、`fetchOptions()`、`feedback_->setHoveredActor()` | 不推进战斗逻辑 |
| `onPointerDown(world, source)` | 统一按下处理 | 鼠标左键按下/手指按下 | `hitCard/hitPotion/hitEntity/hitReward`、`checkCard/checkPotion`、`beginDrag`、`finishDrag`、`cancelDrag`、`handleMapClick`、`onRewardClicked`、`onRewardSkipClicked` | 鼠标左键与触摸共用 |
| `onPointerMove(world, source)` | 统一移动处理 | 鼠标移动/手指滑动 | `updateDrag`、`updateMapHover`、`updateActorHover`、`updateRewardHover`、`updateDeckScrollByPointer` | 鼠标移动可触发鼠标停留；触摸仅按下时触发 |
| `onPointerUp(world, source)` | 统一抬起处理 | 鼠标左键抬起/手指抬起 | `finishDrag`、`cancelDrag` | 位移超过阈值才提交；未移动保持“点击拿起” |
| `onPointerCancel(source)` | 取消当前指针操作 | 触摸被系统打断 | `cancelDrag()` | 清空 `pointerDown_/dragging_/deckScrollActive_` |
| `onWheel(deltaY, world)` | 鼠标滚轮处理 | 鼠标滚轮 | `layout_->hitDeckScrollArea()`、`feedback_->scrollDeck()` | 仅牌组窗口打开且鼠标在滚动区时生效 |

#### `bind()` 详细说明

- **功能**：把其他层实现的对象注入交互层；交互层只保存指针，不负责其生命周期。
- **参数**：
  - `service`：`BattleService`，非拥有；由单局层创建，生命周期长于交互层。
  - `layout`：战斗布局命中查询，非拥有。
  - `feedback`：交互视觉反馈，非拥有。
  - `deckData`：牌组数据，非拥有。
  - `session`：单局层流程回调，非拥有。
  - `rewardHandler`：战利品选择接口，非拥有；无战利品流程时可传 `nullptr`。
  - `mapLayout`：地图按钮命中查询，非拥有；非地图界面可为 `nullptr`。
  - `mapHandler`：地图选择回调，非拥有；非地图界面可为 `nullptr`。
  - `events`：全局层/引导/埋点事件接口，非拥有。
- **前置条件**：`BattleService` 已构造完成；调用方保证所有指针有效。
- **后置条件**：交互层可开始接收指针事件；`inputEnabled_` 根据 `status()` 刷新。
- **不做的事**：不调用 `submit()`、不创建 UI、不切换场景。

#### `unbind()` 详细说明

- **功能**：取消当前拖动、关闭牌组窗口/选择弹窗/战利品窗口、清空所有指针和本地状态。
- **调用**：`cancelDrag()`、`feedback_->closeDeck()`、`feedback_->hideChoicePrompt()`、`feedback_->hideRewardWindow()`。
- **后置条件**：`service_ == nullptr`，所有后续指针事件直接返回。
- **注意**：`unbind()` 之后不得再使用 `service_/layout_/feedback_/rewardHandler_` 等指针。

### 6.3 指针与滚轮事件函数

> 本节所有 `onPointer*` 均由 `BattleInputPerception` 归一化后调用：鼠标左键与单指触摸走同一套逻辑；右键/中键/多指不会进入这些函数。

| 函数 | 功能 | 调用/依赖 | 说明 |
| --- | --- | --- | --- |
| `onPointerDown(world, source)` | 处理指针按下 | `hitCard/hitPotion/hitEntity/hitReward`、`checkCard/checkPotion`、`beginDrag`、`finishDrag`、`cancelDrag`、`handleMapClick`、`onRewardClicked`、`onRewardSkipClicked` | 战利品窗口/选择弹窗/牌组窗口优先拦截；触摸点按角色触发状态/动作面板 |
| `onPointerMove(world, source)` | 处理指针移动 | `updateDrag`、`updateMapHover`、`updateActorHover`、`updateRewardHover`、`updateDeckScrollByPointer` | 鼠标移动可触发鼠标停留；触摸仅在按下/滑动时生效 |
| `onPointerUp(world, source)` | 处理指针抬起 | `finishDrag`、`cancelDrag` | 按下后移动超过阈值才提交；未移动保持“点击拿起”状态 |
| `onPointerCancel(source)` | 处理指针取消 | `cancelDrag()` | 触摸取消时清理拖动与牌组滑动状态 |
| `onWheel(deltaY, world)` | 处理鼠标滚轮 | `layout_->hitDeckScrollArea()`、`feedback_->scrollDeck()` | 仅牌组窗口打开且鼠标在滚动区时生效 |

#### `onPointerDown()` 流程

1. 若 `!service_`，返回；
2. 保存 `lastMouseWorld_ = world`；
3. 若 `mode_ == Map`：
   - 调用 `handleMapClick(world)`；
   - 返回；
4. 若 `mode_ != Battle`，返回；
5. 若 `rewardOpen_`：
   - 命中战利品项：`onRewardClicked(rewardId)`；
   - 命中跳过按钮：`onRewardSkipClicked()`；
   - 其他点击忽略；
   - 返回，不触发任何战斗 API；
6. 若 `choiceOpen_`：
   - 只处理选择弹窗内点击（由交互层自己的弹窗 UI 处理）；
   - 返回，不触发卡牌/药水/结束回合；
7. 若 `deckOpen_`：
   - 若 `layout_->hitDeckScrollArea(world)`：
     - `deckScrollActive_ = true`；
     - `lastDeckScrollY_ = world.y`；
     - `pointerDown_ = true`、`pressPos_ = world`；
     - 返回（进入牌组触摸/拖动滚动）；
   - 否则若点击牌组按钮/关闭区域，调用 `onDeckToggleClicked()`；
   - 其他点击忽略；
   - 返回；
8. 若 `!inputEnabled_`，返回；
9. 若已选中一张牌/药水（`dragItemUid_ != 0`）：
   - 命中同一张牌/同一槽位：`cancelDrag()`（再次点击放下/取消）；
   - 命中实体：`finishDrag(hitEntity(world))`（第二次点击目标出牌）；
   - 其他位置：`cancelDrag()`；
   - 返回；
10. 否则：
    - 命中卡牌：`onCardPressed(selectedActor_, cardUid)`；
    - 命中药水：`onPotionPressed(selectedActor_, slot)`；
    - 命中按钮：根据命中结果调用 `onEndTurnClicked()` / `onDeckToggleClicked()` / `onAbandonClicked()` / `onPauseClicked()`；
    - 命中角色：`onActorSelected(actor)`；若 `source == Touch`，再调用 `updateActorHover(world)` 显示状态/动作面板；
    - 触摸点击空白：调用 `updateActorHover(world)` 清除鼠标停留面板；
11. 记录 `pointerDown_ = true`、`pressPos_ = world`。

#### `onPointerMove()` 流程

1. 更新 `lastMouseWorld_`；
2. 若 `mode_ == Map`：
   - 仅 `source == Mouse` 时调用 `updateMapHover(world)`；
   - 返回；
3. 若 `rewardOpen_`：
   - 调用 `updateRewardHover(world)`（鼠标鼠标停留/触摸滑动均可）；
   - 返回；
4. 若 `deckOpen_`：
   - 若 `deckScrollActive_ && pointerDown_`，调用 `updateDeckScrollByPointer(world)`；
   - 返回；
5. 若 `choiceOpen_`：只更新交互层自己的 UI 鼠标停留，不触发战斗输入；
6. 若 `dragItemUid_ != 0`：
   - 若 `pointerDown_` 且按下后移动距离超过阈值，`dragging_ = true`；
   - 调用 `updateDrag(world)`；
   - 返回；
7. 若 `source == Mouse`：调用 `updateActorHover(world)`；触摸未按下时不产生鼠标停留。

#### `onPointerUp()` 流程

1. 若 `deckOpen_ && deckScrollActive_`：
   - `deckScrollActive_ = false`、`pointerDown_ = false`；
   - 返回；
2. 若 `mode_ == Battle && pointerDown_ && dragItemUid_ != 0 && dragging_`：
   - `EntityId target = (layout_ ? layout_->hitEntity(world) : kNoEntity)`；
   - `finishDrag(target)`；
3. 若只是点击未拖动：保持 `CardSelected` 状态，等待第二次点击或滑动；
4. `pointerDown_ = false`、`dragging_ = false`。

#### `onPointerCancel()` 流程

```cpp
void BattleInteractionLayer::Impl::onPointerCancel(InputSource source) {
    cancelDrag();
    deckScrollActive_ = false;
    pointerDown_ = false;
    dragging_ = false;
}
```

- 触摸被系统打断时调用；
- 不提交任何意图；
- 不改变 `selectedActor_` 等业务状态。

#### `onWheel()` 流程

```cpp
void BattleInteractionLayer::Impl::onWheel(float deltaY, const cocos2d::Vec2& world) {
    if (!deckOpen_ || !layout_ || !feedback_) return;
    if (!layout_->hitDeckScrollArea(world)) return;

    feedback_->scrollDeck(deltaY);
}
```

- 只读 `getScrollY()`；`getScrollX()` 忽略；
- 不触发任何 `BattleService` 调用；
- 牌组关闭时直接返回；
- 触摸没有滚轮，牌组窗口内上下滑动走 `updateDeckScrollByPointer()`。

#### `updateDeckScrollByPointer()` 说明

```cpp
void BattleInteractionLayer::Impl::updateDeckScrollByPointer(const cocos2d::Vec2& world) {
    if (!deckOpen_ || !deckScrollActive_ || !feedback_) return;

    // 手指向上滑动 (world.y 减小) 时 deltaY 为负，与滚轮方向约定保持一致；
    // 若项目手感相反，只需调整这里的符号/缩放。
    const float deltaY = (lastDeckScrollY_ - world.y) * kTouchScrollScale;
    lastDeckScrollY_ = world.y;

    feedback_->scrollDeck(deltaY);
}
```

- 仅触摸在牌组滚动区域按下并滑动时生效；
- 鼠标拖动牌组滚动区域同样可走本函数（`source` 不区分）；
- 不调用任何 `BattleService` 接口。

### 6.4 鼠标停留与地图函数

| 函数 | 功能 | 调用/依赖 | 说明 |
| --- | --- | --- | --- |
| `updateMapHover(world)` | 更新地图按钮鼠标停留 | `mapLayout_->hitMapNode()`、`mapHandler_->onMapNodeHovered()` | 只有鼠标停留节点变化时才回调 |
| `handleMapClick(world)` | 处理地图按钮点击 | `mapLayout_->hitMapNode()`、`mapHandler_->onMapNodeClicked()` | 未命中返回；不直接切换场景 |
| `updateActorHover(world)` | 更新战斗角色鼠标停留 | `layout_->hitEntity()`、`service_->options()`、`feedback_->setHoveredActor()`、`events_->onActorHovered()` | 鼠标停留变化时刷新状态/动作面板 |
| `onActorSelected(actor)` | 选中角色 | `feedback_->setSelectedActor()`、`events_->onActorSelected()`、`fetchOptions()` | 只改本地选中态，不提交动作 |

#### `updateActorHover()` 说明

- 命中 `kNoEntity`：若之前有鼠标停留角色，调用 `feedback_->setHoveredActor(kNoEntity, {})` 和 `events_->onActorHovered(kNoEntity)`；
- 命中角色且与 `hoveredActor_` 不同：
  - `hoveredActor_ = actor`；
  - `auto opts = fetchOptions(actor)`；
  - `feedback_->setHoveredActor(actor, opts)`；
  - `events_->onActorHovered(actor)`；
- 每帧 `update()` 中若仍有鼠标停留角色，可重新拉取 `options()` 刷新面板，因为提交后状态可能变化。

### 6.5 战斗动作函数

| 函数 | 功能 | 调用/依赖 | 说明 |
| --- | --- | --- | --- |
| `onCardPressed(actor, uid)` | 按下卡牌，尝试拿起 | `canPickCard()` → `service_->checkCard()`；`fetchOptions()`；`beginDrag()`；失败 `handleReject()` | 不校验目标；只校验能否拿起 |
| `onPotionPressed(actor, slot)` | 按下药水，尝试拿起 | `canPickPotion()` → `service_->checkPotion()`；`beginDrag()`；失败 `handleReject()` | `slot` 是槽位下标，不是 `PotionId` |
| `onEndTurnClicked(actor)` | 结束当前角色回合 | `IntentRequest{EndTurn, actor, 0, kNoEntity}` → `canSubmit()` → `commitIntent()` | 可先 `check`；重复提交会返回 `ActorEndedTurn` |
| `onDeckToggleClicked()` | 打开/关闭牌组窗口 | `deckData_->getDeckCards()`、`feedback_->openDeck/closeDeck()`、`events_->onDeckToggled()` | 打开时读取牌组数据；关闭时清理 |
| `onChoiceConfirm()` | 确认选择 | `commitChoice()` | 校验数量在 `[minPick, maxPick]`；否则提示 |
| `onChoiceCancel()` | 取消选择 | 无 | 当前文档不支持取消；仅当 `minPick == 0` 时可按空选择提交 |
| `onAbandonClicked()` | 放弃战斗 | `events_->onBattleExitRequested()`、`session_->requestAbandonBattle()` | 交互层不销毁 `BattleService` |
| `onPauseClicked()` | 暂停战斗 | `IGameFlowHandler::onPauseRequested()`（扩展） | 暂停时停止提交并显示暂停菜单 |

#### `onCardPressed()` 流程

```cpp
void BattleInteractionLayer::Impl::onCardPressed(EntityId actor, std::uint32_t cardUid) {
    if (!service_) return;

    IntentResult r = canPickCard(actor, cardUid);
    if (!r.accepted) {
        handleReject(r.reason);
        return;
    }

    // 从 options(actor) 中找到对应 PlayCard 选项，取合法目标
    for (const ActionOption& opt : fetchOptions(actor)) {
        if (opt.kind == ActionKind::PlayCard && opt.itemUid == cardUid) {
            beginDrag(opt);
            return;
        }
    }

    // checkCard 通过但 options 没有对应项：按规则错误处理
    handleReject(RejectReason::ForbiddenByRule);
}
```

#### `onPotionPressed()` 流程

与卡牌类似，但使用 `checkPotion(actor, slot)`，并从 `options(actor)` 中找 `ActionKind::UsePotion && itemUid == slot` 的选项。

### 6.6 拖动函数

| 函数 | 功能 | 调用/依赖 | 说明 |
| --- | --- | --- | --- |
| `beginDrag(option)` | 进入拖动/选中状态 | `feedback_->beginDrag()`；保存 `dragKind_/dragItemUid_/legalTargets_`；设置 `inputState_=CardSelected` | 不提交意图 |
| `updateDrag(worldPos)` | 更新拖动位置与目标 | `layout_->hitEntity()`；判断目标是否在 `legalTargets_`；`feedback_->moveDrag()` | 无目标时 `hoverTarget=kNoEntity` |
| `finishDrag(target)` | 结束拖动并提交 | `canSubmit()` → `service_->check()`；`commitIntent()` → `service_->submit()`；`feedback_->endDrag()`；失败 `handleReject()` | 无目标牌传 `kNoEntity` |
| `cancelDrag()` | 取消拖动 | `feedback_->endDrag()`；清空本地拖动状态 | 不调用任何战斗 API |

#### `finishDrag()` 流程

```cpp
void BattleInteractionLayer::Impl::finishDrag(EntityId target) {
    if (!service_) return;

    IntentRequest req{dragKind_, selectedActor_, dragItemUid_, target};

    IntentResult checkResult = canSubmit(req);
    if (!checkResult.accepted) {
        handleReject(checkResult.reason);
        cancelDrag();
        return;
    }

    feedback_->endDrag();

    IntentResult submitResult = service_->submit(req);
    if (!submitResult.accepted) {
        handleReject(submitResult.reason);
        resetInteractionState();
        return;
    }

    resetInteractionState();
    refreshInputEnabled();

    if (service_->status() == ServiceStatus::AwaitChoice) {
        showPendingChoice();
    } else if (service_->status() == ServiceStatus::Finished) {
        const bool victory = service_->outcome().victory;
        if (session_) session_->notifyBattleFinished();
        if (victory) showRewardWindow();
    }
}
```

#### 无目标牌

- `ActionOption.needsTarget == false` 时，`target` 传 `kNoEntity`；
- 点击出牌与“拖出后松手在空白处”都走同一条路径；
- 不要给无目标牌传敌人 id，否则会得到 `InvalidTarget`。

#### 点击拿起/再次点击放下

- 第一次点击卡牌：`onPointerDown` → `onCardPressed` → `beginDrag`，进入 `CardSelected`；
- 第二次点击同一张牌：`onPointerDown` 检测到 `dragItemUid_` 相同 → `cancelDrag()`，放下；
- 第二次点击合法目标：`onPointerDown` 命中实体 → `finishDrag(target)`，提交；
- 第二次点击空白：`cancelDrag()`；
- 若第一次按下后移动超过阈值再松开：`onPointerUp` 直接 `finishDrag(target)`，表现为拖拽出牌。

### 6.7 选择请求函数

| 函数 | 功能 | 调用/依赖 | 说明 |
| --- | --- | --- | --- |
| `showPendingChoice()` | 拉取并展示选择请求 | `service_->pendingChoice()`；`feedback_->showChoicePrompt()`；`events_->onChoicePromptShown()`；设置 `choiceOpen_=true`、`inputState_=Choosing` | 仅在 `AwaitChoice` 调用；屏蔽其他战斗输入 |
| `commitChoice(...)` | 提交选择答案 | `service_->submitChoice()`；`feedback_->hideChoicePrompt()`；失败 `handleReject()` | `requestId/actor` 必须与 prompt 一致；数量在 `[minPick,maxPick]` |

#### `showPendingChoice()` 流程

```cpp
void BattleInteractionLayer::Impl::showPendingChoice() {
    if (!service_ || service_->status() != ServiceStatus::AwaitChoice) return;

    auto prompt = service_->pendingChoice();
    if (!prompt.has_value()) return;

    choicePrompt_ = *prompt;
    choiceOpen_ = true;
    inputState_ = InputState::Choosing;

    if (feedback_) feedback_->showChoicePrompt(choicePrompt_);
    if (events_) events_->onChoicePromptShown(choicePrompt_);
}
```

#### `commitChoice()` 流程

```cpp
void BattleInteractionLayer::Impl::commitChoice(std::uint32_t requestId,
                                          EntityId actor,
                                          const std::vector<EntityId>& picks) {
    if (!service_) return;

    IntentResult r = service_->submitChoice(requestId, actor, picks);
    if (!r.accepted) {
        handleReject(r.reason);
        if (r.reason == RejectReason::ChoiceMismatch) {
            choiceOpen_ = false;
            if (feedback_) feedback_->hideChoicePrompt();
            showPendingChoice(); // 重新拉取
        }
        return;
    }

    choiceOpen_ = false;
    if (feedback_) feedback_->hideChoicePrompt();
    refreshInputEnabled();

    if (service_->status() == ServiceStatus::AwaitChoice) {
        showPendingChoice();
    } else if (service_->status() == ServiceStatus::Finished) {
        const bool victory = service_->outcome().victory;
        if (session_) session_->notifyBattleFinished();
        if (victory) showRewardWindow();
    }
}
```

### 6.8 状态与服务适配函数

| 函数 | 功能 | 调用/依赖 | 说明 |
| --- | --- | --- | --- |
| `refreshInputEnabled()` | 根据稳定点刷新输入开关 | `service_->status()`；`view().readyActors` | `AwaitAction` 且角色可操作时开启；`AwaitChoice/Finished` 关闭 |
| `resetInteractionState()` | 清空本地交互状态 | `cancelDrag()`；清空 `selectedActor_/hoveredActor_/choiceOpen_` 等 | 不关闭牌组窗口时可保留 |
| `fetchOptions(actor)` | 获取角色合法动作 | `service_->options(actor)` | 返回副本；actor 不可操作返回空 |
| `canPickCard(actor, uid)` | 校验卡牌能否拿起 | `service_->checkCard(actor, uid)` | 纯检查，无副作用 |
| `canPickPotion(actor, slot)` | 校验药水能否使用 | `service_->checkPotion(actor, slot)` | 纯检查，无副作用 |
| `canSubmit(intent)` | 校验完整意图 | `service_->check(intent)` | 纯检查，无副作用 |
| `commitIntent(intent)` | 提交意图并处理稳定点 | `service_->submit(intent)`；`refreshInputEnabled()`；`showPendingChoice()`；`session_->notifyBattleFinished()`；`showRewardWindow()` | 成功后才更新状态；胜利结束弹战利品 |
| `handleReject(reason)` | 统一拒绝处理 | `feedback_->showReject()`；`events_->onIntentRejected()`；必要时 `refreshInputEnabled()` | 不自动重试 |

#### `commitIntent()` 说明

```cpp
void BattleInteractionLayer::Impl::commitIntent(const IntentRequest& intent) {
    if (!service_) return;

    IntentResult r = service_->submit(intent);
    if (!r.accepted) {
        handleReject(r.reason);
        return;
    }

    refreshInputEnabled();

    if (service_->status() == ServiceStatus::AwaitChoice) {
        showPendingChoice();
    } else if (service_->status() == ServiceStatus::Finished) {
        const bool victory = service_->outcome().victory;
        if (session_) session_->notifyBattleFinished();
        if (victory) showRewardWindow();
    }
}
```

#### `handleReject()` 说明

- 调用 `feedback_->showReject(reason)`；
- 调用 `events_->onIntentRejected(dragKind_, reason)`（若有事件接收者）；
- 对于 `ItemNotFound/PotionConsumed/ActorDead/ActorEndedTurn/ActorNotFound`，调用 `refreshInputEnabled()` 刷新 UI；
- 不自动重试提交；
- `ChoiceMismatch` 由 `commitChoice()` 重新拉取 prompt。

### 6.9 战利品选择函数

| 函数 | 功能 | 调用/依赖 | 说明 |
| --- | --- | --- | --- |
| `showRewardWindow()` | 打开战后战利品窗口 | `rewardHandler_->getPendingRewards()`；`feedback_->showRewardWindow()`；`events_->onRewardWindowShown()` | 仅在 `Finished` 且 `victory==true` 时调用；保存 `rewards_` 副本并进入 `RewardOpen` |
| `closeRewardWindow()` | 关闭战利品窗口 | `feedback_->hideRewardWindow()`；`refreshInputEnabled()` | 清空 `rewards_/hoveredRewardId_`，恢复输入状态 |
| `updateRewardHover(world)` | 更新战利品鼠标停留 | `layout_->hitReward(world)`；`feedback_->setHoveredReward()` | 只有鼠标停留 id 变化时才回调 |
| `onRewardClicked(rewardId)` | 点击某项战利品 | `rewardHandler_->checkReward()`；`rewardHandler_->selectReward()`；`feedback_->showRewardReject()`；`events_->onRewardSelected()`；`closeRewardWindow()` | 先 check 后 select；成功后关闭窗口 |
| `onRewardSkipClicked()` | 点击跳过战利品 | `rewardHandler_->skipReward()`；`feedback_->showRewardReject()`；`events_->onRewardSkipped()`；`closeRewardWindow()` | 跳过失败则保持窗口打开并提示 |

#### `showRewardWindow()` 流程

```cpp
void BattleInteractionLayer::Impl::showRewardWindow() {
    if (!service_ || !rewardHandler_ || !feedback_) return;
    if (service_->status() != ServiceStatus::Finished) return;
    if (!service_->outcome().victory) return;
    if (rewardOpen_) return; // 防止重复弹出

    std::vector<RewardView> rewards = rewardHandler_->getPendingRewards();
    if (rewards.empty()) return;

    rewards_ = std::move(rewards);
    rewardOpen_ = true;
    hoveredRewardId_ = 0;
    inputState_ = InputState::RewardOpen;
    inputEnabled_ = false;

    feedback_->showRewardWindow(rewards_);
    if (events_) events_->onRewardWindowShown();
}
```

**说明**：

- 只在 `Finished` 且 `outcome().victory == true` 时调用；
- 调用前单局层应已通过 `notifyBattleFinished()` 完成 `outcome().deltas` 应用并生成待选奖励；
- `getPendingRewards()` 返回空数组时不弹窗；
- 用 `rewardOpen_` 防止重复弹出；
- 战利品窗口打开期间 `inputEnabled_ = false`，不调用任何 `BattleService` 提交接口。

#### `onRewardClicked()` 流程

```cpp
void BattleInteractionLayer::Impl::onRewardClicked(std::uint32_t rewardId) {
    if (!rewardOpen_ || !rewardHandler_) return;

    RewardResult check = rewardHandler_->checkReward(rewardId);
    if (!check.accepted) {
        if (feedback_) feedback_->showRewardReject(check.reason);
        return;
    }

    RewardResult r = rewardHandler_->selectReward(rewardId);
    if (!r.accepted) {
        if (feedback_) feedback_->showRewardReject(r.reason);
        return;
    }

    closeRewardWindow();
    if (events_) events_->onRewardSelected(rewardId);
}
```

**说明**：

- 先调用 `checkReward()` 做无副作用校验；
- 再调用 `selectReward()` 真正应用到 Run；
- `selectReward()` 失败时状态不变，保持窗口打开并显示原因；
- 成功后关闭窗口并发出 UI 级事件；
- 交互层不直接修改牌组/遗物/金币。

#### `onRewardSkipClicked()` 流程

```cpp
void BattleInteractionLayer::Impl::onRewardSkipClicked() {
    if (!rewardOpen_ || !rewardHandler_) return;

    RewardResult r = rewardHandler_->skipReward();
    if (!r.accepted) {
        if (feedback_) feedback_->showRewardReject(r.reason);
        return;
    }

    closeRewardWindow();
    if (events_) events_->onRewardSkipped();
}
```

#### `closeRewardWindow()` 流程

```cpp
void BattleInteractionLayer::Impl::closeRewardWindow() {
    if (!rewardOpen_) return;

    rewardOpen_ = false;
    rewards_.clear();
    hoveredRewardId_ = 0;

    if (feedback_) feedback_->hideRewardWindow();

    inputState_ = InputState::Idle;
    refreshInputEnabled();
}
```

#### `updateRewardHover()` 流程

```cpp
void BattleInteractionLayer::Impl::updateRewardHover(const cocos2d::Vec2& world) {
    if (!rewardOpen_ || !layout_ || !feedback_) return;

    auto id = layout_->hitReward(world);
    std::uint32_t rewardId = id.value_or(0);
    if (rewardId == hoveredRewardId_) return;

    hoveredRewardId_ = rewardId;
    feedback_->setHoveredReward(rewardId);
}
```

#### 战利品窗口与战斗结束的衔接

在 `finishDrag()`、`commitIntent()`、`commitChoice()` 的 `Finished` 分支中统一按以下顺序处理：

```cpp
if (service_->status() == ServiceStatus::Finished) {
    const bool victory = service_->outcome().victory;
    if (session_) session_->notifyBattleFinished(); // 单局层应用 deltas、生成奖励
    if (victory) showRewardWindow();                // 仅胜利弹战利品
}
```

**注意**：

- `notifyBattleFinished()` 只调用一次；交互层可用 `rewardOpen_` 或额外标志避免重复通知；
- 失败（`victory == false`）不弹战利品，走失败结算；
- 若单局层在 `notifyBattleFinished()` 中已经销毁 `BattleService`，则不能再访问 `service_->outcome()`；因此应先读取 `victory` 再通知单局层；
- 若需要等 `BattleEnded` 动画播完再弹窗，可由场景协调器在演出结束后调用 `showRewardWindow()`，但逻辑上 `status()` 已经是 `Finished`，战斗输入应保持关闭。

---

## 7. 典型流程

### 7.1 地图选择

```
onPointerMove(Mouse) 或 触摸点按前
  → IMapLayoutQuery::hitMapNode(world)
  → 命中变化 → IMapSelectionHandler::onMapNodeHovered(nodeId)

onPointerDown(左键/触摸)
  → handleMapClick(world)
  → IMapLayoutQuery::hitMapNode(world)
  → 命中非 0 → IMapSelectionHandler::onMapNodeClicked(nodeId)
  → 地图层/单局层决定进入战斗/商店/事件
```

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
7. onPointerUp 且移动超过阈值
   → finishDrag(target)
   → service.check(intent)
   → service.submit(intent)
   → feedback.endDrag()
   → status()==AwaitChoice → showPendingChoice()
   → status()==Finished   → 读取 outcome().victory
                           → session.notifyBattleFinished()
                           → victory ? showRewardWindow() : 失败结算
```

### 7.3 点击拿起、再次点击放下

```
第一次 onPointerDown 命中卡牌
  → onCardPressed → beginDrag
  → 进入 CardSelected

第二次 onPointerDown 命中同一张牌
  → cancelDrag()
  → feedback.endDrag()
  → 回到 Idle

第二次 onPointerDown 命中合法目标
  → finishDrag(target) → check/submit

第二次 onPointerDown 命中空白
  → cancelDrag()
```

### 7.4 无目标牌

```
onCardPressed → beginDrag(option{needsTarget=false})
onPointerUp（或第二次点击空白）
  → finishDrag(kNoEntity)
  → check(IntentRequest{PlayCard, actor, uid, kNoEntity})
  → submit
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

### 7.6 结束回合

```
onPointerDown 命中结束回合按钮
  → onEndTurnClicked(actor)
  → canSubmit(IntentRequest{EndTurn, actor, 0, kNoEntity})
  → commitIntent(req)
  → 若所有角色结束，BattleService 内部执行敌方回合
  → status() 回到 AwaitAction/AwaitChoice/Finished
```

### 7.7 选择请求

```
submit() 后 status()==AwaitChoice
  → showPendingChoice()
  → service.pendingChoice()
  → feedback.showChoicePrompt(prompt)
  → 玩家点击候选/确认
  → onChoiceConfirm()
  → commitChoice(requestId, actor, picks)
  → service.submitChoice(...)
  → 成功 → hideChoicePrompt() → 继续判断 status()
  → 失败 ChoiceMismatch → 重新 showPendingChoice()
```

### 7.8 牌组查看与滚轮

```
点击牌组按钮
  → onDeckToggleClicked()
  → 若关闭：deckData.getDeckCards()
            feedback.openDeck(cards)
            events.onDeckToggled(true)
            deckOpen_=true
  → 若打开：feedback.closeDeck()
            events.onDeckToggled(false)
            deckOpen_=false

牌组打开时鼠标滚轮 onWheel
  → layout.hitDeckScrollArea(world)
  → feedback.scrollDeck(deltaY)

牌组打开时触摸滑动 onPointerDown/Move/Up(Touch)
  → layout.hitDeckScrollArea(world)
  → deckScrollActive_=true、lastDeckScrollY_=world.y
  → onPointerMove → updateDeckScrollByPointer(world)
       → feedback.scrollDeck((lastDeckScrollY_ - world.y) * kTouchScrollScale)
  → onPointerUp → deckScrollActive_=false
```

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
submit()/submitChoice() 后 status()==Finished
  → 读取 outcome().victory
  → session.notifyBattleFinished()
       → 单局层应用 outcome().deltas
       → 单局层发布领域事件
       → 若胜利，单局层生成待选奖励列表
  → 若 victory==true：
       showRewardWindow()
         → rewardHandler.getPendingRewards()
         → 列表为空：不弹窗
         → 列表非空：
              rewardOpen_=true、inputState_=RewardOpen、inputEnabled_=false
              feedback.showRewardWindow(rewards)
              events.onRewardWindowShown()

onPointerMove（rewardOpen_）
  → layout.hitReward(world)
  → 鼠标停留变化 → feedback.setHoveredReward(rewardId)

onPointerDown（rewardOpen_）
  → 命中战利品项 → onRewardClicked(rewardId)
       → rewardHandler.checkReward(rewardId)
       → 失败：feedback.showRewardReject(reason)，窗口保持打开
       → rewardHandler.selectReward(rewardId)
       → 失败：feedback.showRewardReject(reason)，窗口保持打开
       → 成功：closeRewardWindow()、events.onRewardSelected(rewardId)
  → 命中跳过按钮 → onRewardSkipClicked()
       → rewardHandler.skipReward()
       → 失败：feedback.showRewardReject(reason)
       → 成功：closeRewardWindow()、events.onRewardSkipped()

closeRewardWindow()
  → feedback.hideRewardWindow()
  → rewardOpen_=false、rewards_.clear()、hoveredRewardId_=0
  → inputState_=Idle、refreshInputEnabled()
```

---

## 8. 交互层代码示例

### 8.1 `bind / unbind / setMode`

```cpp
void BattleInteractionLayer::Impl::bind(BattleService* service,
                                  IBattleLayoutQuery* layout,
                                  IBattleUiFeedback* feedback,
                                  IDeckViewData* deckData,
                                  IBattleSessionFlow* session,
                                  IRewardSelectionHandler* rewardHandler,
                                  IMapLayoutQuery* mapLayout,
                                  IMapSelectionHandler* mapHandler,
                                  IInteractionEventSink* events) {
    service_ = service;
    layout_ = layout;
    feedback_ = feedback;
    deckData_ = deckData;
    session_ = session;
    rewardHandler_ = rewardHandler;
    mapLayout_ = mapLayout;
    mapHandler_ = mapHandler;
    events_ = events;
    refreshInputEnabled();
}

void BattleInteractionLayer::Impl::unbind() {
    cancelDrag();
    if (deckOpen_ && feedback_) {
        feedback_->closeDeck();
        deckOpen_ = false;
    }
    if (choiceOpen_ && feedback_) {
        feedback_->hideChoicePrompt();
        choiceOpen_ = false;
    }
    if (rewardOpen_ && feedback_) {
        feedback_->hideRewardWindow();
        rewardOpen_ = false;
        rewards_.clear();
        hoveredRewardId_ = 0;
    }
    if (events_ && selectedActor_ != kNoEntity) {
        events_->onActorSelected(kNoEntity);
    }

    service_ = nullptr;
    layout_ = nullptr;
    feedback_ = nullptr;
    deckData_ = nullptr;
    session_ = nullptr;
    rewardHandler_ = nullptr;
    mapLayout_ = nullptr;
    mapHandler_ = nullptr;
    events_ = nullptr;

    resetInteractionState();
}

void BattleInteractionLayer::Impl::setMode(InteractionMode mode) {
    if (rewardOpen_ && feedback_) {
        feedback_->hideRewardWindow();
        rewardOpen_ = false;
        rewards_.clear();
        hoveredRewardId_ = 0;
    }
    mode_ = mode;
    resetInteractionState();
    refreshInputEnabled();
}
```

### 8.2 `Impl::init / attach / detach / update`

```cpp
bool BattleInteractionLayer::Impl::init() {
    inputPerception_ = std::make_unique<BattleInputPerception>(this);
    owner_->scheduleUpdate();
    return true;
}

void BattleInteractionLayer::Impl::attach() {
    // 内部注册 EventListenerMouse + EventListenerTouchOneByOne，
    // 将鼠标左键/单指触摸统一为 onPointerDown/Move/Up/Cancel，滚轮为 onWheel。
    if (inputPerception_) inputPerception_->attach(owner_);
}

void BattleInteractionLayer::Impl::detach() {
    cancelDrag();
    deckScrollActive_ = false;

    if (inputPerception_) inputPerception_->detach();
}

void BattleInteractionLayer::Impl::update(float dt) {
    if (!service_) return;

    refreshInputEnabled();

    if (mode_ == InteractionMode::Battle && hoveredActor_ != kNoEntity) {
        auto opts = fetchOptions(hoveredActor_);
        if (feedback_) feedback_->setHoveredActor(hoveredActor_, opts);
    }
}
```

### 8.3 统一指针与滚轮事件

```cpp
void BattleInteractionLayer::Impl::onPointerDown(const cocos2d::Vec2& world, InputSource source) {
    if (!service_) return;

    lastMouseWorld_ = world;

    if (mode_ == InteractionMode::Map) {
        handleMapClick(world);
        return;
    }

    if (mode_ != InteractionMode::Battle) return;

    // 战利品窗口/选择弹窗/牌组窗口优先拦截
    if (rewardOpen_) {
        if (layout_) {
            if (auto reward = layout_->hitReward(world)) {
                onRewardClicked(*reward);
                return;
            }
        }
        if (isRewardSkipButtonHit(world)) {
            onRewardSkipClicked();
        }
        return;
    }

    if (choiceOpen_) {
        // 选择弹窗的候选点击由交互层自己的弹窗 UI 处理
        return;
    }

    if (deckOpen_) {
        // 牌组滚动区域内按下：开始滑动滚动
        if (layout_ && layout_->hitDeckScrollArea(world)) {
            deckScrollActive_ = true;
            lastDeckScrollY_ = world.y;
            pointerDown_ = true;
            pressPos_ = world;
            return;
        }
        // 其他位置点击牌组按钮/外部：关闭牌组
        onDeckToggleClicked();
        return;
    }

    if (!inputEnabled_) return;

    // 已拿起一张牌/药水：第二次点击
    if (dragItemUid_ != 0) {
        if (layout_) {
            auto card = layout_->hitCard(world);
            if (dragKind_ == ActionKind::PlayCard &&
                card.has_value() && *card == dragItemUid_) {
                cancelDrag(); // 再次点击同一张牌：放下
                return;
            }

            auto potion = layout_->hitPotion(world);
            if (dragKind_ == ActionKind::UsePotion &&
                potion.has_value() && *potion == dragItemUid_) {
                cancelDrag(); // 再次点击同一瓶药水：放下
                return;
            }

            EntityId target = layout_->hitEntity(world);
            if (target != kNoEntity) {
                finishDrag(target); // 第二次点击目标：出牌/喝药
                return;
            }
        }
        cancelDrag(); // 点击空白：放下
        return;
    }

    // 首次点击：按优先级命中
    if (layout_) {
        if (auto card = layout_->hitCard(world)) {
            onCardPressed(selectedActor_, *card);
            pointerDown_ = true;
            pressPos_ = world;
            return;
        }
        if (auto potion = layout_->hitPotion(world)) {
            onPotionPressed(selectedActor_, *potion);
            pointerDown_ = true;
            pressPos_ = world;
            return;
        }
    }

    // 固定按钮：结束回合/牌组/放弃/暂停由交互层自己的按钮命中
    // 这里省略按钮矩形判断，实际可用 Node 命中或 ui::Button
    if (isEndTurnButtonHit(world)) {
        onEndTurnClicked(selectedActor_);
        return;
    }
    if (isDeckButtonHit(world)) {
        onDeckToggleClicked();
        return;
    }
    if (isAbandonButtonHit(world)) {
        onAbandonClicked();
        return;
    }

    if (layout_) {
        EntityId actor = layout_->hitEntity(world);
        if (actor != kNoEntity) {
            onActorSelected(actor);
            // 触摸没有鼠标停留：点按角色直接显示状态/动作面板
            if (source == InputSource::Touch) {
                updateActorHover(world);
            }
            return;
        }
        // 触摸点空白：清除角色状态/动作面板
        if (source == InputSource::Touch) {
            updateActorHover(world);
        }
    }
}

void BattleInteractionLayer::Impl::onPointerMove(const cocos2d::Vec2& world, InputSource source) {
    lastMouseWorld_ = world;

    if (mode_ == InteractionMode::Map) {
        if (source == InputSource::Mouse) updateMapHover(world);
        return;
    }

    if (mode_ != InteractionMode::Battle) return;

    if (rewardOpen_) {
        updateRewardHover(world);
        return;
    }

    if (deckOpen_) {
        if (deckScrollActive_ && pointerDown_) {
            updateDeckScrollByPointer(world);
        }
        return;
    }

    if (choiceOpen_) return;

    if (dragItemUid_ != 0) {
        if (pointerDown_ && pressPos_.getDistance(world) > kDragThreshold) {
            dragging_ = true;
        }
        updateDrag(world);
        return;
    }

    // 鼠标移动触发鼠标停留；触摸未按下时不会进入鼠标停留
    if (source == InputSource::Mouse) {
        updateActorHover(world);
    }
}

void BattleInteractionLayer::Impl::onPointerUp(const cocos2d::Vec2& world, InputSource source) {
    if (deckOpen_ && deckScrollActive_) {
        deckScrollActive_ = false;
        pointerDown_ = false;
        return;
    }

    if (mode_ == InteractionMode::Battle &&
        pointerDown_ && dragItemUid_ != 0 && dragging_) {
        EntityId target = (layout_ ? layout_->hitEntity(world) : kNoEntity);
        finishDrag(target);
    }

    pointerDown_ = false;
    dragging_ = false;
}

void BattleInteractionLayer::Impl::onPointerCancel(InputSource source) {
    cancelDrag();
    deckScrollActive_ = false;
    pointerDown_ = false;
    dragging_ = false;
}

void BattleInteractionLayer::Impl::onWheel(float deltaY, const cocos2d::Vec2& world) {
    if (!deckOpen_ || !layout_ || !feedback_) return;
    if (!layout_->hitDeckScrollArea(world)) return;

    feedback_->scrollDeck(deltaY);
}
```

### 8.4 鼠标停留、地图、拖动辅助函数

```cpp
void BattleInteractionLayer::Impl::updateMapHover(const cocos2d::Vec2& world) {
    if (!mapLayout_ || !mapHandler_) return;

    std::uint32_t nodeId = mapLayout_->hitMapNode(world);
    if (nodeId == hoveredMapNode_) return;

    hoveredMapNode_ = nodeId;
    mapHandler_->onMapNodeHovered(nodeId);
}

void BattleInteractionLayer::Impl::handleMapClick(const cocos2d::Vec2& world) {
    if (!mapLayout_ || !mapHandler_) return;

    std::uint32_t nodeId = mapLayout_->hitMapNode(world);
    if (nodeId == 0) return;

    mapHandler_->onMapNodeClicked(nodeId);
}

void BattleInteractionLayer::Impl::updateActorHover(const cocos2d::Vec2& world) {
    if (!layout_ || !service_) return;

    EntityId actor = layout_->hitEntity(world);
    if (actor == hoveredActor_) return;

    hoveredActor_ = actor;

    if (actor == kNoEntity) {
        if (feedback_) feedback_->setHoveredActor(kNoEntity, {});
        if (events_) events_->onActorHovered(kNoEntity);
        return;
    }

    auto opts = fetchOptions(actor);
    if (feedback_) feedback_->setHoveredActor(actor, opts);
    if (events_) events_->onActorHovered(actor);
}

void BattleInteractionLayer::Impl::beginDrag(const ActionOption& option) {
    dragKind_ = option.kind;
    dragItemUid_ = option.itemUid;
    legalTargets_ = option.targets;
    inputState_ = InputState::CardSelected;

    if (feedback_) {
        feedback_->beginDrag(option.kind, option.actor, option.itemUid, option.targets);
    }
}

void BattleInteractionLayer::Impl::updateDrag(const cocos2d::Vec2& worldPos) {
    EntityId hoverTarget = kNoEntity;
    bool legal = false;

    if (layout_) {
        hoverTarget = layout_->hitEntity(worldPos);
        legal = hoverTarget != kNoEntity &&
                std::find(legalTargets_.begin(), legalTargets_.end(), hoverTarget) != legalTargets_.end();
    }

    if (feedback_) {
        feedback_->moveDrag(worldPos, hoverTarget, legal);
    }
}

void BattleInteractionLayer::Impl::updateDeckScrollByPointer(const cocos2d::Vec2& world) {
    if (!deckOpen_ || !deckScrollActive_ || !feedback_) return;

    const float deltaY = (lastDeckScrollY_ - world.y) * kTouchScrollScale;
    lastDeckScrollY_ = world.y;

    feedback_->scrollDeck(deltaY);
}

void BattleInteractionLayer::Impl::cancelDrag() {
    if (feedback_) feedback_->endDrag();

    dragItemUid_ = 0;
    dragKind_ = ActionKind::EndTurn;
    legalTargets_.clear();
    pointerDown_ = false;
    dragging_ = false;
    if (inputState_ == InputState::CardSelected || inputState_ == InputState::Dragging) {
        inputState_ = InputState::Idle;
    }
}
```

### 8.5 选择、牌组、拒绝处理示例

```cpp
void BattleInteractionLayer::Impl::onDeckToggleClicked() {
    if (!feedback_) return;

    if (!deckOpen_) {
        std::vector<BattleCardView> cards;
        if (deckData_) cards = deckData_->getDeckCards();

        feedback_->openDeck(cards);
        deckOpen_ = true;
        inputState_ = InputState::DeckOpen;
        if (events_) events_->onDeckToggled(true);
    } else {
        feedback_->closeDeck();
        deckOpen_ = false;
        inputState_ = InputState::Idle;
        if (events_) events_->onDeckToggled(false);
    }
}

void BattleInteractionLayer::Impl::onAbandonClicked() {
    if (events_) events_->onBattleExitRequested();
    if (session_) session_->requestAbandonBattle();
}

void BattleInteractionLayer::Impl::handleReject(RejectReason reason) {
    if (feedback_) feedback_->showReject(reason);
    if (events_) events_->onIntentRejected(dragKind_, reason);

    switch (reason) {
    case RejectReason::ActorNotFound:
    case RejectReason::ActorDead:
    case RejectReason::ActorEndedTurn:
    case RejectReason::ItemNotFound:
    case RejectReason::PotionConsumed:
        refreshInputEnabled();
        break;
    default:
        break;
    }
}
```

### 8.6 服务适配函数示例

```cpp
std::vector<ActionOption> BattleInteractionLayer::Impl::fetchOptions(EntityId actor) const {
    if (!service_) return {};
    return service_->options(actor);
}

IntentResult BattleInteractionLayer::Impl::canPickCard(EntityId actor, std::uint32_t cardUid) const {
    if (!service_) return {false, RejectReason::BattleFinished};
    return service_->checkCard(actor, cardUid);
}

IntentResult BattleInteractionLayer::Impl::canPickPotion(EntityId actor, std::uint32_t slot) const {
    if (!service_) return {false, RejectReason::BattleFinished};
    return service_->checkPotion(actor, slot);
}

IntentResult BattleInteractionLayer::Impl::canSubmit(const IntentRequest& intent) const {
    if (!service_) return {false, RejectReason::BattleFinished};
    return service_->check(intent);
}

void BattleInteractionLayer::Impl::refreshInputEnabled() {
    if (!service_ || mode_ != InteractionMode::Battle) {
        inputEnabled_ = false;
        return;
    }

    switch (service_->status()) {
    case ServiceStatus::AwaitAction:
        inputEnabled_ = true;
        break;
    case ServiceStatus::AwaitChoice:
    case ServiceStatus::Finished:
    default:
        inputEnabled_ = false;
        break;
    }
}

void BattleInteractionLayer::Impl::resetInteractionState() {
    cancelDrag();
    selectedActor_ = kNoEntity;
    hoveredActor_ = kNoEntity;
    choiceOpen_ = false;
    choicePrompt_ = ChoicePrompt{};
    rewardOpen_ = false;
    rewards_.clear();
    hoveredRewardId_ = 0;
    deckScrollActive_ = false;
    lastDeckScrollY_ = 0.0f;
    hoveredMapNode_ = 0;
    inputState_ = InputState::Idle;
}
```

### 8.7 战利品选择示例

```cpp
void BattleInteractionLayer::Impl::showRewardWindow() {
    if (!service_ || !rewardHandler_ || !feedback_) return;
    if (service_->status() != ServiceStatus::Finished) return;
    if (!service_->outcome().victory) return;
    if (rewardOpen_) return; // 防止重复弹出

    std::vector<RewardView> rewards = rewardHandler_->getPendingRewards();
    if (rewards.empty()) return;

    rewards_ = std::move(rewards);
    rewardOpen_ = true;
    hoveredRewardId_ = 0;
    inputState_ = InputState::RewardOpen;
    inputEnabled_ = false;

    feedback_->showRewardWindow(rewards_);
    if (events_) events_->onRewardWindowShown();
}

void BattleInteractionLayer::Impl::closeRewardWindow() {
    if (!rewardOpen_) return;

    rewardOpen_ = false;
    rewards_.clear();
    hoveredRewardId_ = 0;

    if (feedback_) feedback_->hideRewardWindow();

    inputState_ = InputState::Idle;
    refreshInputEnabled();
}

void BattleInteractionLayer::Impl::updateRewardHover(const cocos2d::Vec2& world) {
    if (!rewardOpen_ || !layout_ || !feedback_) return;

    auto id = layout_->hitReward(world);
    std::uint32_t rewardId = id.value_or(0);
    if (rewardId == hoveredRewardId_) return;

    hoveredRewardId_ = rewardId;
    feedback_->setHoveredReward(rewardId);
}

void BattleInteractionLayer::Impl::onRewardClicked(std::uint32_t rewardId) {
    if (!rewardOpen_ || !rewardHandler_) return;

    RewardResult check = rewardHandler_->checkReward(rewardId);
    if (!check.accepted) {
        if (feedback_) feedback_->showRewardReject(check.reason);
        return;
    }

    RewardResult r = rewardHandler_->selectReward(rewardId);
    if (!r.accepted) {
        if (feedback_) feedback_->showRewardReject(r.reason);
        return;
    }

    closeRewardWindow();
    if (events_) events_->onRewardSelected(rewardId);
}

void BattleInteractionLayer::Impl::onRewardSkipClicked() {
    if (!rewardOpen_ || !rewardHandler_) return;

    RewardResult r = rewardHandler_->skipReward();
    if (!r.accepted) {
        if (feedback_) feedback_->showRewardReject(r.reason);
        return;
    }

    closeRewardWindow();
    if (events_) events_->onRewardSkipped();
}
```

### 8.8 输入感知模块实现示例

```cpp
BattleInputPerception::BattleInputPerception(IBattleInputHandler* handler)
    : handler_(handler) {}

void BattleInputPerception::attach(cocos2d::Node* owner) {
    if (!handler_ || !owner || mouseListener_ || touchListener_) return;

    // 鼠标：左键按下/移动/抬起 + 滚轮
    mouseListener_ = cocos2d::EventListenerMouse::create();
    mouseListener_->onMouseDown = CC_CALLBACK_1(BattleInputPerception::handleMouseDown, this);
    mouseListener_->onMouseMove = CC_CALLBACK_1(BattleInputPerception::handleMouseMove, this);
    mouseListener_->onMouseUp = CC_CALLBACK_1(BattleInputPerception::handleMouseUp, this);
    mouseListener_->onMouseScroll = CC_CALLBACK_1(BattleInputPerception::handleMouseScroll, this);
    owner->getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouseListener_, owner);

    // 触摸：单指按下/移动/抬起/取消
    touchListener_ = cocos2d::EventListenerTouchOneByOne::create();
    touchListener_->setSwallowed(true);
    touchListener_->onTouchBegan = CC_CALLBACK_2(BattleInputPerception::handleTouchBegan, this);
    touchListener_->onTouchMoved = CC_CALLBACK_2(BattleInputPerception::handleTouchMoved, this);
    touchListener_->onTouchEnded = CC_CALLBACK_2(BattleInputPerception::handleTouchEnded, this);
    touchListener_->onTouchCancelled = CC_CALLBACK_2(BattleInputPerception::handleTouchCancelled, this);
    owner->getEventDispatcher()->addEventListenerWithSceneGraphPriority(touchListener_, owner);
}

void BattleInputPerception::detach() {
    if (mouseListener_) {
        cocos2d::Director::getInstance()->getEventDispatcher()->removeEventListener(mouseListener_);
        mouseListener_ = nullptr;
    }
    if (touchListener_) {
        cocos2d::Director::getInstance()->getEventDispatcher()->removeEventListener(touchListener_);
        touchListener_ = nullptr;
    }
    activeTouchId_ = -1;
}

void BattleInputPerception::handleMouseDown(cocos2d::Event* event) {
    if (!mouseEnabled_ || !handler_) return;

    auto* mouse = static_cast<cocos2d::EventMouse*>(event);
    if (mouse->getMouseButton() != cocos2d::EventMouse::MouseButton::BUTTON_LEFT)
        return;

    handler_->onPointerDown(mouse->getLocation(), InputSource::Mouse);
}

void BattleInputPerception::handleMouseMove(cocos2d::Event* event) {
    if (!mouseEnabled_ || !handler_) return;

    auto* mouse = static_cast<cocos2d::EventMouse*>(event);
    handler_->onPointerMove(mouse->getLocation(), InputSource::Mouse);
}

void BattleInputPerception::handleMouseUp(cocos2d::Event* event) {
    if (!mouseEnabled_ || !handler_) return;

    auto* mouse = static_cast<cocos2d::EventMouse*>(event);
    if (mouse->getMouseButton() != cocos2d::EventMouse::MouseButton::BUTTON_LEFT)
        return;

    handler_->onPointerUp(mouse->getLocation(), InputSource::Mouse);
}

void BattleInputPerception::handleMouseScroll(cocos2d::Event* event) {
    if (!mouseEnabled_ || !handler_) return;

    auto* mouse = static_cast<cocos2d::EventMouse*>(event);
    handler_->onWheel(mouse->getScrollY(), mouse->getLocation());
}

bool BattleInputPerception::handleTouchBegan(cocos2d::Touch* touch, cocos2d::Event* event) {
    if (!touchEnabled_ || !handler_) return false;

    // 只接受第一根手指；多指忽略
    if (activeTouchId_ != -1) return false;
    activeTouchId_ = touch->getID();

    handler_->onPointerDown(touch->getLocation(), InputSource::Touch);
    return true; // 捕获触摸，防止穿透
}

void BattleInputPerception::handleTouchMoved(cocos2d::Touch* touch, cocos2d::Event* event) {
    if (!touchEnabled_ || !handler_) return;
    if (touch->getID() != activeTouchId_) return;

    handler_->onPointerMove(touch->getLocation(), InputSource::Touch);
}

void BattleInputPerception::handleTouchEnded(cocos2d::Touch* touch, cocos2d::Event* event) {
    if (!touchEnabled_ || !handler_) return;
    if (touch->getID() != activeTouchId_) return;

    activeTouchId_ = -1;
    handler_->onPointerUp(touch->getLocation(), InputSource::Touch);
}

void BattleInputPerception::handleTouchCancelled(cocos2d::Touch* touch, cocos2d::Event* event) {
    if (!handler_) return;
    if (touch->getID() != activeTouchId_) return;

    activeTouchId_ = -1;
    handler_->onPointerCancel(InputSource::Touch);
}
```

**说明**：

- 触摸点击与鼠标点击的区别只在来源；交互层通过 `pressPos_` 与 `kDragThreshold` 判断是点击还是拖动，逻辑完全复用；
- 触摸滑动超过阈值进入 `dragging_`，抬手时 `onPointerUp` 走 `finishDrag()`；
- 触摸未移动则停留在 `CardSelected`，第二次点按同一张牌/药水 = 放下，点按目标 = 提交；
- 牌组窗口内触摸滑动通过 `updateDeckScrollByPointer()` 转为 `scrollDeck()`，与鼠标滚轮共用同一表现接口；
- 触摸取消调用 `onPointerCancel()`，取消当前拖动和牌组滑动，不提交任何意图；
- 多指只取第一根手指，第二根手指不产生事件；不支持缩放/旋转。

---

## 9. 函数调用关系总表

| 交互层函数 | 调用的其他层接口 | 调用的交互层函数 | 其他层应完成的动作 |
| --- | --- | --- | --- |
| `init()` | 创建 `BattleInputPerception` | `std::make_unique<BattleInputPerception>(this)`、`scheduleUpdate()` | — |
| `bind()` | 保存所有接口指针（含 `rewardHandler_`） | `refreshInputEnabled()` | — |
| `unbind()` | `feedback_->closeDeck/hideChoicePrompt/hideRewardWindow` | `cancelDrag()`、`resetInteractionState()` | 清理牌组/选择弹窗/战利品窗口表现 |
| `setMode()` | 无 | `resetInteractionState()`、`refreshInputEnabled()` | 离开战斗模式时关闭战利品窗口 |
| `onEnter()` | `BattleInputPerception::attach(this)` | — | 内部注册鼠标+触摸监听 |
| `onExit()` | `BattleInputPerception::detach()` | `cancelDrag()` | 注销鼠标+触摸监听 |
| `update()` | `service_->options()`、`feedback_->setHoveredActor()` | `refreshInputEnabled()`、`fetchOptions()` | 刷新鼠标停留面板 |
| `onPointerDown(world, source)` | `layout_->hit*`、`service_->check*`、`feedback_->beginDrag`、`mapLayout_->hitMapNode` | `onCardPressed()`、`onPotionPressed()`、`finishDrag()`、`cancelDrag()`、`handleMapClick()`、`onActorSelected()`、`onRewardClicked()`、`onRewardSkipClicked()` | 鼠标/触摸统一按下处理；命中区域正确、拖拽反馈开始；战利品窗口优先拦截 |
| `onPointerMove(world, source)` | `layout_->hitEntity/hitReward`、`feedback_->moveDrag/setHoveredActor/setHoveredReward`、`mapLayout_->hitMapNode` | `updateDrag()`、`updateActorHover()`、`updateMapHover()`、`updateRewardHover()`、`updateDeckScrollByPointer()` | 鼠标移动更新鼠标停留；触摸滑动更新拖动/牌组滚动 |
| `onPointerUp(world, source)` | `layout_->hitEntity` | `finishDrag()` | 鼠标左键/手指抬起；超过阈值才提交 |
| `onPointerCancel(source)` | 无 | `cancelDrag()` | 触摸取消时清理拖动/滚动状态 |
| `onWheel(deltaY, world)` | `layout_->hitDeckScrollArea`、`feedback_->scrollDeck` | — | 鼠标滚轮滚动牌组窗口 |
| `onCardPressed()` | `service_->checkCard`、`service_->options`、`feedback_->beginDrag` | `fetchOptions()`、`beginDrag()`、`handleReject()` | 高亮合法目标 |
| `onPotionPressed()` | `service_->checkPotion`、`service_->options`、`feedback_->beginDrag` | `fetchOptions()`、`beginDrag()`、`handleReject()` | 高亮合法目标 |
| `finishDrag()` | `service_->check`、`service_->submit`、`feedback_->endDrag`、`session_->notifyBattleFinished`、`showRewardWindow` | `canSubmit()`、`commitIntent()`、`handleReject()`、`refreshInputEnabled()`、`showRewardWindow()` | 渲染层消费事件播动画；单局层处理结束并生成战利品 |
| `cancelDrag()` | `feedback_->endDrag` | — | 清除拖动预览与高亮 |
| `onDeckToggleClicked()` | `deckData_->getDeckCards`、`feedback_->openDeck/closeDeck`、`events_->onDeckToggled` | — | 显示/隐藏牌组窗口 |
| `onChoiceConfirm()` | `service_->submitChoice`、`feedback_->hideChoicePrompt` | `commitChoice()`、`handleReject()` | 隐藏弹窗、继续流程 |
| `onAbandonClicked()` | `events_->onBattleExitRequested`、`session_->requestAbandonBattle` | — | 单局层销毁 `BattleService` |
| `showRewardWindow()` | `rewardHandler_->getPendingRewards`、`feedback_->showRewardWindow`、`events_->onRewardWindowShown` | — | 渲染层显示战利品窗口 |
| `updateRewardHover()` | `layout_->hitReward`、`feedback_->setHoveredReward` | — | 更新战利品鼠标停留高亮 |
| `onRewardClicked()` | `rewardHandler_->checkReward/selectReward`、`feedback_->showRewardReject`、`events_->onRewardSelected` | `closeRewardWindow()` | 单局层校验并应用奖励到 Run |
| `onRewardSkipClicked()` | `rewardHandler_->skipReward`、`feedback_->showRewardReject`、`events_->onRewardSkipped` | `closeRewardWindow()` | 单局层清空待选奖励并推进流程 |
| `closeRewardWindow()` | `feedback_->hideRewardWindow` | `refreshInputEnabled()` | 渲染层隐藏战利品窗口 |
| `handleReject()` | `feedback_->showReject`、`events_->onIntentRejected` | `refreshInputEnabled()` | 显示拒绝提示 |

---

## 10. 实现约束与注意事项

1. **线程**：所有鼠标/触摸回调、`update()`、`BattleService` 调用都在 cocos 主线程；不要开子线程直接调用 `BattleService`。
2. **`view()` 生命周期**：`submit()/submitChoice()` 后引用失效；交互层只保存 `uid/EntityId/ActionKind` 等值。
3. **`pollEvents()`**：只由渲染层每帧调用一次，交互层不得调用。
4. **事件顺序**：指针回调里 `submit()` 后，渲染层在下一帧 `tick()` 中通过 `view()/pollEvents()` 补齐表现；不要用动画状态反推逻辑。
5. **输入屏蔽**：`AwaitChoice` 时必须屏蔽卡牌/药水/结束回合输入；`Finished` 后关闭战斗输入。
6. **输入归一化**：鼠标左键和单指触摸都经 `BattleInputPerception` 转为 `onPointerDown/Move/Up`；右键/中键/多指在感知模块内忽略。
7. **拖动阈值**：按下后移动超过约 6 像素才视为拖动/滑动；未移动则保持“点击拿起”，等待第二次点击。
8. **重复点击**：第二次点击/点按同一张牌/同一药水槽位 = 放下；点击空白 = 放下；点击合法目标 = 提交。
9. **无目标牌**：`target` 必须传 `kNoEntity`；不要传敌人 id。
10. **`checkCard` 与 `check` 分工**：`checkCard` 只判断能否拿起；目标合法性由 `check(intent)` 判断。
11. **`checkPotion`**：`itemUid` 是药水槽位下标，不是 `PotionId`。
12. **选择请求**：`requestId` 与 `actor` 必须原样来自 `pendingChoice()`；当前设计不支持取消选择，`minPick > 0` 时必须选够。
13. **拒绝处理**：不自动重试；`ChoiceMismatch` 重新拉取 prompt；`ItemNotFound/PotionConsumed` 刷新 UI。
14. **`onExit/unbind`**：必须 `inputPerception_->detach()`、取消拖动、关闭牌组/选择/战利品窗口，避免悬空回调。
15. **按钮实现**：固定按钮可用 `ui::Button` 或自定义 `Node` 命中；卡牌/角色/药水不要用 `ui::Button`，统一走指针事件命中。
16. **牌组滚动**：鼠标滚轮走 `onWheel()`，触摸上下滑动走 `updateDeckScrollByPointer()`；两者都调用 `IBattleUiFeedback::scrollDeck(deltaY)`，不依赖 `ui::ScrollView` 的触摸滑动。
17. **生命周期**：`ContentRegistry/EffectLibrary` > `BattleService` > 交互层；`unbind()` 后不得再使用任何依赖指针。
18. **触摸取消**：`onPointerCancel()` 只取消当前拖动/牌组滑动，不提交意图，不改 `selectedActor_`。
19. **触摸鼠标停留**：触摸没有 hover；点按角色调用 `onActorSelected()` + `updateActorHover(world)` 显示状态/动作面板，点按空白清除鼠标停留。
20. **战利品触发时机**：只在 `status()==Finished && outcome().victory==true` 时弹窗；失败不弹战利品。
21. **战利品归属**：奖励生成、校验、加入牌组/发放遗物/金币、跳过推进均由单局层完成；交互层只捕获点击并调用 `checkReward/selectReward/skipReward`。
22. **战利品模态**：`rewardOpen_` 期间屏蔽卡牌/药水/结束回合输入，不调用任何 `BattleService` 提交接口；`onPointerDown` 只处理战利品项和跳过按钮。
23. **防重复**：`showRewardWindow()` 用 `rewardOpen_` 防重复弹出；`notifyBattleFinished()` 只调用一次。
24. **先读结果再通知**：若单局层在 `notifyBattleFinished()` 中销毁 `BattleService`，交互层必须先读取 `outcome().victory`，再调用通知。
25. **奖励校验**：`checkReward()` 无副作用，`selectReward()/skipReward()` 可能改变 Run 状态；失败时窗口保持打开并显示 `RewardRejectReason`。
26. **清理**：`onExit/unbind/setMode` 离开战斗时关闭战利品窗口并清空 `rewards_/hoveredRewardId_`。

---

## 11. 当前文档缺口与后续扩展

| 缺口 | 影响 | 建议 |
| --- | --- | --- |
| 主界面/角色选择/返回主界面/重开 | 交互层只覆盖战斗与地图 | 由独立菜单层/全局场景流程实现，交互层提供 `IGameFlowHandler` 回调 |
| 角色与卡牌内容实现 | 已定义 `battle_content_api.hpp` 的 `IContentCatalog` / `CharacterDefView` / `CardDefView`，内容层尚未填表 | 内容层实现角色表、通用/角色专属/特殊卡牌表、效果参数和本地化 key；单局层用 `startingDeck` 构建快照、用 `getCardsForCharacter()` 生成奖励池 |
| 战后战利品生成与 Run 应用 | 交互层已定义 `IRewardSelectionHandler` 契约，但单局层尚未实现 | 单局层在 `notifyBattleFinished()` 后生成 `RewardView`，实现 `getPendingRewards/checkReward/selectReward/skipReward`，负责选牌入牌组/发遗物/金币/跳过推进 |
| 地图数据与分支路线 | 只有地图按钮命中与回调 | 增加 `IMapDataProvider` 提供可选节点与显示数据 |
| 战斗日志 | `pollEvents()` 取走即清空 | 由战斗层或单局层单独记录日志，不能与渲染层争抢 `pollEvents()` |
| 牌堆数量/内容 | `BattleView` 只有手牌 | 扩展 `BattleView` 或增加 `IBattlePileQuery` 返回抽牌堆/弃牌堆/消耗堆 |
| 卡牌效果描述 | `BattleCardView` 只有 `nameKey` | 内容层/localization 补 `descriptionKey` 或效果数值 |
| 双人局域网联机 | 文档只有架构说明 | 增加房间/准备/意图同步/断线重连接口；交互层通过意图网关提交 |
| 遗物同触发时机结算规则 | 触发器已存在，规则未文档化 | 战斗层文档明确同优先级多个效果的结算顺序 |
| 暂停 | 只有逻辑不推进的特性 | 增加暂停遮罩与 `IGameFlowHandler::onPauseRequested/onResumeRequested` |

---

## 12. 接入检查表

- [ ] `BattleInputPerception` 注册 `EventListenerMouse` 的 down/move/up/scroll 与 `EventListenerTouchOneByOne` 的 began/moved/ended/cancelled；
- [ ] 鼠标只处理左键；触摸只接受第一根手指；右键/中键/多指忽略；
- [ ] 触摸点击与鼠标点击共用 `onPointerDown/Up`，触摸滑动与鼠标拖动共用 `onPointerMove/Up`；
- [ ] 触摸滑动牌组窗口通过 `updateDeckScrollByPointer()` 调用 `scrollDeck()`，与鼠标滚轮方向一致；
- [ ] 触摸取消走 `onPointerCancel()`，取消拖动/滚动且不提交意图；
- [ ] `onEnter()` attach 感知模块，`onExit()` detach；
- [ ] `bind()` 只保存非拥有指针，`unbind()` 清理状态；
- [ ] 每次提交后重新 `refreshInputEnabled()`；
- [ ] `AwaitChoice` 时只处理选择弹窗，屏蔽其他输入；
- [ ] 卡牌：`checkCard` → `check` → `submit`；
- [ ] 药水：`checkPotion` → `check` → `submit`；
- [ ] 无目标牌使用 `kNoEntity`；
- [ ] 不保存 `view()` 引用；
- [ ] 不调用 `pollEvents()`；
- [ ] 不应用 `outcome.deltas`；
- [ ] 牌组滚轮只在牌组打开且命中滚动区域时转发；
- [ ] 拒绝操作不消耗能量/卡牌，并给出 `RejectReason` 反馈；
- [ ] 地图模式不调用战斗 API；
- [ ] 战利品仅在 `Finished && outcome().victory` 时弹出；
- [ ] 战利品窗口打开期间屏蔽战斗输入，不调用 `BattleService` 提交；
- [ ] 战利品选择先 `checkReward` 再 `selectReward`，跳过走 `skipReward`；
- [ ] `selectReward/skipReward` 成功后才关闭窗口并通知 `IInteractionEventSink`；
- [ ] `unbind/onExit/setMode` 清理战利品窗口与本地奖励状态；
- [ ] 单局层负责奖励生成、校验、加入牌组/发放奖励与推进流程；
- [ ] 角色/卡牌定义通过 `battle_content_api.hpp` 查询，交互层不直接修改内容目录；
- [ ] 通用卡牌/角色专属卡牌/特殊卡牌分类正确，`CardDefView.effects/upgradedEffects` 与战斗层 `EffectLibrary` 标签一致；
- [ ] `IContentCatalog` 生命周期长于所有使用它的层，非法 id 在 Debug 断言。
