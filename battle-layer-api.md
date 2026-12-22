# 战斗层 API 参考

本文面向战斗逻辑（B-L）开发者，说明 `spire::battle` 中的核心类型、调用契约和结算顺序。声明依据为 `battle_layer_api.hpp`（v3）。采用 C++17，源文件使用 UTF-8 编码，MSVC 项目启用 `/utf-8`。

**单局、交互和渲染模块**通过 `battle_service_api.hpp` 中的 `BattleService` 接入。调用示例和联调要求见[战斗层接入与行为指南](battle-layer-behavior-guide.md)。各模块的分工见[项目开发分工与协作规范](team-responsibilities.md)。

## 目录

1. [概述](#1-概述)
   - [按角色查询战斗牌堆](#11-按角色查询战斗牌堆)
2. [快速开始](#2-快速开始)
3. [命名空间与基础类型](#3-命名空间与基础类型)
4. [枚举参考](#4-枚举参考)
5. [数据结构参考](#5-数据结构参考)
6. [类参考](#6-类参考)
7. [调用契约与运行模型](#7-调用契约与运行模型)
8. [典型时序](#8-典型时序)
9. [扩展指南](#9-扩展指南)
10. [常见问题](#10-常见问题)
11. [符号速查](#11-符号速查)

## 1. 概述

战斗核心接收队伍快照和战斗配置，在单一逻辑线程内处理行动、效果与选择，结束后生成战斗结果。单局模块负责应用结果、生成奖励和切换房间。战斗核心不依赖场景、动画或网络传输。

| 关注点 | 核心接口（B-L 内部） | 服务接口（跨模块） |
| --- | --- | --- |
| 驱动 | `Battle::step()` 推进一个逻辑步骤 | 构造、`submit()` 和 `submitChoice()` 自动推进到稳定点 |
| 行动 | `Intent` 使用 `owner`，`submitIntent()` 只确认入队 | `IntentRequest` 使用 `actor`，`submit()` 返回 `IntentResult` |
| 选择 | `ChoiceRequest`、`ChoiceAnswer` | `ChoicePrompt`、`submitChoice(requestId, actor, picks)` |
| 读取状态 | `Battle::state()` 返回 `BattleState` 的只读引用 | `BattleService::view()` 返回 `BattleView` 的只读引用 |
| 查看牌堆 | `PlayerState` 分别保存抽牌堆、弃牌堆和消耗牌堆 | `BattleService::pile(actor, type)` 按需返回卡牌视图副本 |
| 观察事件 | `BattleObserver` 接收内部通知 | `pollEvents()` 取走待播放的 `BattleEvent` |
| 结束 | `Battle::result()` 返回 `BattleResult` 的只读引用 | `BattleService::outcome()` 返回 `BattleOutcome` 的只读引用 |

> **适用范围**　本页描述声明约定和目标运行模型。早期实现只覆盖部分路径。帧调度、触发器、选择恢复等能力应通过对应测试后再接入业务。见[实现差异与验收](battle-layer-behavior-guide.md#10-实现差异与验收)。

### 1.1 按角色查询战斗牌堆

`battle_service_api.hpp` 在 `spire::battle` 命名空间新增 `PileType` 和 `BattleService::pile()`。原有调用签名、`BattleView` 布局及三个牌堆计数字段均保持不变。只显示张数的界面继续使用 `view()`。

```text
enum class PileType : std::uint8_t { Draw, Discard, Exhaust };

// BattleService 的 public 成员
std::vector<BattleCardView> pile(EntityId actor, PileType type) const;
```

| `type` | 对应张数 | 返回顺序 |
| --- | --- | --- |
| `PileType::Draw` | `drawPileCount` | 按 `(defId, upgraded, uid)` 升序排列副本。相同定义下，未升级牌在前。列表首尾均不代表下一张牌 |
| `PileType::Discard` | `discardPileCount` | 按当前弃牌堆的入堆顺序，最早入堆的牌在前 |
| `PileType::Exhaust` | `exhaustPileCount` | 按当前消耗牌堆的入堆顺序，最早入堆的牌在前 |

- **范围**　`actor` 为 `BattleActorView::id`。在任一稳定点均可查询队伍中存在的角色，包括已结束本阶段行动或已倒地的角色。手牌仍通过 `BattleActorView::hand` 读取。牌堆详情不包含其他区域的牌。
- **返回值**　每张牌对应一个 `BattleCardView`，保留 `uid`、`defId`、`upgraded`、`type`、`target` 和 `nameKey`。`cost` 取有效升级费用或基础费用，再加实例的 `costDelta`。浏览时不模拟出牌，`previewDamage` 和 `previewBlock` 均为 `-1`。
- **空结果**　空堆、`kNoEntity`、不存在的角色或无效枚举值均返回空数组。需要区分无效角色和空堆时，先在 `view().party` 中按 ID 检查角色。
- **只读保证**　查询不推进战斗、不消耗随机数、不改变真实牌序、不生成或取走事件。返回值独立于服务，调用方修改副本不会影响战斗。战斗推进后副本不会自动更新。
- **可见性**　本次增量始终隐藏抽牌堆的实际顺序，不提供查看下一张牌的开关。调用方负责校验可查看的角色范围。联机时须在发送数据前由权威端执行可见性检查。

#### 接入已有 C++ 工程

[牌堆查询增量补丁](battle-pile-query.patch) 包含工程与文档两份 `battle_service_api.hpp` 的变更、`battle_service.cpp` 的实现、内部视图转换函数和独立测试。补丁面向包含 `include/spire/battle`、`docs`、`src/battle` 的早期工程。已包含该功能的版本无需重复应用。

将补丁保存到该工程根目录，在根目录先执行检查。检查失败时核对基线或确认是否已应用。检查通过后再应用补丁并重新编译战斗库与调用方。

```sh
git apply --check battle-pile-query.patch
git apply battle-pile-query.patch
```

以下命令从 C++ 工程根目录构建并运行独立测试，适用于 Windows PowerShell 和 g++。

```powershell
g++ -std=c++17 -Iinclude tests/test_battle_piles.cpp src/battle/battle.cpp src/battle/battle_service.cpp src/battle/effect_library.cpp src/battle/damage_calculator.cpp -o test_battle_piles.exe
if ($LASTEXITCODE -eq 0) { .\test_battle_piles.exe }
```

窗口打开、刷新与关闭流程见[接入指南第 4.6 节](battle-layer-behavior-guide.md#46-浏览战斗牌堆)。

## 2. 快速开始

以下函数供战斗核心测试或服务适配代码使用。调用方准备有效的快照、已加载的内容库和已绑定的效果库。每次推进只执行有限步，遇到等待状态立即将控制权交还调用方。

```cpp
#include "battle_layer_api.hpp"
#include <cstddef>

namespace spire::battle::example {

class Observer final : public BattleObserver {
public:
    void onChoiceRequested(const ChoiceRequest& request) override {
        pending = request;
    }
    std::optional<ChoiceRequest> pending;
};

BattleStatus advance(Battle& battle, std::size_t budget = 256) {
    for (std::size_t i = 0; i < budget; ++i) {
        const auto status = battle.step();
        if (status != BattleStatus::Running) return status;
    }
    return BattleStatus::Running;
}

BattleStatus start(BattleSnapshot snapshot, BattleConfig config,
                   const ContentRegistry& content, const EffectLibrary& effects) {
    Observer observer;
    Battle battle(std::move(snapshot), config, content, effects, &observer);
    return advance(battle);
}

}  // namespace spire::battle::example
```

`start()` 只用于检查开局的返回状态，函数返回时销毁本场战斗。持续驱动时由调用方保存 `Observer` 和 `Battle`，并确保先销毁 `Battle`。示例中的 256 是测试调用的步数预算。耗尽预算后，调用方可保留现场继续推进，或记录相位、输入和剩余工作以排查循环。

| `advance()` 返回值 | 下一步 |
| --- | --- |
| `Running` | 保留当前对象，安排下一次推进 |
| `AwaitInput` | 从存活且尚未结束行动的角色中确定 `owner`，提交一条 `Intent` |
| `AwaitChoice` | 从观察者保存的请求中读取候选项，等待对应角色回答。答案获受理后清除旧请求 |
| `Finished` | 读取 `result()`，在对象销毁前复制后续仍需使用的数据 |

只有 `submitIntent()` 或 `submitChoice()` 返回 `true` 后才按新输入继续推进。返回 `false` 时保留当前等待点，检查输入。不得在观察者回调中再次调用驱动函数。

## 3. 命名空间与基础类型

所有符号位于 `spire::battle` 命名空间。下表的 ID 均为整数别名。即使底层类型一致，实体、定义、实例和槽位编号也不可互换。

| 别名 | 底层类型 | 用途 |
| --- | --- | --- |
| `EntityId` | `std::uint32_t` | 战斗内角色、敌人的唯一 ID |
| `CardId` | `std::uint16_t` | 卡牌定义 ID |
| `RelicId` | `std::uint16_t` | 遗物定义 ID |
| `PotionId` | `std::uint16_t` | 药水定义 ID |
| `StatusId` | `std::uint16_t` | 状态定义 ID |
| `EnemyDefId` | `std::uint16_t` | 敌人定义 ID |
| `MoveId` | `std::uint16_t` | 敌人招式 ID |
| `EncounterId` | `std::uint32_t` | 遭遇定义 ID |
| `EffectTag` | `std::uint16_t` | 效果标签，映射到 `IEffect` 实现 |

| 常量 | 值 | 含义 |
| --- | --- | --- |
| `kNoEntity` | `0` | 无效实体 / 无目标 |
| `kNoEncounter` | `0` | 未指定遭遇，由生成器决定 |

## 4. 枚举参考

### 4.1 `RoomType`

| 值 | 说明 |
| --- | --- |
| `Normal` | 普通战斗，按权重随机遭遇 |
| `Elite` | 精英战斗，受限、固定遭遇，奖励更高 |
| `Boss` | Boss 战，固定遭遇 |
| `Event` | 事件中的战斗 |
| `Rest` | 休息点（保留，通常不进入战斗） |
| `Shop` | 商店（保留，通常不进入战斗） |
| `Treasure` | 宝箱（保留，通常不进入战斗） |

### 4.2 `Phase`

`Phase` 描述战斗所处的规则阶段。任一阶段满足终局条件时进入 `BattleEnd`。

`BattleStart` → `PlayerTurnStart` → `PlayerInput` → `PlayerTurnEnd` → `EnemyTurn`。敌方行动结束且战斗仍在继续时，返回 `PlayerTurnStart`。

| 值 | 说明 |
| --- | --- |
| `BattleStart` | 建队、生成敌人、洗每个角色的牌、生成首轮敌人意图 |
| `PlayerTurnStart` | 每个存活角色：格挡清零、能量重置、抽牌，派发 `RoundStart` |
| `PlayerInput` | 任意存活角色可提交意图。所有角色结束回合后离开 |
| `PlayerTurnEnd` | 每个角色弃手牌、结算消耗，派发 `PlayerTurnEnd` |
| `EnemyTurn` | 按槽位顺序执行敌人意图，结束后生成下一轮意图 |
| `BattleEnd` | 已判定胜负，等待读取 `BattleResult` |

### 4.3 `BattleStatus`

`Battle::step()` 的返回值。

| 值 | 说明 | 调用方应做什么 |
| --- | --- | --- |
| `Running` | 正在推进 | 再次调用 `step()` |
| `AwaitInput` | 等待意图 | 构造并 `submitIntent()` |
| `AwaitChoice` | 等待选择答案 | 构造并 `submitChoice()` |
| `Finished` | 已结束 | 读取 `result()`，停止调用 |

### 4.4 `EventType`

下表列出内部事件的处理职责。未取消的事件按 `Before → Apply → After` 结算。服务层将需要展示的结果转换为 `BattleEventType`，两个枚举不可按序号互转。

| 事件 | 触发时机 | Before 阶段可做 | Apply 阶段 | After 阶段用于 |
| --- | --- | --- | --- | --- |
| `BattleStart` | 开场 | — | 建队、生成敌人、洗牌 | 开场遗物触发 |
| `RoundStart` | 玩家阶段开始，每个存活角色一次 | — | 格挡清零、能量、抽牌 | 回合开始触发 |
| `PlayerTurnEnd` | 玩家阶段结束，每个存活角色一次 | — | 弃手牌、消耗 | 回合结束触发 |
| `CardDrawn` | 抽到一张牌 | 检查抽牌限制 | 移入手中 | 响应指定牌型 |
| `DeckShuffled` | 弃牌堆洗回 | — | 重洗抽牌堆 | 响应重洗 |
| `CardPlayed` | 打出一张牌 | 修改费用、取消 | 扣能量、执行卡牌效果 | 打出后触发、连击 |
| `CardDiscarded` | 一张牌被弃置 | — | 移入弃牌堆 | 弃牌触发 |
| `CardExhausted` | 一张牌被消耗 | — | 移入消耗堆 | 消耗触发 |
| `Damage` | 伤害结算 | 力量、易伤、减伤修正、取消 | 扣格挡与生命 | 反伤、吸血、死亡 |
| `HpLoss` | 直接失去生命 | 减免 | 扣生命 | 死亡判定 |
| `Heal` | 治疗 | 治疗加成 | 增加生命（封顶） | 治疗触发 |
| `BlockGain` | 获得格挡 | 格挡加成 | 增加格挡 | 获得格挡触发 |
| `StatusApplied` | 施加状态 | 层数修正 | 增加层数 | 响应状态增加 |
| `StatusRemoved` | 移除状态 | — | 减少层数 | 响应状态消失 |
| `Death` | 单位死亡 | 免死、复活 | 标记 `alive=false` | 亡语、击杀统计、胜负 |
| `BattleEnded` | 战斗结束 | — | 汇总 delta/stats | 通知观察者 |

### 4.5 `EventPhase`

| 值 | 说明 |
| --- | --- |
| `Before` | 触发器可改 `Event::amount` 或置 `canceled`。取消后跳过 Apply 与 After |
| `Apply` | 由 `Battle` 内部执行唯一一次状态变更，触发器不参与 |
| `After` | 可派生新事件，不得改写当前事件字段 |

### 4.6 `CardType`

| 值 | 说明 |
| --- | --- |
| `Attack` | 攻击牌 |
| `Skill` | 技能牌 |
| `Power` | 能力牌 |
| `Status` | 状态牌 |
| `Curse` | 诅咒牌 |

### 4.7 `TargetType`

| 值 | 说明 | 是否需要目标 |
| --- | --- | --- |
| `None` | 无目标 | 否 |
| `Self` | 使用者自己 | 否 |
| `SingleEnemy` | 单个敌人 | 是 |
| `AllEnemies` | 全体敌人 | 否 |
| `RandomEnemy` | 随机敌人 | 否 |
| `SingleAlly` | 单个队友（含自己） | 是 |
| `AllAllies` | 全体队友 | 否 |

### 4.8 `Rarity`

`Basic`、`Common`、`Uncommon`、`Rare`、`Special`，仅用于内容生成、展示。

### 4.9 `RunDelta::Kind`

| 值 | `a` 的含义 | 其他字段 |
| --- | --- | --- |
| `Hp` | 变化后的生命值 | — |
| `MaxHp` | 新的生命上限 | — |
| `Gold` | 变化量（可正可负） | — |
| `AddCard` | — | `card` 为要加入的卡 |
| `RemoveCard` | — | `card` 为要移除的卡 |
| `UpgradeCard` | — | `card` 为要升级的卡 |
| `ConsumePotion` | `PotionId` | — |
| `AddRelic` | `RelicId` | — |

### 4.10 `Intent::Kind`

| 值 | 说明 | 必填字段 |
| --- | --- | --- |
| `PlayCard` | 打出一张手牌 | `owner`、`cardUid`（实例 `uid`）及按目标类型填写的 `target` |
| `UsePotion` | 使用一瓶药水 | `owner`、`cardUid`（内部约定为 `PotionId`）及按目标类型填写的 `target` |
| `EndTurn` | 结束该角色本阶段行动 | `owner` |

无须指定目标时填 `kNoEntity`。**药水编号在两层含义不同。** 服务请求的 `itemUid` 是角色药水槽位，内部 `Intent::cardUid` 按 v3 声明表示 `PotionId`。适配代码须先核对角色和槽位，再查定义。若同种药水占用多个槽位，须保留原槽位关联并验证实际消耗位置。

### 4.11 `Frame::Kind`

| 值 | 说明 |
| --- | --- |
| `Event` | 结算一个事件：Before → Apply → After |
| `Effects` | 顺序执行一组 `EffectSpec` |
| `Choice` | 等待玩家选择 |

## 5. 数据结构参考

### 5.1 跨层契约

#### `BattleConfig`

| 字段 | 类型 | 默认 | 说明 |
| --- | --- | --- | --- |
| `seed` | `uint64_t` | 0 | 主随机种子，决定洗牌、敌人、随机效果 |
| `act` | `uint16_t` | 1 | 第几幕 |
| `floor` | `uint16_t` | 0 | 当前楼层 |
| `room` | `RoomType` | `Normal` | 房间类型 |
| `encounter` | `EncounterId` | `kNoEncounter` | 指定遭遇。0 表示按权重生成 |
| `ascension` | `uint8_t` | 0 | 难度等级 |

#### `CardInstance` / `RelicInstance` / `PotionInstance`

| 结构 | 字段 | 说明 |
| --- | --- | --- |
| `CardInstance` | `uid` | 战斗内唯一 ID |
| | `defId` | 指向 `CardDef` |
| | `upgraded` | 是否已升级 |
| | `costDelta` | 本场费用修正（与定义费用相加） |
| `RelicInstance` | `defId` | 指向 `RelicDef` |
| | `counter` | 通用计数器（触发限制等） |
| `PotionInstance` | `defId` | 指向 `PotionDef` |
| | `consumed` | 是否已消耗 |

#### `PlayerSnapshot` / `BattleSnapshot`

| 结构 | 字段 | 说明 |
| --- | --- | --- |
| `PlayerSnapshot` | `id` | 单局层稳定角色 ID，战斗内沿用 |
| | `hp` / `maxHp` | 进入战斗时的生命、上限 |
| | `deck` | 牌组（战斗开始时复制并洗牌） |
| | `relics` | 遗物 |
| | `potions` | 药水 |
| `BattleSnapshot` | `party` | 队伍成员，顺序固定。不可为空 |

#### `RunDelta`

| 字段 | 说明 |
| --- | --- |
| `kind` | 增量类型（见 4.9） |
| `owner` | 受影响的角色 ID。必须对应快照中的角色 |
| `a` / `b` | 参数，含义随 `kind` 变化 |
| `card` | 卡牌类增量的载荷 |

#### `BattleStats`

| 字段 | 说明 |
| --- | --- |
| `rounds` | 完整轮数（玩家阶段 + 敌方阶段算一轮） |
| `cardsPlayed` | 全队出牌总数 |
| `damageDealt` / `damageTaken` | 全队累计造成与承受的伤害。格挡、过量伤害等计入口径须与统计测试一致 |

#### `BattleResult`

| 字段 | 说明 |
| --- | --- |
| `victory` | 是否胜利 |
| `deltas` | 需要 单局层应用的全部增量，按产生顺序排列 |
| `stats` | 统计 |
| `finalSeed` | 战斗结束时的随机状态（日志、复现用） |

### 5.2 内容定义

各类定义以 `id` 标识。除 `EncounterDef` 外，以下卡牌、遗物、药水、状态、敌人和招式定义都包含本地化键 `key`。`EffectSpec` 的参数含义由对应效果标签约定。

#### `EffectSpec`

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `tag` | `EffectTag` | 效果标签，`EffectLibrary` 据此查实现 |
| `a` | `int32_t` | 主参数（伤害、格挡、层数等） |
| `b` | `int32_t` | 次参数（次数、模式、概率等） |
| `status` | `StatusId` | 与状态相关的效果使用 |
| `aux` | `uint32_t` | 卡牌 ID/条件 ID/子效果索引等 |

#### `CardDef`

| 字段 | 说明 |
| --- | --- |
| `id` / `key` | 定义 ID 与本地化键 |
| `cost` | 基础费用 |
| `upgradedCost` | 升级后费用。`< 0` 表示不变 |
| `type` | 卡牌大类 |
| `target` | 目标类型 |
| `rarity` | 稀有度 |
| `effects` | 未升级效果列表（按顺序执行） |
| `upgradedEffects` | 升级后效果。为空则沿用 `effects` |

#### `RelicDef` / `PotionDef` / `StatusDef`

| 结构 | 字段 | 说明 |
| --- | --- | --- |
| `RelicDef` | `triggers` | 事件类型 → 触发效果列表。战斗开始时注册为 `Trigger` |
| `PotionDef` | `target` / `effects` | 使用目标与效果 |
| `StatusDef` | `debuff` | 是否为负面状态，用于驱散与展示 |
| | `decayPerTurn` | 每轮衰减层数。0 表示不衰减 |

#### `EnemyDef` / `EnemyMoveDef` / `EncounterDef`

| 结构 | 字段 | 说明 |
| --- | --- | --- |
| `EnemyDef` | `minHp` / `maxHp` | 生成血量范围 |
| | `pattern` | 招式循环表 |
| `EnemyMoveDef` | `effects` | 招式执行的效果序列 |
| `EncounterDef` | `act` / `room` | 适用幕次与房间类型 |
| | `enemies` | 敌人列表，顺序即槽位顺序 |

### 5.3 运行时状态

#### `StatusStack`

| 字段 | 说明 |
| --- | --- |
| `id` | 状态定义 ID |
| `stacks` | 当前层数。`<= 0` 表示不存在 |

#### `PlayerState`

| 字段 | 说明 |
| --- | --- |
| `id` | 战斗内实体 ID |
| `hp` / `maxHp` | 生命、上限。`hp <= 0` 时由 `Death` 标记倒地 |
| `block` | 格挡，玩家阶段开始时清零 |
| `energy` | 能量，玩家阶段开始时重置 |
| `statuses` | 状态层数列表 |
| `drawPile` / `hand` / `discardPile` / `exhaustPile` | 四个牌堆（每人独立） |
| `relics` / `potions` | 该角色的遗物、药水 |
| `endedTurn` | 是否已结束本玩家阶段行动 |
| `alive` | 是否存活。`false` 时跳过行动且不可被常规单体选中 |

#### `EnemyState`

| 字段 | 说明 |
| --- | --- |
| `id` / `defId` | 实体 ID 与定义 ID |
| `hp` / `maxHp` / `block` | 生命、上限、格挡 |
| `statuses` | 状态层数 |
| `intentMove` | 下次行动的招式 ID |
| `intentTarget` | 下次行动的目标。`kNoEntity` 表示无目标 |
| `intentValue` | 意图展示数值（UI 用） |
| `slot` | 槽位，决定行动顺序 |
| `patternPos` | 招式循环表位置 |
| `alive` | 是否存活 |

#### `BattleState`

| 字段 | 说明 |
| --- | --- |
| `config` | 战斗配置 |
| `phase` | 当前相位 |
| `round` | 当前轮数 |
| `party` | 全队状态，顺序固定 |
| `enemies` | 全部敌人，按 `slot` 排序 |
| `rngShuffle` | 洗牌、随机弃牌流 |
| `rngEnemy` | 敌人 AI 流 |
| `rngEffect` | 随机效果流 |
| `deltas` | 待交给 单局层的增量 |
| `stats` | 统计 |
| `nextEntityId` | 下一个实体 ID（仅开场使用） |

#### `Rng`

| 方法 | 说明 |
| --- | --- |
| `explicit Rng(uint64_t seed = 0)` | 以种子构造 |
| `uint32_t nextU32()` | 取下一个 32 位随机数 |
| `int32_t range(int32_t lo, int32_t hi)` | 取闭区间随机整数。`lo > hi` 返回 `lo` |
| `void shuffle(std::vector<CardInstance>&)` | 原地洗牌，必须由确定流驱动 |

### 5.4 调度与事件

#### `Intent`

| 字段 | 说明 |
| --- | --- |
| `kind` | 意图种类 |
| `owner` | 发起角色 ID |
| `cardUid` | 出牌时为 `CardInstance::uid`。使用药水时为 `PotionId` |
| `target` | 目标实体。无目标填 `kNoEntity` |
| `aux` | 预留辅助参数 |

#### `Event`

| 字段 | 说明 |
| --- | --- |
| `type` | 事件类型 |
| `phase` | 当前阶段 |
| `source` | 来源实体。`kNoEntity` 表示系统 |
| `target` | 目标实体 |
| `amount` | 主数值（伤害、治疗、格挡、层数） |
| `payload` | 辅助载荷（StatusId/CardId/MoveId） |
| `canceled` | Before 阶段置 `true` 可取消 |

#### `ChoiceRequest` / `ChoiceAnswer`

| 结构 | 字段 | 说明 |
| --- | --- | --- |
| `ChoiceRequest` | `requestId` | 请求 ID，用于配对答案 |
| | `owner` | 应由哪个角色选择 |
| | `candidates` | 候选实体（卡牌用 uid 包装） |
| | `minPick` / `maxPick` | 选择数量范围 |
| | `promptKey` | 本地化提示 key |
| `ChoiceAnswer` | `requestId` | 对应请求 ID |
| | `owner` | 提交答案的角色，必须与请求一致 |
| | `picks` | 选中的实体 ID |

#### `Trigger`

| 字段 | 说明 |
| --- | --- |
| `type` | 监听的事件类型 |
| `priority` | 执行顺序。0–99 前置，100 默认，200+ 后置 |
| `owner` | 归属角色。`kNoEntity` 表示队伍、系统级 |
| `effects` | 触发时执行的效果列表 |
| `counter` | 可选计数器（每回合、每场限制） |

#### `Frame`

| 字段 | 有效 Kind | 说明 |
| --- | --- | --- |
| `kind` | — | 帧种类 |
| `event` | `Event` | 正在结算的事件 |
| `listeners` | `Event` | 监听者快照（按优先级排序） |
| `cursor` | `Event`/`Effects` | 当前监听者或效果的处理位置 |
| `applied` | `Event` | 是否已执行 Apply |
| `effects` | `Effects` | 待执行效果列表 |
| `self` / `target` | `Effects` / `Choice` | 效果链发起者、初始目标 |
| `choice` | `Choice` | 待回答的请求 |
| `answer` | `Choice` | 已收到的答案 |

## 6. 类参考

### 6.1 `ContentRegistry`

静态内容查询接口。**进程级只读，生命周期必须长于 `Battle`**。

| 方法 | 返回 | 说明 |
| --- | --- | --- |
| `card(CardId)` | `const CardDef&` | 查询卡牌定义 |
| `relic(RelicId)` | `const RelicDef&` | 查询遗物定义 |
| `potion(PotionId)` | `const PotionDef&` | 查询药水定义 |
| `status(StatusId)` | `const StatusDef&` | 查询状态定义 |
| `enemy(EnemyDefId)` | `const EnemyDef&` | 查询敌人定义 |
| `move(MoveId)` | `const EnemyMoveDef&` | 查询敌人招式 |
| `encounter(EncounterId)` | `const EncounterDef&` | 查询遭遇 |

> 内容加载时校验编号、引用关系、效果标签和目标类型。对无效编号的访问不属于正常业务分支，调用方不得依赖特定构建模式下的错误处理。

### 6.2 `Battle`

`Battle` 持有一场战斗的状态、待处理意图和结算进度。该类禁止拷贝。核心驱动由服务实现或测试程序负责。

#### 构造

以下为类内声明节选。

```text
Battle(BattleSnapshot snapshot,
       BattleConfig config,
       const ContentRegistry& content,
       const EffectLibrary& effects,
       BattleObserver* observer = nullptr);
```

| 参数 | 说明 |
| --- | --- |
| `snapshot` | 全队战前状态。按值拷贝，之后不与外部共享 |
| `config` | 种子、层数、房间等 |
| `content` | 内容库。生命周期须长于 `Battle` |
| `effects` | 效果库。生命周期须长于 `Battle` |
| `observer` | 只读观察者，可为 `nullptr`。生命周期须长于 `Battle` |

初始化包括建队、生成敌人、洗牌、注册开场触发器和生成首轮敌人意图。构造 `Battle` 后仍需调用 `step()` 确定下一步。

#### 方法

| 方法 | 返回 | 说明 |
| --- | --- | --- |
| `BattleStatus step()` | `BattleStatus` | 推进一个逻辑步骤。栈空时取出下一条意图或切换战斗阶段 |
| `bool submitIntent(Intent)` | 是否受理 | 返回 `true` 表示已受理并入队，实际执行前仍需校验 |
| `bool submitChoice(ChoiceAnswer)` | 是否受理 | 回填选择。`requestId` 与 `owner` 必须匹配 |
| `const BattleState& state() const` | 只读状态 | 用于规则查询、测试和生成对外视图 |
| `const BattleResult& result() const` | 只读结果 | 仅 `Finished` 后有效 |
| `bool finished() const` | 是否结束 | 与 `step()` 返回 `Finished` 一致 |

#### 调用契约

- `step()` 是唯一推进方式。不要在多线程中同时调用。
- `AwaitInput` 时至少还有一个存活角色未结束回合。
- `AwaitChoice` 时栈顶一定是一个尚未回答的 `Frame::Kind::Choice` 帧。
- 只在 `AwaitInput` 提交新意图。即使已入队，执行前仍须重新校验角色、物品、费用和目标。
- `submitChoice` 只在 `AwaitChoice` 且请求匹配时被受理。
- 析构时不需要额外清理。未结束的战斗直接丢弃即可。

### 6.3 `BattleContext`

构造签名为 `BattleContext(Battle& battle, EntityId self, EntityId target)`。核心为当前效果提供上下文。效果实现只在 `IEffect::execute()` 调用期间使用它，不得保存上下文或其内部指针。

#### 查询

| 方法 | 返回 | 说明 |
| --- | --- | --- |
| `state()` | `const BattleState&` | 只读整场状态 |
| `self()` | `PlayerState*` | 发起效果的角色。可能为 `nullptr` |
| `player(EntityId)` | `PlayerState*` | 按 ID 查角色。不存在返回 `nullptr` |
| `enemy(EntityId)` | `EnemyState*` | 按 ID 查敌人 |
| `enemies()` | `const std::vector<EnemyState>&` | 全部敌人 |
| `currentCard()` | `const CardInstance*` | 当前结算的卡。非卡牌效果返回 `nullptr` |
| `selfId()` | `EntityId` | 发起角色 ID |
| `targetId()` | `EntityId` | 初始目标 ID |

> `self()` / `player()` / `enemy()` 返回的指针可能为空。完成空值检查后只用于读取，状态变更统一通过下列方法触发，以保留事件顺序和统计。

#### 变更（唯一合法入口）

| 方法 | 说明 |
| --- | --- |
| `damage(src, dst, amount)` | 造成伤害：Before 修正 → 扣格挡、生命 → After 反伤、死亡 |
| `loseHp(target, amount)` | 直接失去生命，无视格挡 |
| `heal(target, amount)` | 治疗，封顶到 `maxHp` |
| `gainBlock(target, amount)` | 获得格挡 |
| `applyStatus(target, id, stacks)` | 施加、移除状态。负值表示减少 |
| `draw(owner, count)` | 抽牌。每张产生 `CardDrawn`，抽牌堆耗尽且有弃牌可用时先产生 `DeckShuffled` 再继续 |
| `discard(owner, cardUid)` | 弃置手牌中的一张 |
| `exhaust(owner, cardUid)` | 消耗手牌中的一张 |
| `gainEnergy(owner, amount)` | 获得能量 |
| `spendEnergy(owner, amount)` | 消耗能量（调用方先校验足够） |
| `addDelta(RunDelta)` | 记录跨层增量，战斗结束统一交给 单局层 |

#### 派生

| 方法 | 说明 |
| --- | --- |
| `pushEvent(Event)` | 压入派生事件。深度优先，先于当前帧的后续步骤结算 |
| `pushEffects(std::vector<EffectSpec>)` | 压入效果链（Effects 帧），顺序执行 |
| `requestChoice(ChoiceRequest)` | 压入选择帧。`step()` 将返回 `AwaitChoice` |
| `rng()` | 随机流。随机效果必须使用它（回放一致） |

### 6.4 `IEffect`

以下为头文件声明节选。

```text
class IEffect {
public:
    virtual ~IEffect() = default;
    virtual void execute(const EffectSpec& spec, BattleContext& ctx) = 0;
};
```

每个效果标签映射到一个实现。实现须遵守以下约束。

- 通过 `ctx` 查询状态、申请变更或派生效果。
- 随机行为使用 `ctx.rng()`。
- 不要保存 `ctx` 或其中的指针。
- 不要直接访问 `Battle` 的内部成员。

### 6.5 `EffectLibrary`

| 方法 | 说明 |
| --- | --- |
| `void bind(EffectTag tag, IEffect* effect)` | 绑定标签与实现。重复绑定属于配置错误 |
| `void execute(const EffectSpec& spec, BattleContext& ctx) const` | 按 `spec.tag` 查表执行。未注册标签 Debug 断言并忽略 |

启动时注册，战斗期间保持绑定不变。`bind()` 接收非拥有型指针。注册方须持有效果对象，直到最后一次调用结束。

### 6.6 `BattleObserver`

| 回调 | 时机 | 典型用途 |
| --- | --- | --- |
| `onEventResolved(const Event&)` | 事件 Apply/After 完成后 | 转换表现事件、记录日志 |
| `onStateChanged()` | 状态变化后 | 标记视图需要刷新 |
| `onChoiceRequested(const ChoiceRequest&)` | 压入选择帧时 | 复制请求，生成 `ChoicePrompt` |
| `onBattleFinished(const BattleResult&)` | 战斗结束时 | 构造对外结算结果 |

回调只做轻量记录或复制数据，返回后再处理输入。不得在回调中重入 `step()`、`submitIntent()` 或 `submitChoice()`。

## 7. 调用契约与运行模型

### 7.1 驱动与顺序

`step()` 是单线程逻辑步骤，与画面刷新频率无关。内部调度遵循以下顺序。

1. 栈中有未完成帧时先处理栈顶。选择帧缺少答案时返回 `AwaitChoice`，保留其余帧和游标。
2. 栈空后才能按先进先出的顺序取下一条意图。执行前重新校验，失效意图不得扣费或改变目标状态。
3. 一组效果按声明顺序执行。若多个子帧需要连续压栈，应按预期执行顺序的逆序压入。子帧结束后从父帧的原位置继续。
4. 同一事件的监听者按 `priority` 升序排列，同优先级保持注册顺序。`Frame::listeners` 保存指针，调度期间须保证对应触发器地址有效。
5. 无待处理工作时，依据战斗阶段返回等待状态，或进入下一阶段。已经结束的战斗再次调用 `step()` 仍返回 `Finished`。

### 7.2 事件处理

`Before` 允许调整当前事件的 `amount` 或设置 `canceled`。取消后跳过本事件的 `Apply` 和 `After`。`Apply` 负责一次状态变更。`After` 可根据结果派生新事件或效果，不再改写已应用的事件。

`EventPhase` 约束处理时机，`Trigger::priority` 控制同一时机内的先后顺序。实现触发器时，需分别验证触发条件、执行顺序、重复触发限制和取消路径。当前 `IEffect::execute()` 只接收效果描述与上下文，不能假设它直接持有可修改的 `Event&`。

### 7.3 随机与重演

| 随机流 | 用途 | 使用方 |
| --- | --- | --- |
| `rngShuffle` | 洗牌与随机弃牌 | 牌堆管理逻辑 |
| `rngEnemy` | 生成敌人、选择招式与目标 | 敌方行动逻辑 |
| `rngEffect` | 随机目标、随机数值等效果 | `BattleContext::rng()` |

重演需要相同的初始快照、完整配置、内容版本、规则版本及有序输入记录。输入记录同时包含行动与选择答案。固定队伍、敌人槽位和触发器的遍历顺序。统一数值运算和取整时机，避免依赖无序容器遍历顺序、系统时间或全局随机源。查询与预览不得消耗随机数。

### 7.4 错误处理

| 场景 | 处理要求 |
| --- | --- |
| `submitIntent()` 返回 `false` | 检查发起角色与参数，保留输入现场 |
| 意图已入队，执行时条件变化 | 跳过失效意图，调试记录包含角色、物品、目标及校验时状态 |
| 选择回答不匹配 | 返回 `false`，保留原请求与后续效果 |
| 内容编号无效、标签缺失或重复注册 | 在装载阶段报告配置错误，定位定义编号和标签，修正后重试 |
| 连锁触发长期无法结束 | 记录最近的事件、触发器、游标与栈深，在测试中报告失败。不得将调试预算耗尽解释为战斗胜负 |

业务拒绝由返回值表达。对外服务负责映射为 `IntentResult` 和 `RejectReason`，调用方不应依赖内部断言来决定交互流程。

### 7.5 生命周期与所有权

| 对象 | 所有权 | 生命周期 |
| --- | --- | --- |
| `ContentRegistry` | 调用方 | 长于所有 `Battle` |
| `EffectLibrary` | 调用方 | 长于所有 `Battle` |
| `BattleObserver` | 调用方，可为空 | 长于对应 `Battle` |
| `BattleSnapshot` | 按值传入 | 构造后核心不再引用原快照 |
| `Battle` | 调用方 | 不可拷贝 |
| `BattleContext` | 栈上临时 | 仅 `execute` 期间 |

## 8. 典型时序

### 8.1 打出一张牌

1. 服务把合法的 `IntentRequest` 转为内部 `Intent`，保留发起者、卡牌实例编号及目标。
2. 核心取出意图，再次核对相位、角色、手牌归属、实际费用和目标。允许修改费用的规则生效后，按最终费用检查能量。
3. `CardPlayed` 进入应用阶段，完成扣费并安排效果。若效果触发 `Damage`，先修正攻击值，再处理格挡和生命，最后处理受击响应与死亡判定。
4. 若中途需要选择，保留已完成的步骤。恢复时不得重复支付费用或执行已完成的效果。
5. 按牌的去向和触发规则完成收尾，检查胜负。下一步可能等待输入、要求选择或直接结束。

### 8.2 提交选择

`requestChoice()` 创建待选请求，观察者记录请求副本。核心返回 `AwaitChoice` 后，驱动方依据请求构造 `ChoiceAnswer`。检查 `requestId`、`owner`、候选范围与选择数量。有效答案只恢复当前请求一次，过期答案不得覆盖更新的请求。

### 8.3 结束行动与战斗

某角色结束行动后，其他存活且未结束的角色仍可行动。全部存活角色结束行动后处理玩家阶段收尾。敌方按槽位顺序行动，若战斗仍在进行则准备下一轮意图并开始新一轮。

战斗结束时汇总 `victory`、`deltas`、`stats` 和 `finalSeed`。服务将内部结果转换为 `BattleOutcome`。胜利和失败均需处理已产生的变更。主动放弃由单局模块销毁未完成的服务，不从中读取结果。

## 9. 扩展指南

### 9.1 内容与规则

| 扩展项 | 实现步骤 | 最少验证项 |
| --- | --- | --- |
| 卡牌 | 配置 `CardDef` 的费用、类型、目标与效果，按需填充升级字段 | 费用回退、同名牌实例区分、目标失效 |
| 遗物 | 在 `RelicDef::triggers` 中声明监听的事件与效果，明确归属和计数重置时机 | 同优先级顺序、每轮或每场次数限制 |
| 药水 | 配置 `PotionDef::target` 和 `effects`，确认外部槽位与内部定义的映射 | 同种药水分占两个槽位、重复使用、战后回写 |
| 敌人 | 定义 `EnemyMoveDef`，由 `EnemyDef::pattern` 指向招式，再将敌人加入 `EncounterDef` | 生命范围、预告与实际行动一致、倒地后跳过 |
| 新效果 | 定义标签和参数约定，实现 `IEffect`，启动时绑定至 `EffectLibrary` | 标签唯一、参数边界、派生顺序及重演一致性 |

### 9.2 自定义效果示例

以下效果为发起角色增加固定格挡。`spec.a` 表示格挡量。示例展示上下文的用法，注册方负责选择未占用的标签并维持对象生命周期。

```cpp
#include "battle_layer_api.hpp"

namespace spire::battle::example {

class GrantBlock final : public IEffect {
public:
    void execute(const EffectSpec& spec, BattleContext& ctx) override {
        const auto* actor = ctx.self();
        if (!actor || !actor->alive || spec.a <= 0) return;
        ctx.gainBlock(actor->id, spec.a);
    }
};

void registerBlock(EffectLibrary& library, EffectTag tag, GrantBlock& effect) {
    library.bind(tag, &effect);
}

}  // namespace spire::battle::example
```

### 9.3 合作联机

服务器在转交请求前验证玩家与角色的归属，对行动和选择统一定序。客户端按已确认的顺序显示结果。传输、超时、重连及权限判断由联机模块负责。战斗模块提供可重演的规则执行与结果，所有参与重演的节点须使用一致的内容和规则版本。

## 10. 常见问题

| 问题 | 排查与处理 |
| --- | --- |
| 为什么连续得到 `Running`？ | 检查阶段或栈顶游标是否在变化。长期重复同一状态时检查触发器循环及选择帧 |
| 为什么入队成功却未执行？ | 对照入队与实际执行时的手牌、能量、目标存活状态和角色结束标记 |
| 如何确定当前可行动角色？ | 核心检查 `PlayerInput`、`alive` 和 `endedTurn`。外部先判断 `AwaitAction`，再读 `view().readyActors` |
| 如何实现每回合首次触发？ | 明确计数器的归属与重置阶段，验证角色独立计数和取消事件的计数规则 |
| 预览与实战数值不同如何定位？ | 依次核对基础值、修正顺序、取整时机、格挡吸收量和实际生命变化 |
| 能否保存 `BattleContext` 或中途存档？ | 上下文只在效果执行期间有效。当前接口不提供中途存档，复现方式见第 7.3 节 |
| 界面如何获取战斗状态？ | 通过 `BattleService::view()` 读取当前视图，表现事件由渲染模块统一取走 |

## 11. 符号速查

| 符号 | 类别 | 章节 |
| --- | --- | --- |
| `PileType` / `BattleService::pile()` | 对外枚举与只读查询 | 1.1 |
| `BattleConfig` | 结构体 | 5.1 |
| `BattleSnapshot` / `PlayerSnapshot` | 结构体 | 5.1 |
| `CardInstance` / `RelicInstance` / `PotionInstance` | 结构体 | 5.1 |
| `RunDelta` / `BattleStats` / `BattleResult` | 结构体 | 5.1 |
| `EffectSpec` / `CardDef` / `RelicDef` / `PotionDef` / `StatusDef` | 结构体 | 5.2 |
| `EnemyDef` / `EnemyMoveDef` / `EncounterDef` | 结构体 | 5.2 |
| `StatusStack` / `PlayerState` / `EnemyState` / `BattleState` | 结构体 | 5.3 |
| `Rng` | 类 | 5.3 |
| `Intent` / `Event` / `ChoiceRequest` / `ChoiceAnswer` | 结构体 | 5.4 |
| `Trigger` / `Frame` | 结构体 | 5.4 |
| `ContentRegistry` | 类 | 6.1 |
| `Battle` | 类 | 6.2 |
| `BattleContext` | 类 | 6.3 |
| `IEffect` / `EffectLibrary` | 类 | 6.4 / 6.5 |
| `BattleObserver` | 类 | 6.6 |
| `Phase` / `BattleStatus` / `EventType` / `EventPhase` | 枚举 | 4 |
| `RoomType` / `CardType` / `TargetType` / `Rarity` | 枚举 | 4 |
| `Intent::Kind` / `Frame::Kind` / `RunDelta::Kind` | 嵌套枚举 | 4 |
