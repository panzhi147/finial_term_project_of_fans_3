# 单局层 API 参考

> `Match` 和 `RunSession` 是保留的单局调用入口。`RunSession` 内部使用 `RunState` 持有服务和阶段。桌面客户端与旧回放使用不同的路线规则，同一局只创建一个入口。详见[九层接入说明](INTEGRATION-CHECKLIST.md)。

[接入说明](../README.md) · [行为指南](run-layer-behavior-guide.md) · [Match 声明](../compat/include/src/match.hpp) · [RunSession 声明](../compat/include/run_session.hpp)

适用范围为当前分支的 C++17 独立单局库，配套 [battle_layer 的公共接口](../src/battle/logic/include/spire/battle/battle_service_api.hpp) 与 [数据类型](../src/battle/logic/include/spire/battle/battle_layer_api.hpp)。

新版实现位于 [Match](../src/run/logic/match.hpp) 和 [RunSession](../src/run/logic/run_session.hpp)。下方的旧路径头文件会转发到这里，已有调用方可以继续使用。桌面客户端通过 [GameSession](../src/global/logic/GameSession.h) 的 `run()` 访问 [RunState](../src/run/logic/core/model/RunState.h)。

## 1. 接入与迁移

场景持有一个 `spire::Match`。它内部的 `spire::run::RunSession` 管理队伍、战斗服务和结果回写。使用 Match 时不要再为同一房间创建第二个 RunSession。所有操作在同一逻辑线程执行。

使用根 CMake 工程并链接 `spire_campaign`。实现位于 [run_session.cpp](../src/run/logic/run_session.cpp) 和 [match.cpp](../src/run/logic/match.cpp)，原有头文件路径继续有效。仅需逻辑时配置 `-DSPIRE_DESKTOP=OFF`。应用启动时用 [ContentLoader](../src/battle/logic/include/spire/battle/content_loader.hpp) 加载数据。两个库由调用方持有，生命周期覆盖整局。

```cpp
#include "src/match.hpp"
#include <spire/battle/content_loader.hpp>
#include <memory>
#include <utility>

std::unique_ptr<spire::Match> createRun(
    const spire::battle::ContentRegistry &content,
    const spire::battle::EffectLibrary &effects,
    const spire::battle::CharacterPreset &hero)
{
    auto snapshot = spire::battle::ContentLoader::buildSnapshotFromPreset(hero, 17);
    spire::MatchConfig config;
    config.seed = 200;
    config.party.push_back({snapshot.party.at(0)});
    config.names.push_back(hero.name);
    return std::make_unique<spire::Match>(content, effects, std::move(config));
}
```

| 旧调用 | 现行约定 |
|---|---|
| `Match(catalog, effects, config)`、`config.heroes` | 传入只读内容库和效果库，`config.party` 保存实际初始队伍 |
| `player.gold` | 统一读写 `player.character.gold`，只保存一份余额 |
| `match.view()`、`match.takeEvents()` | B-R 借用 `match.battle()`，统一读取视图和事件 |
| `match.apply(...)` 提交战斗操作 | B-I 调用战斗服务。Match 只接受选路和领奖 |
| `Match::sync()` | 检查 `battleFinished()`，收尾和解绑后调用 `finishBattle()` |

## 2. 公开方法

### 2.1 Match

构造函数为 `Match(const battle::ContentRegistry &content, const battle::EffectLibrary &effects, MatchConfig config)`。整章模式从 Route 开始，单场模式直接开战。空队伍或单场创建失败进入 Error。

| 方法 | 返回与使用条件 |
|---|---|
| `config() const`、`party() const` | 只读引用。前者是初始配置，后者是当前队伍，战斗中实时血量请读战斗视图 |
| `page() const`、`stage() const` | 当前 Page 和已完成全队领奖的关卡数。stage 从 0 开始 |
| `routes() const`、`prizes() const` | 分别按值返回 2 个 EncounterId、3 个 CardId。无参数领奖接口默认查询队伍中首个未领取的角色 |
| `prizesFor(EntityId actor) const` | 按值返回 3 个 CardId。多人界面按领奖者查询。角色不存在或候选不足时，空位为 0，禁用该位置 |
| `apply(Command c)` | 成功处理单局操作返回 true 并写入历史。拒绝返回 false，查看 error() |
| `claimed(EntityId id) const` | 当前领奖状态，角色未知也返回 false |
| `battle()` | 借用 BattleService 指针，无服务时为 nullptr。禁止自行释放 |
| `battleFinished()` | 有服务且逻辑结束时返回 true，不取走事件，不改变页面 |
| `finishBattle()` | 返回 run::Settlement，详见第 5 节 |
| `abandonBattle()` | 只允许放弃进行中的战斗。成功进入 Abandoned，保留战前队伍 |
| `victory() const`、`stats() const` | 最近一次成功结算的胜负和统计。判断整局胜负前先检查 page() 是否为 Result |
| `battlesSettled() const` | 成功结算场次，失败回滚和放弃均不计入 |
| `subscribe(run::RunSession::Listener listener)` | 注册全局层回调，见第 6 节 |
| `history() const`、`error() const` | 已接受的单局操作列表和错误文本的只读引用 |
| `writeReplay(std::ostream &out) const` | 写入单局记录，返回是否成功 |
| `static readReplay(std::istream &in, MatchConfig &config, std::vector<Command> &commands)` | 返回是否解析成功。失败时保留两个输出参数 |

### 2.2 RunSession

