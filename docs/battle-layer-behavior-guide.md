# 战斗层接入与行为指南

> [九层客户端](INTEGRATION-CHECKLIST.md) 的单人和联机战斗共用 `CombatScene`、`BattleService`、QA 输入和 `Playback`。单人模式由 `RunState::finishCombat` 结算，联机由房主裁定。本文的独立快照构造和手动增量回写仅适用于快照调用方。

## 客户端接入补充

- 从 `RunState::battleService()` 借用服务。离开战斗前解除交互绑定。下一个房间须重新取得服务，禁止保存跨房间指针。
- 联机模式下，`submit` 或 `submitChoice` 的 `accepted` 表示本机校验和命令发送成功。房主仍可能拒绝操作。界面在权威快照到达后更新，拒绝原因通过 `coopNoticeText()` 显示。`run()` 不会替房主推进战斗。
- `readyActors` 仅列出本机可操作的角色。玩家已准备且仍可撤销时，`options` 仅提供 `EndTurn`，再次提交即取消准备。强制结束的角色无法撤销。只显示本机玩家的选牌请求。
- 直接使用 `BattleView` 或 `ActionOption::targets` 里的编号，不要将网络协议中的原始怪物编号直接传给战斗接口。联机结束后以房主快照为准，`outcome()` 不承担网络存档或全队增量回放。断线重同步不会补发历史表现事件。
- `Playback` 统一消费单人和联机事件。状态栏、交互层和浮窗只读 `view()`、`pile()` 等查询结果。

本指南面向单局逻辑（R-L）、战斗交互（B-I）、战斗渲染（B-R）与全局逻辑（G-L）开发者。战斗逻辑（B-L）负责实现和维护 `battle_service_api.hpp` 中的 `BattleService`。示例使用 C++17。

**接入入口**　每场战斗由 R-L 创建一个 `BattleService`。B-I 提交玩家请求，B-R 消费表现事件，R-L 在结束后回写结果，G-L 通过单局事件更新档案。模块编号见[项目开发分工与协作规范](team-responsibilities.md)，战斗核心的调度与效果实现见[战斗层 API 参考](battle-layer-api.md)。

