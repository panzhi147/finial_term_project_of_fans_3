# 战斗层 API 参考

> [九层客户端](INTEGRATION-CHECKLIST.md) 的单人和联机战斗共用 `CombatScene`、`BattleService`、QA 输入和 `Playback`。单人模式由 `RunState::finishCombat` 结算，联机由房主裁定。本文的独立快照构造和手动增量回写仅适用于快照调用方。

## 客户端接入补充

- 从 `RunState::battleService()` 借用服务。离开战斗前解除交互绑定。下一个房间须重新取得服务，禁止保存跨房间指针。
- 联机模式下，`submit` 或 `submitChoice` 的 `accepted` 表示本机校验和命令发送成功。房主仍可能拒绝操作。界面在权威快照到达后更新，拒绝原因通过 `coopNoticeText()` 显示。`run()` 不会替房主推进战斗。
- `readyActors` 仅列出本机可操作的角色。玩家已准备且仍可撤销时，`options` 仅提供 `EndTurn`，再次提交即取消准备。强制结束的角色无法撤销。只显示本机玩家的选牌请求。
- 直接使用 `BattleView` 或 `ActionOption::targets` 里的编号，不要将网络协议中的原始怪物编号直接传给战斗接口。联机结束后以房主快照为准，`outcome()` 不承担网络存档或全队增量回放。断线重同步不会补发历史表现事件。
- `Playback` 统一消费单人和联机事件。状态栏、交互层和浮窗只读 `view()`、`pile()` 等查询结果。

[构建与测试](../src/battle/logic/README.md) · [行为指南](battle-layer-behavior-guide.md) · [内容配置](battle-content.md)

本分支提供完整源码。直接链接 `spire_battle` 即可使用牌堆查询和重洗事件，无需应用补丁。

适用于当前 C++17 实现。跨层调用使用 [battle_service_api.hpp](../src/battle/logic/include/spire/battle/battle_service_api.hpp)，公共类型见 [battle_layer_api.hpp](../src/battle/logic/include/spire/battle/battle_layer_api.hpp)，数据装配见 [content_loader.hpp](../src/battle/logic/include/spire/battle/content_loader.hpp)。各模块使用同一版头文件并一起重新编译。

## 1. 接入与迁移

保留原有 14 个 `BattleService` 方法的签名。新增 `tryCreate` 和 `previewCard`，其余增量主要是视图、事件和结果字段。旧源码按成员名读取字段的方式可以继续使用。结构布局有变化，不直接混用旧二进制或按内存布局保存的结构体。

| 调用方 | 增量 | 接入建议 |
| --- | --- | --- |
| 单局逻辑 | `tryCreate`、`BattleView::encounter`、`PlayerSnapshot::characterId/heroClass/maxEnergy/gold` | 创建失败时显示加载错误，保存实际遭遇编号用于重演 |
| 交互 | `previewCard`、`ActionOption::starCost/xCost`、卡牌特性标志 | 先查能否拿起，选好目标后再查询预览 |
| 渲染 | `BattleEvent::cardUid/slot/blocked`、新增角色资源与敌人意图详情 | 同名卡牌按实例关联，药水按槽位关联 |
| 单局回写 | `ConsumePotion.b`、`GainPotion` 和 `RelicCounter` | 依次应用增量，保留槽位编号，新增枚举值需要补充分支 |
| 单局奖励和商店 | `CardDef::cardClass`、`CardDef::multiplayerOnly` | 由内容加载器从卡牌表读取。职业键与角色的 heroClass 对应，无色牌使用 Colorless。单人模式排除联机专属牌 |
| 内容维护 | `ContentLoader`、`ContentRegistry::findEvent` 及字符串 ID 查询 | 读取 JSON 内容，重载成功后仅新战斗使用新版本 |

本次区间选择更新保留 `pendingChoice()` 和 `submitChoice()` 的签名。`CardInstance`、`CardDef` 和 `EffectSpec` 追加了可选字段，单局层、交互层与战斗静态库应使用同一版本的头文件重新编译。

### 1.1 最小接入示例

```cpp
#include "spire/battle/battle_service_api.hpp"
#include "spire/battle/content_loader.hpp"

namespace game {
using namespace spire::battle;

std::unique_ptr<BattleService> enter(const std::string& dataDir, std::string& error) {
    ContentRegistry content;
    std::unordered_map<std::string, CharacterPreset> heroes;
    if (!ContentLoader::loadFromDirectory(dataDir, content, heroes, &error)) return {};
    auto hero = heroes.find("ironclad");
    if (hero == heroes.end()) {
        error = "Missing character ironclad";
        return {};
    }
    BattleSnapshot team = ContentLoader::buildSnapshotFromPreset(hero->second, 11);
    BattleConfig config;
    config.seed = 42;
    config.encounter = 1;
    return BattleService::tryCreate(std::move(team), config, content, EffectLibrary{}, &error);
}
}
```

