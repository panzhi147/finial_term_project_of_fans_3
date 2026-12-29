# 战斗内容配置和扩展

下文的文件路径与命令均以 [src/battle/logic](../src/battle/logic/) 为起点。

静态定义保存于 [data](../src/battle/logic/data)，按次生成的角色、手牌、怪物和行动队列由战斗服务持有。编辑 JSON 后需要重新加载内容并新建战斗。已经开始的战斗继续使用旧版本，便于重演和排查问题。

## 1. 目录与读入顺序

`ContentLoader::loadFromDirectory` 接受包含下列七张表的目录。文件使用 UTF-8，根节点为数组。路径指向 `data` 本身。加载失败时函数返回 `false`，`error` 说明原因，原有目录与角色预设保留。

| 文件 | 条目身份 | 用途 |
| --- | --- | --- |
| [cards.json](../src/battle/logic/data/cards.json) | `id` 和 `apiId` | 卡牌类型、目标、费用、升级、特性、图标、描述和效果 |
| [monsters.json](../src/battle/logic/data/monsters.json) | `id` 和 `apiId` | 生命区间、外观、AI、起始状态和招式 |
| [relics.json](../src/battle/logic/data/relics.json) | `id` 和 `apiId` | 遗物描述和触发规则 |
| [potions.json](../src/battle/logic/data/potions.json) | `id` 和 `apiId` | 药水目标、数值和执行器 |
| [events.json](../src/battle/logic/data/events.json) | 字符串 `id` | 剧情事件标题、内容、选项、金币门槛和效果令牌 |
| [characters.json](../src/battle/logic/data/characters.json) | 字符串 `id` | 角色原型、生命、能量、立绘键、初始牌组、遗物和药水 |
| [encounters.json](../src/battle/logic/data/encounters.json) | 正整数 `id` | 幕、房间类型和有序怪物列表。重复相同怪物 ID 会创建不同实体 |

加载器沿用原项目的 `ContentDatabase` 和 `GenericTable`。先读基础表，再按文件名顺序合并与 `data` 同级的 `mods/*.json`。扩展文件的根节点为对象，键为上表文件名去掉 `.json`。同一字符串 ID 的后续条目**整行替换**旧定义，新增条目按 ID 加入。角色和遭遇引用会在合并后解析。

- 字符串 `id` 用于内容引用或原生行为分派，每类内部唯一。`apiId` 是同类唯一的 1 至 65535 整数。发布后保留两个 ID 的对应关系，排序和翻译不影响编号。扩展已有内容时沿用原来的 `apiId`。
- `characters.json` 的 `startingDeck` 每一个元素都创建一张独立的牌。提高卡牌数量时重复写入该字符串 ID。`heroClass` 决定职业规则与随机池，可使用 `Ironclad`、`Silent`、`Necrobinder`、`Regent`。沿用现有职业规则的新角色可以只加配置，自创新职业机制需要扩展 C++ 规则。
- `encounters.json` 的 `room` 接受 `Normal`、`Elite`、`Boss`、`Event`。未指定固定编号时，自动选取相同幕和房间内的条目。多人敌人生命仍使用原引擎的合作倍率。
- `events.json` 描述剧情内容。单局层通过 `findEvent(id)` 取得 `StoryEvent` 与 `StoryOption`，根据 `minGold`、`effect` 决定是否可选及后续动作。战斗层不执行剧情脚本。`pollEvents()` 返回的是战斗中产生的表现事件，两者生命周期独立。

## 2. 新增一个可试玩的配置

将下面内容保存为 `mods/practice.json`。该例子增加了角色、援助牌、训练目标、遭遇和剧情入口。可直接使用 `pilot` 预设并指定遭遇 `60001`，无需界面或剧情模块。

