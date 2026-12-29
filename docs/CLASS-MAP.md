# SpireCampaign · 从项目架构读到类与函数

[项目首页](../README.md) · [九层职责](ARCHITECTURE.md) · [功能实现](IMPLEMENTATION.md) · [完整继承图](class-map.svg) · [离线交互索引](class-atlas.html)

**第一遍先看对象归谁管，第二遍再看方法由谁实现。** 以下图示以 `v1.1.0` 的正式工程为准。图中保留有助于理解设计的方法，省略部分参数和限定符。完整声明、重载及代码位置都在 [class-atlas.html](class-atlas.html) 内。将它下载到电脑后用浏览器打开即可，页面本身不需要联网。

| 想回答的问题 | 在离线索引中的操作 |
| --- | --- |
| 哪些类继承了某个基类？ | 打开「继承全图」，点基类。超过 6 个子类时点「展开全部」。 |
| 哪个函数必须由子类实现？ | 搜索 `IMonsterAI`，点「仅纯虚」。再查看「虚函数与重写」中的默认行为。 |
| 子类自己的头文件没有声明某个方法，为什么能调用它？ | 搜索 `Player`，点「祖先声明」，查找 `heal`。 |
| 某个函数在哪里写的？ | 搜索 `submitChoice`。点声明下方的实现路径，到本地源码查看函数体。 |
| 单局交互层为什么没有单独的商店控制类？ | 从「单局交互」进入「全部」，选择 `ShopScene`。同一个类按职责分文件实现。 |

## 1. 看懂三种关系

图中的空心三角指向**基类**，实心菱形放在**拥有者**一端，虚线指向**使用的对象**。例如 `RunState` 可以销毁当前战斗引擎而保留这次冒险，`Player` 则直接继承了战斗单位的能力。

```mermaid
classDiagram
    direction TB
    GameSession <|-- SceneNavigator
    GameSession <|-- Console
    GameSession *-- UserSettings : 用户偏好
    GameSession *-- RunState : 当前冒险
    GameSession o-- NetMultiplayerTransport : 共享连接
    RunState *-- Player : 主玩家
    RunState *-- CombatEngine : 战斗期间
    RunState *-- BattleService : 当前服务
    BattleService ..> CombatEngine : 冒险中借用
    CombatScene ..> RunState : 获取已有状态
    CombatScene *-- BattleRenderer
    CombatScene *-- Playback
    CombatScene ..> BattleInteractionLayer : 创建并绑定
    BattleInteractionLayer ..> BattleService : 提交意图
    Playback ..> BattleService : 获取事件
    Playback ..> BattleRenderer : 播放表现
    CombatEngine *-- ActionPipeline
    Combatant <|-- Player
    Combatant <|-- Monster
    class RunState {
        +combat()
        +battleService()
        +localPlayer()
    }
    class BattleService {
        +check(intent)
        +submit(intent)
        +submitChoice(requestId, actor, picks)
        +view()
        +pile(actor, type)
    }
    class CombatEngine {
        +playCardAs()
        +actions()
    }
```

图中画的是图形客户端的一局冒险。[RunState](../src/run/logic/core/model/RunState.h) 的 `combat_` 和 `localBattle_` 分别保存引擎和服务。另一个入口可以从战前快照创建独立战斗，这时 [BattleService::Impl](../src/battle/logic/src/battle/battle_impl.hpp) 还能用 `ownedEngine` 自己保存引擎。两条路径的生命周期不同。

### 图例与 C++ 关键词

| 写法 | 在项目中怎样理解 |
| --- | --- |
| `+`、`#`、`-` | 分别表示 `public`、`protected`、`private`。图中依次对应公开、受保护、私有成员。 |
| `virtual` | 通过基类指针或引用调用虚函数时，实际对象的类型决定执行哪个实现。基类可以先给出默认行为。 |
| `= 0` | 纯虚声明。还有纯虚方法尚未实现的类是抽象类，不能直接实例化。 |
| `override` | 子类明确要求编译器检查它是否真的重写了基类虚函数。参数或 `const` 写错会导致编译错误。 |
| `final` | 写在类上禁止继续派生，写在虚函数上禁止继续重写。 |
| `static` | 函数属于类，不需要具体对象。静态成员函数不能是虚函数。 |
| `~类名()` | 析构函数，用于销毁对象。通过基类指针删除派生对象时，虚析构可以保证派生类的清理逻辑执行。 |

## 2. 同一套会话怎样支持图形端和命令行端

