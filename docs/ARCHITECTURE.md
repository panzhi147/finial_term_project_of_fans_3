# 杀戮尖塔 · SpireCampaign 项目架构

[工程首页](../README.md) · [项目总览](../项目文档.md) · [团队分工](../team-responsibilities.md) · [接入与验收](../INTEGRATION-CHECKLIST.md)

本文以 `v1.0.1` 的[根工程构建配置](../CMakeLists.txt)为准，说明代码放在哪里、谁拥有游戏状态，以及一次操作如何从输入传到画面。正式图形客户端使用 C++17、Cocos2d-x 3.17 和 Win32 x86。

需要跟读具体方法时，请参阅[框架与功能实现说明](IMPLEMENTATION.md)。该文档按九个模块讲解实现，并以伤害计算、中途选牌和联机购买为例追踪跨层调用。

## 1. 九层职责对照

项目按两个维度划分九个模块。定位改动时，先按**状态的有效范围**选行，再按**要完成的工作**选列。模块编号沿用[团队分工](../team-responsibilities.md)。

| 业务范围 | 逻辑 · 决定操作是否合法及结果 | 交互 · 识别操作并提交请求 | 渲染 · 展示状态及变化 |
| --- | --- | --- | --- |
| **战斗** · 一场战斗 | [B-L 战斗逻辑](../battle/logic/) · 出牌、伤害、牌堆、回合、胜负 | [B-I 战斗交互](../battle/interaction/) · 拖牌、选目标、确认选牌、结束回合 | [B-R 战斗渲染](../battle/rendering/) · 战场、手牌、指向箭头、动画与音效 |
| **单局** · 一次冒险 | [R-L 单局逻辑](../run/logic/) · 地图、队伍、房间、交易、奖励与存档 | [R-I 单局交互](../run/interaction/) · 选路、购买、事件选择与领奖 | [R-R 单局渲染](../run/rendering/) · 地图、商店、牌组、奖励与结局画面 |
| **全局** · 整个游戏会话 | [G-L 全局逻辑](../global/logic/) · 游戏会话、设置、续局与联机调度 | [G-I 全局交互](../global/interaction/) · 标题菜单、大厅操作、快捷键与暂停 | [G-R 全局渲染](../global/rendering/) · 大厅、菜单、断线提示与通用控件 |

以商店为例，商品价格和能否购买由 [ShopModel](../run/logic/core/model/ShopModel.cpp) 决定，鼠标移入哪件商品、点击后提交什么请求由 [ShopSceneActions](../run/interaction/ShopSceneActions.cpp) 处理，商品和详情面板由 [ShopScene](../run/rendering/scenes/ShopScene.cpp) 绘制。后两个文件分别实现同一个 `ShopScene` 类的不同方法，查找功能时要同时看目录和方法名。

## 2. 从程序入口找到游戏状态

[Win32 入口](../application/win32/main.cpp)根据启动参数选择运行方式。默认由 [AppDelegate](../application/AppDelegate.cpp) 初始化窗口、资源搜索路径和内容库，再由 [SceneNavigator](../application/scenes/SceneNavigator.cpp) 打开标题场景。指定 `--bycmd` 时直接进入[命令行客户端](../application/cli/)，复用游戏逻辑、设置和存档。

下图表示图形客户端中的对象关系。**持有**表示负责保存对象并管理其生命周期，**引用**表示使用已有对象。

```mermaid
flowchart TD
    Nav["SceneNavigator · 场景切换"] -->|继承| Session["GameSession · 游戏会话"]
    Session -->|持有| Settings["UserSettings · 用户设置"]
    Session -->|持有| Run["RunState · 当前冒险"]
    Session -->|联机时持有| Net["NetMultiplayerTransport · 网络连接"]
    Run -->|战斗期间持有| Engine["CombatEngine · 战斗规则"]
    Run -->|为界面提供| Service["BattleService · 战斗公共接口"]
    Service -.->|引用当前引擎| Engine
    Nav -->|进入战斗场景| Scene["CombatScene · 组装交互与渲染"]
    Scene -.->|绑定已有服务| Service
```

| 状态 | 管理位置 | 何时变化 |
| --- | --- | --- |
| 用户偏好、当前冒险、网络连接 | [GameSession](../global/logic/GameSession.h) | 修改设置、开始或继续冒险、进入或退出联机 |
| 队伍、主牌组、金币、地图、房间阶段 | [RunState](../run/logic/core/model/RunState.h) | 选路、交易、战斗结算、领奖或恢复存档 |
| 战斗手牌、能量、格挡、敌方行动 | [CombatEngine](../battle/logic/src/battle/CombatEngine.cpp) | 出牌、触发效果、敌方行动或回合切换 |
| 拖动目标、选中项、待播动画 | [BattleInteractionLayer](../battle/interaction/battle_interaction_layer.cpp) 与 [Playback](../battle/rendering/playback.cpp) | 操作、取消、播放或退出场景 |