```json
{
  "cards": [
    {
      "id": "custom_guard", "apiId": 60001, "name": "支援防御",
      "type": "Skill", "rarity": "Common", "target": "SingleAlly",
      "cost": 1, "upgradedCost": 0, "desc": "使一名友方获得 7 点格挡。",
      "effects": [{"op": "block", "value": 7}]
    }
  ],
  "monsters": [
    {
      "id": "custom_dummy", "apiId": 60001, "name": "训练目标",
      "tier": "Normal", "sprite": "dummy", "minHp": 20, "maxHp": 20,
      "aiMode": "cycle",
      "moves": [{"moveId": 25, "name": "轻击", "intent": "Attack", "damage": 3}]
    }
  ],
  "encounters": [
    {"id": 60001, "act": 1, "room": "Event", "enemies": ["custom_dummy"]}
  ],
  "characters": [
    {
      "id": "pilot", "name": "练习角色", "heroClass": "Regent",
      "maxHp": 32, "maxEnergy": 4,
      "startingDeck": ["custom_guard", "strike_r", "strike_r", "strike_r", "strike_r"],
      "startingRelics": [], "startingPotions": []
    }
  ],
  "events": [
    {
      "id": "start_trial", "title": "训练场", "body": "进入一场练习。",
      "choices": [{"id": "go", "label": "进入", "effect": "battle:60001"}]
    }
  ]
}
```

验收时先确认初始生命 32、能量 4，训练目标的招式号为 25。将第一张实例的援助牌打向自己，应剩 3 点能量并获得 7 点格挡。结束行动后敌人打 3 点，下一轮角色仍有 32 点生命。示例中的 `battle:60001` 只是约定给单局层的令牌，正式接入时需在单局层建立对应处理。

## 3. 卡牌、药水与遗物

### 卡牌

`type` 可选 `Attack`、`Skill`、`Power`、`Status`、`Curse`。`target` 可选 `None`、`Self`、`SingleEnemy`、`AllEnemies`、`SingleAlly`、`AllAllies`。需要随机选敌时使用 `damage_random` 操作及无目标请求。新牌应明确填写 `cost`、`upgradedCost`。使用伤害、格挡或魔法量时，同时填写基础和升级字段，例如 `damage` 与 `upgradedDamage`。

原有特殊牌继续使用原生规则。新增 ID 应在 `effects` 中描述动作，否则单独填写伤害文本并不能实现新牌行为。`upgradedEffects` 非空时整组替代基础效果。每个操作的 `upgradedValue` 默认继承 `value`，`upgradedHits` 默认继承 `hits`。

| 目的 | `op` | 参数 |
| --- | --- | --- |
| 伤害 | `damage`、`damage_all`、`damage_random` | `value`、`hits`，涉及单体时配合 `SingleEnemy`。`useCardStat` 为真时改从卡牌数值字段读取 |
| 防御、恢复 | `block`、`heal` | `value`，目标可用 `Self`、`SingleAlly` 或 `AllAllies` |
| 抽牌、资源 | `draw`、`gain_energy`、`gain_stars`、`forge`、`summon_osty` | `value` 表示数量 |
| 对象选择 | `choose_discard`、`choose_exhaust` | 使用 `minPick` 和 `maxPick` 设置闭区间。旧配置可继续使用 `value` 指定固定张数 |
| 随机与变更 | `discard_random`、`exhaust_random`、`upgrade_hand`、`lose_hp` | 数量或开关由 `value` 提供 |
| 状态 | `apply_power_target`、`apply_power_self`、`apply_power_all` | `param` 是已登记状态名，例如 `Vulnerable`，`value` 是增量 |
| 临时生成 | `add_temp_card` | `param` 是卡牌字符串 ID，`hits` 是张数，`dest` 选择手牌、抽牌堆或弃牌堆 |

#### 选牌数量

例如，下面的效果让玩家从手牌中弃置 0～2 张，升级后弃置 1～3 张。把它放进卡牌的 `effects` 数组即可。改为 `choose_exhaust` 会消耗所选牌。

```json
{
  "op": "choose_discard",
  "minPick": 0,
  "maxPick": 2,
  "upgradedMinPick": 1,
  "upgradedMaxPick": 3
}
```