> 本版以 `CombatEngine` 为执行核心。已有调用可继续使用，新增内容装配、目标预览、事件实例编号和药水槽位回写。迁移清单见[第 10 节](#10-实现差异与验收)。

## 目录

1. [通用约定](#1-通用约定)
2. [启动与依赖装配](#2-启动与依赖装配)
3. [单局层](#3-单局层)
4. [交互层](#4-交互层)
   - [浏览战斗牌堆](#46-浏览战斗牌堆)
5. [渲染层](#5-渲染层)
6. [全局层](#6-全局层)
7. [跨层行为矩阵](#7-跨层行为矩阵)
8. [错误与边界](#8-错误与边界)
9. [逐帧集成示例](#9-逐帧集成示例)
10. [实现差异与验收](#10-实现差异与验收)

## 1. 通用约定

### 1.1 先判断服务状态

**稳定点**是战斗完成当前可自动执行的步骤后，等待下一次输入或已结束的位置。构造、成功的 `submit()` 和 `submitChoice()` 都会同步推进到稳定点。调用方每次只处理一条输入，返回后重新读取 `status()`。

| `ServiceStatus` | 允许的输入 | 本次更新应做什么 |
| --- | --- | --- |
| `AwaitAction` | 出牌、使用药水、结束某角色的行动 | 从 `view().readyActors` 选择有权操作的角色，再查 `options(actor)` |
| `AwaitChoice` | 仅回答当前选择请求 | 读取 `pendingChoice()`，按请求指定的角色显示候选项 |
| `Finished` | 停止提交 | R-L 读取 `outcome()`，B-R 继续处理剩余事件和收尾表现 |

`run()` 用于显式推进。正常场景更新无需重复调用。服务状态决定能做什么，界面还可在播放动画或暂停时暂缓接收输入。

### 1.2 查询、提交与读取

| 调用 | 对状态的影响 | 调用方约束 |
| --- | --- | --- |
| `status()`、`finished()`、`options()`、`checkCard()`、`checkPotion()`、`check()`、`pendingChoice()` | 查询或校验，不提交操作 | 结果反映查询时刻。不能用旧结果代替提交时的校验 |
| `submit()`、`submitChoice()` | 成功后推进，拒绝时状态不变 | 检查 `accepted` 和 `reason`。失败时不得自行扣费、移牌或播放成功动画 |
| `pile(actor, type)` | 返回指定牌堆的卡牌视图副本 | 打开或刷新牌堆窗口时查询。列表不包含真实抽牌顺序 |
| `view()` | 借用当前 `BattleView` | 需要跨提交使用时先复制。每次推进后重新读取，避免保留子对象引用 |
| `pollEvents()` | 取走自上次轮询以来的全部事件并清空队列 | 由 B-R 统一调用，向动画、音效等组件分发同一批数据 |
| `outcome()` | 借用终局结果 | 仅在 `finished()` 为真后读取。服务销毁前复制后续需要的数据 |

所有服务调用均由同一逻辑线程执行。来自其他线程的输入先排队交给逻辑线程。当前范围为合作 PvE，角色归属校验、消息定序和传输由联机模块负责。

## 2. 启动与依赖装配

`battle_service_api.hpp` 依赖同一版本的 `battle_layer_api.hpp`。各目标应使用同一套头文件及配套实现，避免混用文档目录和工程目录中布局不同的 `ContentRegistry` 定义。

| 步骤 | 主责模块 | 交付与检查 |
| --- | --- | --- |
| 1. 加载定义 | G-L、B-L | 调用 `ContentLoader::loadFromDirectory` 加载七张表与可选扩展。加载失败保留原内容并报告原因 |
| 2. 注册效果 | B-L、G-L | 文件内容直接走原生效果与命名操作，默认构造 `EffectLibrary` 即可。手工配置可绑定效果编号 |
| 3. 组装输入 | R-L | 建立非空 `BattleSnapshot::party` 和 `BattleConfig`，保留重演所需的初始副本 |
| 4. 创建服务 | R-L | 调用 `tryCreate`，先检查是否成功。随后按首个稳定点分派界面 |
| 5. 绑定场景 | B-I、B-R | 借用服务，读取首个视图，取出开场事件。服务的所有权留在 R-L |

数据表结构见[内容配置和扩展](battle-content.md)。以下示例假定内容已成功加载。`BattleService` 禁止拷贝，单局对象持有返回的独占指针。

```cpp
#include "spire/battle/battle_service_api.hpp"
#include <memory>
#include <utility>

namespace spire::battle::example {

std::unique_ptr<BattleService> startBattle(
    BattleSnapshot snapshot, BattleConfig config,
    const ContentRegistry& content, const EffectLibrary& effects, std::string& error) {
    return BattleService::tryCreate(
        std::move(snapshot), config, content, effects, &error);
}

}  // namespace spire::battle::example
```

## 3. 单局层

### 3.1 行为清单

| 编号 | 行为 | 调用 | 说明 |
| --- | --- | --- | --- |
| R1 | 进入战斗 | 构造 `BattleService` | 完成队伍初始化、敌人生成、洗牌和首轮意图准备 |
| R2 | 多角色队伍 | 填 `snapshot.party` | 数组顺序决定展示与遍历顺序 |
| R3 | 暂停战斗 | 停止调用 `submit()`、`submitChoice()` 和 `run()` | 逻辑不会自己推进 |
| R4 | 恢复战斗 | 读取 `status()` 后恢复交互 | 无需额外 API |
| R5 | 放弃战斗 | 销毁 `BattleService` | 不产生 `outcome` |
| R6 | 查询是否结束 | `finished()` | 与 `status() == ServiceStatus::Finished` 一致 |
| R7 | 读取结果 | `outcome()` | 仅结束后有效 |
| R8 | 应用结果 | 遍历 `outcome().deltas` | 按 `owner` 定位角色并处理变更 |
| R9 | 处理失败 | 检查 `outcome().victory` | 失败时仍需应用 `deltas` |
| R10 | 发布领域事件 | 单局层自己的事件总线 | 战斗层不发布成就事件 |
| R11 | 统计上报 | `outcome().stats` | 累计场次，并记录完整轮数、出牌及伤害统计 |
| R12 | 重演、调试 | 重新构造并逐条提交 | 保存完整输入和版本，见第 3.4 节 |
| R13 | 清理 | 销毁服务 | 先解除输入回调与渲染引用 |

### 3.2 构建快照

| 输入 | 填写规则 |
| --- | --- |
| `BattleSnapshot::party` | 顺序固定，支持 1 至 4 名角色。角色 `id` 唯一、稳定且不为 `kNoEntity` |
| `PlayerSnapshot` | 传入 `id`、`characterId`、`heroClass`、`hp`、`maxHp`、`maxEnergy`、`gold`、`deck`、`relics` 和 `potions` |
| `CardInstance` | `uid` 标识具体实例，`defId` 指向卡牌定义。同名牌必须可区分。升级与临时费用修正分别存入 `upgraded`、`costDelta` |
| `BattleConfig` | 设置 `seed`、`act`、`floor`、`room`、`encounter` 和 `ascension`。固定联调场景使用真实遭遇编号。传 0 时按幕与房间选取，结果从 `view().encounter` 读取 |

构造时快照按值传入。战斗过程中，R-L 不再通过修改原快照改变战斗，也不根据中间视图提前改写本局的永久牌组或生命值。

### 3.3 结算与回写

将“是否已处理本场结果”保存在本场战斗的单局控制对象中。`finished()` 在后续更新中仍会返回 `true`，不能把它当成只触发一次的通知。

1. 确认战斗结束且尚未处理，复制 `BattleOutcome`。先校验全部 `owner` 和相关物品编号，再按返回顺序应用 `deltas`。
2. 记录 `stats`，标记本场结果已处理，再向全局层发布一次结算通知。若回写失败，保留现场，避免对已经写入的条目重复累加。
3. 依据 `victory` 进入胜利或失败分支。两条分支都需要处理已产生的生命变化和药水消耗。
4. 等待收尾表现完成或明确跳过，解除场景回调与服务引用，销毁服务，再切换页面。

| `RunDelta::Kind` | R-L 的处理 |
| --- | --- |
| `Hp`、`MaxHp` | 将目标角色的生命值或生命上限**设为** `a` |
| `Gold` | 将 `a` **加到**对应的金币余额，可为负值 |
| `AddCard`、`RemoveCard`、`UpgradeCard` | 根据 `card` 和约定的实例匹配规则操作本局牌组。同名卡须避免误删或误升级 |
| `ConsumePotion` | `a` 为 `PotionId`，`b` 为原槽位。仅清空该槽，不移动其他药水 |
| `GainPotion` | 在槽位 `b` 写入药水 `a`，按产生顺序处理消耗后再次补充 |
| `RelicCounter` | 把遗物 `a` 的持久计数设为 `b` |
| `AddRelic` | 将 `a` 解释为 `RelicId`，更新目标角色的遗物 |

### 3.4 暂停、放弃与重演

暂停时停止提交行动与选择，不调用 `run()`。恢复时先获取当前状态和提示。主动放弃尚未结束的战斗时，清理回调并销毁服务，单局模块按放弃规则处理，不读取未完成的结果。

当前接口不提供战斗中途存档。重演时使用完整快照、配置、内容及规则版本重建服务，按原顺序提交行动和选择答案。逐步比较稳定点、视图与事件序列。`finalSeed` 仅作结果记录，不能单独恢复战斗。

## 4. 交互层

### 4.1 行为清单

| 编号 | 行为 | API 顺序 | 说明 |
| --- | --- | --- | --- |
| I1 | 初始化 | `status()`、`view()` | 绑定服务，建立 UI |
| I2 | 查询可行动角色 | `view().readyActors` | 同时检查服务状态与角色操作权限 |
| I3 | 刷新面板 | `view()` | 生命、能量、手牌与敌方意图 |
| I4 | 选中角色 | 本地状态 | 只影响后续 `options(actor)` |
| I5 | 查看可用动作 | `options(actor)` | 含出牌、药水、结束回合 |
| I6 | 检查出牌资格 | `checkCard(actor, uid)` | 开始拖动前校验费用与行动限制 |
| I7 | 高亮合法目标 | `options(actor)[i].targets` | 按 `kind`、`actor`、`itemUid` 匹配选项 |
| I8 | 无目标牌出牌 | `check`/`submit`，`target=kNoEntity` | 仅在操作确认后提交 |
| I9 | 有目标牌拖拽 | `checkCard` → 拖拽 → `check` → `submit` | 悬停时用 `previewCard(actor, uid, target)` 获取目标相关预览 |
| I10 | 取消拖拽 | 本地取消，不调用逻辑 | 状态未变 |
| I11 | 使用药水（拖拽前） | `checkPotion(actor, slot)` | 检查存在、未消耗、可用 |
| I12 | 使用药水（提交） | `check` → `submit` | `kind=UsePotion` |
| I13 | 结束某角色回合 | `submit(req)`，类型为 `EndTurn` | 可先 `check` |
| I14 | 处理提交结果 | 检查 `IntentResult` 与 `status()` | 决定是否继续操作、处理选择或退出 |
| I15 | 处理拒绝 | `RejectReason` 分支 | 见第 8.1 节 |
| I16 | 选择请求 | `pendingChoice()` | `AwaitChoice` 时 |
| I17 | 提交选择 | `submitChoice(id, actor, picks)` | 数量、范围、归属校验 |
| I18 | 多角色切换 | `readyActors` + `options(actor)` | 每个角色独立资源 |
| I19 | 自动、托管 | `options` + `check` + `submit` | 不需要额外 API |
| I20 | 战斗结束 | `status() == ServiceStatus::Finished` | 停止提交，由 R-L 读取结算结果 |
| I21 | 暂停、菜单 | 停止提交 | 保留服务与待选请求 |
| I22 | 重连、重开 | 由 R-L 重建服务 | 清除旧回调与交互状态 |
| I23 | 浏览抽牌堆、弃牌堆或消耗牌堆 | `pile(actor, type)` | 按角色和牌堆类型查询，关闭窗口不提交行动 |

### 4.2 请求字段

| `ActionKind` | `actor` | `itemUid` | `target` |
| --- | --- | --- | --- |
| `PlayCard` | 出牌角色 | 手牌实例 `uid` | 需要单体目标时填候选实体 ID，否则填 `kNoEntity` |
| `UsePotion` | 使用药水的角色 | 药水槽位下标，0 是有效槽位 | 取自该药水选项的 `targets`，无须指定时填 `kNoEntity` |
| `EndTurn` | 结束行动的角色 | 0 | `kNoEntity` |

`SingleEnemy` 和 `SingleAlly` 需要选择目标，后者可包含自己。`None`、`Self`、`AllEnemies`、`RandomEnemy` 和 `AllAllies` 不要求指定单体。界面以 `ActionOption::needsTarget` 和 `targets` 为准，随机目标由战斗逻辑决定。

### 4.3 出牌、使用药水与结束行动

1. **按下。** 读取当前角色和物品编号。出牌调用 `checkCard(actor, uid)`，使用药水调用 `checkPotion(actor, slot)`。这一步只判断能否开始操作。
2. **选择目标。** 在当前 `options(actor)` 中按动作类型和物品编号查找对应选项。选项顺序没有约定。找不到时刷新界面，取消拖动时只清理本地状态。
3. **确认。** 按第 4.2 节填写完整请求。先调用 `check()`，通过后调用 `submit()`。即使前一次检查通过，仍须处理提交时的拒绝。
4. **同步。** 提交成功后重新查询 `status()`，按当前稳定点决定下一次操作。输入层不自行移动逻辑手牌、扣费或扣血。

```cpp
#include "spire/battle/battle_service_api.hpp"

namespace spire::battle::example {

IntentResult confirm(BattleService& service, const IntentRequest& request) {
    const auto checked = service.check(request);
    if (!checked.accepted) return checked;
    return service.submit(request);
}

IntentResult playCard(BattleService& service, EntityId actor,
                      std::uint32_t uid, EntityId target = kNoEntity) {
    return confirm(service, {ActionKind::PlayCard, actor, uid, target});
}

IntentResult usePotion(BattleService& service, EntityId actor,
                       std::uint32_t slot, EntityId target = kNoEntity) {
    return confirm(service, {ActionKind::UsePotion, actor, slot, target});
}

IntentResult endTurn(BattleService& service, EntityId actor) {
    return confirm(service, {ActionKind::EndTurn, actor, 0, kNoEntity});
}

}  // namespace spire::battle::example
```

**结束行动的重复输入。** 当同一玩家阶段内还有队友可以行动时，已结束的角色再次提交会被拒绝。最后一名角色结束后，服务可能已经完成敌方行动并进入下一轮。此时相同的 `EndTurn` 可能结束新一轮的行动。每次点击只提交一次，场景切换或轮次变化时清除积压的输入。

### 4.4 回答选择

一名队员触发选择会暂停全队的普通操作。进入 `AwaitChoice` 后读取 `pendingChoice()`，按值保存提示，使用 `requestId` 避免重复创建弹窗。若状态要求选择但没有提示，记录接入错误，暂停普通操作并检查服务实现。

- 使用原提示中的 `actor` 和 `requestId`。`picks` 填 `ChoiceOption::id`，每个编号必须属于本次候选集且不能重复。已选数量在闭区间 `[minPick, maxPick]` 内时允许确认。上下限相同表示定量选择。
- 以当前提示为准。例如配置为 `[0,3]`，实际只剩 2 张候选时显示“可选 0～2 张”，初始就可以确认。只有 `minPick == 0` 时才可提交空列表。关闭弹窗不会取消逻辑请求。当前接口没有独立的取消方法。
- 数量越界会收到 `ChoiceMismatch`，保留当前弹窗和未完成请求。收到拒绝后重新获取提示，不得把旧答案改为新请求号后自动重发。成功后仍可能立即出现下一次选择。

```cpp
#include "spire/battle/battle_service_api.hpp"

namespace spire::battle::example {

IntentResult answer(BattleService& service, const ChoicePrompt& shown,
                    const std::vector<EntityId>& picks) {
    return service.submitChoice(shown.requestId, shown.actor, picks);
}

}  // namespace spire::battle::example
```

### 4.5 多角色与托管

每个角色独立维护手牌、能量、遗物和药水。切换角色时清除上一个角色的拖动记录并重新查询动作。`readyActors` 说明角色是否具备行动条件，联网时另由服务器验证操作者权限。

托管逻辑复用同一套查询与提交接口。每次根据当前状态选定一条合法请求，提交后重新评估。需要目标却没有候选项时跳过该选项。遇到 `AwaitChoice` 时按提示生成答案。超时、断线和托管策略由上层实现。

### 4.6 浏览战斗牌堆

接口声明和字段语义见 [API 参考第 5.1 节](battle-layer-api.md#51-按角色查询战斗牌堆)。B-I 负责确定角色和牌堆，B-L 提供只读数据，B-R 显示列表与滚动区域。

1. **显示入口。** 从对应角色的 `drawPileCount`、`discardPileCount`、`exhaustPileCount` 读取张数。点击时记录角色的实体 ID 和 `PileType`，不要把队伍下标或当前行动者列表当作角色 ID。
2. **打开窗口。** 确认角色仍在 `view().party` 中且允许查看。按窗口页签选择查询类型，把返回的独立副本交给 B-R。若沿用交互设计中的 `getDeckCards()`，由适配器保存当前角色与所选牌堆，并把查询结果传给 `openDeck(cards)`。无需将三个牌堆合并，也无需单独维护牌堆镜像。
3. **刷新内容。** 切换角色、切换牌堆或窗口打开期间战斗已推进时重新查询。仅滚动窗口时复用现有副本。空堆显示空状态，角色已离开队伍时关闭窗口或重新选择角色。
4. **关闭窗口。** 清理本地滚动与选中状态，重新检查 `status()`。浏览不会结束回合、回答选择或取消待选请求。若处于 `AwaitChoice`，返回原选择流程。

```cpp
#include "spire/battle/battle_service_api.hpp"

namespace spire::battle::example {

// 调用方传入当前选择的角色与页签，每次只查询一个牌堆。
std::vector<BattleCardView> openPile(const BattleService& service,
                                     EntityId actor, PileType tab) {
    return service.pile(actor, tab);
}

}  // namespace spire::battle::example
```

| 窗口页签 | 查询 | 显示规则 |
| --- | --- | --- |
| 抽牌堆 | `service.pile(actor, PileType::Draw)` | 使用服务返回的展示顺序，提示“已隐藏抽牌顺序”。不标记下一张牌 |
| 弃牌堆 | `service.pile(actor, PileType::Discard)` | 最早弃置的牌在前 |
| 消耗牌堆 | `service.pile(actor, PileType::Exhaust)` | 最早进入消耗牌堆的牌在前 |

同名牌按 `uid` 区分，卡图和名称按 `defId`、`nameKey` 查找，升级标记取 `upgraded`。牌堆卡片仅供查看，不能从此窗口发起 `PlayCard`。预览字段为 `-1` 时不显示伤害或格挡预览。

## 5. 渲染层

### 5.1 行为清单

| 编号 | 行为 | API | 说明 |
| --- | --- | --- | --- |
| V1 | 加载静态资源 | 资源映射表 | 按定义 ID 和本地化键查询资源 |
| V2 | 初始化布局 | `view()` | 服务构造后读取首个视图 |
| V3 | 每帧刷新面板 | `view()` | 血量、能量、手牌、敌人意图 |
| V4 | 消费事件 | `pollEvents()` | 每帧一次，取走即清空 |
| V5 | 战斗开始演出 | `BattleStarted` 事件 | 首个稳定点前产生 |
| V6 | 出牌动画 | `CardPlayed` + `view().party[i].hand` 差异 | `payload` 是 CardId，`cardUid` 标记实例 |
| V7 | 抽牌、重洗动画 | `CardDrawn` / `DeckShuffled` | 抽牌：抽牌堆→手牌。重洗：弃牌堆→抽牌堆 |
| V8 | 弃牌、消耗动画 | `CardDiscarded` / `CardExhausted` | `payload` 是 CardId，`cardUid` 标记实例 |
| V9 | 药水动画 | `PotionUsed` | `payload` 是 PotionId，`slot` 标记槽位 |
| V10 | 伤害飘字 | `Damage` | `amount`、`target` |
| V11 | 治疗、格挡 | `Heal` / `BlockGain` / `BlockCleared` | 治疗与新增格挡读取 `amount`，清零按 `target` 处理 |
| V12 | 状态图标 | `StatusApplied` | `payload` 是 StatusId |
| V13 | 死亡动画 | `Death` | `target` |
| V14 | 敌人行动 | `EnemyActed` | `payload` 是 MoveId |
| V15 | 回合提示 | `RoundStarted` / `PlayerTurnEnded` | 按轮次显示提示，必要时从 `view().round` 获取 |
| V16 | 选择高亮 | `pendingChoice()` + `view()` | 复用 B-I 的当前提示 |
| V17 | 结束演出 | `BattleEnded` 与 R-L 提供的胜负信息 | 通知 R-L 收尾完成 |
| V18 | 音效/VFX | 同一事件流 | 不需要额外 API |
| V19 | 暂停、后台 | 与输入同步暂停 | 保留已取出的待播事件 |
| V20 | 大量事件积压 | 批量取出，分帧播放 | 与输入端协调播放速度和操作节奏 |
| V21 | 牌堆详情窗口 | B-I 传入的 `BattleCardView` 列表 | 显示卡牌、升级标记、空状态与滚动区域，隐藏实际抽牌顺序 |

### 5.2 视图与事件的分工

`view()` 给出当前稳定点的完整展示数据。`pollEvents()` 返回上次读取之后发生的表现事件。构造后也可能有开场事件。每次场景更新由 B-R 统一取一批，再将同一批数据交给动画与音效组件。第 9 节给出逐帧示例。

| 读取位置 | 主要内容 |
| --- | --- |
| `view().party[i]` | 角色 ID、生命与上限、格挡、能量、存活和结束标记、状态、遗物、药水及牌堆数量 |
| `view().party[i].hand` | 手牌实例 `uid`、定义 `defId`、费用、升级、目标规则、名称键和预览。预览为 `-1` 时不显示具体数值 |
| `view().enemies[i]` | 敌方实体与定义编号、生命、格挡、状态及 `intentMove`、`intentName`、`intentHits`、`intentBlock`、`intentTargets`、`intentValue` |
| `view().round`、`view().readyActors` | 当前轮次与可行动角色编号。数组下标仅用于遍历，提交时使用实体 ID |

### 5.3 事件到表现

`BattleEvent` 的 `source` 和 `target` 表示参与实体。`kNoEntity` 表示系统来源或没有目标。`toPlayer` 标记目标所属阵营。`payload` 的含义由事件类型决定，未定义的字段不得用于推断业务状态。

| 事件 | 主要字段 | 表现建议 |
| --- | --- | --- |
| `BattleStarted` | — | 入场、BGM、开场镜头 |
| `CardPlayed` | `source`、`cardUid`、`payload`=CardId | 手牌飞向中央、卡面放大 |
| `CardDrawn` | `target`、`cardUid`、`amount = 1` | 每张牌产生一个事件，从抽牌堆移入该角色的手牌 |
| `DeckShuffled` | `target`、`amount` | 按实际移入张数播放重洗，先于依赖这次重洗的抽牌 |
| `CardDiscarded` | `target`、`cardUid`、`payload` | 手牌飞向弃牌堆 |
| `CardExhausted` | `target`、`cardUid`、`payload` | 手牌消散、消耗堆 |
| `PotionUsed` | `source`、`slot`、`payload`=PotionId | 药水投掷、破碎 |
| `Damage` | `source`、`target`、`amount`、`blocked` | 受击、飘字、震屏 |
| `Heal` | `target`、`amount` | 绿色数字、光效 |
| `BlockGain` | `target`、`amount` | 护盾值跳动 |
| `BlockCleared` | `target` | 回合开始时清除自然归零的格挡。保留格挡时不播放清零动画 |
| `StatusApplied` | `target`、`payload`、`amount` | 状态图标叠加、减少 |
| `Death` | `target` | 倒地、淡出 |
| `EnemyActed` | `source`、`payload`=MoveId | 敌人动作、技能特效 |
| `RoundStarted` | `amount`=轮数 | 回合横幅 |
| `PlayerTurnEnded` | — | 玩家阶段结束提示 |
| `BattleEnded` | — | 胜负结算 |

### 5.4 动画与状态同步

1. 需要连续动画时，保存当前显示数据的副本。服务推进后按顺序将事件交给本地播放队列。
2. 动画按本地时间推进。已经取走的事件由表现模块保存，不能通过再次调用 `pollEvents()` 重取。
3. 播放完成或用户跳过后，以最新 `view()` 校准生命、格挡、手牌和牌堆数量。伤害事件的 `amount` 用于约定的提示，不能从结算后的生命值再扣一次。
4. 即使已处于 `Finished`，仍须处理剩余事件。根据服务状态完成退出，避免因缺少个别动画事件而一直等待。

### 5.5 区分同名卡牌

`CardPlayed.source` 和 `cardUid` 唯一定位该角色打出的实例，`payload` 供查找卡牌定义。抽牌、弃牌和消耗使用 `target` 与 `cardUid`。普通出牌进入弃牌堆不保证额外发出 `CardDiscarded`，播放结束时以最新牌堆和手牌视图为准。

### 5.6 悬停预览与多人意图

`previewCard(actor, uid, target)` 不扣费、不消耗随机数，也不清空事件。无效请求返回空值，及时撤下旧提示。预览是针对当前目标的估计值，不能据此更新实际生命。多段、连锁和条件效果以服务结算为准。

敌方同时攻击多人时，`intentTargets` 列出目标，`intentTarget` 仅在单目标时有效。优先从 `intentName`、`intentHits` 和 `intentBlock` 绘制招式信息。`intentValue` 为首名存活目标的单击估值。每个角色的受击数值和格挡吸收量以对应 `Damage` 事件为准。

## 6. 全局层

### 6.1 结算通知

G-L 负责应用启动与跨局数据管理。R-L 将本场结果应用到单局后，向全局发布一次结算通知。全局逻辑不持有 `BattleService`，也不读取战斗表现队列。即使两个岗位由同一成员兼任，仍保持此调用边界。

### 6.2 行为清单

| 编号 | 行为 | 数据来源 | 说明 |
| --- | --- | --- | --- |
| G1 | 成就解锁 | 单局层领域事件 | 例如首次胜利，特殊条件按统计口径核验 |
| G2 | 跨局统计 | 事件携带的 `BattleStats` | 场次、回合、伤害 |
| G3 | 解锁内容 | 单局层、内容表 | 全局层保存已解锁内容的 ID |
| G4 | 战斗内成就 | `BattleStats` 或扩展字段 | 细分指标需扩展结果契约 |
| G5 | 排行榜、上报 | 单局层上报 | 战斗层不接触网络 |
| G6 | 反作弊 | 服务器重算 | 用完整初始状态及有序输入日志复核 |
| G7 | 跨局存档 | 全局档案管理 | 不持有 `BattleService` |
| G8 | 新手引导 | 交互层、渲染层 | 全局层只提供触发条件 |
| G9 | 成就展示 | 全局层 UI | 不访问战斗状态 |

### 6.3 统计与成就

结算通知建议包含本局与本场的关联标识、`victory` 和 `stats`。需要追溯时，可按业务需求附带 `deltas` 摘要、版本及 `finalSeed`。这些通知字段由单局和全局模块约定，不能假定服务已经提供独立的战斗编号。

| 数据 | 可支持的用途 | 使用限制 |
| --- | --- | --- |
| `victory` | 胜负统计、首次胜利 | 放弃未结束的战斗不生成战斗结果 |
| `stats.rounds`、`stats.cardsPlayed` | 完整轮数、全队出牌总数 | 当前显示轮次与已完成轮数可能不同 |
| `stats.damageDealt`、`stats.damageTaken` | 总伤害统计 | 判定无伤前须确认统计是否包括格挡、直接失去生命等情况 |
| `deltas` | 消耗品、卡牌与角色变化记录 | 单局已应用的变更不得由全局再次写入 |

需要单回合击杀数等细粒度条件时，由 B-L 在实际结算时累计，并与 R-L、G-L 约定结果字段。不得依赖动画是否播放来发放成就。

## 7. 跨层行为矩阵

| 行为 | R-L 单局逻辑 | B-I 战斗交互 | B-R 战斗渲染 | G-L 全局逻辑 |
| --- | --- | --- | --- | --- |
| 进入战斗 | 组装快照并创建服务 | 读取状态并绑定操作 | 初始化视图，取开场事件 | 提供已装载的共享依赖 |
| 查看牌堆 | 保持服务有效 | 按角色和页签调用 `pile()` | 展示卡牌副本 | 无直接调用 |
| 出牌或使用药水 | 保持服务有效 | 检查、选择目标、确认提交 | 显示候选目标，播放结果 | 无直接调用 |
| 结束行动 | 等待稳定点 | 提交一次 `EndTurn` | 表现阶段变化与敌方行动 | 无直接调用 |
| 待选择 | 保留服务 | 读取提示并提交答案 | 呈现选择与反馈 | 无直接调用 |
| 暂停与恢复 | 保留本场对象 | 暂停提交，恢复时重新查询 | 保留待播队列 | 管理应用前后台状态 |
| 正常结束 | 只回写一次，通知全局并转场 | 停止提交并解除绑定 | 处理剩余事件、报告收尾完成 | 更新档案与统计 |
| 主动放弃 | 清理并销毁未完成的服务 | 清除旧输入 | 释放场景引用 | 按单局的放弃通知处理 |
| 重演 | 根据初始记录重建 | 重放行动和选择 | 按需展示 | 不重复计入档案 |

## 8. 错误与边界

### 8.1 拒绝原因

| `RejectReason` | 出现场景 | 交互层处理 |
| --- | --- | --- |
| `None` | 请求通过 | 检查 `accepted` 后按当前稳定点处理 |
| `BattleFinished` | 结束后还提交 | 关闭输入层 |
| `ActorNotFound` | actor 已不存在 | 刷新角色列表 |
| `ActorDead` | 角色倒地 | 禁用该角色 |
| `ActorEndedTurn` | 已结束回合 | 禁用该角色 |
| `WrongPhase` | 不在可行动阶段、正在选择 | 忽略或刷新状态 |
| `ItemNotFound` | 手牌实例不存在或药水槽位无效 | 刷新手牌、药水栏 |
| `NotEnoughEnergy` | 能量不足 | 置灰、提示 |
| `ForbiddenByRule` | 当前规则限制使用 | 置灰并说明原因 |
| `PotionConsumed` | 药水已用 | 刷新药水栏 |
| `InvalidTarget` | 目标非法 | 取消拖拽、高亮合法目标 |
| `ChoiceMismatch` | 请求号、角色或选择内容不匹配 | 保留未完成的请求，重新读取当前提示 |

### 8.2 常见异常

| 现象 | 优先检查 |
| --- | --- |
| 提交后界面仍显示旧手牌 | 是否保留了上次 `view()` 的引用，是否在表现完成后重新读取视图 |
| 某个组件收不到事件 | 是否有多个组件分别调用 `pollEvents()`，或当前版本尚未生成对应事件 |
| 同一动画重复播放 | 检查输入是否重复提交、同一批事件是否重复分发或监听器是否重复绑定。连续空轮询不会重新生成旧事件 |
| 提交后没有变化 | 先检查 `accepted` 和 `reason`，再对照角色、实例、费用、目标与当前状态 |
| 选择无法继续 | 检查请求号、应答角色、选项编号与数量。确认服务已经实现选择提示和恢复 |
| 结果被重复应用 | 检查是否在每次 `finished()` 为真时重复回写，或在多个页面各自处理了结果 |
| 战斗结束后崩溃 | 检查场景是否仍持有服务、视图、手牌元素或结果对象的旧引用 |

## 9. 逐帧集成示例

每场战斗创建一个 `SceneStep`。场景在逻辑线程的每次更新中调用一次 `tick()`，随后将控制权交回 Cocos2d-x。`Port` 是示例定义的场景适配接口，由单局、交互和渲染代码共同实现。它不属于 `BattleService` 的公共声明。

```cpp
#include "spire/battle/battle_service_api.hpp"
#include <utility>

namespace spire::battle::example {

struct Port {
    virtual ~Port() = default;

    // B-R 按值接收事件，推进已有动画，返回是否仍在播放。
    virtual bool present(std::vector<BattleEvent> batch, float dt) = 0;
    virtual void draw(const BattleView& view) = 0;

    // B-I 每次最多处理一条输入。没有新输入时立即返回。
    virtual void action(BattleService& service) = 0;
    virtual void choice(BattleService& service, ChoicePrompt prompt) = 0;
    virtual void missingPrompt() = 0;

    // R-L 接收结果副本。退出场景的操作安排在 tick() 返回后。
    virtual void settle(BattleOutcome result) = 0;
};

class SceneStep {
    bool settled_ = false;

public:
    // true 表示可以解除回调并退出本场战斗。
    bool tick(BattleService& service, Port& port, float dt) {
        if (settled_) return true;
        if (port.present(service.pollEvents(), dt)) return false;
        port.draw(service.view());

        switch (service.status()) {
        case ServiceStatus::AwaitAction:
            port.action(service);
            break;
        case ServiceStatus::AwaitChoice: {
            auto prompt = service.pendingChoice();
            if (prompt) port.choice(service, std::move(*prompt));
            else port.missingPrompt();
            break;
        }
        case ServiceStatus::Finished:
            settled_ = true;
            port.settle(service.outcome());
            return true;
        }
        return false;
    }
};

}  // namespace spire::battle::example
```

该示例采用先播放、再接收输入的顺序。本次输入产生的事件由下一次更新取走。没有新事件时，`present()` 仍须推进现有动画。`draw()` 不保存视图引用，`choice()` 按请求号复用弹窗，`missingPrompt()` 记录错误并阻止非法提交。

`settle()` 将结果交给 R-L。示例标记只防止同一个 `SceneStep` 重复交接。若场景可重建，R-L 还需在本场战斗的持有对象中记录回写状态。销毁服务前，确保输入回调、表现任务和延迟操作都不再访问服务。

## 10. 实现差异与验收

### 10.1 本版的验证边界

| 能力 | 当前实现 | 联调要求 |
| --- | --- | --- |
| 数据加载 | JSON 基础表和按文件名合并的扩展，定义编号与表中行序无关 | 先校验 `tryCreate` 返回值，加载失败时显示错误 |
| 操作 | 单体、群体、友方、费用、药水和选择按当前稳定点判断 | 渲染或网络延迟后重新校验，禁止提前扣费 |
| 多人 | 每名队员独立结束，选择期间全队暂停 | 选择面板绑定请求指定的角色，不能固定为队伍首位 |
| 事件 | 开场、出牌、抽弃、消耗、药水、状态、受击、回合与收尾等由事件队列提供 | 渲染层唯一消费，已取走的批次由表现层保留 |
| 结算 | 输出最终生命、上限、药水槽位、金币和遗物计数变化，按实际变化生成 | R-L 自行保证一次应用，并另外处理关卡奖励 |
| 工程范围 | 不包含场景生命周期、联机收发、动画、地图选项执行、存档和成就 | 仍需由对应层执行以下跨模块验收 |

自动回归使用 [64 个公共接口场景](../src/battle/logic/battle-tests/README.md)。[独立集成测试](../src/battle/logic/tests/native_integration.cpp) 扩展检查真实角色和遭遇、第二名队员的选择、连续选牌和升级区间、击杀奖励、外部扩展及内容重载。

### 10.2 联调验收清单

以下为团队联调清单，自动测试通过后仍需在游戏界面中核对。首轮固定数据及 A01 至 A06 用例见[项目开发分工与协作规范](team-responsibilities.md)。

- [ ] **开场与查询**　组装非空队伍，核对首个稳定点、手牌、能量和敌方意图。连续查询不扣费、不改变牌序。
- [ ] **普通攻击**　角色 `11` 使用实例 `301` 攻击目标 `81`。攻击值 8，目标初始生命 12、格挡 3。确认最终生命 7、格挡 0，能量与手牌只变化一次。编号为测试数据，实际请求取自视图。
- [ ] **拒绝请求**　对不存在的目标提交请求，核对 `InvalidTarget`。视图、牌堆、能量与未取事件均不因拒绝而改变。
- [ ] **药水与选择**　两瓶同种药水只消耗指定槽位。错误答案保留当前请求，正确答案恢复一次，重复答案不得再次付费或重放效果。
- [ ] **多人行动**　一名角色结束后，仍可由其他存活角色操作。最后一名角色结束后，检查是否进入下一轮或终局。
- [ ] **查看牌堆**　分别查看两个角色的三个牌堆，核对列表长度与同一稳定点的计数。检查同名牌、升级牌、空堆和无效角色。确认弃牌与消耗牌的入堆顺序。
- [ ] **查询无副作用**　两场战斗使用相同种子、快照和输入，仅在其中一场重复查询并修改返回副本。比较后续抽牌与重洗结果，确认未取事件仍能正常读取。
- [ ] **重洗与表现**　抽牌堆耗尽且弃牌可用时，重洗事件先于依赖此次重洗的抽牌事件。连续两次取事件且中间没有推进时，第二批为空。
- [ ] **收尾与回写**　分别覆盖胜利、失败、主动放弃。验证结算只处理一次，旧场景回调不能访问已销毁的服务。
- [ ] **重演**　使用相同版本、初始输入和行动及选择记录，逐步比较状态、事件与最终结果。

## 附录　API 反查表

| 调用目的 | 调用 |
| --- | --- |
| 安全创建服务 | `BattleService::tryCreate(...)` |
| 查询指定目标的手牌预览 | `previewCard(actor, uid, target)` |
| 查询当前阶段 | `status()` |
| 查询可行动角色 | `view().readyActors` |
| 读取手牌与敌方意图 | `view()` |
| 查看抽牌堆、弃牌堆或消耗牌堆 | `pile(actor, PileType::Draw)`、`pile(actor, PileType::Discard)`、`pile(actor, PileType::Exhaust)` |
| 列出当前合法动作 | `options(actor)` |
| 检查出牌资格 | `checkCard(actor, uid)` |
| 检查药水使用资格 | `checkPotion(actor, slot)` |
| 校验完整请求 | `check(intent)` |
| 提交出牌、使用药水或结束行动 | `submit(intent)` |
| 查询当前选择 | `pendingChoice()` |
| 提交选择答案 | `submitChoice(id, actor, picks)` |
| 取走表现事件 | `pollEvents()` |
| 读取结算结果 | `finished()` / `outcome()` |
| 开始或重演战斗 | 构造 `BattleService` |
| 放弃战斗 | 销毁 `BattleService` |