示例加载一次并创建一个新角色。正式项目由全局模块缓存内容库。单局进行中应传入该次冒险的实际生命、药水、遗物和牌组。服务保留创建时的内容版本，外部重载成功或销毁加载器不会改变进行中的战斗。

### 1.2 调用规则

- 所有战斗调用在同一逻辑线程进行。服务禁止拷贝。构造、成功提交和成功回答选择会同步执行到下一个稳定点。
- 稳定点是逻辑暂时停止并等待外部处理的位置。`AwaitAction` 等待操作，`AwaitChoice` 等待指定角色选择，`Finished` 允许读取最终结果。
- 对外只通过 `BattleService` 操作战斗。底层由 `CombatEngine`、行动队列和类型化事件总线驱动。早期文档中的 `Battle::step()`、`Frame`、`BattleContext` 和旧触发器栈不属于当前调用入口。
- `view()` 和 `outcome()` 返回借用的只读引用。需要跨推进或场景切换保留的数据应先复制。`pile()`、`options()`、`previewCard()`、`pendingChoice()` 和 `pollEvents()` 返回独立值。
- 用户操作不合法时检查 `IntentResult`。数据损坏或自动执行超过 4096 步属于配置或逻辑错误，直接构造和执行可能报告异常。宿主应停止该场战斗并保留重现输入，避免将故障当作正常胜负。

## 2. 公开方法

下表省略命名空间。只读查询不改变随机流、行动队列、牌序或待取事件。

| 方法 | 返回值 | 调用条件和作用 |
| --- | --- | --- |
| `BattleService(snapshot, config, content, effects)` | 实例 | 快照按值复制。调用方保证输入有效，构造后可立即读视图 |
| `tryCreate(snapshot, config, content, effects, error)` | `unique_ptr<BattleService>` | 静态方法。构造失败返回空指针，非空的 `string* error` 接收原因 |
| `run()` | `ServiceStatus` | 显式推进。等待玩家时重复调用不会代替玩家行动 |
| `status() const` | `ServiceStatus` | 当前稳定点 |
| `view() const` | `const BattleView&` | 全队、敌人、轮次与可行动角色 |
| `pile(actor, type) const` | `vector<BattleCardView>` | 按角色读取三种牌堆，返回副本 |
| `options(actor) const` | `vector<ActionOption>` | 当前所有可用动作，包含结束行动。无权行动或暂停选择时返回空列表 |
| `checkCard(actor, uid) const` | `IntentResult` | 只检查能否开始出牌，不要求提供单体目标 |
| `checkPotion(actor, slot) const` | `IntentResult` | 只检查能否开始用药，0 为有效槽位 |
| `check(request) const` | `IntentResult` | 完整校验，包括目标 |
| `previewCard(actor, uid, target) const` | `optional<BattleCardView>` | 完整请求合法时返回针对该目标的手牌预览，无效返回空值 |
| `submit(request)` | `IntentResult` | 重新校验，成功后实际执行。拒绝不消耗能量或物品，也不清空已排队事件 |
| `pendingChoice() const` | `optional<ChoicePrompt>` | 仅在选择阶段返回提示副本 |
| `submitChoice(requestId, actor, picks)` | `IntentResult` | 验证请求、角色、数量、去重与候选范围。成功恢复一次 |
| `pollEvents()` | `vector<BattleEvent>` | 按发生顺序取走并清空事件，推荐只由渲染层消费 |
| `finished() const` | `bool` | 等价于 `status() == ServiceStatus::Finished` |
| `outcome() const` | `const BattleOutcome&` | 仅结束后有效。读取不会应用结果 |

## 3. 输入与编号

| 类型 | 字段和约定 |
| --- | --- |
| `BattleConfig` | `seed` 为 64 位无符号随机种子。指定非零 `encounter` 时以对应表行为准，0 时从同 `act` 和 `room` 的条目中等概率选取。没有候选时创建失败。`floor`、`ascension` 保留输入，当前层不额外施加楼层或进阶倍率 |
| `BattleSnapshot` | `party` 按展示顺序保存 1 至 4 名角色。每名角色拥有独立的牌堆、能量、药水、遗物和选择上下文 |
| `PlayerSnapshot` | 非零唯一 `id`、`hp`、`maxHp`、`deck`、`relics`、`potions`、`characterId`、`heroClass`、`maxEnergy`、`gold`。生命可为 0，表示倒地 |
| `CardInstance` | `uid` 在本角色牌组内非零且唯一。为临时生成实例保留编号空间，初始值须小于 `UINT32_MAX - 1024`。`defId` 对应定义，`upgraded` 标识升级，`costDelta` 是实例费用增量。可选字段 `minPick` 和 `maxPick` 成对覆盖这张实例的选择数量，见第 4.1 节 |
| `RelicInstance` | `defId` 与持久计数 `counter`。单局负责传入已生效的初始属性 |
| `PotionInstance` | `defId` 与 `consumed`。用掉一瓶后保留原槽位，禁止把后续药水前移 |

