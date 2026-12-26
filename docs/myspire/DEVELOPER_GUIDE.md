# 杀戮尖塔 C++ 开发者工坊与扩展接口指南 (Developer Guide)

本文档介绍如何使用项目内置的 **图形化 WebUI 开发者工坊**、**Mod 热重载机制**，以及 **C++ 数据/AI/效果/遗物注册表接口** 来修改现有内容或扩展新卡牌、怪物和遗物。

---

## 1. 启动图形化开发者工坊 (WebUI)

项目提供零外部依赖的本地 Web 工坊（基于 Python 3 标准库 `http.server`）：

- **一键启动**：双击 `tools/launch_dev_studio.bat`
- **命令行启动**：
  ```powershell
  python tools/dev_studio_web.py --port 18765
  ```
  浏览器会自动打开 `http://127.0.0.1:18765/`。

### 工坊四大功能页
1. **卡牌工坊**：按职业/关键字检索全部卡牌；可视化修改基础数值与升级后数值、Flags（`exhaust`/`ethereal`/`innate`/`retain`/`xCost`）、描述占位符（`{D}`/`{B}`/`{M}`），并在 **效果编排器 (`effects[]`)** 中以零代码下拉方式拼接机制。右侧实时渲染卡框、卡画与普通/升级形态预览。
2. **怪物工坊**：按幕数（`Act 1 / 2 / 3`）与层级（`Normal / Elite / Boss`）筛选；支持调整血量范围、缩放、**RGB 色调 (`tint`)**（右侧 Canvas 实时预览着色效果）、**开局能力 (`startPowers[]`)** 以及 **声明式 AI 行动表 (`moves[]`, `cycle`/`weighted`)**。
3. **遗物工坊**：按稀有度与职业筛选，支持实时图标预览以及 **声明式遗物触发器 (`triggers[]`)** 编排。
4. **Mod 与热重载**：将在各工坊编辑的内容加入队列并一键导出为 `Resources/mods/<pack>.json`，或启停已有 Mod（包括示例包 `example_custom_pack.json.sample`），同时支持一键全量 Schema + 贴图资源路径校验与运行目录同步。

---

## 2. 命令行校验与同步

```powershell
# 全量校验 cards.json / monsters.json / relics.json / events.json 及活跃 Mod
python tools/dev_studio_web.py --validate

# 手动同步 Resources/data 与 Resources/mods 到已构建的 bin/SlayTheSpireCpp/*/Resources
python tools/dev_studio_web.py --sync
```

---

## 3. 游戏内热重载 (`F5`) 与 Mod 包规则

- **Mod 目录**：`Resources/mods/*.json` 会在启动和每次热重载时按文件名顺序自动加载，通过 `GenericTable::upsert` 覆盖或追加条目。
  - 若需临时禁用某个 Mod，将其后缀改为 `.json.disabled`（WebUI 点击“停用”会自动重命名并同步）。
  - 仓库自带示例包：`Resources/mods/example_custom_pack.json.sample`（含 `mod_flare_blade`、`mod_crystal_golem`、`mod_prism_shard`）。
- **游戏内热重载**：
  - 在游戏任意界面按 **`F5`**，或打开 **局内暂停菜单 -> `开发者：热重载配置与 Mod (F5)`**。
  - 热重载会重新执行 `DeveloperApi::reloadContentAndMods`，刷新所有声明式卡牌、怪物 AI、遗物与事件表，并在屏幕顶部弹出提示。

---

## 4. 声明式 JSON Schema 与操作码参考

### 4.1 卡牌 `effects[]` 操作码
每项结构：`{ "op": "...", "value": 6, "upgradedValue": 9, "hits": 1, "upgradedHits": 1, "param": "", "dest": "Hand", "useCardStat": false }`

