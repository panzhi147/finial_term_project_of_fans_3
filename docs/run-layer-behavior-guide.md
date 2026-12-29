# 单局层行为指南

> `Match` 和 `RunSession` 是保留的单局调用入口。`RunSession` 内部使用 `RunState` 持有服务和阶段。桌面客户端与旧回放使用不同的路线规则，同一局只创建一个入口。详见[九层接入说明](INTEGRATION-CHECKLIST.md)。

[API 参考](run-layer-api.md) · [团队分工](team-responsibilities.md) · [配套战斗层行为指南](battle-layer-behavior-guide.md)

下文的选路、领奖和 RUN2 记录流程适用于 `Match`。桌面端继续单人冒险时，`GameSession::restoreAdventure()` 先通过 [SaveManager](../src/run/logic/core/model/SaveManager.h) 读取 JSON 存档，再调用 `RunState::prepareLoadedRoom()` 恢复房间。联机时不写入或删除单人存档。

## 1. 通用约定

由场景协调者持有 Match。战斗交互层和渲染层借用同一个服务，只有单局层负责销毁。所有服务调用在同一逻辑线程完成。战斗结束、表现结束、结算成功是三个不同的时刻。

## 2. 跨层调用顺序

| 时机 | 负责模块 | 操作 |
|---|---|---|
| 启动 | G-L、B-L | 加载并校验内容和效果，保持两个库有效 |
| 开局 | G-I、G-L、R-L | 确认角色和种子，按出战顺序建立初始队伍。创建 Match 后立即订阅结果 |
| 选路 | R-I、R-R、R-L | 展示 routes()，队首提交路线下标。按 page() 切换 |
| 进房 | R-L | 确认 battle() 非空，绑定交互与渲染。服务构造后可能已经结束 |
| 输入 | B-I | AwaitAction 时校验并提交操作，AwaitChoice 时回答当前请求。暂停期间停止提交 |
| 表现 | B-R | 同一处读取 pollEvents() 并分发给动画、音效和日志。需要跨帧的数据先复制 |
| 收尾 | B-I、B-R | 停止输入，播放剩余事件或明确跳过。解除回调、监听和服务引用 |
| 结算 | R-L | 调用 finishBattle()，按返回值和新页面处理 |
| 领奖 | R-I、R-R、R-L | 按角色调用 prizesFor(id)，跳过值为 0 的空位。提交时保留原下标，claimed(id) 为 true 后禁用重复领取 |
| 整局结束 | G-L、R-L | 根据 RunEnded 处理档案和跨局统计，Result 页面展示最终结果 |

## 3. 正常流程

```mermaid
flowchart TD
    Start[创建 Match] --> Mode{整章模式}
    Mode -->|是| Route[Route 选择路线]
    Mode -->|否| Battle[Battle 持有战斗服务]
    Route -->|选路成功| Battle
    Battle --> Check{battleFinished}
    Check -->|否| Battle
    Check -->|是| End[停止输入并等待收尾]
    End --> Release[解除交互和渲染引用]
    Release --> Settle{finishBattle}
    Settle -->|InvalidDelta| Err[Error 保留现场]
    Settle -->|Applied| Outcome{战败或最终战}
    Outcome -->|是| Result[Result 整局结束]
    Outcome -->|否| Reward[Reward 分别领奖]
    Reward -->|第一场全员领完| Route
    Reward -->|第二场全员领完| Battle
    Battle -->|进行中确认放弃并解绑| Abandoned[Abandoned 不结算]
```

## 4. 场景接入示例

下面的函数由宿主在逻辑线程调用。两个布尔参数由宿主维护，分别表示收尾已完成或已跳过，以及交互和渲染均已解除引用。每次进入新房间要重置标记，并撤销旧房间的延迟回调。

```cpp
#include "src/match.hpp"

void leaveRoom(spire::Match &match, bool playbackDone, bool detached)
{
    if (match.page() != spire::Page::Battle || !match.battleFinished())
        return;
    if (!playbackDone || !detached)
        return;

    const auto result = match.finishBattle();
    if (result == spire::run::Settlement::InvalidDelta) {
        // 保留现场，宿主显示 match.error()。
        return;
    }
    if (result == spire::run::Settlement::Applied) {
        // 旧服务已失效。按 match.page() 打开奖励页或结果页。
    }
}
```

- 交互回调 notifyBattleFinished() 只记录结束信号。不要在回调栈内立即释放服务。
- 使用渲染分支的 Playback 时，选择接收 BattleService 引用的 tick 重载。不要再通过 Match 取事件。最后一批事件尚未交给播放器前，播放队列为空不代表收尾完成。
- 暂停保留服务。主动放弃时先解绑，再调用 abandonBattle()。若返回 false 且战斗已结束，走正常收尾流程。
- 全局层登记统计时使用回调参数中的 stats。不要同时在 BattleWon 和 RunEnded 中重复累计同一场伤害。

## 5. 联调差异

以下为指定版本的本地联调记录，其他分支的代码没有随本文档修改。

| 版本 | 需要核对的内容 |
|---|---|
| battle_layer · be1cbc1 | 使用同一套正式头文件、静态库和 JSON 内容，直接使用 tryCreate 和牌堆查询 |
| interaction_slayer · 574fdf4 | Cocos2d-x 3.17 单点触摸监听器使用 setSwallowTouches(true) |
| rendering_layer · 36e579c | playback.cpp 中的 RelicTriggered、EnergyGain 不在该版公共事件枚举内。run_visuals.hpp 仍使用旧目录和 Match 视图接口，需要改为从官方内容库构建显示数据、从服务读取表现 |

## 6. 联合验收

| 用例 | 操作 | 预期 |
|---|---|---|
| R01 | 使用 ID 17 和 29 的两名角色，牌组中存在相同 uid | 允许开战，按角色区分实例 |
| R02 | 非队首选路或提交越界下标 | 返回 false，不进入房间，不增加历史 |
| R03 | 开场即结束或最后一击击败敌人 | 仍可读取开场或最后一批事件，收尾前服务有效 |
| R04 | 提前结算、正常结算、重复结算 | 依次返回 Pending、Applied、NoBattle |
| R05 | 先增加金币再提供错误 owner | 整批回滚，无胜负通知，服务保留 |
| R06 | 使用两瓶同名药水中的第二瓶 | 只标记第二个槽位已消耗 |
| R07 | 战败并产生生命变化 | 结果写回，进入 Result，先发 BattleLost 再发 RunEnded |
| R08 | 对未结束战斗确认放弃 | 服务释放，保留战前队伍，不发布胜负 |
| R09 | 一名角色重复领奖 | 第二次拒绝，其他队员仍可领取 |
| R10 | 打完整章并读取 RUN2 | 两轮全员领奖后进入首领战，记录可恢复初始队伍和单局操作 |