`EntityId` 和 `EncounterId` 为 32 位无符号数。`CardId`、`RelicId`、`PotionId`、`EnemyDefId`、`StatusId`、`MoveId` 为 16 位无符号数。`kNoEntity` 和 `kNoEncounter` 均为 0。怪物运行时实体编号取自 `BattleEnemyView.id`，不得直接使用怪物定义编号或所在槽位。招式号按怪物定义区分。

## 4. 交互与选择

`IntentRequest` 的字段依次是 `kind`、`actor`、`itemUid` 和 `target`。

| 动作 | itemUid | target |
| --- | --- | --- |
| `PlayCard` | 手牌实例 `uid` | 单体目标使用 `options()` 的候选编号 |
| `UsePotion` | 零起始槽位 `slot` | 同上。被动药水不能主动使用 |
| `EndTurn` | 0 | `kNoEntity` |

`SingleEnemy` 选择存活敌人，`SingleAlly` 选择存活友方且包含自己。`Self`、`None`、`AllEnemies`、`AllAllies` 和 `RandomEnemy` 传 `kNoEntity`。无目标动作的 `targets` 为空。`options` 的顺序不构成契约，按 `kind + actor + itemUid` 匹配。

`ActionOption` 还给出 `defId`、`cost`、`labelKey`、`needsTarget`、`starCost` 和 `xCost`。X 费牌消耗当前剩余能量，星辰费用另计。查询成功不会预留资源，实际提交时仍会校验。

`IntentResult.accepted` 为真时 `reason` 必为 `None`。拒绝原因包括 `BattleFinished`、`WrongPhase`、`ActorNotFound`、`ActorDead`、`ActorEndedTurn`、`ItemNotFound`、`NotEnoughEnergy`、`ForbiddenByRule`、`InvalidTarget`、`PotionConsumed` 和 `ChoiceMismatch`。星辰不足、不可主动使用的药水及禁打规则归入 `ForbiddenByRule`。

### 4.1 选择数量与提交

`pendingChoice()` 返回的 `ChoicePrompt` 给出当前请求的有效范围。用原 `requestId` 和 `actor` 调用 `submitChoice()`，传入本次 `options` 中互不重复的 `ChoiceOption::id`。使用 `promptKey` 和 `labelKey` 显示提示，数量以两个数值字段为准。

- `minPick <= picks.size() <= maxPick`，两端都允许。比如 `[1,3]` 可选 1、2 或 3 张，`[2,2]` 必须恰好选 2 张。`minPick == 0` 时可以提交空列表。
- 有待选请求时，数量越界、编号重复、编号不属于候选集、角色或请求号不符均返回 `ChoiceMismatch`。原请求继续有效，全队普通行动仍暂停。成功后刷新状态，后续效果可能立即产生新请求。
- 设可选张数为 N。没有候选或配置上限为 0 时直接跳过。N 不超过配置下限时沿用全部处理的规则。其他情况显示选择提示，上限取配置上限和 N 中的较小值。仅剩一张候选且允许零选时仍会询问。

