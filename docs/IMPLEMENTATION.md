# 杀戮尖塔 · 框架与功能实现说明

[项目总览](项目文档.md) · [九层目录与对象关系](ARCHITECTURE.md) · [团队分工](team-responsibilities.md) · [构建与运行](../README.md)

本文对应 `v1.0.1` 的正式客户端和云端中继。读者可以从一次玩家操作出发，找到接收输入、修改状态、同步结果和刷新画面的代码。文中的方法名可直接在对应文件中搜索。图中省略了日志、空指针检查等辅助步骤。

## 阅读导航

| 想弄清的问题 | 建议先读 |
| --- | --- |
| 为什么同一次操作要经过多个模块？ | [框架与设计取舍](#framework) |
| 点下「开始新冒险」后，角色、地图和场景从哪里来？ | [全局层的三个模块](#global) |
| 地图、事件、商店、宝箱、奖励和存档怎样串起来？ | [单局层的三个模块](#run) |
| 拖牌、伤害、选牌、敌人行动和动画怎样配合？ | [战斗层的三个模块](#battle) |
| 客机买牌由谁扣钱？掉线后怎样接着玩？ | [多人协作与状态同步](#coop) |
| 四种职业怎样实现各自的特殊机制？ | [职业机制](#heroes) |
| 新增内容、修改规则、排查问题时从哪里开始？ | [内容、扩展与验证](#maintenance) |

<a id="framework"></a>

## 一、框架与设计取舍

### 1. 九个模块怎样分工

**范围决定状态归谁管理，职责决定代码放在哪个目录。** 例如一张卡牌有三个不同的生命周期。图鉴从内容库读取卡牌定义，冒险中玩家拥有的是主牌组里的实例，战斗中拿到的是本场手牌。把手牌丢进弃牌堆不应永久删掉主牌组里的牌。

| 范围 | 逻辑 L | 交互 I | 渲染 R |
| --- | --- | --- | --- |
| 全局 G | [会话和设置](../src/global/logic/) | [菜单与大厅操作](../src/global/interaction/) | [页面与公共控件](../src/global/rendering/) |
| 单局 R | [冒险状态和房间规则](../src/run/logic/) | [选路与房间操作](../src/run/interaction/) | [地图、房间与弹窗](../src/run/rendering/) |
| 战斗 B | [战斗服务和规则](../src/battle/logic/) | [意图识别与提交](../src/battle/interaction/) | [战场与事件播放](../src/battle/rendering/) |

以「喝下一瓶药水」为例。战斗外由单局顶栏处理，战斗内由战斗交互层选择目标。两种情况都要检查对应槽位，只有规则判定使用成功后才能更新库存。全局层参与保存或联机调度，渲染层根据结果刷新图标。一次功能只经过实际需要的模块。

### 2. 框架解决了哪些问题

| 实现思路 | 解决的问题 | 代码中的做法 |
| --- | --- | --- |
| 场景树与回调 | 谁接收点击，弹窗如何覆盖底层画面？ | Cocos2d-x 用 `Scene` 组织页面，`Node` 表示页面中的对象。按钮保存一个回调函数，点击时调用它。场景负责创建控件并绑定回调。 |
| 状态机 | 现在允许做什么，完成后去哪里？ | [StateMachine.h](../src/battle/logic/include/core/generic/StateMachine.h) 把过程拆成有限的阶段。单局用 `RunPhase` 管理房间，战斗用 `CombatPhase` 管理回合。进入某个阶段时可以执行预先登记的函数。 |
| 门面接口 | 界面是否必须知道规则对象如何组织？ | [BattleService](../src/battle/logic/include/spire/battle/battle_service_api.hpp) 提供校验、提交、查询和取事件的统一入口。交互层只需传动作、操作者、物品和目标。 |
| 命令与动作队列 | 怎样区分玩家的请求与规则产生的一串效果？ | `GameCommand` 描述玩家想做什么。引擎内部的 [ActionPipeline](../src/battle/logic/include/core/generic/ActionPipeline.h) 按顺序执行伤害、抽牌、选择等动作。一条命令可以产生许多动作。 |
| 事件订阅 | 一次出牌怎样同时更新统计和动画？ | [TypedEventBus](../src/battle/logic/include/core/generic/EventBus.h) 按 C++ 事件类型分发通知。会话可累计出牌数，战斗服务可生成表现事件。订阅对象析构时自动解除订阅。 |
| 数据定义与策略注册 | 哪些变化只改数值，哪些需要写代码？ | JSON 保存内容定义。[注册表](../src/battle/logic/include/core/generic/Registry.h) 用标识查找创建具体行为对象的函数，例如按怪物类型选用不同决策算法。 |
| 状态快照 | 客机中途恢复，如何知道世界现在是什么样？ | 房主把某一版本的游戏状态打包。客机恢复这个版本，再播放附带的变化。快照描述结果，事件解释结果怎样发生。 |

这些工具在不同层组合使用。项目允许同一个 C++ 类的成员函数分布在多个文件里。例如 `ShopScene::rebuildShelf()` 在渲染目录，`ShopScene::buyCard()` 在交互目录，价格与扣款规则在单局逻辑目录。查找某项功能时，应沿方法调用往下看。

### 3. 一局游戏的主线

```mermaid
flowchart TD
    Title["标题页"] -->|创建冒险| Bless["开局赐福"]
    Title -->|继续冒险| Restore["读档并按阶段恢复房间"]
    Bless --> Map["地图选路"]
    Map -->|普通、精英、首领| Combat["战斗"]
    Map -->|其他节点| Room["商店、营地、宝箱或事件"]
    Room -->|完成且队伍存活| Map
    Room -->|全队死亡| Loss["失败结算"]
    Combat -->|战败| Loss
    Combat -->|普通、精英或前两幕首领胜利| Reward["战后奖励"]
    Reward -->|普通或精英战| Map
    Reward -->|前两幕首领战| Act["生成下一幕"]
    Act --> Map
    Combat -->|第三幕首领胜利| Win["胜利结算"]
    Win --> Title
    Loss --> Title
```

判断「现在在哪里」时，先读 `RunState::phase()`。同一张地图可以承载两种状态。`MapScreen` 允许选路，`PostCombatReward` 在地图上覆盖奖励弹窗。能看见地图不代表当前可以移动。

<a id="global"></a>

## 二、全局层的三个模块

### G-L · 会话、启动和场景调度

[GameSession](../src/global/logic/GameSession.h) 持有当前冒险 `run_`、用户设置 `settings_` 和网络连接 `netTransport_`。图形端的 [SceneNavigator](../src/application/scenes/SceneNavigator.h) 与文字端的 [Console](../src/application/cli/Console.h) 都继承它。两种入口各自提供存档和设置路径，共用会话操作。

| 玩家操作 | 跨层调用与状态变化 |
| --- | --- |
| 打开游戏 | [Win32 入口](../src/application/win32/main.cpp) 解析 `--bycmd`。图形模式由 [AppDelegate](../src/application/AppDelegate.cpp) 设置 1280 × 720 设计分辨率、`SHOW_ALL` 缩放策略和资源路径，装载内容，读取设置，进入标题页。内容加载失败时报告错误并停止启动。 |
| 创建冒险 | 标题页提供职业和种子，`TitleScene::beginRun()` 解析种子，`SceneNavigator::startNewRun()` 清理上一局的网络调度，交给 `RunState::startNewRun()` 初始化队伍和地图，再打开赐福页。 |
| 继续冒险 | `savedRunSummary()` 提供预览。点击继续后，`continueSavedRun()` 调用 `restoreAdventure()`，恢复房间数据，再由 `enterCurrentRoom()` 根据单局阶段创建场景。读档细节见 [单局存档](#save)。 |
| 修改快速模式、震动、悬停提示 | 暂停菜单变更 `UserSettings`，调用 `saveSettings()` 写入设置文件。战斗场景读取设置，控制播放速度、震动回调和提示开关。改变播放速度不会改变伤害公式。 |
| 暂离或放弃 | 单机暂离尝试保存后回标题，主动放弃清理存档并进入失败结算。联机客机退出时断开自己的连接，房主放弃整局时提交 `AbandonRun`。 |
| 返回前台 | `AppDelegate::applicationWillEnterForeground()` 恢复动画并请求同步。`requestCoopResync()` 只让仍连接的客机请求状态，掉线后的重新建连另有流程。 |

**切换场景的时机。** [SceneNavigator.cpp](../src/application/scenes/SceneNavigator.cpp) 将 `RunPhase` 映射为场景。`replaceWith()` 在过渡动画期间暂存待切换场景，由调度器稍后替换。联机战斗结束时，如果还有表现事件，先延迟切场，等战斗画面收尾后再调用 `completeDeferredCombatEndTransition()`。这两种等待分别解决重复切场和最后一次攻击动画被截断的问题。

### G-I · 菜单、输入框、快捷键和大厅操作

| 功能 | 入口 | 实现方式 |
| --- | --- | --- |
| 标题菜单和图鉴 | [TitleSceneActions.cpp](../src/global/interaction/TitleSceneActions.cpp) | `handleHomeAction()` 按按钮标识分派。`showCompendium()` 遍历内容库生成临时卡牌实例，复用牌组查看器，玩家主牌组保持原样。 |
| 种子、昵称、服务器地址 | [TouchInputField.cpp](../src/global/interaction/ui/TouchInputField.cpp) | `sanitize()` 按输入类型和长度过滤文本。桌面路径处理焦点、键盘与粘贴，移动端分支用 `EditBox` 回调交回文本。 |
| 快捷键与暂停 | [Hotkeys.cpp](../src/global/interaction/Hotkeys.cpp) · [PauseMenuOverlayActions.cpp](../src/global/interaction/PauseMenuOverlayActions.cpp) | 全局监听器处理全屏、暂停和内容重载。菜单的放弃按钮第一次点击切换为确认状态，第二次才执行放弃。 |
| 查找房间 | [MultiplayerLobbySceneActions.cpp](../src/global/interaction/MultiplayerLobbySceneActions.cpp) | 云端查询和局域网扫描将结果交给共享对象，用互斥锁保护读写。大厅在 `update()` 取结果后刷新控件，避免后台扫描直接修改场景树。 |
| 创建、加入、选人和准备 | 同上 | 云端可按房间号加入，局域网可按地址加入。`selectHero()`、`toggleReady()` 更新大厅状态。房主在选人阶段且所有已连接成员准备后才能开局。收到有效 `StartRunPayload` 后停止扫描，将连接、种子和成员交给会话。 |

### G-R · 公共页面、控件和视觉反馈

- **标题页。** [TitleScene](../src/global/rendering/scenes/TitleScene.cpp) 把 `onHomeAction` 回调交给 [global_pages](../src/global/rendering/global_pages.cpp) 构造主页，再添加职业选择、角色展示和种子输入。`selectCharacter()` 更新预览，创建冒险时才生成本局角色。
- **大厅。** [MultiplayerLobbyScene](../src/global/rendering/scenes/MultiplayerLobbyScene.cpp) 分别构造浏览页、等待房间和选角页。`buildLobbySignature()` 将影响显示的字段组合成可比较的值。阶段或该值变化时重建页面，减少每帧重复创建控件。
- **通用组件。** [UiTheme](../src/global/rendering/ui/UiTheme.cpp) 和 [widgets](../src/global/rendering/widgets.cpp) 统一标签、按钮、面板和布局。[PauseMenuOverlay](../src/global/rendering/ui/PauseMenuOverlay.cpp) 显示设置与确认状态，[DisconnectNotice](../src/global/rendering/scenes/DisconnectNotice.cpp) 显示断线后的可用操作。
- **动画。** [SpriteAnimLibrary](../src/global/rendering/ui/SpriteAnimator.cpp) 按需读取动画配置，根据起始帧、数量和帧率构造动作，可在缺少对应特效资源时使用程序绘制的效果。具体播放哪段战斗反馈由战斗渲染层决定。

> **输入支持范围**　战斗和地图已经接入触摸监听，商店详情仍使用鼠标悬停。现有输入分支不能单独证明整套客户端已适配手机，本文描述的正式构建目标为 Win32。

<a id="run"></a>

## 三、单局层的三个模块

### R-L · 冒险状态、地图与房间规则

#### 1. 从种子生成一局冒险

[RunState.cpp](../src/run/logic/core/model/RunState.cpp) 是追踪冒险进度的起点。它保留队伍、主牌组、地图、当前节点、房间数据和战斗对象。场景被替换后，这些数据仍由同一个 `RunState` 保存。

1. **清理上一局。** `startNewRun()` 重置种子、玩家编号和卡牌实例编号生成器，清空旧投票、房间准备、已领取标记、个人商店和掉线记录。
2. **建立角色。** `initializeMember()` 根据职业预设建立初始角色和主牌组。多人开局由 `startNewCoopRun()` 使用成员资料扩展队伍，每名玩家有自己的牌组。
3. **分离随机来源。** [ScopedRng](../src/battle/logic/include/core/generic/Random.h) 从主种子派生多个随机数流。地图使用 `Map`，商店使用 `Shop`，洗牌使用 `Shuffle`，怪物决策使用 `CombatAI`。多洗一次牌不会直接消耗地图的随机数。复查随机问题时，还要保持内容版本、同一随机数流中的调用顺序和玩家操作一致。
4. **生成有方向的地图。** [MapGenerator::generateAct()](../src/run/logic/core/model/MapGenerator.cpp) 先选本幕首领，再逐层连接节点。下一层候选列来自当前列及相邻列，`wouldCross()` 排除交叉连线。生成节点后写入 `nextNodes`，再安排房间类型。第 1、9、15、16 层分别固定为普通战、宝箱、营地和首领，其他楼层结合随机结果与位置限制分配。
5. **进入初始阶段。** `setupStateMachine()` 为各阶段登记回调，切换阶段时发布 `RunStateChangedEvent`。新局从 `NeowBlessing` 开始，赐福完成后进入 `MapScreen`。

#### 2. 进入节点与离开房间

`SpireMap::reachableNextNodes()` 以当前节点为起点返回允许到达的节点。刚开局没有当前位置时，候选为第一层节点。`RunState::enterMapNode()` 再检查一次可达性和节点是否存在，通过后才会标记已访问、更新楼层与地图版本、重置房间记录并创建本房间数据。

| 房间 | 进入时准备什么 | 完成时谁修改状态 |
| --- | --- | --- |
| 普通、精英、首领 | `buildEncounter()` 确定阵容，`makeMonster()` 构造怪物，`startCustomCombat()` 保存入场记录并创建战斗引擎 | 战斗层判定胜负，`finishCombat()` 汇总结果并决定下一阶段 |
| 事件 | 选取事件定义，保存事件 ID 与当前选项 | [EventModel](../src/run/logic/core/model/EventModel.cpp) 检查条件并解析效果，例如获得金币、按比例治疗、付款删牌。涉及指定卡牌时，先返回需要选择的类型，再处理实例编号 |
| 营地 | 重置本房间行动记录 | `applyRestHeal()` 处理休息，强化使用牌组实例编号。多人分别记录每位玩家是否已行动，还可通过 `RestMendAlly` 指定队友 |
| 商店 | [ShopModel](../src/run/logic/core/model/ShopModel.cpp) 生成卡牌、遗物、药水货架，记录售价、售出情况和本店删牌标记 | 购买方法检查商品和支付条件后修改库存与金币。删牌还会更新累计删牌次数，影响后续价格 |
| 宝箱 | 单机调用 [generateTreasureRewards()](../src/run/logic/core/model/RewardGenerator.cpp)。多人分别生成金币，共用遗物候选池 | 多人由 [TreasureRpsDraft::claimExclusiveRelic()](../src/run/logic/core/multiplayer/CoopCoordinator.cpp) 锁定已领取的槽位。当前图形入口采用先选先得，同一件遗物不能被两人领取 |

单机完成非战斗房间时，`completeNonCombatRoomAndOpenMap()` 检查队伍是否存活、是否待换幕，再清理房间临时状态。多人由 `checkRoomReady()` 先检查在线成员是否都准备好。这样，即使一名玩家已经购物完毕，其他玩家仍可继续操作。

#### 3. 战斗结束、奖励和换幕

`finishCombat()` 在释放战斗对象前累计伤害、击杀和精英统计。战败或全队无人存活时进入 `Defeat`。获胜且仍有存活成员时，按合作规则复起倒地队友，然后处理奖励。

- 普通战和精英战使用对应角色的卡池。精英战还会处理遗物奖励。每个玩家的稀有牌概率修正和药水掉落概率分别维护。
- 前两幕首领战设置 `pendingActTransition_`，进入 `PostCombatReward`。候选可包含本职业稀有牌和无色稀有牌。玩家完成领奖后才生成下一幕地图。第三幕首领战胜利直接进入 `Victory`。
- 多人通过 `pendingRewardsForPlayer(pid)` 读取个人奖励。领取卡牌时，`claimCardReward()` 依次检查阶段、玩家、领取标记、下标和卡牌资格，再加入对应牌组并标记已领取。重复请求无法再领一张。

**为什么筛选要做两次？** [CardOffers.h](../src/run/logic/core/model/CardOffers.h) 的 `eligible()` 限制职业、联机专属标记、牌型和稀有度。生成候选时用 `pickUnique()` 避免重复。提交购买或领奖时用 `canReceiveOfferedCard()` 再校验归属。第二次检查能挡住旧界面提交的无效商品。这条规则只管商店和奖励，事件、战斗效果仍能产生特殊牌。

<a id="save"></a>

#### 4. 单机存档和独立单局接口

| 机制 | 保存或传递的内容 | 恢复方式 |
| --- | --- | --- |
| 单机存档 | [SaveManager](../src/run/logic/core/model/SaveManager.cpp) 写入种子、阶段、角色、主牌组、地图、商店、待领奖励和战斗入场记录等 | `loadFromFile()` 解析 JSON，`prepareLoadedRoom()` 按保存的阶段重建房间。战斗按入场生命、遗物、药水和敌方阵容等重新开打，无法从上次拖牌的瞬间接续 |
| 偏好设置 | [UserSettings](../src/global/logic/core/model/UserSettings.cpp) 单独保存全屏、快速模式、屏幕震动等偏好 | 图形端通过 `FileUtils::getWritablePath()` 确定目录，使用 `settings.json` 和 `save_run.json` 两个文件。联机会话跳过常规单机自动存档 |
| 独立单局接口 | [Match](../src/run/logic/match.cpp) 管理选路及战斗入口，[RunSession](../src/run/logic/run_session.cpp) 用战前队伍快照和配置建立战斗 | `settle()` 确认战斗已结束，再按顺序应用 `RunDelta`，即一项项战后变化。发现无效变化时回滚。整批通过后关闭战斗并通知订阅者 |

桌面冒险的战斗引擎直接使用当前队伍。独立接口走快照与增量结算路径。同一场战斗只走一条路径，避免把已经生效的金币、药水等变化再应用一次。旧版 `RUN2` 路线与领奖记录的覆盖范围见[单局接口](run-layer-api.md)。

### R-I · 把页面操作变成业务请求

#### 1. 一次地图点击怎样避免误选

[MapInput.cpp](../src/run/interaction/MapInput.cpp) 为一次触摸保存 `drawing` 和 `dragged` 两个标记。按下时检查遮挡和绘图工具。移动超过 7 个坐标单位后按拖动滚屏。抬手时若正在预览、刚画过线、发生了拖动或有弹窗覆盖，便停止处理。剩余点击才交给 `hitRoute()` 判断点中了哪个节点。

[RoomActions.cpp](../src/run/interaction/RoomActions.cpp) 的 `selectNode()` 先检查 `MapScreen` 和可达列表。单机直接进入节点并通知场景导航。联机提交 `VoteMapNode`，再次点自己的已选节点会撤票。房主只在所有在线成员选择同一个可达节点后推进。

#### 2. 各房间怎样收集输入

| 功能 | 交互入口与实现 | 与其他层的交接 |
| --- | --- | --- |
| 开局赐福、事件选择 | [NeowSceneActions](../src/run/interaction/NeowSceneActions.cpp) 和 [EventSceneActions](../src/run/interaction/EventSceneActions.cpp) 读取选择结果。升级、移除、蜕变等操作需要指定牌时打开相应模式的牌组查看器 | 查看器回传卡牌实例编号。单机修改主牌组并显示结果，多人将选项和必要的编号发给房主。普通事件按玩家记录完成状态 |
| 营地 | [RestSceneActions](../src/run/interaction/RestSceneActions.cpp) 区分休息、强化和援助队友 | 休息用玩家身份，强化用卡牌编号，援助用队友编号。操作完成后更新本房间的已行动状态 |
| 商店 | [ShopSceneActions](../src/run/interaction/ShopSceneActions.cpp) 将鼠标坐标转换到货架局部坐标，命中商品时显示详情。购买和删牌各有独立回调 | 悬停只更新提示。单机购买成功后保存并重建货架。多人发送 `ShopAction`，等待房主确认 |
| 宝箱 | [TreasureSceneActions](../src/run/interaction/TreasureSceneActions.cpp) 处理开箱、打开单机奖励面板和领金币，多人点遗物时由 `rooms::selectTreasure()` 提交槽位 | 房主记录槽位归属，其他人收到更新后看到该槽位已被领取 |
| 战后领奖 | [RewardOverlayActions](../src/run/interaction/RewardOverlayActions.cpp) 处理金币、遗物、药水、选牌与跳过。选牌时重新核对展示下标和定义 ID | 单机领牌走 `claimCardReward()`。单机领金币目前直接在回调里更新金币、统计和领取标记。多人统一走 `ClaimReward`。修改金币规则要检查两条路径 |
| 顶栏与药水 | [TopHudBarActions](../src/run/interaction/TopHudBarActions.cpp) 绑定看地图、查主牌组、暂停、使用或丢弃药水 | 战斗外先检查是否允许使用，再交给 [InventoryHooks](../src/run/logic/core/model/InventoryHooks.cpp) 等逻辑。战斗内需要指定目标时走战斗交互流程 |
| 离开房间 | `rooms::leave()` 将「继续」转换为离开请求 | 单机完成房间后回地图。多人切换自己的 `RoomReady`，可在队伍出发前撤销准备 |

#### 3. 跟读一个房间事件

以 [events.json](../src/battle/logic/data/events.json) 的 `cleric_heal` 为例。假设玩家有 50 金币，当前生命为 45，最大生命为 80。

1. 定义中 `minGold` 为 35，效果字段为 `pay_gold_heal:35:25`。前者决定可选门槛，后者依次表示操作、费用和治疗百分比。
2. `rooms::bindChoices()` 用 `isChoiceAvailableForPlayer()` 判断选项是否可用。若只有 34 金币，按钮变暗并关闭触摸响应。
3. 单机点击后 `EventScene::chooseEvent()` 调用 `EventModel::applyChoice()`。底层再次检查门槛，用 `splitEffect()` 解析参数。扣除 35 金币并恢复 20 点生命，得到 15 金币和 65 点生命。
4. 单机 `finishEvent()` 保存摘要并更新页面。多人由 `VoteEventChoice` 把选项 ID 发给房主，房主按操作者执行并记录个人结果。这里的选项由各人独立选择，地图选路才要求在线成员达成一致。

维护这类事件时应同时核对 `minGold`、效果字符串中的费用和按钮文案。只改文案不会改变扣款金额，只改效果数值可能使可选门槛与实际收费不一致。

### R-R · 场景、弹窗与数据展示

**地图如何从图结构变成画面。** [MapView](../src/run/rendering/MapView.cpp) 将节点、类型、路线和访问状态转换为展示数据。[RouteMap](../src/run/rendering/route_map.cpp) 负责坐标、绘制、滚动、聚焦和标记线，并提供命中查询。[MapScene](../src/run/rendering/scenes/MapScene.cpp) 添加队友投票标记和顶栏。战后它挂载 [RewardOverlay](../src/run/rendering/ui/RewardOverlay.cpp)，由遮罩阻止底层地图接收选路操作。

**同一副牌如何支持多种用途。** [DeckViewerOverlay](../src/run/rendering/ui/DeckViewerOverlay.cpp) 在查看、升级、移除和蜕变等模式下复用卡牌列表。[CardNode](../src/run/rendering/ui/CardNode.cpp) 绘制卡框、名称和高亮，[CardAnimEffects](../src/run/rendering/ui/CardAnimEffects.cpp) 接收变化前后的卡牌副本播放升级或蜕变动画。动画使用副本，避免牌组变化后继续引用已经移动或删除的元素。

**事件页和营地怎样显示操作结果。** [EventScene](../src/run/rendering/scenes/EventScene.cpp) 调用 [buildEventPanel()](../src/run/rendering/event_panel.cpp) 构造选项，完成后隐藏选项、显示结果正文和继续按钮。[RestScene](../src/run/rendering/scenes/RestScene.cpp) 根据本人是否已行动启用按钮。休息显示的基础回复量由单局层按最大生命的 30% 向下取整，至少 1 点，实际治疗还受生命上限限制。多人界面同时显示队友的准备进度。

**页面如何更新。** [ShopScene](../src/run/rendering/scenes/ShopScene.cpp) 的 `rebuildShelf()` 先关闭旧详情，再按当前库存重建货架。联机状态更新时也会调用它。[TopHudBar](../src/run/rendering/ui/TopHudBar.cpp) 刷新血量、金币、药水和遗物，[GameOverScene](../src/run/rendering/scenes/GameOverScene.cpp) 读取本局统计生成结算页，[GameOverSceneActions](../src/run/interaction/GameOverSceneActions.cpp) 处理再来一局和返回菜单。

<a id="battle"></a>

## 四、战斗层的三个模块

### B-L · 规则执行、输入校验和结果输出

#### 1. 怎样把一场战斗交给界面

[RunState::startCustomCombat()](../src/run/logic/core/model/RunState.cpp) 记录入场数据，创建 [CombatEngine](../src/battle/logic/src/battle/CombatEngine.cpp)。单机将角色、事件总线和随机数发生器交给引擎。多人传入队伍和每个人的牌组。单机 `startCombat()` 也会转入 `startCoopCombat()` 的共同初始化流程。

[PlayerCombatSlot](../src/battle/logic/include/core/model/CombatEngine.h) 把一名玩家在战斗中的手牌、抽牌堆、弃牌堆、消耗堆、待选请求和正在结算的卡牌放在一起。引擎按 `PlayerId` 找到对应槽位。敌人阵容和战斗阶段由整场战斗共享。这个划分允许两名玩家都有一张同名牌，且不会互相移走对方的牌。

| 标识 | 回答的问题 | 误用的后果 |
| --- | --- | --- |
| 内容定义键与 `apiId` | 这是哪种牌？例如内部键 `strike_r` 对应公共定义编号 `1` | 同名牌共享定义，无法据此确定打出哪一张 |
| `CardInstanceId` / `uid` | 玩家手里具体哪一张牌？ | 若按手牌下标提交，抽牌或排序后可能指向另一张牌 |
| `actor` 与 `target` | 谁执行，作用于谁？ | 不能根据场上站位推断身份。服务把界面编号转换为引擎使用的玩家或怪物编号 |
| `requestId` | 当前回答的是哪一次选牌？ | 同一角色连续两次选牌，上一轮的弹窗不能回答下一轮 |
| `clientReqId` | 房主确认的是哪一次网络操作？ | 它用于关联网络请求与结果，不能代替选牌请求编号 |

[StrongId.h](../src/battle/logic/include/core/generic/StrongId.h) 为多种内部编号提供独立的 C++ 类型，编译器可以发现把玩家编号当作怪物编号传递的错误。跨接口恢复成通用编号后，仍要检查编号是否属于当前角色和当前候选集合。

#### 2. 引擎阶段和公共接口怎样对应

[BattleService](../src/battle/logic/src/battle/battle_service.cpp) 通过内部对象 `Impl` 隐藏引擎、目录和缓存。调用方使用[公共头文件](../src/battle/logic/include/spire/battle/battle_service_api.hpp)。界面只需处理三个**稳定点**，即引擎完成当前能做的工作、可以向外返回控制权的位置。

| 服务状态 | 此时可以做什么 | 内部如何到达 |
| --- | --- | --- |
| `AwaitAction` | 读 `view()`、查 `options(actor)`、提交出牌、药水或结束回合 | 本地引擎到达 `PlayerInput`，没有待执行动作 |
| `AwaitChoice` | 读 `pendingChoice()`，按请求提交 `submitChoice()` | 当前效果需要玩家补充选择，动作队列暂停 |
| `Finished` | 读 `outcome()`，等待画面收尾 | 引擎判定胜负，服务整理最终结果 |

单机的 `Impl::advance()` 先检查战斗是否结束，再调用 `flushActions()`。每次最多执行 4096 步，遇到待选、战斗结束或队列为空就停止。如果耗尽步数仍未到合法稳定点，服务会报告异常，避免把未完成的结算当作下一次出牌机会。联机则由 `syncNetwork()` 根据最新快照、本机身份和属于自己的待选请求更新服务。

#### 3. 示例一 · 打出一张「打击」

假设玩家持有未升级的 `strike_r`，有 3 点能量、2 点力量，目标有易伤和 5 点格挡，生命充足，双方无其他修正。预期结果为消耗 1 点能量，目标的 5 点格挡全部耗尽，生命减少 7 点。

```mermaid
sequenceDiagram
    participant I as 战斗交互
    participant S as BattleService
    participant E as CombatEngine
    participant Q as 动作队列
    participant P as Playback 与渲染器
    I->>S: checkCard 检查能否拿牌
    I->>S: previewCard 预览指定目标
    S-->>I: 返回预览值
    I->>S: submit 提交出牌请求
    S->>E: 校验通过后调用 playCardAs
    E->>Q: 加入伤害和收尾动作
    S->>E: advance 推进结算
    E->>Q: 依次执行动作
    Q-->>E: 更新格挡、生命和牌堆
    E-->>S: 事件总线通知变化
    S-->>I: 返回受理结果
    P->>S: pollEvents 和 view
    S-->>P: 事件批次和最新视图
```

1. **拿牌和选目标。** `checkCard()` 允许尚未指定目标时先检查拿牌条件。`previewCard()` 结合目标生成临时预览。最终 `submit()` 重新验证角色、行动阶段、卡牌、费用和目标，避免用拖动开始时的旧判断完成操作。
2. **支付并暂存。** `playCardAs()` 按实例编号把牌移出手牌，暂存到 `inFlightCard`。普通卡扣有效费用，本例剩 2 点能量。X 费卡记录本次消耗的能量作为 `xValue`，星星费用单独处理。
3. **计算攻击。** `dispatchCardEffects()` 为「打击」计算伤害并加入 `DamageAction`。[DamageCalculator](../src/battle/logic/src/battle/DamageCalculator.cpp) 先加力量，再乘易伤倍率，结果为 `(6 + 2) × 1.5 = 12`。已预计算的数值在执行时跳过重复加成。
4. **结算承伤。** [DamageAction::execute()](../src/battle/logic/src/battle/CombatActions.cpp) 调用 `resolveIncomingHit()`。本例格挡吸收 5 点，实际扣血 7 点，事件分别记录吸收量和生命损失。因此卡面预览的 12 和实际掉血的 7 可以同时正确。
5. **处理后续效果。** 引擎检查受伤触发、反伤、死亡和胜负。正常收尾时 `FinishCardPlayAction` 调用 `finishInFlightCardPlay()`，更新攻击相关遗物计数，再把本例的「打击」放入弃牌堆。带消耗的牌进消耗堆，普通能力牌生效后不进入常规弃牌堆。

**计算顺序为什么集中管理？** [ModifierPipeline](../src/battle/logic/include/core/generic/ModifierPipeline.h) 按阶段、优先级稳定排序。攻击先处理力量与固定加成，再处理虚弱、易伤、钢笔尖等倍率，最后向下取整并限制为非负。格挡使用另一条管线处理敏捷和脆弱。承伤还要处理无实体、格挡和特殊减伤，`HpLoss` 会绕过格挡。修改某个倍率时应先判断它属于攻击计算还是承伤处理。

#### 4. 示例二 · 「杂技」为什么能中途停下来

[cards.json](../src/battle/logic/data/cards.json) 中的 `acrobatics` 消耗 1 点能量，普通版抽 3 张，升级版抽 4 张，当前定义为 `minPick = maxPick = 1`。假设打出前有 5 张手牌，抽牌堆足够，且没有其他触发。

| 时刻 | 手牌数 | 队列与状态 |
| --- | ---: | --- |
| 打出「杂技」 | 4 | 卡牌移到 `inFlightCard`。主效果依次排入抽牌、请求弃牌，之后还有出牌收尾 |
| 执行 `DrawCardsAction` | 7 | 新抽到的牌已进入手牌，可以成为本次弃牌候选 |
| 执行 `RequestCardChoiceAction` | 7 | `beginCardChoice()` 保存候选，进入 `WaitingForCardChoice`。收尾动作仍在队列里 |
| 玩家确认一张候选 | 6 | `resolvePendingCardChoiceAs()` 校验编号并丢弃该牌，恢复结算 |
| 执行 `FinishCardPlayAction` | 6 | 「杂技」自身进入弃牌堆。若无其他触发，回到 `AwaitAction` |

先暂存再收尾，能防止「杂技」在自己的抽牌过程中被洗回牌堆。队列保留了尚未执行的工作，玩家回答后无需重新出牌或再次支付费用。

**选择数量的边界。** `beginCardChoice()` 根据用途从手牌、弃牌堆或可升级卡牌中收集候选。上限为零或没有候选时直接返回。候选数不超过最低要求时自动处理全部。其他情况下，上限取定义上限和实际候选数中的较小值。例如规则为 `[0, 2]` 而候选只有一张，仍允许玩家选零张。服务检查请求编号、角色、数量和候选是否重复。无效回答返回 `ChoiceMismatch`，保留当前请求。离线角色的处理见[断线与重连](#reconnect)。

#### 5. 回合、牌堆和敌人行动

| 功能 | 规则执行与对应方法 | 如何通知其他层 |
| --- | --- | --- |
| 开战与回合开始 | `startCoopCombat()` 分开洗普通牌和固有牌，初始化敌方意图。`beginPlayerTurn()` 重置行动与准备状态，按规则处理能量、抽牌和回合开始效果 | 回合、能量、抽牌等事件更新战场。`BattleView` 提供角色、手牌、可行动对象和敌人意图 |
| 抽牌与重洗 | `drawCardsImmediate()` 检查禁止抽牌和 10 张手牌上限。抽牌堆为空时将弃牌堆移入抽牌堆并洗牌。两堆都空时停止 | `DeckShuffledEvent`、`CardDrawnEvent` 和手牌变化分别描述洗牌与抽牌结果 |
| 结束回合 | `setPlayerTurnReady()` 更新本人状态和 [TurnSyncBarrier](../src/battle/logic/src/battle/CoopCoordinator.cpp)。所有需参与的角色准备完毕、没有待选且队列为空，才进入回合结束 | 普通准备可在等待队友时撤回，强制结束的角色不能撤回。队友头顶的标记读取 `endedTurn` |
| 清理手牌 | `finishPlayerTurn()` 处理回合末触发。保留且非虚无的牌留在手中，虚无牌进入消耗堆，其余进入弃牌堆，并清除临时回合费用 | 移动事件带目标牌堆，表现层据此区分弃牌和消耗 |
| 敌人执行意图 | [MonsterAIRegistry](../src/battle/logic/src/battle/MonsterAI.cpp) 根据怪物标识选择 AI。`beginEnemyTurn()` 为存活怪物依次排入 `EnemyExecuteIntentAction`，最后排入 `FinishEnemyTurnAction` | [CombatActions](../src/battle/logic/src/battle/CombatActions.cpp) 执行已有意图并记录行动。`onAllEnemiesFinishedTurn()` 为存活怪物计算下一次意图，随后进入新回合 |
| 胜负判定 | `checkEndOfCombatConditions()` 检查队伍和怪物状态。终局回调清理未完成动作和待选，胜利时触发遗物效果 | `CombatEndedEvent` 转成表现事件。单局层负责后续奖励和阶段切换 |

#### 6. 状态、遗物和药水怎样插入规则

- [PowerCollection](../src/battle/logic/src/battle/Power.cpp) 按状态标识维护层数。`apply()` 会处理神器抵消负面状态等情况，`tickEndOfRound()` 处理有持续时间的状态。力量影响伤害、禁止抽牌影响抽牌，具体生效点分布在对应规则中。
- [RelicHooks](../src/battle/logic/src/battle/Relic.cpp) 在获得遗物、开战、玩家回合开始、回合结束和胜利时执行对应效果。**钩子**指规则预留的调用时机。例如回合末统一触发遗物，攻击计数类遗物还需要在出牌收尾时更新。
- [PotionExecutor](../src/battle/logic/src/battle/Potion.cpp) 依据效果标识从注册表创建对应行为。`usePotionAs()` 先校验阶段、玩家与槽位，再执行效果。成功后才清空或移除槽位并发布 `PotionUsedEvent`。战斗外能否使用另有检查。
- [ActionPipeline](../src/battle/logic/include/core/generic/ActionPipeline.h) 用双端队列组织动作。`emplaceBottom()` 把后续动作排到队尾，`emplaceTop()` 让反应动作插到队首。例如命中带荆棘的存活怪物时，反伤可以先于剩余动作处理。排查多段伤害的次序时要同时看这两种入队位置。

### B-I · 从鼠标或触摸到合法操作

[CombatScene::init()](../src/battle/interaction/scenes/CombatScene.cpp) 创建交互层、渲染器和播放器，再用 `bind()` 连接已有战斗服务。[交互接口](../src/battle/interaction/battle_interaction_api.hpp) 把布局查询 `IBattleLayoutQuery` 和视觉反馈 `IBattleUiFeedback` 分开。当前渲染器同时提供两类能力，交互层可以询问「这个位置是谁」并请求「高亮这个目标」，无需重新计算布局。

| 环节 | 代码中做了什么 | 为什么需要 |
| --- | --- | --- |
| 监听和去重 | [BattleInputPerception](../src/battle/interaction/battle_interaction_input.cpp) 将鼠标和触摸统一为按下、移动、抬起、取消。跟踪活动触点，过滤 Win32 同一次按压产生的重复事件 | 避免一张牌被处理两次 |
| 输入分派 | 优先处理奖励或选择弹窗、牌堆窗口和已有选中操作，再判断卡牌、药水、按钮或角色 | 点击遮罩上的选项时，底层战场不应同时出牌 |
| 选中与拖动 | [操作实现](../src/battle/interaction/battle_interaction_actions.cpp) 缓存动作类型、操作者、物品和合法目标。移动超过阈值后进入拖动，调用 `hitEntity()` 与 `previewCard()` 更新目标和预览 | 将短按选中和拖动释放分开处理 |
| 提交与拒绝 | [服务适配](../src/battle/interaction/battle_interaction_service.cpp) 先预检，再经 `commitIntent()` 提交。拒绝时清理拖动、刷新可用状态并显示原因 | 起手合法不保证松手仍合法，例如目标已被队友击败 |
| 选择窗口 | `samePrompt()` 对照当前请求，`validPicks()` 校验已选编号，`commitChoice()` 才调用服务。`minPick` 为零时取消可提交空列表 | 防止旧窗口回答新问题，也让可选效果能够跳过 |
| 解绑 | [BattleInteractionLayer](../src/battle/interaction/battle_interaction_layer.cpp) 管理绑定与退出。可能触发切场的回调前保存 `generation_`，返回后若绑定代数已改变就停止后续操作 | 回调可能已经替换了场景，旧引用不能继续使用 |

**触屏如何完成第二次点击。** 拿起卡牌后，若第一次抬手没有超过拖动阈值，交互层保留选中状态。下一次按下由 `handlePendingSelectionPointerDown()` 处理。需要目标的牌点中单位后进入提交校验，无目标牌点击空白战场即可提交。再次点中原牌会取消选择。鼠标右键与系统触摸取消也会清除拖动状态。测试时要同时覆盖短按两次和拖动松手，确认一次手势只产生一个请求。

### B-R · 从状态和事件到画面

**视图决定画什么。** [BattleRenderer::present()](../src/battle/rendering/battle_renderer.cpp) 保存 `BattleView`，更新角色名称和选中状态，再调用 [battle_board.cpp](../src/battle/rendering/battle_board.cpp) 绘制战场。绘制产生的区域也用于命中检测，`hitEntity()` 将世界坐标转到根节点的局部坐标后查找目标。[card_face.cpp](../src/battle/rendering/card_face.cpp) 负责卡面、图标、文本与提示。队友存活且已结束回合时显示「已结束」，倒地时显示「倒地」。

**事件决定怎样过渡。** 单机由 [battle_events.cpp](../src/battle/logic/src/battle/battle_events.cpp) 订阅引擎事件并转换为 `BattleEvent`。联机由 [network_events.cpp](../src/battle/logic/src/battle/network_events.cpp) 转换房主随快照发来的表现事件。两条路径最后都交给 [Playback](../src/battle/rendering/playback.cpp)。

1. `tick()` 取出事件批次。`pollEvents()` 会清空服务队列，因此图形客户端只有这一处读取。日志通过批次回调或已有的网络记录获取信息。
2. `begin()` 根据事件类型选择受影响的单位、音效、颜色和持续时间。`animate()` 按帧推进，快速模式提高播放速度。播放期间暂停战斗输入。
3. 队列播完或跳过时，清理临时效果，调用 `present(view)` 呈现最新状态并解除锁定。若联机只更新了准备标记，没有动画，`CombatScene::update()` 仍会比较版本并刷新。
4. 当最后一批动画完成，场景读取胜负，先 `detach()` 解除引用。单机交给 `finishCombat()`，联机进入房主已确认的下一阶段，避免重复结算。

**查看牌堆是只读操作。** 交互层命中牌堆后调用 `pile(actor, type)`，服务复制卡牌。抽牌堆副本按 `(defId, upgraded, uid)` 排序，弃牌和消耗堆保留入堆顺序。[牌堆与选择窗口](../src/battle/rendering/battle_windows.cpp) 负责列表、滚动和高亮。翻看抽牌堆不暴露真实下一张，也不会消耗随机数或取走待播事件。

<a id="coop"></a>

## 五、多人协作与状态同步

### 1. 大厅、传输、房主和中继分别做什么

多人冒险采用**房主裁定**。即使选择云端房间，真正执行卡牌、交易、战利品等规则的仍是房主客户端。与单机相比，主要变化是操作需要经过请求、裁定和同步。

| 环节 | 实现与职责 |
| --- | --- |
| 发现与加入 | [NetTransport.cpp](../src/shared/core/multiplayer/NetTransport.cpp) 支持局域网发现、按地址直连、云端建房与按房间号加入。握手交换协议版本和内容指纹。指纹是根据内容定义生成的版本标记，用来发现客户端内容不一致 |
| 传输 | TCP 提供连续字节流，一次接收可能只有半条消息，也可能包含多条。`appendFrame()` 在 JSON 前写入 4 字节大端长度，`tryPopFrame()` 等到完整消息再取出，并拒绝零长度或超过 2 MiB 的帧 |
| 收发与主线程 | 网络工作线程处理连接和消息缓冲。图形端由 `SceneNavigator::ensureCoopScheduler()` 定时调用 `pollMultiplayerCommands()`，[NetworkSession.cpp](../src/global/logic/NetworkSession.cpp) 取出命令、拒绝结果或快照，再更新冒险状态 |
| 房主规则 | [CoopAuthority](../src/run/logic/core/multiplayer/CoopAuthority.cpp) 在执行前创建 `VisualEventRecorder`，由 [CommandDispatcher](../src/run/logic/core/multiplayer/CoopCoordinator.cpp) 按操作类型选择规则。成功后推进必要的战斗动作、处理终局、增加状态版本并生成快照 |
| 云端中继 | [spire_cloud_server.py](../server/spire_cloud_server.py) 用 Python `asyncio` 管理多个连接。处理房间、心跳、转发、重连及快照缓存。默认 TCP 游戏端口为 `27555`，HTTP 健康检查端口为 `27557` |

### 2. 示例三 · 客机购买一张牌

假设客机有 100 金币，自己的货架第 3 张牌标价 65。点击后，交互层发送商品位置，实际价格和可用金币从房主保存的这名玩家的状态读取。

```mermaid
sequenceDiagram
    participant UI as 客机商店
    participant G as 客机会话
    participant T as 直连或云中继
    participant H as 房主
    participant S as 房主的 ShopModel
    UI->>G: ShopAction，buy_card，slotIndex = 2
    G->>T: 发送带请求编号的命令
    T->>H: 交付操作与玩家身份
    H->>S: 用操作者的个人货架查商品
    alt 购买通过
        S-->>H: 金币为 35，牌加入主牌组，商品已售
        H-->>T: 广播带版本号的状态快照
        T-->>G: 传回快照
        G-->>UI: 应用新状态并重建货架
    else 余额不足或商品已售
        S-->>H: 拒绝交易
        H-->>T: 返回拒绝原因
        T-->>G: 通知请求者
        G-->>UI: 显示失败提示
    end
```

1. **界面只提交购买意图。** `ShopScene::buyCard()` 在联机分支填写 `ShopAction`、`buy_card` 和从零开始的 `slotIndex`。`GameSession::submitGameCommand()` 补上本机身份与请求编号。返回成功代表已提交，尚未扣款。
2. **同一规则处理房主和客机。** 房主自己的命令进入本机待处理队列，客机发送 `cmd_request`。云端中继根据当前连接填写操作者与顺序号，再转给房主。
3. **按操作者查账。** `CommandDispatcher::apply()` 检查是否位于商店，使用 `shopForPlayer(cmd.actorId)` 取货架。`buyCardForPlayer()` 核对玩家、下标、职业资格、售出标记和金币，通过后扣款、加牌、标记已售。若同一槽位再次提交，售出标记会阻止重复扣款。
4. **界面读取已确认的结果。** 房主广播 `state_snapshot`。客机应用后，商店注册的状态更新回调触发 `rebuildShelf()`。若收到 `cmd_rejected`，会话记录原因并更新提示，不需要撤销一次预扣款。

单机购买直接调用 `ShopModel::buyCard()`，再转入 `buyCardForPlayer()`。两条路径最终执行同一份卡牌交易规则。联机出牌也遵循相同思路，`BattleService::submit()` 把出牌转换为 `PlayCard` 命令，房主分派到 `CombatEngine::playCardAs()`。

### 3. 快照怎样避免旧状态覆盖新状态

[RunStateSnapshot.cpp](../src/run/logic/core/multiplayer/RunStateSnapshot.cpp) 分别编解码冒险状态和地图。房主生成的 `StateSnapshotEnvelope` 把当前状态、版本、对应请求和表现事件放在一起。

| 字段或对象 | 用途 | 客机行为 |
| --- | --- | --- |
| `stateVersion` | 标记游戏状态的先后顺序 | 已有正版本时，忽略小于或等于当前版本的快照 |
| `mapVersion`、`mapJson` | 地图单独计版本，减少重复发送 | 版本一致时复用已有地图。版本不同但消息缺少地图时，先请求重新同步 |
| `stateJson` | 保存当前玩家、房间及战斗等数据 | `applySnapshot()` 恢复状态，包括战斗中正在结算的牌与待选候选。旧数据缺少 `maxPick` 时按 `minPick` 恢复固定数量 |
| `visualEvents` | 记录这次操作应播放的变化 | 客机排队交给战斗播放器。云端从缓存响应同步请求时清空历史事件，避免重播旧攻击 |

另一个容易忽略的问题是**选牌弹窗的连续性**。同步后 `BattleService::syncNetwork()` 会重新读取本人的待选请求。若角色、数量上下限、提示和候选编号序列都没变，就沿用之前的 `requestId`。这样队友状态更新时，本人正在操作的同一个窗口仍然有效。

<a id="reconnect"></a>

### 4. 断线、离线和重新连接

| 阶段 | 实现 |
| --- | --- |
| 检测 | 客机周期性发送心跳。网络明确关闭时可直接发现断线，无消息时通过约 25 秒超时识别。房主从成员列表比较玩家 ID 与连接状态 |
| 离线 | `RunState::reconcileMembers()` 保留人物和牌组，标记离线，清除该玩家的地图投票和房间准备标记。地图重新检查一致投票，其他房间重新检查在线成员准备情况 |
| 战斗继续 | `CombatEngine::updateParticipation()` 重建要等待的玩家集合。离线玩家有未完成选择时，按候选顺序取最低要求数量。允许零张时提交空选择。随后推进剩余动作，重新检查是否可以结束回合 |
| 恢复原席位 | [断线弹窗](../src/global/rendering/scenes/DisconnectNotice.cpp) 在允许重连时调用 `reconnect()`。客户端提供原玩家编号和本次会话的凭证。服务端检查房间阶段、席位状态、内容指纹和凭证，成功后恢复该身份 |
| 恢复状态 | 重连后客户端请求同步。云端有缓存时返回最新状态并补入地图，否则向房主请求。成员状态变化后，房主也会广播完整快照 |

**恢复条件。** 意外断线时应保留原客户端进程。昵称与房间号不能证明原席位身份。主动离开、关闭程序或房主离开后，不能依靠这个流程恢复。当前实现不提供房主迁移。

<a id="heroes"></a>

## 六、四个职业怎样复用同一套战斗框架

[characters.json](../src/battle/logic/data/characters.json) 定义职业初始生命、能量、起始牌组和遗物。后续差异通过卡牌、状态、遗物钩子和专属动作表达。下面各取一个可追踪的例子。

| 职业 | 从规则到界面的实现 |
| --- | --- |
| 铁甲战士 | 初始遗物 `burning_blood` 在 `RelicHooks::onVictory()` 尝试恢复 6 点生命，受生命上限限制。实际发生治疗时发布治疗事件，再由视图反映战后生命 |
| 静谧猎手 | `survivor` 提供格挡并请求弃牌，`acrobatics` 抽牌后请求弃牌。两者共用 `RequestCardChoiceAction`、同一选牌窗口和提交接口，区别在请求前排入了什么动作 |
| 亡灵契约师 | `SummonOstyAction` 按操作者更新召唤物当前与最大生命，发布 `OstyChangedEvent` 并刷新手牌显示。`DoomCheckAction` 比较目标厄运层数与生命，满足条件后处理剩余生命与死亡 |
| 星穹摄政王 | `GainStarsAction` 更新星星资源并刷新手牌，选牌和出牌都检查星星费用。`ForgeAction` 累加本人的锻造加成，检查战斗牌堆中是否已有 `sovereign_blade`，缺少时创建临时牌 |

这些机制主要集中在 [CombatEngine.cpp](../src/battle/logic/src/battle/CombatEngine.cpp)、[CombatActions.cpp](../src/battle/logic/src/battle/CombatActions.cpp) 和 [Relic.cpp](../src/battle/logic/src/battle/Relic.cpp)。新增职业还涉及预设校验、选角界面、内容标识、联机和存档兼容性，单独增加 JSON 记录不足以完成接入。

<a id="maintenance"></a>

## 七、内容、扩展与验证

### 1. 内容从 JSON 到可执行效果

1. **加载定义。** [ContentDatabase](../src/battle/logic/src/battle/ContentDatabase.cpp) 读取卡牌、怪物、遗物、药水和事件表，扫描模组目录，将扩展名为 `.json` 的文件排序后逐个加载。构建时会把 [源数据](../src/battle/logic/data/) 复制到运行目录的 `Resources/data/`。
2. **建立公共目录。** [ContentLoader](../src/battle/logic/src/battle/content_loader.cpp) 将内部定义转换为公共目录，检查相应类型内的 `apiId` 是否有效且唯一，再载入角色和遭遇表，解析起始牌组、遗物、药水及敌人引用。`RunState::loadTeamCatalog()` 还会检查四个现有职业各有一套预设，成功后才安装新目录。
3. **决定效果实现。** `dispatchCardEffects()` 先检查按卡牌 ID 注册的自定义函数，再处理定义中的效果列表，最后进入内置卡牌分支。数值表、声明式效果和 C++ 特殊规则三者并存。桌面冒险的部分敌人组合也由 `RunState::buildEncounter()` 选择，修改遭遇表时应核对实际入口。
4. **重载与联机。** 图形端在主菜单、没有联机连接时允许按 F5 重载。修改源表后要先把文件同步到运行目录。联机各端需要使用兼容的内容与程序版本。

#### 增加一张先伤害、后施加易伤的牌

仓库提供了[完整模组示例](../Resources/mods/example_custom_pack.json.sample)。下方是其中 `mod_flare_blade` 的效果字段节选，不能单独作为完整模组使用。

```json
{
  "effects": [
    { "op": "damage", "useCardStat": true },
    { "op": "apply_power_target", "value": 2, "upgradedValue": 3, "param": "Vulnerable" }
  ]
}
```

[DeveloperApi::executeDeclarativeCardEffects()](../src/battle/logic/src/battle/DeveloperApi.cpp) 读取操作名和参数，按顺序构造动作。第一项使用卡牌自身的伤害数据，第二项给目标施加易伤。检查顺序时选一个没有易伤、神器或其他干扰效果的存活目标，比较第一击与随后一张相同基础伤害的攻击。第一击不应享受自己随后施加的易伤。

开发时先判断现有操作能否表达需求。只改费用或已有数值，优先改内容表。组合已有动作，可写效果列表。需要新的结算时机或跨回合状态，再扩展动作、状态或注册函数。新字段若要在重连后保留，还应更新快照读写并验证实际显示。

### 2. 图形端、命令行与日志怎样互相验证

[Console.cpp](../src/application/cli/Console.cpp) 解析文字命令，[Battle.cpp](../src/application/cli/Battle.cpp)、[Rooms.cpp](../src/application/cli/Rooms.cpp) 和 [Lobby.cpp](../src/application/cli/Lobby.cpp) 分别处理战斗、房间与大厅。图形端用鼠标命中手牌，文字端把输入序号转换成实际对象。两者最终使用共同的游戏规则。文字端独立运行时自行读取战斗事件，不与图形端的 `Playback` 同时消费。

[EventLog.cpp](../src/shared/EventLog.cpp) 记录玩家操作、阶段、快照、联机请求与结果。排查「点了但没有生效」时，先确认是否有请求记录，再查拒绝原因或新状态，最后核对画面是否刷新。文字命令与日志路径见[命令行手册](CLI.md)。

### 3. 从现象定位到测试

| 现象 | 建议按顺序检查 | 对应测试 |
| --- | --- | --- |
| 拿得起牌却打不出去 | `checkCard()` 的预检范围 → `hitEntity()` 目标 → `check()` / `submit()` 的拒绝原因。确认使用实例编号 | [REJ02、REJ06](../src/battle/logic/battle-tests/actions.cpp) |
| 出牌时抽回了正在结算的牌 | `inFlightCard` → 重洗时的弃牌堆 → `FinishCardPlayAction` 的排队位置 | [ACT07](../src/battle/logic/battle-tests/actions.cpp) |
| 看牌堆后抽牌顺序或动画改变 | 查询是否只排序副本 → 是否误调用 `pollEvents()` | [PILE06](../src/battle/logic/battle-tests/party_and_piles.cpp) |
| 可选牌变成必选或旧弹窗还能提交 | JSON 上下限 → `beginCardChoice()` → 快照读写 → `samePrompt()` → `submitChoice()` | [CHOICE02 至 CHOICE06](../src/battle/logic/battle-tests/party_and_piles.cpp) |
| 奖励或商店混入其他职业的牌 | 生成时的职业 → 个人货架或奖励归属 → `canReceiveOfferedCard()` | [card_offers](../tests/integration/card_offer_check.cpp) |
| 战后出现重复结算 | 核对桌面与独立接口入口 → 解绑时机 → `finishCombat()` 或 `settle()` 的调用次数 | [team_settlement、team_replay](../tests/integration/run_battle_check.cpp) |
| 队友掉线后无法继续 | 连接状态 → `reconcileMembers()` → 回合、地图投票或房间准备集合 → 快照版本 | [coop_battle_bridge](../tests/integration/coop_battle_check.cpp)、[relay_local](../server/test_cloud_server.py) |
| 规则正常但点击、动画或切场异常 | 活动触点与弹窗 → 绑定代数 → 播放锁 → 场景切换 | [qa_input](../tests/qa/interaction_win32.cpp)、[campaign_win32](../tests/integration/campaign_win32.cpp) |

按 [README](../README.md) 完成构建后，可在仓库根目录执行以下命令。第一条只检查源码结构，第二条筛选本文示例相关的测试，第三条运行完整测试。若构建目录不同，请替换 `build/campaign317`。图形用例需要可交互的 Windows 桌面。

```powershell
python -B tests/integration/check_layers.py
ctest --test-dir build/campaign317 -C Release --output-on-failure -R '^(layer_boundaries|ACT07|REJ02|REJ06|PILE06|CHOICE0[2-6]|coop_battle_bridge|card_offers|team_settlement|team_replay|relay_local)$'
ctest --test-dir build/campaign317 -C Release --output-on-failure
```

### 4. 跨层改动的交付检查

- **逻辑**　写清操作前提、成功结果、失败时保持不变的数据。新增规则应能在无窗口测试中复查。
- **交互**　验证点击、拖动、取消、重复提交和旧窗口回调。操作被拒绝后，应能继续合法操作。
- **渲染**　分别检查有动画、跳过动画和只有状态变化的三条路径。只读查看不应消耗事件。
- **联机与存档**　确认新增字段属于本场、整局还是用户设置。检查房主执行、客机恢复和单机读档是否各自覆盖需要保留的数据。
- **接口与文档**　公共行为发生变化时，同步更新[战斗接口](battle-layer-api.md)、[战斗行为指南](battle-layer-behavior-guide.md)或[单局接口](run-layer-api.md)，并在对应测试中覆盖边界条件。