**战斗有两种接入方式。** 桌面冒险从 [RunState::startCustomCombat](../run/logic/core/model/RunState.cpp) 进入战斗，单机服务引用当前引擎，联机服务通过 `syncNetworkBattle()` 绑定同步后的状态。使用[单局公共接口](../run-layer-api.md)的调用方从 [Match](../run/logic/match.cpp) 和 [RunSession](../run/logic/run_session.cpp) 进入，由 `RunState::beginSnapshot()` 用战前快照创建服务。每局选择一个入口，避免重复创建战斗。

## 3. 一张牌从拖动到结算

以下流程以单机图形客户端为例。联机模式下，提交后的裁定过程见第 4 节。

| 步骤 | 调用位置 | 输入与结果 |
| --- | --- | --- |
| 1. 识别操作 | [输入监听](../battle/interaction/battle_interaction_input.cpp) → [操作处理](../battle/interaction/battle_interaction_actions.cpp) | 识别鼠标或触摸操作，确定操作者、卡牌实例和目标。 |
| 2. 预检与提交 | [交互服务调用](../battle/interaction/battle_interaction_service.cpp) | 拿牌前调用 `checkCard()`，确定目标后可用 `check()` 预检，确认操作时调用 `submit()`。 |
| 3. 执行规则 | [BattleService](../battle/logic/src/battle/battle_service.cpp) → [CombatEngine](../battle/logic/src/battle/CombatEngine.cpp) | 服务重新校验请求。通过后调用 `playCardAs()`，推进战斗并更新视图。拒绝时向交互层返回原因。 |
| 4. 处理后续选择 | [战斗公共接口](../battle/logic/include/spire/battle/battle_service_api.hpp) | 若进入 `AwaitChoice`，读取 `pendingChoice()`，用匹配的请求编号和操作者调用 `submitChoice()`。候选不能重复，数量须在闭区间 `[minPick, maxPick]` 内。 |
| 5. 呈现结果 | [Playback](../battle/rendering/playback.cpp) → [BattleRenderer](../battle/rendering/battle_renderer.cpp) | 根据只读视图刷新画面，按事件顺序播放出牌、伤害和状态变化。 |
| 6. 战斗收尾 | [CombatScene::update](../battle/interaction/scenes/CombatScene.cpp) → [RunState::finishCombat](../run/logic/core/model/RunState.cpp) | 战斗结束后等待动画播放完毕，解除场景绑定，再由单局层汇总统计并进入奖励或结局。 |

### 读取状态的约定

- **查看当前状态**用 `view()`。查看抽牌堆、弃牌堆、消耗堆用 `pile(actor, type)`。抽牌堆按展示规则排序，列表顺序不能用于预测下一张牌。
- **播放变化过程**用 `pollEvents()`。调用会取走并清空事件，图形客户端只由 `Playback::tick()` 消费。需要记录日志时复用已取出的事件批次，避免动画遗漏。
- **结束战斗**时先检查 `finished()`，再读取 `outcome()`。`notifyBattleFinished()` 只设置结束标记，输入回调中不得销毁服务。

完整接口及异常处理见[战斗 API](../battle-layer-api.md)和[战斗行为指南](../battle-layer-behavior-guide.md)。

## 4. 联机时谁决定结果

联机采用**房主裁定**。客机提交操作，房主执行规则并发布结果。局域网可直接连接房主，云端房间通过[中继服务器](../server/spire_cloud_server.py)转发消息。中继负责房间、连接、重连凭证和快照缓存，战斗与交易规则仍由房主执行。

```mermaid
sequenceDiagram
    participant C as 客机
    participant N as 网络传输（直连或云中继）
    participant H as 房主
    participant R as 单局与战斗逻辑
    C->>N: 提交 GameCommand
    N->>H: 传递操作请求
    H->>R: CoopAuthority 校验并执行
    alt 操作通过
        R-->>H: 新状态、版本号、表现事件
        H-->>N: 广播状态快照
        N-->>C: 应用新版本并更新画面
    else 操作被拒绝
        H-->>N: 返回拒绝原因
        N-->>C: 提示提交者
    end
```

**发送成功只表示请求已发出。** 例如联机购买卡牌时，客机等待房主确认后再显示金币和牌组变化。排查不同步问题时，按下表顺序查找。

