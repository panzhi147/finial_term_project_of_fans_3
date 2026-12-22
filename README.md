# 单局层接入说明

[单局层 API 参考](run-layer-api.md) · [单局层行为指南](run-layer-behavior-guide.md) · [配套战斗层 API](https://github.com/panzhi147/finial_term_project_of_fans_3/blob/be1cbc1e7f9bb1ed1b3087bb68272425954f1ce6/battle-layer-api.md)

[分工文档第 3 节](team-responsibilities.md)规定战斗服务的所有权和事件读取顺序。[行为指导书第 3 节](https://github.com/panzhi147/finial_term_project_of_fans_3/blob/be1cbc1e7f9bb1ed1b3087bb68272425954f1ce6/battle-layer-behavior-guide.md)说明输入、结算与重演。

## 文件与依赖

- `run_session.hpp / .cpp` 管理跨房间队伍、战斗服务、增量回写和结算通知。
- `src/match.hpp / .cpp` 管理路线、房间、奖励和整局状态。单局层不依赖本地 `content.hpp`。
- 调用方传入同一版本的 `ContentRegistry`、`EffectLibrary` 和 `MatchConfig`。两个库须比单局对象活得更久。初始队伍按出战顺序放进 `config.party`，角色 ID 唯一且非零。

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

本地使用 MSVC C++17、Win32 x86 验证。使用 battle_layer 提交 be1cbc1 的 battle/logic/include 和 spire_battle 静态库，内容从同一版本的 data 目录加载。请勿把旧的同名头文件放在官方路径之前。

## 官方战斗层接入

1. 使用 ContentLoader::loadFromDirectory 加载内容和预设，使用 buildSnapshotFromPreset 创建角色。将快照中的每个角色放入 RunPlayer::character。
2. 金币只读写 character.gold。Gold 增量是有符号变化量，药水增量按槽位更新，RelicCounter 写入新的计数。卡牌编号在所属角色的牌组内唯一。
3. RunSession 通过 BattleService::tryCreate 创建战斗，失败时读取 startError()。战斗交互层的 notifyBattleFinished 只表示逻辑结束，仍须等待渲染收尾和解除绑定。
4. 编译 run_session.cpp 和 src/match.cpp 时把 battle/logic/include 加入搜索路径，并链接同版本的 spire_battle。不要链接旧版 src/battle.cpp 或 src/content.cpp。