直接接入单场战斗时可使用 `RunSession(party, content, effects, config)`。队伍按值传入，末尾配置可省略。构造本身不会开战。

| 方法 | 约定 |
|---|---|
| `party() const`、`ended() const` | 当前队伍只读引用、整局是否已结束 |
| `BuildSnapshot() const` | 按出战顺序复制快照，仅清零副本中的临时费用修正 |
| `BuildConfig() const` | 返回初始配置或最近成功开战的配置副本 |
| `startBattle(config, endsRunOnVictory = false)` | 通过 tryCreate 创建服务。失败返回 false，用 startError() 查看原因。第二个参数决定获胜是否结束整局 |
| `battle()`、`abandonBattle()` | 借用服务、放弃未结束战斗。直接调用 RunSession 不负责页面切换 |
| `settle()` | 对持有的服务执行整批回写和通知。已手动应用的部分先回滚 |
| `Apply(const RunDelta &delta)` | 手动写入一条增量，返回 true 仅表示该条成功 |
| `PublishBattleFinished(const BattleOutcome &outcome)` | 手动确认整批并发布。持有服务时只接受该服务的结果引用。外部服务的调用方须自行防重 |
| `applyRoomDeltas(const std::vector<RunDelta> &deltas)` | 非战斗房间批量写入。失败不改变队伍，不发布战斗事件 |
| `subscribe(Listener listener)` | 同步注册结算监听器，空回调忽略 |

## 3. 输入与编号

`MatchConfig` 包含 seed、party、chapter、encounter、names、contentVersion、ruleVersion。默认整章，单场默认遭遇 1。names 是可选的顺序名称列表。版本字符串由加载方填写。

- 队伍有 1 至 4 名角色，顺序固定。角色 ID 非零且全队唯一，可使用 17、29 等非连续值。
- 卡牌由角色 ID 与实例 uid 联合定位。uid 非零，在同一角色内唯一。defId 标识定义，同名牌可以共存。
- `Command{type, actor, value}` 的 actor 是角色 ID，value 是候选下标。Route 仅队首可选 0 或 1，Reward 每人可选 0 至 2。不要传遭遇 ID 或卡牌定义 ID 代替下标。

## 4. 房间与奖励

候选牌与领奖角色的职业一致，或属于无色牌。单人模式排除联机专属牌。界面提交原始下标，单局层按 actor 重新核对候选，拒绝越界、空位和重复领取。回放格式沿用 RUN2。旧回放若曾选中其他职业的牌，同一位置会替换为当前角色可用的牌。

当前示例前两场提供分路，全员领奖后推进 stage。第二次领奖结束自动创建内容库中第一幕的首个 Boss。每次奖励增加一张牌，最多恢复 23 点生命；第一场另加 3 号遗物。具体数值是示例配置。

最后一人奖励成功写入后，即使下一场创建失败，当前操作仍可能返回 true。调用方应重新读取 page() 和 error()，不得再次发奖。

## 5. 结算与增量

| Settlement | 队伍和服务 | 调用方处理 |
|---|---|---|
| NoBattle | 无服务，未写入 | 忽略重复通知 |
| Pending | 服务仍在，未写入 | 等待逻辑结束 |
| InvalidDelta | 恢复结算前队伍，保留服务 | Match 进入 Error，记录错误，不发奖 |
| Applied | 已写回，服务已销毁 | 丢弃旧指针，读取新页面 |

胜败均按返回顺序处理增量，`owner` 指定角色。整批有效才提交。

| Kind | 字段含义 |
|---|---|
| Hp、MaxHp | a 为结算后的值 |
| Gold | a 为有符号变化量。使用 64 位中间值检查 32 位余额范围 |
| AddCard | 用 card 新增实例，清零临时费用修正 |
| RemoveCard、UpgradeCard | 在所属角色牌组按 card.uid 定位 |
| ConsumePotion | a 为药水定义，b 为原槽位，标记已消耗并保留槽位 |
| GainPotion | a 为药水定义，b 为已消耗槽位或末尾新槽位 |
| AddRelic | a 为遗物定义 |
| RelicCounter | a 为遗物定义，b 为新计数 |

## 6. 事件与记录

`RunEvent` 携带 type、victory、config、stats、finalSeed。每场成功结算先发 BattleWon 或 BattleLost。整局结束时再发 RunEnded，统计场次只计前一个事件。回调签名为 `void(const spire::run::RunEvent &)`，需长期保留时复制事件。回调期间 Match 尚未更新页面，以事件内容为准，等 finishBattle() 返回后切场。

RUN2 保存初始队伍、种子、模式、版本、选路与领奖操作。仅 Route、Reward、Result 可写。读入后由调用方核对版本和内容定义。完整战斗重演另需操作与选择记录，finalSeed 无法单独恢复战斗。旧 RUN1、LIGHT1、LIGHT2 不兼容。

## RUN2 实例选牌信息

回放末尾允许零到多行 `PICKS <角色编号> <卡牌实例编号> <minPick> <maxPick>`。同一角色和实例最多出现一次，最小值可以为 0，最大值必须大于等于最小值。没有这行的旧文件沿用卡牌定义。此协议用于团队独立单局库。

桌面冒险的 `SaveManager` 使用 JSON 存档，联机使用 `RunStateSnapshot`。两种格式的牌实例都允许同时省略上下限或同时提供合法整数对。它们和 RUN2 不可互换。战斗续局恢复到战斗入口。