- 基础字段和升级字段分别成对填写，每对须满足 `0 <= 下限 <= 上限`，且为整数。省略升级范围会继承同一层的基础范围。配置 `[0,0]` 会直接跳过该选牌步骤。
- 战斗按实例覆盖、单个效果、卡牌定义的顺序查找范围。实例覆盖适用于该实例的每次选牌。若一张牌有多次不同的选牌，建议分别在效果上填写。对内置牌可直接在卡牌行配置范围，例如“早有准备”基础为 `[1,1]`，升级为 `[2,2]`。`magic` 仍独立控制抽牌数量。
- 未提供范围时，原有选牌效果沿用正整数 `value` 和 `upgradedValue`，内存组装的效果沿用 `EffectSpec::a`，原生卡牌保留原有张数。只设置范围不会给普通卡牌新增选牌效果。
- 实际可选数量受候选集限制。下限已达到或超过可选张数时直接处理所有候选。允许零选时，即使只剩一张候选，也会等待玩家确认。没有候选时直接继续。

`exhaust` 与 `upgradedExhaust` 分别决定基础版和升级版是否消耗。`ethereal`、`retain`、`innate` 分别影响回合结束处理、保留和开场抽取。新增复杂机制可在 [DeveloperApi.cpp](../src/battle/logic/src/battle/DeveloperApi.cpp) 扩展命名动作，或在核心中增加专用处理。扩展动作列表时同步更新 [content_loader.cpp](../src/battle/logic/src/battle/content_loader.cpp) 的校验和测试。

### 药水与遗物

药水默认用自身字符串 ID 查找 [PotionExecutor](../src/battle/logic/src/battle/Potion.cpp)。新药水可以用 `effect` 复用已有执行器，例如 `fire_potion`，并设置匹配的目标和 `value`。`fairy_potion` 为受到致命伤害时触发的被动效果。新增独立行为需注册执行器。

遗物从 `triggers` 声明 `hook`、`op`、`value`、`param` 和可选 `triggerTurn`。战斗阶段包含 `onCombatStart`、`onTurnStart`、`onTurnEnd` 和 `onVictory`。获得遗物时的一次性变化由单局模块处理。原生遗物仍可使用专用规则，覆盖时应检查是否会同时触发两套效果。

## 4. 怪物与状态

`aiMode` 采用 `builtin` 时按字符串 ID 分派原有 AI。新增怪物建议填写 `cycle` 或 `weighted`，并提供非空 `moves`。前者按行循环，后者使用 `weight` 和 `maxConsecutive`。每条招式通过 `damage`、`hits`、`block`、`buffPower`、`buffAmount`、`debuffPower`、`debuffAmount`、`statusCardId` 和 `statusCount` 等字段构成。

`startPowers` 是由 `power` 和 `amount` 构成的数组。状态规则沿用 [Types.h](../src/battle/logic/include/core/model/Types.h) 的 `PowerId` 与 [Power.cpp](../src/battle/logic/src/battle/Power.cpp)，公共 `StatusId` 为内部序号加一。声明型内容可以组合已注册状态。创建新的结算时机或状态语义仍需扩展原生规则。

## 5. 如何验证修改

1. 保存 JSON 后重新运行 `python battle-tests/run_tests.py --case OPEN04`。这个场景会实际加载目录，并验证基础开局。
2. 用 `ContentRegistry::cardId("custom_guard")` 和 `findEvent("start_trial")` 检查新增内容，按上面的预期验证开战。相同 ID 的覆盖会影响后续战斗。
3. 按[构建与测试](../src/battle/logic/README.md)运行 CTest。`native_integration` 会把基础表复制到专用构建目录，写入隔离测试扩展，验证引用错误、重复编号和重载失败时旧内容仍可使用。
4. 单独为新机制增加确定输入的数值断言。批量抽牌和可用动作检查能发现内容缺失、调用失败或崩溃，无法证明每条特殊规则都与卡牌文本相符。

验收用 [contract.json](../src/battle/logic/mods/contract.json) 增加一张无目标消耗牌。它不在任何角色的初始牌组里。移除该扩展后 `PILE07` 会因缺少触发牌而标记为未验证。