```mermaid
classDiagram
    class GameSession {
        <<abstract>>
        +run()
        +settings()
        #saveFilePath()*
        #settingsFilePath()*
    }
    class SceneNavigator {
        +instance()$
        +startNewRun()
        -saveFilePath()
        -settingsFilePath()
    }
    class Console {
        +loop()
        +execute()
        +saveFilePath()
        +settingsFilePath()
    }
    GameSession <|-- SceneNavigator
    GameSession <|-- Console
```

[GameSession](../src/global/logic/GameSession.h) 有两个受保护的纯虚方法。图形端的 [SceneNavigator](../src/application/scenes/SceneNavigator.h) 将它们重写为私有方法，命令行端的 [Console](../src/application/cli/Console.h) 则公开这两个方法。可见性决定调用者能否用某个类型访问方法，虚函数分派决定实际执行哪一版方法。基类自己的代码可以调用这两个受保护的方法。

## 3. 战斗逻辑如何使用继承

### 3.1 玩家与怪物共用哪些能力

```mermaid
classDiagram
    class Combatant {
        #int hp_
        #int block_
        +hp() int
        +heal(amount) int
        +gainBlock(amount) int
        +isAlive() bool
    }
    class Player {
        +int energy
        +int gold
        +hasRelic(id) bool
    }
    class Monster {
        +lastMove(moveId) bool
        +lastMoves(moveId, consecutiveCount) bool
    }
    Combatant <|-- Player
    Combatant <|-- Monster
    MonsterAIRegistry ..> IMonsterAI : 选择策略
    IMonsterAI ..> Monster : 读取或修改
    IMonsterAI <|-- JawWormAI
    IMonsterAI <|-- CultistAI
    class IMonsterAI {
        <<interface>>
        +onCombatStart()
        +rollNextMove()*
    }
    class JawWormAI {
        +rollNextMove()
    }
    class CultistAI {
        +rollNextMove()
    }
```

[Combatant](../src/battle/logic/include/core/model/Combatant.h) 中只有析构函数显式写了 `virtual`。玩家和怪物都能直接用 `heal()`，无需各写一次。怪物的行动策略另有接口 [IMonsterAI](../src/battle/logic/include/core/model/MonsterAI.h)。`onCombatStart()` 默认什么也不做，`rollNextMove()` 是纯虚函数。[MonsterAI.cpp](../src/battle/logic/src/battle/MonsterAI.cpp) 中的策略类提供了各自的行动算法。

### 3.2 为什么动作队列能统一执行不同效果

```mermaid
classDiagram
    class IAction {
        <<interface>>
        +typeName()*
        +execute(ctx)*
        +visualDelay() float
    }
    class ActionBase {
        <<abstract>>
        +typeName()
    }
    class DamageAction {
        +StaticTypeName()$
        +execute(ctx)
        +visualDelay() float
    }
    class DrawCardsAction {
        +StaticTypeName()$
        +execute(ctx)
        +visualDelay() float
    }
    class ActionPipeline {
        +addToBottom(action)
        +addToTop(action)
        +stepOne(ctx)
        +runUntilIdle(ctx)
    }
    IAction <|-- ActionBase
    ActionBase <|-- DamageAction
    ActionBase <|-- DrawCardsAction
    ActionPipeline *-- IAction : 持有待执行动作
```

1. [IAction](../src/battle/logic/include/core/generic/ActionPipeline.h) 规定每个动作都能报告名称、执行规则并给出表现延迟。前两项是纯虚方法，第三项有默认值。
2. `ActionBase<Derived, ContextT>` 用 `Derived::StaticTypeName()` 实现 `typeName()`。这里把派生类自身作为模板参数传给基类，这种写法叫 **CRTP**，即奇异递归模板模式。中间基类仍然没有实现 `execute()`。
3. [DamageAction](../src/battle/logic/include/core/model/CombatActions.h) 继承 `ActionBase<DamageAction, CombatEngine>`。它重写 `execute(CombatEngine&)` 和 `visualDelay()`。伤害规则位于 [CombatActions.cpp](../src/battle/logic/src/battle/CombatActions.cpp)。
4. `ActionPipeline::stepOne()` 取出队首的 `unique_ptr<IAction<ContextT>>`，调用 `current->execute(ctx)`。取到伤害动作时执行伤害逻辑，取到抽牌动作时执行抽牌逻辑。队列只需要知道公共接口。

## 4. 为什么同一个战斗场景能实现四个基类