| `op` | 作用 | `param` / `dest` 说明 |
|---|---|---|
| `damage` / `damage_all` / `damage_random` | 单体 / 全体 / 随机敌人伤害 | `hits` / `upgradedHits` 控制段数；`useCardStat=true` 取卡面 `damage` |
| `block` | 获得格挡 | `useCardStat=true` 取卡面 `block` |
| `draw` / `gain_energy` / `gain_stars` | 抽牌 / 获得能量 / 获得星辰 | 数值为 `value`（升级取 `upgradedValue`） |
| `apply_power_self` / `apply_power_target` / `apply_power_all` | 对自身 / 单体目标 / 全体敌人施加 Power | `param` 填 `PowerId` 名称（如 `Vulnerable`、`Strength`、`Hex`、`Intangible`） |
| `heal` / `lose_hp` | 回复生命 / 流失生命 | — |
| `summon_osty` / `forge` | 召唤或强化奥斯提 / 锻造 | — |
| `add_temp_card` | 生成临时卡牌 | `param` 填卡牌 ID，`dest` 为 `Hand \| Discard \| DrawTop \| DrawRandom` |
| `discard_random` / `exhaust_random` / `upgrade_hand` | 随机弃牌 / 随机消耗 / 升级手牌 | — |

### 4.2 怪物 `aiMode`、`startPowers[]` 与 `moves[]`
- `act`：`1` / `2` / `3`；`tint`：`[R, G, B]`（0–255 整型数组）。
- `aiMode`：`builtin`（C++ 专用 AI） / `cycle`（按 `moves[]` 顺序循环） / `weighted`（按 `weight` 加权随机，配合 `maxConsecutive` 避免连续重复）。
- `startPowers[]`：`[{ "power": "Curiosity", "amount": 2 }]`。
- `moves[]` 支持字段：`moveId`、`name`、`intent`（`Attack|AttackDefend|AttackDebuff|AttackBuff|Defend|DefendBuff|Buff|Debuff|StrongDebuff|Sleep|Escape|Unknown`）、`damage`、`hits`、`block`、`debuffPower`、`debuffAmount`、`buffPower`、`buffAmount`、`statusCardId`、`statusCount`、`weight`、`maxConsecutive`、`buffAllMonsters`、`blockAllMonsters`、`healAllies`。

### 4.3 遗物 `triggers[]`
每项结构：`{ "hook": "...", "op": "...", "value": 1, "param": "", "triggerTurn": 0 }`

- `onObtain` 支持：`increase_max_hp`、`gain_gold`、`heal`。
- `onVictory` 支持：`heal`。
- `onCombatStart` / `onTurnStart` / `onTurnEnd` 支持：`block`、`draw`、`gain_energy`、`gain_stars`、`heal`、`summon_osty`、`forge`、`apply_power_self`、`apply_power_all`、`damage_all`、`add_temp_card`。`triggerTurn > 0` 时仅在第 `triggerTurn` 回合触发。

---

## 5. C++ 扩展注册表接口 (`DeveloperApi`)

若需要超越声明式 JSON 的复杂逻辑，可在 C++ 中直接调用 `Classes/core/model/DeveloperApi.h`（及 `MonsterAI.h`）提供的线程安全注册表：

```cpp
#include "core/model/DeveloperApi.h"
#include "core/model/MonsterAI.h"

// 1. 注册自定义卡牌 + 逻辑钩子
DeveloperApi::registerCustomCard(cardDef,
    [](CombatEngine& eng, const CardInstance& card,
       PlayerId actorId, MonsterInstanceId target,
       PlayerId targetAlly, int xValue) {
        // 自定义伤害、状态或牌堆联动逻辑
    });

// 2. 注册自定义怪物 + 自定义 AI 工厂
DeveloperApi::registerCustomMonster(monsterDef, []() {
    return std::make_unique<MyCustomBossAI>();
});

// 3. 注册自定义遗物 + 多阶段事件回调
CustomRelicHooks hooks;
hooks.onCombatStart = [](CombatEngine& eng, Player& p) { /* ... */ };
hooks.onTurnStart   = [](CombatEngine& eng, Player& p, int turn) { /* ... */ };
DeveloperApi::registerCustomRelic(relicDef, hooks);
```
