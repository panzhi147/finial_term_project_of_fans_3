# 单局逻辑层与全局逻辑层

## 新版入口

| 模块 | 入口 | 用途 |
| --- | --- | --- |
| 单局流程 | [RunState](run/logic/core/model/RunState.h) | 初始化角色，生成地图，进入房间，结算战斗并推进章节 |
| 房间规则 | [model](run/logic/core/model) | 事件、商店、营火、奖励、牌组与物品管理 |
| 单局存档 | [SaveManager](run/logic/core/model/SaveManager.h) | 读写单人冒险的 JSON 存档 |
| 联机 | [multiplayer](run/logic/core/multiplayer) | 处理主机指令、地图投票、遗物分配和状态同步 |
| 全局会话 | [GameSession](global/logic/GameSession.h) | 持有单局状态，管理设置、存档和网络连接 |
| 快照战斗 | [Match](run/logic/match.hpp) 和 [RunSession](run/logic/run_session.hpp) | 按队伍快照开战，回写增量，记录 RUN2 路线和奖励选择 |

应用继承 `GameSession`，实现 `saveFilePath()` 和 `settingsFilePath()`。通过 `run()` 访问同一份单局状态。继续冒险时调用 `restoreAdventure()`，它会在读档后恢复房间。联机时跳过单人存档的写入和删除。

`Match` 通过 `RunSession` 持有独立的 `RunState`。同一场战斗只使用一条结算路径，避免同时调用 `Match::finishBattle()` 和 `RunState::finishCombat()`。RUN2 只记录快照模式的部分操作，继续游戏使用 JSON 存档。

## 工程依赖

使用 C++17，将仓库根目录加入头文件搜索路径，按完整工程配置提供 `core/`、`shared/`、`spire/battle/` 和 `json/`。编译 `run/logic`、`global/logic` 及其子目录中的实现文件，并配套使用同版的战斗、网络和公共模块。本分支不含完整的独立构建环境。

## Match 快照模式

[接口参考](run-layer-api.md) · [行为指南](run-layer-behavior-guide.md) · [团队分工](team-responsibilities.md)

以下流程仅适用于快照模式。调用方提供 `ContentRegistry`、`EffectLibrary` 和 `MatchConfig`，两个库的生命周期覆盖整局。

## 一场战斗

1. 整章模式由队首角色调用 `match.apply({CommandType::Route, id, index})`。单场模式在构造时开战。
2. B-I 和 B-R 通过 `match.battle()` 借用同一个服务。B-I 负责操作和选择，暂停时停止提交。B-R 独占事件队列，读取视图，分发表现事件。
3. 开场和操作后检查 `match.battleFinished()`。返回 true 后停止输入，服务仍存在，页面仍为 Battle。
4. B-R 播完收尾或明确跳过。交互层、渲染层解除回调并放弃所有借用引用后，由场景协调者调用 `match.finishBattle()`。借出的指针在成功结算后失效。
5. 单局层按角色 ID 在胜利和失败时都回写结果。成功时返回 Applied，普通胜利进入 Reward，失败或最终战进入 Result。重复调用返回 NoBattle。Pending 表示尚未结束。InvalidDelta 时恢复队伍，保留战斗服务，进入 Error。
6. 每名队员通过 `match.apply({CommandType::Reward, id, index})` 领取一次奖励。全部领取后推进关卡。全局层通过 `match.subscribe(...)` 接收已确认的结果，按事件中的统计更新档案。

未结束的战斗允许主动放弃。先解除场景引用，再调用 `match.abandonBattle()`，成功时进入 Abandoned，保留战前队伍，不读取结果或发布胜负事件。

## 单局记录与测试范围

`writeReplay` 和 `readReplay` 使用 RUN2，记录初始队伍、种子、模式、版本及选路、领奖操作。读取时由调用方核对内容版本和规则版本。战斗中禁止写入。完整重演还需外部提供战斗行动与选择记录。旧 RUN1、LIGHT1、LIGHT2 文件不兼容。

示例前两场从 1、2、4 号遭遇选路，第三场从内容库中选择第一幕的第一个首领。奖励牌池、回复量与首场遗物是示例规则。加载方须保证对应定义存在。