```mermaid
classDiagram
    class Scene["cocos2d::Scene"]
    Scene <|-- CombatScene
    IBattleSessionFlow <|-- CombatScene
    IDeckViewData <|-- CombatScene
    IGameFlowHandler <|-- CombatScene
    IBattleLayoutQuery <|-- BattleRenderer
    IBattleUiFeedback <|-- BattleRenderer
    CombatScene *-- BattleRenderer
    CombatScene ..> BattleInteractionLayer : bind
    BattleInteractionLayer ..> IBattleLayoutQuery
    BattleInteractionLayer ..> IBattleUiFeedback
    class CombatScene {
        +init()
        +update(dt)
        +onExit()
        +getDeckCards()
        +notifyBattleFinished()
        +onPauseRequested()
    }
    class BattleRenderer {
        +hitEntity()
        +hitCard()
        +setHoveredActor()
        +beginDrag()
        +present()
    }
```

在 [CombatScene::init](../src/battle/interaction/scenes/CombatScene.cpp) 中，`layer->bind(...)` 多次传入相同指针。对照 [bind 的参数表](../src/battle/interaction/battle_interaction_api.hpp)，每个位置都要求不同的接口。

| 参数 | 实际对象 | 交互层可通过它调用的代表方法 |
| --- | --- | --- |
| `layout` | `renderer.get()` 作为 `IBattleLayoutQuery` | `hitEntity()`、`hitCard()` |
| `feedback` | 同一个渲染器作为 `IBattleUiFeedback` | `beginDrag()`、`showReject()` |
| `deckData` | `this` 作为 `IDeckViewData` | `getDeckCards()` |
| `session` | 同一个场景作为 `IBattleSessionFlow` | `networked()`、`notifyBattleFinished()` |
| `gameFlow` | 同一个场景作为 `IGameFlowHandler` | `onPauseRequested()`、`onRouteRequested()` |

剩下的 `init()`、`update()` 与 `onExit()` 是场景生命周期回调。战斗交互层自身继承 `cocos2d::Layer`，内部的 `BattleInteractionLayer::Impl` 才实现 `IBattleInputHandler`。两者分别处理场景树接入与输入事件。

## 5. 联机接口、房主与中继

```mermaid
classDiagram
    class IMultiplayerTransport {
        <<interface>>
        +sendCommand(cmd)*
        +pollIncomingCommands()*
        +broadcastStateSnapshot(env)
        +pollIncomingSnapshots()
    }
    class NetMultiplayerTransport {
        +createCloudRoom()
        +joinCloudRoom()
        +suspendGuest()
        +reconnect()
        +shutdown()
    }
    IMultiplayerTransport <|-- LocalLoopbackTransport
    IMultiplayerTransport <|-- NetMultiplayerTransport
    IMultiplayerTransport <|-- SharedNetTransportAdapter
    SharedNetTransportAdapter --> NetMultiplayerTransport : 转发
    NetMultiplayerTransport ..> SpireCloudServer : TCP 消息
    SpireCloudServer *-- RoomState
    RoomState --> ClientSession
    GameSession ..> CoopAuthority : 房主调用
    CoopAuthority ..> RunState : 裁定指令
```

[传输接口](../src/shared/core/multiplayer/IMultiplayerTransport.h) 负责定义收发能力。[网络实现](../src/shared/core/multiplayer/NetTransport.h) 额外负责建房、入房和重连。[云中继](../server/spire_cloud_server.py) 是单独运行的 Python 服务，管理在线房间和消息转发。房主在 [GameSession::processNetworkCommands](../src/global/logic/NetworkSession.cpp) 中取出请求并调用 [CoopAuthority](../src/run/logic/core/multiplayer/CoopAuthority.cpp)，让客户端规则决定游戏状态如何变化。

## 6. 完整继承图与更新方式

![九层模块和全部直接继承关系](class-map.svg)

图中 **P** 表示纯虚函数，**V** 表示虚函数，**R** 表示重写。一个类若继承多个基类，会在相应分组分别出现。图中没有直接派生类的类型可在索引中搜索。独立函数按文件列出，头文件的声明和实现文件的定义分别保留。

在仓库根目录运行下列命令可重新生成 SVG 和 HTML。需要 Python 3.11 或更新版本，依赖仅用于建图。建议在 Python 虚拟环境中安装。

```powershell
python -m pip install -r tools/class_atlas/requirements.txt
python -B tools/class_atlas/generate.py
```

[生成器](../tools/class_atlas/generate.py) 按根工程的正式源码目录扫描，使用语法树识别 C++ 和 Java 声明，使用 Python 标准库解析中继。外部库只显示项目直接继承的类型。工具合并平台条件分支，跳过测试、历史副本、第三方库内部和函数体内的临时类型，专门展开 `CREATE_FUNC`。源码链接指向本地相对路径，行号随代码变动。请保留仓库目录结构，修改源码后重新生成索引。新增基类分组时同步维护 [海报布局](../tools/class_atlas/poster.py)。
