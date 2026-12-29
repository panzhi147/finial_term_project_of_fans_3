# 九模块接入与验收清单

当前交付目标为 Windows x86，基于 Cocos2d-x 3.17 和 C++17。可通过[根目录工程](../CMakeLists.txt)构建桌面程序。[运行指南](WIN32-PLAY.md)面向试玩人员，[分工矩阵](team-responsibilities.md)用于追踪负责人。

## 代码来源

| 来源 | 版本与使用范围 |
| --- | --- |
| 团队合并节点 | `aca4f32`。保留战斗服务、内容表、QA 交互、单局接口和原测试。该节点早于上一轮 Demo 补充实现 |
| [团队渲染分支](https://github.com/panzhi147/finial_term_project_of_fans_3/commit/4b85933a635ebcfa384a2d7c7c9f7817f8d9279c) | 采用该提交的 `render` 和 `Resources`，保留本工程接入改动 |
| [MySpire](https://github.com/xmycc/MySpire/commit/7767ad446f227349d0cb04d4899c78d56b41f1f7) | 使用已提交的核心、场景、界面、桌面入口、资源、测试、服务器和[原始说明](myspire/)。原工程环境说明与本版不同时，以根目录构建命令为准 |
| [MySpire v2.4.1](https://github.com/xmycc/MySpire/commit/2668d6714a8b5dd1018f87e4633553fb2f075c9f) | 桌面联机同步至该提交。使用现有场景导航器合并同帧通知，过渡中保留最后一个目标，延后消费网络更新。独立命令行客户端不在桌面包内 |

## 联机与选牌边界

- 采用上游协议版本 2。双方仍核对内容指纹。原版固定数量与等价的上下限配置可互通，改变实际选牌区间会改变指纹。房主的奖励与购买结果为准。默认中继保留本机设置，玩家可在大厅主动切换到上游中继。
- [候选规则](../src/run/logic/core/model/CardOffers.h)供桌面单局和 RUN2 共用。单局按玩家生成奖励与货架，缺少个人列表时返回空候选。显示时保留房主下标，领取或购买时按玩家重新校验。无效卡牌不扣金币，不占用领奖机会。事件、战斗效果和已有牌组不受候选规则影响。

## 九层职责和构建入口

| 编号 | 实现及维护入口 | 边界 |
| --- | --- | --- |
| B-L | [BattleService](../src/battle/logic/src/battle/battle_service.cpp) 和 [CombatEngine](../src/battle/logic/src/battle/CombatEngine.cpp) | 检查行动、推进战斗、生成视图和事件。`spire_battle` 保留原库名，`battle_logic` 为它的 CMake 别名 |
| B-I | [QA 输入](../src/battle/interaction/) 和 [CombatScene](../src/battle/interaction/scenes/CombatScene.cpp) | 将手势、按键和选择转成服务请求，锁定和恢复输入 |
| B-R | [BattleRenderer](../src/battle/rendering/battle_renderer.cpp) 和 [Playback](../src/battle/rendering/playback.cpp) | 生成布局和命中区域，播放同一条事件队列 |
| R-L | [RunState](../src/run/logic/core/model/RunState.cpp)、[Match](../src/run/logic/match.cpp)、[RunSession](../src/run/logic/run_session.cpp) | 拥有本局状态和服务，维护房间、地图、奖励、存档、合作裁定与回放协议 |
| R-I | [RoomActions](../src/run/interaction/RoomActions.cpp)、[MapInput](../src/run/interaction/MapInput.cpp) 和 [房间操作](../src/run/interaction/) | 判断点击、组织选择、提交命令、处理领取与离开 |
| R-R | [地图视图](../src/run/rendering/MapView.cpp)、[事件面板](../src/run/rendering/event_panel.cpp) 和 [房间场景](../src/run/rendering/scenes/) | 绘制与刷新节点、路线、状态栏、房间和结算 |
| G-L | [GameSession](../src/global/logic/GameSession.cpp) 和 [NetworkSession](../src/global/logic/NetworkSession.cpp) | 管理当前单局、设置、保存与恢复、网络命令和同步 |
| G-I | [全局操作](../src/global/interaction/) | 接收开局、设置、大厅和快捷键请求 |
| G-R | [全局画面](../src/global/rendering/) | 绘制主菜单、设置、联机大厅和通用控件 |

[根构建文件](../CMakeLists.txt) 按目录编译这九个模块。`spire_campaign` 汇集无窗口逻辑及公共基础设施，`campaign_ui` 汇集六个交互、渲染模块并链接导航器。逻辑不引用 Cocos。场景类保留已有声明，显示代码在 `rendering`，同一类的操作方法在 `interaction/*Actions.cpp`。这能保留 Cocos 的创建和回调方式，编译客户端时要链接整个 `campaign_ui`。

### 运行时交接

1. [AppDelegate](../src/application/AppDelegate.cpp) 设置资源搜索路径。`ContentLoader` 加载同一份正式数据，`RunState` 建立角色、牌组和遭遇。
2. [SceneNavigator](../src/application/scenes/SceneNavigator.cpp) 根据 `RunPhase` 切换场景。地图选路和战斗预览都使用 `RouteMap`。预览不提交选路，正式地图只接受可达节点。开局祝福与普通事件共用选项绑定和面板。
3. 战斗场景通过 `RunState::battleService()` 借用服务。单人模式直接操作该局的 `CombatEngine`，由 `finishCombat` 完成一次结算。画面播完后先解绑输入，再释放服务并进下一房间。
4. 联机模式通过 `GameCommand` 发往房主，`CoopAuthority` 执行命令并生成快照。`RunState::syncNetworkBattle` 在收到权威状态后重建只读视图。网络中的怪物编号与玩家编号可能相同，战斗视图使用独立标记，协议中的原编号保持不变。
5. [网络事件转换](../src/battle/logic/src/battle/network_events.cpp) 将房主的战斗表现转换为 `BattleEvent`。两种模式都由 `Playback` 独占 `pollEvents()`。联机结算以房主快照为准，末帧完成后只切换场景。
6. 旧接口创建快照战斗时，`RunSession` 通过同一个 `RunState` 管理服务、队伍快照和阶段。`Match` 保留选路及领奖命令，`RUN2` 继续使用原示例规则。快照调用方仍按 `RunDelta` 回写，桌面共享玩家对象时禁止重复应用。

### 兼容与迁移

- `Classes/`、`render/`、`src/match.hpp`、`run_session.hpp`、`compat/include/battle/QA/` 等旧头文件由 `compat/include/` 统一转发到当前实现。`createServiceCombatScene()` 与 `CombatScene::createScene()` 创建同一类型。原路径下没有并行编译的场景、交互源码或战斗静态库。
- `compat/include/battle/QA`  只存放兼容头。[输入测试](../tests/qa/)和[准备脚本](../tools/win32/)独立维护。`src/shared/content` 的 `placeholderContentCatalog()` 专供旧调用者使用，游戏内容以 `src/battle/logic/data` 为准。
- `src/application/` 保留 Win32 入口与导航。`src/shared/` 保存网络传输及通用工具。原生套接字与游戏规则分别维护。
- 旧工程若手工列举了 `.cpp`，请改用根 CMake 目标。旧包含路径和对外调用保留，重新编译静态库与调用端。此项不承诺旧二进制可直接替换。

### 内容和资源

- 正式卡表为 193 张牌、70 种敌人、41 件遗物、10 种药水、21 个事件及 4 名角色。按 MySpire 同步巨石像事件先扣 4 点最大生命再回复 50% 的规则，以及贤者之石说明。桌面遭遇组合沿用 MySpire 的 `buildEncounter`，独立战斗服务使用 `encounters.json`。
- 团队战斗画面从 `Resources/images` 读取素材。MySpire 场景优先读取 `Resources/campaign/images` 下的 233 张同名异尺寸原图，共用素材回退到默认路径。
- `Resources/mods/example_custom_pack.json.sample` 是示例。复制为同目录中的 `.json` 可启用。定义须有对应类型内唯一的 `apiId`。主菜单按 F5 可重载，进行中的战斗和联机房间保持当前数据。团队 `src/battle/logic/mods/contract.json` 只供测试使用。

## 验收范围

按 [README 的构建步骤](../README.md) 编译 Release 并运行 CTest。以下检查与应用使用同一份源码。

| 检查 | 入口与判定 |
| --- | --- |
| 目录与依赖 | [layer_boundaries](../tests/integration/check_layers.py) 检查九个目录、逻辑依赖、旧头文件和事件消费点 |
| 旧接口编译 | [legacy_interfaces.cpp](../tests/integration/legacy_interfaces.cpp) 与窗口测试一同编译，检查旧包含路径和关键返回类型 |
| 卡牌归属 | [card_offers](../tests/integration/card_offer_check.cpp) 覆盖四个职业各 128 个种子、普通战斗、精英、首领、商店、旧存档、联机个人候选、非法领取与购买、RUN2 和协议指纹 |
| 联机战斗 | [coop_battle_bridge](../tests/integration/coop_battle_check.cpp) 检查二号玩家权限、同号目标、房主裁定、事件读取、回合准备与撤销、退出战斗 |
| 战斗契约和原生内容 | [战斗检查](../src/battle/logic/battle-tests/) 验证合法与非法行动、选牌、药水、牌堆、事件和结算 |
| 团队跨层回归 | [team_settlement、team_replay](../tests/integration/run_battle_check.cpp) 覆盖结算及 RUN2 实例选牌上下限 |
| MySpire 核心 | [myspire_core](../tests/integration/myspire_tests.cpp) 执行原测试集，包含多幕、房间、合作命令、同步和本机中继。单独准备测试目录，避免引入团队测试卡 |
| 中继协议 | [relay_local](../server/test_cloud_server.py) 在本机临时端口检查房间和掉线处理 |
| QA 输入 | [qa_input](../tests/qa/interaction_win32.cpp) 使用 Cocos 的鼠标、触摸及节点生命周期 |
| 桌面流程 | [campaign_win32](../tests/integration/campaign_win32.cpp) 经过标题、点击赐福并验证最大生命、点击地图节点、战斗、牌堆、地图、暂停、存档重进、拖牌、结束回合、领取金币和继续前进。另检查 21 个事件的插图与选项节点、四类房间、放弃后重开、角色切换、单人和联机区间选牌窗口，以及二号玩家的回合准备和撤销。另验证首领奖牌、商店购买职业牌和无色牌、重复切场、过渡中切换目标以及本机中继按钮。房间类型和第二局测试手牌由测试指定，正式内容表保持原值 |

## 仍需单独安排的工作

- MySpire 该版本提供单局统计和设置，未提供完整玩家档案、跨局累计、成就解锁或独立难度选择。团队全局展示组件没有相应持久化数据源，这些项仍待实现。
- 单人战斗续局恢复战斗入口。逐步还原每个动作和动画需要额外的持久化协议。
- 已验收本机窗口和回环通信。多台实体电脑联机、公网部署、长时间断线重连和完整三幕逐房间人工通关仍需团队验收。原版移动端工程没有接入本次 Win32 构建。