| 环节 | 源码入口 | 检查内容 |
| --- | --- | --- |
| 提交与传输 | [GameSession.cpp](../global/logic/GameSession.cpp)、[NetTransport.cpp](../shared/core/multiplayer/NetTransport.cpp) | 本机玩家编号、请求编号、连接与发送结果 |
| 房主处理 | [NetworkSession.cpp](../global/logic/NetworkSession.cpp)、[CoopAuthority.cpp](../run/logic/core/multiplayer/CoopAuthority.cpp) | 请求是否到达、是否被拒绝、房主是否广播结果 |
| 客机恢复 | [RunStateSnapshot.cpp](../run/logic/core/multiplayer/RunStateSnapshot.cpp) | 状态版本是否更新、地图版本是否匹配、是否需要重新同步 |
| 表现收尾 | [CombatScene.cpp](../battle/interaction/scenes/CombatScene.cpp) | 是否收到表现事件、动画是否完成、是否执行延迟切场 |

两个同名文件分别承担不同工作。[单局的 CoopCoordinator.cpp](../run/logic/core/multiplayer/CoopCoordinator.cpp) 负责命令编解码和分派，[战斗的 CoopCoordinator.cpp](../battle/logic/src/battle/CoopCoordinator.cpp) 实现 `TurnSyncBarrier`，记录参战玩家的回合准备状态。

## 5. 源码、配置与构建边界

### 正式构建使用哪些目录

| 构建目标 | 来源与用途 |
| --- | --- |
| `spire_battle` | [战斗构建配置](../battle/logic/CMakeLists.txt)编译 `battle/logic/src/battle/*.cpp`，生成独立的 C++17 静态库。战斗规则不依赖 Cocos2d-x 窗口。 |
| `spire_campaign` | 汇总单局逻辑、全局逻辑和 [shared](../shared/) 中的传输、日志与通用代码，链接战斗库。 |
| `campaign_ui` | 汇总六个交互和渲染模块及场景导航，接入 Cocos2d-x。 |
| `SpireCampaign` | 组装 Win32 入口、应用初始化和命令行客户端，生成可执行程序。 |

**维护战斗实现时以 [battle/logic](../battle/logic/) 为准。** [battle/integration](../battle/integration/) 保留了独立集成源码，根工程未编译这份副本。它与根目录的 [integration](../integration/) 测试目录用途不同。

公共头文件以 [battle/logic/include/spire/battle](../battle/logic/include/spire/battle/) 为准。根目录的 [battle_service_api.hpp](../battle_service_api.hpp) 转发到正式接口。[battle/battle_layer](../battle/battle_layer/) 保留旧接口资料。`Classes/`、`render/`、`src/`、`proj.win32/` 等路径用于兼容旧引用，新业务实现放在九层对应目录。

### 内容与资源

[battle/logic/data](../battle/logic/data/) 保存角色、卡牌、怪物、遭遇、事件、药水和遗物七类 JSON 定义。构建时复制到运行目录的 `Resources/data/`，启动时由 `RunState::loadTeamCatalog()` 调用 [ContentLoader](../battle/logic/src/battle/content_loader.cpp) 读取。[Resources](../Resources/) 还保存图片、字体和模组等资源。

修改卡牌数值时编辑源 JSON 并重新构建。新增效果若现有规则无法表达，还需修改战斗逻辑。若问题是商店或奖励出现其他职业的牌，先检查单局层的 [CardOffers.h](../run/logic/core/model/CardOffers.h)、[ShopModel.cpp](../run/logic/core/model/ShopModel.cpp) 和 [RewardGenerator.cpp](../run/logic/core/model/RewardGenerator.cpp)。详见[内容配置指南](../battle-content.md)。

### 平台范围

[战斗输入](../battle/interaction/battle_interaction_input.cpp)和[地图输入](../run/interaction/MapInput.cpp)已有触摸监听，[商店详情](../run/interaction/ShopSceneActions.cpp)仍由鼠标悬停触发。当前根工程的图形目标要求 MSVC 和 Win32。仓库中的引擎模板与[上游移动端资料](myspire/MOBILE_BUILD.md)供移植参考，当前版本尚未交付 Android 或 iOS 客户端。

## 6. 修改后的验证

在仓库根目录执行以下命令。第一项只需 Python，后续命令使用按 [README](../README.md) 配置的 Release 构建目录。

```powershell
python -B integration/check_layers.py
cmake --build build/campaign317 --config Release
ctest --test-dir build/campaign317 -C Release --output-on-failure
```

[层级检查脚本](../integration/check_layers.py)核对九个目录、逻辑层的直接头文件依赖、部分渲染层操作、旧路径转发头及图形端事件消费点。它只检查源码结构，行为仍需通过测试验证。

| 改动范围 | 优先运行的测试 |
| --- | --- |
| 战斗接口、卡牌效果与选择规则 | `native_integration`、[战斗接口测试](../battle/logic/battle-tests/) |
| 奖励、商店与单局结算 | `card_offers`、`team_settlement`、`team_replay` |
| 联机裁定与中继 | `coop_battle_bridge`、`myspire_core`、`relay_local` |
| 窗口、输入与场景切换 | `qa_input`、`campaign_win32`，需可交互的 Windows 桌面 |