单局层可在 `CardInstance` 上同时填写 `minPick` 和 `maxPick`。这两个可选整数仅覆盖本实例已有的选牌效果，留空时由效果和卡牌定义决定。只填一项、负数或下限大于上限会使 `tryCreate()` 失败。内存组装的 `EffectSpec` 对 `ChooseDiscard` 和 `ChooseExhaust` 同样支持这两个字段。配置优先级和升级规则见[内容配置](battle-content.md#选牌数量)。

例如，单局层可以只对一张已有选牌效果的牌设置实例范围，同名的其他牌仍遵循原定义。

```cpp
// card 为本次传入的 spire::battle::CardInstance
card.minPick = 0;
card.maxPick = 2;
```

## 5. 视图与牌堆

| 视图 | 关键字段 |
| --- | --- |
| `BattleView` | `round` 从 1 开始，`encounter` 为本场实际遭遇，`party` 与 `enemies` 按固定顺序排列，`readyActors` 列出此刻可操作的角色 |
| `BattleActorView` | `id`、`characterId`、`hp/maxHp`、`energy/maxEnergy`、`alive`、`endedTurn`、`block`、`statuses`、`relics`、`potions`、`hand`、三个牌堆计数。专属资源为 `stars`、`forgeBonus`、`ostyHp/ostyMaxHp` |
| `BattleEnemyView` | `id/defId`、生命、格挡、存活、状态和意图。`intentMove` 为当前招式编号，`intentName` 为名称，`intentHits` 为次数，`intentBlock` 为预计格挡 |
| `BattleStatusView` | `id`、`stacks`、`nameKey`。状态按编号排列 |
| `BattlePotionView` | `slot`、`defId`、`consumed`、`nameKey` |
| `BattleCardView` | `uid`、`defId`、`upgraded`、`cost`、`type`、`target`、`nameKey`、`previewDamage`、`previewBlock`、`starCost`、`xCost`、`exhaust`、`ethereal`、`retain` |

敌方对全体行动时读 `intentTargets`。仅有一个目标时 `intentTarget` 也填入该编号。`intentValue` 是按首名存活目标估算的单次伤害，其他目标有独立状态时可能不同。实际伤害取自事件。单体攻击未指定敌人时不显示伤害估值。`previewCard` 提供目标相关的单次攻击估值，不模拟整条触发链或后续随机结果。预览字段为 `-1` 时不要显示数字。

### 5.1 按角色查询战斗牌堆

`pile(actor, type)` 在三个稳定点都可调用。倒地或本阶段已结束的角色仍可查看。未知角色、无效类型和空堆返回空数组。手牌从 `view().party[i].hand` 读取。

| 枚举 | 对应计数 | 展示顺序 |
| --- | --- | --- |
| `PileType::Draw` | `drawPileCount` | 只排序副本，按 `defId`、`upgraded`、`uid` 升序，不暴露实际牌序 |
| `PileType::Discard` | `discardPileCount` | 最早入堆在前 |
| `PileType::Exhaust` | `exhaustPileCount` | 最早入堆在前 |

费用取有效升级费用或基础费用，再加实例修正。牌堆预览字段始终为 `-1`。返回副本可自行排序或修改，战斗推进后需重新查询。

## 6. 事件与结果

`BattleEvent` 的 `type` 决定 `source`、`target`、`payload`、`amount` 和 `toPlayer` 的语义。`cardUid` 标识实际卡牌，`slot` 为药水下标，`blocked` 为格挡吸收量。未知来源或目标可为 0。事件和视图的详细分工见[行为指南第 5 节](battle-layer-behavior-guide.md#5-渲染层)。

当抽牌堆耗尽且弃牌堆非空时，战斗引擎将弃牌洗回抽牌堆。渲染层先收到 `BattleEventType::DeckShuffled`，再收到依赖这次重洗的 `BattleEventType::CardDrawn`。`target` 为角色编号，`amount` 为重洗张数。开场洗牌不产生重洗事件。回归用例见 [EVENT05](../src/battle/logic/battle-tests/events_and_outcome.cpp)。

`BattleOutcome` 保存 `victory`、`deltas`、`stats` 和 `finalSeed`。`BattleStats.rounds` 在下一玩家轮开始时累计，`cardsPlayed` 按已受理出牌累计，`damageDealt` 和 `damageTaken` 累计伤害事件的实际生命损失。`finalSeed` 是各独立随机流状态的记录摘要，单独使用不能恢复战斗。

| `RunDelta::Kind` | `owner` 指定的角色应如何处理 |
| --- | --- |
| `MaxHp`、`Hp` | 将对应数值设为 `a`。未变化的数值可不发记录 |
| `Gold` | 加上差额 `a` |
| `ConsumePotion`、`GainPotion` | 在槽位 `b` 消耗或放入编号为 `a` 的药水 |
| `RelicCounter` | 编号为 `a` 的遗物计数更新为 `b` |
| `AddCard`、`RemoveCard`、`UpgradeCard`、`AddRelic` | 保留既有枚举。当前战斗临时生成或升级不会自动写回永久牌组 |

## 7. 内容 API 与验收

`ContentLoader::loadFromDirectory(dir, registry, heroes, &error)` 成功后整体替换内容目录和角色预设。`buildSnapshotFromPreset(preset, actor)` 构造单人初始快照。多人时为每位队员分配不同实体编号，再拼接 `party`。

`ContentRegistry` 的 `cardId`、`enemyId`、`relicId`、`potionId` 通过字符串 ID 查询定义编号，未知返回 0。`card`、`enemy`、`relic`、`potion`、`status`、`encounter` 按现有编号读取定义，找不到时抛出 `std::invalid_argument`。`move` 仅用于手工装配的招式表。原生怪物的招式由 AI 生成，实时信息从 `view()` 获取。`findEvent` 返回剧情事件只读指针，找不到返回空指针。重新加载前复制需要保留的内容。

数据格式、扩展方法和限制见[内容配置](battle-content.md)。动态场景调用示例见[行为指南](battle-layer-behavior-guide.md)。回归检查见[测试说明](../src/battle/logic/battle-tests/README.md)。
