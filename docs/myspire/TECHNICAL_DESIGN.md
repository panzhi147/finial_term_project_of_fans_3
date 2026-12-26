# 《杀戮尖塔》Cocos2d-x 4.0 C++ 复刻版 — 技术设计文档

> **项目路径**：`e:\testspire2`  
> **引擎依赖**：Cocos2d-x 4.0 (`E:\cocos2d-x-4.0`) · C++17 · MSVC 19.44 Win32 (x86) · RapidJSON · .NET System.Drawing (GDI+) 美术管线

---

## 1. 玩法调研与机制还原清单

本项目围绕《杀戮尖塔》（*Slay the Spire*）与《杀戮尖塔2》（*Slay the Spire 2*）第一幕核心体验，完整还原了**铁甲战士（Ironclad）**、**静谧猎手（The Silent）**、**亡灵契约师（The Necrobinder）**与**星穹摄政王（The Regent）**四大职业的卡组构筑与回合制策略循环：

### 1.1 角色与牌组体系
- **铁甲战士初始配置**：`80/80` 生命、`99` 金币、初始遗物 **燃烧之血**（战斗胜利回复 6 点生命）、初始 10 张牌组（5 张`打击`、4 张`防御`、1 张`痛击`）。
- **静谧猎手初始配置**：`70/70` 生命、`99` 金币、初始遗物 **蛇之戒指**（每场战斗首回合额外抽 2 张牌）、初始 12 张牌组（5 张`打击`、5 张`防御`、1 张`中和`、1 张`生存者`），涵盖**剧毒**、**小刀**以及**弃牌/过牌连携**。
- **亡灵契约师初始配置**（STS2）：`66/66` 生命、`99` 金币、初始遗物 **束魂护符匣**（战初召唤 `10` HP 骷髅巨手 **奥斯蒂**），初始 10 张牌组（4 张`打击`、4 张`防御`、1 张`贴身护卫`、1 张`释放`），围绕**奥斯蒂召唤挡伤与协同攻击**、**厄运（Doom）回合末低于阈值即死处决**以及**0 费消耗抽 2 牌的魂魄（Soul）流**构建。
- **星穹摄政王初始配置**（STS2）：`75/75` 生命、`99` 金币、初始遗物 **星辰王冠**（战初获得 `3` 颗跨回合保留星辰），初始 10 张牌组（4 张`打击`、4 张`防御`、1 张`尊崇仪式`、1 张`坠星一击`），围绕**跨回合永久保留的星辰（Stars）副资源**与**锻造（Forge）生成并永久成长且可保留（Retain）的专属武器【君主之刃】**构建。
- **卡牌与遗物池过滤**：[cards.json](file:///e:/testspire2/Resources/data/cards.json) 与 [relics.json](file:///e:/testspire2/Resources/data/relics.json) 通过 `cardClass` / `relicClass` 字段区分专属池与公共池（总计 **129 张卡牌** 与 **35 件遗物**），奖励生成、商店货架、事件蜕变均按当前职业自动过滤。

### 1.2 核心战斗数值公式
由 [DamageCalculator.cpp](file:///e:/testspire2/Classes/core/model/DamageCalculator.cpp) 基于 `ModifierPipeline<float, Ctx>` 精确实现原版运算顺序：
- **攻击伤害计算**：
  $$\text{FinalDamage} = \left\lfloor \max\Big(0,\; (\text{Base} + \text{Strength} \times \text{StrMult} + \text{FlatBonus}) \times \text{Weak} \times \text{Vulnerable} \times \text{PenNib}\Big) \right\rfloor$$
  其中：虚弱（`Weak`）默认为 `0.75`（玩家持有静谧猎手遗物**纸鹤**时敌人虚弱降为 `0.60`），易伤（`Vulnerable`）默认为 `1.5`（持有铁甲战士遗物**纸蛙**时提升为 `1.75`），**钢笔尖**第 10 次攻击为 `2.0`，**赤牛**为战斗首次攻击提供 `+8` 固定加成，**精准**提升`小刀`伤害，**腕刃**为 0 费攻击牌提供 `+4` 基础伤害，最终向下取整。
- **格挡计算与伤害结算**：
  $$\text{FinalBlock} = \left\lfloor \max\Big(0,\; (\text{BaseBlock} + \text{Dexterity}) \times \text{Frail}\Big) \right\rfloor$$
  脆弱（`Frail`）乘数为 `0.75`；受击时先扣减格挡，若玩家持有**鸟居**且受到 `2~5` 点未被格挡的普通攻击伤害，则降为 `1` 点。
- **回合末状态衰减**：`Vulnerable`、`Weak`、`Frail` 在对应角色回合结束时层数 `-1`（刚施加的 `justApplied` 标记跳过当回合衰减），`NoDraw` 回合结束清除。

### 1.3 第一幕怪物、精英与首领还原
由 [monsters.json](file:///e:/testspire2/Resources/data/monsters.json) 与 [MonsterAI.cpp](file:///e:/testspire2/Classes/core/model/MonsterAI.cpp) 驱动：
- **普通怪物**：大颚虫（啃咬/猛撞/咆哮及连招限制）、邪教徒（首回合仪式 +3、后续黑暗打击）、红虱/绿虱（开局蜷缩护盾 + 生长/吐网）、中型/大型酸液与尖刺史莱姆（大型史莱姆 `<= 50%` 生命分裂为两只中型）、真菌兽（死亡触发孢子云 2 层易伤）、强盗。
- **第一幕精英**：
  - **地精大块头**：首回合怒吼获得 2 层`激怒`，玩家每次打出技能牌使其永久获得 `+2` 力量。
  - **乐加维林**：前 3 回合沉睡并拥有 8 层`金属化`，受未格挡攻击立刻苏醒，醒后按「重爪斩击 → 重爪斩击 → 灵魂虹吸(-1 力量/-1 敏捷)」循环。
  - **3 哨卫**：开局各自拥有 1 层`人工制品`，按奇偶槽位错峰交替释放`干扰脉冲`（洗入 2 张晕眩）与`能量光束`（9 伤）。
- **第一幕首领**：
  - **史莱姆老大**：黏液喷吐 → 蓄力 → 泰山压顶(35 伤)，`<= 50%` 生命触发分裂生成大型酸液史莱姆与大型尖刺史莱姆（继承剩余生命）。
  - **守护者**：拥有`模式切换(30)`阈值，累积伤害达标立即切入防御形态（获得 20 格挡 + `尖刺护壳 3` 反伤）并在双重重击后切回攻击形态且阈值 `+10`。
  - **六火亡魂**：首回合激活鬼火，第 2 回合`六火分身`根据玩家当前生命按 `floor(HP / 12) + 1` 计算 6 段伤害，后续按灼烧/幽冥突袭/狱炎增幅/炼狱焚灭循环。

### 1.4 局外循环系统
- **程序化尖塔地图**：7 列 × 15 层 + 第 16 层首领节点，6 条自底向上路径，严格禁止交叉连线；满足第 1 层全普通战斗、第 9 层宝箱、第 15 层篝火、1~5 层无精英/篝火、无连续精英/商店/篝火约束。
- **商店、篝火、宝箱、事件与奖励**：商店生成 7 张牌（随机 1 张 5 折）、3 件遗物、3 瓶药水及删牌服务（基础 `75` 金币每次 `+25`，持有**微笑面具**固定 `50` 金币）；篝火支持休息（回复 `30%` 最大生命）与锻造升级；包含涅奥赐福与 6 个第一幕经典事件；支持掉落保底计数器（稀有牌保底偏移、药水 `40% ± 10%` 掉率调节）。

---

## 2. 整体框架设计

项目采用严格的**领域核心层（Pure C++17 `spire_core`）与引擎表现层（Cocos2d-x 4.0 `SlayTheSpireCpp`）双层解耦架构**。核心库不引用任何 `cocos2d.h` 头文件，从而支持在无图形界面的控制台可执行文件 `spire_tests.exe` 中以毫秒级速度运行完整单元测试与自动化战斗模拟。

```mermaid
flowchart TB
    subgraph DataAndArt["数据与美术资产管线"]
        JSON["Resources/data/*.json\n(卡牌/怪物/遗物/药水/事件)"]
        GDI["tools/generate_art_assets.ps1\ntools/generate_ui_assets.ps1\n(GDI+ 抗锯齿 RGBA 程序化生成)"]
        PNG["Resources/images/**/*.png\n(背景/精灵/卡框/图标)"]
        GDI --> PNG
    end

    subgraph CoreLayer["领域核心层：spire_core (纯 C++17 静态库)"]
        GEN["Classes/core/generic/\nStrongId · EventBus · Registry · StateMachine\nModifierPipeline · ActionPipeline · DataTable · ObjectPool · Random"]
        MODEL["Classes/core/model/\nContentDatabase · RunState · CombatEngine · CombatActions\nDamageCalculator · MonsterAI · MapGenerator · Shop/Event/Reward/Save"]
        GEN --> MODEL
        JSON --> MODEL
    end

    subgraph AppLayer["表现与交互层：SlayTheSpireCpp (Cocos2d-x 4.0)"]
        UI["Classes/ui/\nUiTheme · TopHudBar · CardNode · HandView\nTargetingArrow · CombatantNode · DeckViewerOverlay · RewardOverlay"]
        SCENES["Classes/scenes/\nSceneNavigator · Title/Neow/Map/Combat\nRest/Shop/Treasure/Event/GameOver Scenes"]
        APP["Classes/AppDelegate.cpp\n(1280x720 SHOW_ALL · 字体/数据初始化)"]
        PNG --> UI
        APP --> SCENES
        SCENES --> UI
    end

    subgraph TestLayer["自动化验证层：spire_tests"]
        TESTS["tests/test_main.cpp\n(8 大测试套件 · 无头运行)"]
    end

    MODEL -->|"TypedEventBus 事件通知\n只读状态快照"| UI
    SCENES -->|"用户指令调用\nplayCard / enterMapNode"| MODEL
    MODEL --> TESTS
```

### 2.1 分层职责边界
1. **泛型基础层** (`Classes/core/generic/`)：提供强类型 ID、类型安全事件总线、反射数据表加载、策略注册表、通用状态机、数值修饰管线、双端动作队列、对象池与确定性分流随机数引擎。
2. **领域模型层** (`Classes/core/model/`)：封装全部游戏规则与状态机，所有战斗演算通过 `ActionPipeline` 推进，并通过 `TypedEventBus` 广播领域事件，既可调用 `flushActions()` 瞬间完成无头结算，也可由渲染帧循环调用 `stepVisual(dt)` 逐拍推进表现动画。
3. **表现层** (`Classes/ui/` & `Classes/scenes/`)：仅负责 Cocos2d-x 节点树构建、鼠标拖拽/悬停/贝塞尔瞄准箭头交互，并通过 `ScopedSubscription` 监听领域事件更新视图与播放受击/格挡/飘字动画。
4. **Win32 构建与引擎隔离**：在 `CMakeLists.txt` 中直接引用外部 `E:\cocos2d-x-4.0`（不修改引擎源码），采用 `Visual Studio 17 2022 -A Win32`（x86 架构以匹配预编译 `glfw3.lib`/`freetype.lib`），并通过原生的 `cmake -E copy_directory` 与 `cocos_copy_target_dll` 自动同步 `Resources` 与运行期 DLL。

---

## 3. 核心流程设计

### 3.1 局外与局内主状态机 (`RunPhase`)

由 `RunState` 中的 `GenericStateMachine<RunState, RunPhase>` 统一管控整局冒险的宏观状态切换，并通过 `SceneNavigator` 映射到 Cocos2d-x 场景：

```mermaid
stateDiagram-v2
    [*] --> MainMenu
    MainMenu --> NeowBlessing : 开始新冒险(seed)
    MainMenu --> MapScreen : 继续上次冒险(save_run.json)
    NeowBlessing --> MapScreen : 选择涅奥赐福
    MapScreen --> InCombat : 普通/精英/首领节点
    MapScreen --> RestSite : 篝火节点
    MapScreen --> ShopScreen : 商店节点
    MapScreen --> TreasureRoom : 宝箱节点
    MapScreen --> EventRoom : 未知事件节点
    InCombat --> PostCombatReward : 普通/精英胜利
    InCombat --> Victory : 第一幕首领胜利
    InCombat --> Defeat : 玩家生命归零
    PostCombatReward --> MapScreen : 领取/跳过战利品
    RestSite --> MapScreen : 休息或锻造完成
    ShopScreen --> MapScreen : 离开商店
    TreasureRoom --> MapScreen : 开启宝箱领取奖励
    EventRoom --> MapScreen : 完成事件抉择
    EventRoom --> Defeat : 事件陷阱致死
    Victory --> [*]
    Defeat --> [*]
```

### 3.2 战斗回合与双端动作管线时序

战斗中所有操作（打出卡牌、使用药水、怪物意图、反伤/死亡触发）均不直接相互耦合，而是通过 `ActionPipeline<CombatEngine>` 统一调度。其中主动后续动作入队尾（`emplaceBottom`），受击触发/反应式连锁动作（如`火焰屏障`反伤、`尖刺护壳`反伤、`无惧疼痛`消耗加甲、`黑暗之拥`消耗抽牌、`孢子云`死亡挂易伤）插队至队首（`emplaceTop`），确保结算顺序与原版《杀戮尖塔》完全一致：

```mermaid
sequenceDiagram
    participant UI as CombatScene (Cocos2d-x)
    participant CE as CombatEngine
    participant AP as ActionPipeline
    participant Bus as TypedEventBus

    UI->>CE: playCard(cardUid, targetUid)
    CE->>CE: 扣除能量 / 检查激怒(Enrage)
    CE->>AP: emplaceBottom(DamageAction / GainBlockAction / ...)
    CE->>Bus: publish(CardPlayedEvent)
    loop 每帧 stepVisual(dt) 或无头 flushActions()
        UI->>CE: stepVisual(dt)
        CE->>AP: stepOne(*this)
        AP->>CE: 执行 DamageAction
        CE->>Bus: publish(DamageDealtEvent)
        Bus-->>UI: 播放受击震动与飘字动画
        alt 触发反伤/分裂/死亡反应
            CE->>AP: emplaceTop(DamageAction / ApplyPowerAction)
        end
    end
    UI->>CE: endPlayerTurn()
    CE->>AP: 结算金属化/奥利哈钢/自燃/虚无/灼伤
    CE->>AP: 队列化所有存活怪物 EnemyExecuteIntentAction + FinishEnemyTurnAction
    AP-->>CE: FinishEnemyTurnAction -> 掷骰下回合意图 -> PlayerTurnStart
```

### 3.3 程序化尖塔地图生成流程 (`MapGenerator::generateAct1`)
1. **6 条无交叉路径生成**：在 7 列 × 15 层网格中随机生成 6 条路径；强制第 2 条路径与第 1 条路径拥有不同的第 1 层起点，确保至少存在 2 个可选入口；每次向上只允许连接 `col - 1`、`col`、`col + 1`，并通过 `wouldCross()` 检查现有边集合，彻底消除视觉路径交叉。
2. **首领汇合与节点赋权**：第 15 层全部存活节点收敛连接至第 16 层唯一首领节点（随机抽取`史莱姆老大`、`守护者`或`六火亡魂`）。
3. **规则约束着色**：固定第 1 层为普通战斗、第 9 层为宝箱、第 15 层为篝火；校验父节点集合，禁止 1~5 层刷出精英或篝火、禁止第 14 层刷出篝火、禁止精英/商店/篝火连续出现。

### 3.4 存档与读档流程 (`SaveManager`)
在 `SceneNavigator::gotoMap()` 与 `startNewRun()` 时自动将 `RunState`（种子、当前层与节点 ID、玩家 HP/金币/遗物及计数器/药水、完整主牌组含升级状态、完整地图拓扑与已访问标记、战绩统计）序列化为 `save_run.json`；读档时反序列化重建全部数据结构，战斗胜负结束后自动清理存档文件。

---

## 4. 详细类设计

### 4.1 领域模型类图

```mermaid
classDiagram
    class RunState {
        -Player player_
        -TypedEventBus bus_
        -ScopedRng rng_
        -GenericStateMachine~RunState, RunPhase~ fsm_
        -SpireMap map_
        -vector~CardInstance~ masterDeck_
        -unique_ptr~CombatEngine~ combat_
        +startNewRun(seed)
        +enterMapNode(nodeId) bool
        +finishCombat(victory)
        +buildEncounter(type, floor) vector~Monster~
    }

    class Combatant {
        #string name_
        #int hp_
        #int maxHp_
        #int block_
        #PowerCollection powers_
        +heal(amount) int
        +gainBlock(amount) int
        +takeUnblockedHpLoss(amount) int
    }

    class Player {
        +int energy
        +int maxEnergy
        +int gold
        +vector~RelicInstance~ relics
        +vector~PotionInstance~ potions
    }

    class Monster {
        +MonsterInstanceId uid
        +string defId
        +MonsterIntent intent
        +vector~int~ moveHistory
        +bool asleep
        +bool defensiveMode
        +bool splitTriggered
    }

    class CombatEngine {
        -GenericStateMachine~CombatEngine, CombatPhase~ fsm_
        -ActionPipeline~CombatEngine~ actions_
        -vector~Monster~ monsters_
        -vector~CardInstance~ drawPile_
        -vector~CardInstance~ hand_
        -vector~CardInstance~ discardPile_
        -vector~CardInstance~ exhaustPile_
        +playCard(cardUid, target) bool
        +usePotion(slot, target) bool
        +endPlayerTurn() bool
        +stepVisual(dt) bool
        +flushActions()
    }

    class DamageCalculator {
        +attackPipeline()$ ModifierPipeline
        +blockPipeline()$ ModifierPipeline
        +computePlayerAttackDamage(...) int
        +computeMonsterAttackDamage(...) int
        +computePlayerBlock(...) int
        +resolveIncomingHit(...) HitResolution
    }

    class ContentDatabase {
        -GenericTable~string, CardDef~ cards_
        -GenericTable~string, MonsterDef~ monsters_
        -GenericTable~string, RelicDef~ relics_
        -GenericTable~string, PotionDef~ potions_
        +loadFromDirectory(dir) bool
    }

    Combatant <|-- Player
    Combatant <|-- Monster
    RunState *-- Player
    RunState *-- CombatEngine
    CombatEngine o-- Monster
    CombatEngine ..> DamageCalculator : uses
    CombatEngine ..> ContentDatabase : queries
```

### 4.2 表现层组件与场景职责表

| 模块 | 类名 | 职责说明 |
| :--- | :--- | :--- |
| **主题工具** | `UiTheme` | 统一字体 `fonts/simhei.ttf`（UTF-8 中文加描边）、160x160 九宫格哥特面板、正常/按下双态金属雕花按钮（含平滑悬停缩放与高光响应）及容错精灵加载 |
| **顶部状态栏** | `TopHudBar` | 常驻 56px 顶栏，分栏排版展示职业名称、生命、金币、幕层数（分隔线防重叠）、带圆形凹槽的药水栏、带计数/悬浮说明的遗物栏、地图/牌组/全屏/暂停按钮 |
| **卡牌控件** | `CardNode` | 分层构建：底层卡图 + 异形镂空边框（攻击V形尖角/技能圆角/能力圆形徽章） + 三档稀有度金属框与类型铭牌 + 翼形卷轴 + 双职业费用水晶球；支持实时伤害与格挡预览、不可打出红球震颤反馈 |
| **手牌扇形区** | `HandView` | 抽牌飞入动画、按 `CardInstanceId` 原地增量更新扇形排布，打出卡牌时分离并播放飞向目标、入弃牌堆/消耗火花/能力升腾退场动画 |
| **瞄准箭头** | `TargetingArrow` | 经典二次贝塞尔曲线分段圆点 + 随切线旋转箭头，锁定怪物时高亮猩红色 |
| **角色视图** | `CombatantNode` | 独立 `animRoot_` 承载前冲蓄力回弹与击退抖动，精雕双线铁框渐变血条配金橙色扣血残影滞后条（`hpGhostFill_`）、原版冰蓝护盾徽章与边框；支持挥砍火花特效、破盾碎片、能力光环与死亡消融 |
| **能量球系统** | `CombatScene` | 多层逆向旋转能量球（光晕呼吸层 + 职业背景色层 + 双层反向自转星云纹 + 雕花金属外框 + 耗尽暗化反馈），区分铁甲战士熔焰与静谧猎手翡翠风格 |
| **暂停与设置系统** | `PauseMenuOverlay` + `UserSettings` | 支持全流程 `Esc` 或顶栏「暂停」呼出，冻结战斗时间步并屏蔽底层输入；提供窗口/全屏、快速模式(2x)、屏幕震动、悬停状态窗开关持久化（`settings.json`），支持继续、保存暂离、二次确认放弃 |
| **弹窗组件** | `DeckViewerOverlay` / `RewardOverlay` | 滚动网格牌组视图（兼容纯查看、选牌升级/移除/蜕变，以及战斗内多选确定模式 `createCombatChoice`）与支持逐项自动存档的战利品结算面板 |
| **战斗悬浮提示** | `CombatTooltip` + `StatusInspector` | 悬停主角或怪物时动态弹出状态/意图详情浮窗：主角展示生命/格挡与已生效能力卡及减益，敌人展示下回合精确机制预估、被动特性与受施加的减益 |
| **原版美术资产管线** | `tools/fetch_sts_assets.ps1` + `polish_ui_assets.ps1` | 获取 93 张卡牌插画、7 张事件插画、双职业与 16 种怪物立绘、20 件遗物、10 瓶药水、10 枚地图/Boss印记、33 枚能力图标、6 枚意图图标、双职业选人徽记与原版格挡盾牌；配合层峦哥特高塔主界面与多层卡牌/能量球纹理 |
| **场景导航与局内断线重连** | `SceneNavigator` + `SaveManager` + `RunState` | 完整持久化当前 `RunPhase`、`CombatEntrySnapshot`（进战前状态与精确怪物名单）、商店货架与售出标记、待领战利品与已领标记、篝火/宝箱/事件已结算状态；「保存并暂离」及重新读档后精准重返此前已进入的关卡 |

### 4.4 战斗选牌交互状态机与动作序列化设计
针对「生存者」「杂技」「投掷匕首」「早有准备」「武装」「坚毅+」「头槌」「战吼」等需要玩家自由决策目标卡牌的机制，引擎在 `CombatEngine` 与 `ActionPipeline` 之间引入了可挂起状态与在途卡牌生命周期：
1. **在途卡牌暂存（In-Flight Card Lifecycle）**：调用 `CombatEngine::playCard()` 时，打出的牌暂存于 `inFlightCard_`，并在管线尾部追加 `FinishCardPlayAction`。这样「头槌」选择弃牌堆牌放回抽牌堆顶时不会误选自身，「完美打击」在途结算时仍能计入自身，且「灾祸 + 涂毒」「余像 + 全身撞击」以及多段攻击的遗物（`Akabeko`/`Pen Nib`）均能按准确时序生效。
2. **异步挂起与选择恢复**：当 `RequestCardChoiceAction` 执行时，若候选数量超过需选数量，`CombatEngine` 切换状态机至 `CombatPhase::WaitingForCardChoice`，填写 `PendingCardChoice` 并通过 `TypedEventBus` 发布 `CardChoiceRequestedEvent`；`stepVisual()` 与 `flushActions()` 在选牌完成前自动暂停。前端 `CombatScene` 弹出 `DeckViewerOverlay::createCombatChoice(...)`，玩家确认后回调 `resolvePendingCardChoice(chosenUids)` 恢复 `PlayerInput` 并继续结算剩余管线动作。
3. **怪物动作入队序列化与维基规则核对**：`EnemyExecuteIntentAction` 使用 `ActionPipeline::addToTop` 反向批处理入队，保证单只怪物的护盾、攻击、能力与负面效果都在「回合结束结算（`FinishEnemyTurnAction`）」前严格依次完成，使「火焰屏障」反伤、人工制品抵消「中毒/临时失力」、「燃烧/千刀万剐」作为荆棘类伤害不触发「涂毒/尖刺护壳」、以及「狂宴」命中分裂怪物时不触发最大生命加成等细节与原作保持一致。

### 4.3 全屏显示与桌面鼠标坐标体系细节
- **全屏与窗口切换**（[SceneNavigator.cpp](file:///e:/testspire2/Classes/scenes/SceneNavigator.cpp)）：在 [AppDelegate.cpp](file:///e:/testspire2/Classes/AppDelegate.cpp) 中以 `resizable = true` 创建桌面窗口后，通过 `GLViewImpl::setFullscreen()` / `setWindowed(1280, 720)` 切换独占/无边框全屏状态，随后重新调用 `setDesignResolutionSize(1280, 720, ResolutionPolicy::SHOW_ALL)` 与 `Director::setViewport()` 并派发 `GLViewImpl::EVENT_WINDOW_RESIZED` 事件同步各界面按钮状态。
- **鼠标 Y 轴坐标体系**（[CombatScene.cpp](file:///e:/testspire2/Classes/scenes/CombatScene.cpp)）：在 Cocos2d-x 4.0 桌面端 `CCGLViewImpl-desktop.cpp` 中，GLFW 回调已将屏幕 Y 轴转换为原点在左下角的设计分辨率坐标并存入 `EventMouse::_point`；`EventMouse::getLocation()` 会再次调用 `Director::convertToGL()` 导致 Y 轴二次翻转，因此桌面端鼠标交互必须使用 `EventMouse::getLocationInView()` 以获得与节点坐标系完全一致的 `(x, y)` 坐标。此外通过 `"modal_overlay"` 节点标记屏蔽弹出面板期间的底层战斗区域鼠标事件。

---

## 5. C++17 泛型编程与模板过程实现思路

为避免游戏逻辑中常见的硬编码耦合与样板代码膨胀，本项目在 `Classes/core/generic/` 中提炼了 **9 个零引擎依赖的 C++17 泛型基础设施**：

### 5.1 幽灵强类型标识符：`StrongId<Tag, ValueType>` ([StrongId.h](file:///e:/testspire2/Classes/core/generic/StrongId.h))
- **设计动机**：游戏内同时存在卡牌实例 ID、怪物实例 ID、地图节点 ID 等大量整型主键，若直接使用 `uint32_t`，极易发生参数传反导致的静默 bug。
- **实现思路**：以空标签结构体 `Tag` 作为类型参数（Phantom Type），使 `CardInstanceId`（`StrongId<CardTag>`）与 `MonsterInstanceId`（`StrongId<MonsterTag>`）在编译期成为完全不兼容的独立类型；提供 `constexpr` 值语义与 `std::hash` 特化，运行期零额外内存开销。

### 5.2 编译期类型索引与 RAII 事件总线：`TypeId<Domain>` + `TypedEventBus` ([EventBus.h](file:///e:/testspire2/Classes/core/generic/EventBus.h))
- **设计动机**：在不使用高开销 RTTI 或虚基类消息体的前提下，实现领域层向多个 UI 节点的安全广播。
- **实现思路**：利用函数模板局部静态变量 `TypeId<Domain>::id<T>()` 为每个事件结构体分配全局唯一整型编号；`subscribe<EventT>(handler)` 返回移动语义管理的 `ScopedSubscription` 句柄，析构自动退订。总线内部维护 `dispatchDepth_` 标记，支持在回调触发期间安全退订或追加延迟事件（`queue` + `dispatchQueued`）。

### 5.3 通用多态对象工厂与自注册：`GenericRegistry<Key, Base, Args...>` ([Registry.h](file:///e:/testspire2/Classes/core/generic/Registry.h))
- **设计动机**：16 种怪物 AI（`IMonsterAI`）与 10 种药水效果（`IPotionEffect`）如果使用巨型 `switch-case`，每次新增内容都需要修改核心分发文件。
- **实现思路**：使用可变参数模板支持任意构造参数签名 `Args...`；通过 `registerType<Derived>(key)` 在编译期利用 `std::is_base_of_v` 与 `std::is_constructible_v` 校验类型合法性并生成 `std::make_unique<Derived>` 工厂闭包，实现 O(1) 哈希查找实例化与开闭原则扩展。

### 5.4 参数化有限状态机：`GenericStateMachine<Context, StateEnum>` ([StateMachine.h](file:///e:/testspire2/Classes/core/generic/StateMachine.h))
- **设计动机**：`CombatPhase` 与 `RunPhase` 均具备清晰的进入/更新/退出生命周期及转移守卫逻辑。
- **实现思路**：通过模板参数解耦状态枚举与上下文对象，同时支持面向对象状态接口 `IState<Context, StateEnum>` 与轻量级适配器 `LambdaState`；提供 `canTransitionTo` 守卫验证、`onExit -> onTransition -> onEnter` 严格调用序以及状态变迁历史追踪 `history()`。

### 5.5 分阶段可组合数值管线：`ModifierPipeline<ValueT, ContextT>` ([ModifierPipeline.h](file:///e:/testspire2/Classes/core/generic/ModifierPipeline.h))
- **设计动机**：《杀戮尖塔》的伤害与格挡计算涉及力量、敏捷、易伤、虚弱、脆弱、纸蛙、钢笔尖、赤牛等多种条件修饰，必须保证“先加减、后乘算、最后截断取整”的严格优先级。
- **实现思路**：定义四段式优先级桶（`FlatAdd` → `Multiply` → `PostAdd` → `ClampOverride`），每条修饰器可附带条件谓词 `Predicate` 与自定义变换 `Transform`；采用延迟稳定排序 `std::stable_sort`，并支持可选输出 `TraceStep` 计算轨迹以便调试或 UI 数值明细展示。

### 5.6 CRTP 动作反思与双端管线：`ActionBase<Derived, Ctx>` + `ActionPipeline<Ctx>` ([ActionPipeline.h](file:///e:/testspire2/Classes/core/generic/ActionPipeline.h))
- **设计动机**：战斗结算需要支持“顺次入队”与“反击插队”，且调试日志和步进播放需要获取具体动作类名。
- **实现思路**：利用奇异递归模板模式（CRTP）`ActionBase<Derived, ContextT>` 将子类的静态 `StaticTypeName()` 自动绑定为虚接口 `typeName()`；`ActionPipeline` 底层基于 `std::deque<std::unique_ptr<IAction<ContextT>>>`，暴露 `emplaceBottom`（顺序结算）与 `emplaceTop`（反应式插队），同一管线代码无缝支撑无头瞬间演算（`runUntilIdle`）与渲染帧逐拍播放（`stepOne`）。

### 5.7 成员指针反射 JSON 数据表：`JsonTraits<T>` + `FieldDescriptor<Record>` + `GenericTable<Key, Record>` ([DataTable.h](file:///e:/testspire2/Classes/core/generic/DataTable.h))
- **设计动机**：卡牌、怪物、遗物、药水 4 张配置表若各自手写 RapidJSON 解析循环，会产生数百行极易出错的重复代码。
- **实现思路**：
  1. 通过模板特化 `JsonTraits<T>` 统一基本类型与 `std::vector<Elem>` 递归反序列化；
  2. 利用 C++ 成员指针 `MemberT Record::*` 实现声明式字段绑定 `makeField("damage", &CardDef::damage)` 与万能枚举解析适配器 `makeEnumField`（泛型 `ParserFn` 参数自动推导）；
  3. `GenericTable` 在加载 JSON 数组后自动构建哈希索引，供 `ContentDatabase` 以 O(1) 复杂度查询只读定义。

### 5.8 RAII 自动回收对象池与多流确定性 RNG：`ObjectPool<T>` & `ScopedRng` ([ObjectPool.h](file:///e:/testspire2/Classes/core/generic/ObjectPool.h), [Random.h](file:///e:/testspire2/Classes/core/generic/Random.h))
- **`ObjectPool<T>`**：通过自定义 `Deleter` 返回 `std::unique_ptr<T, Deleter>`（`PooledHandle`），作用域结束或释放句柄时自动归还空闲链表并触发重置钩子。
- **`ScopedRng`**：内置 SplitMix64 种子扩展 + Xoshiro256** 伪随机流，按子系统拆分为 `Map`/`Monster`/`Card`/`Relic`/`Potion`/`Shop`/`Event`/`Shuffle`/`CombatAI` 九条独立随机流（避免玩家进商店或事件干扰后续牌组洗牌随机序列），并提供泛型 `shuffle(Container&)` 与带权重采样模板 `pickWeighted(items, weightOf)`。

---

## 6. 编译运行指南与测试验证结果

### 6.1 构建与运行
> **前置环境**：Visual Studio 2022 (`MSVC 19.44`)、Windows 10/11 SDK、Cocos2d-x 4.0 位于 `E:\cocos2d-x-4.0`（引擎 Win32 预编译库为 32 位 x86，请务必使用 `-A Win32`）。

```powershell
# 1. 配置并编译 Win32 Release 版本（含游戏主程序与单元测试）
$cmake = "F:\VSRoot\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S "e:\testspire2" -B "e:\testspire2\build-win32" -G "Visual Studio 17 2022" -A Win32 -DCMAKE_GENERATOR_INSTANCE="F:/VSRoot" -DBUILD_COCOS_APP=ON
& $cmake --build "e:\testspire2\build-win32" --config Release --target SlayTheSpireCpp spire_tests -- /m

# 2. 运行无头自动化测试
& "e:\testspire2\build-win32\Release\spire_tests.exe"

# 3. 启动游戏
& "e:\testspire2\build-win32\bin\SlayTheSpireCpp\Release\SlayTheSpireCpp.exe"
```

### 6.2 游戏操作说明
- **暂停、设置与快捷键**：冒险途中随时按下 **`Esc`** 或点击右上角「暂停」打开暂停与设置菜单，可调节**显示模式（窗口 / 全屏）**、**快速模式（战斗 2 倍速）**、**受击屏幕震动**及**悬停状态提示窗**，或选择**保存并暂离**返回主菜单（下次点击「继续上次冒险」可直接重返此前已进入的关卡房间）；随时按下 **`F11`** / **`Alt + Enter`** 亦可快速切换全屏。
- **战斗操作**：支持**拖拽卡牌向上释放**（单体攻击牌自动显示二次贝塞尔瞄准箭头，指向怪物变红松手打出），也支持**点击选中卡牌再点击目标怪物**的二段式点击操作，**鼠标右键**随时取消当前选牌或药水瞄准。
- **信息查看**：点击右下/左下堆叠图标可实时查看抽牌堆/弃牌堆/消耗堆；点击顶栏药水在战斗中可使用，点击遗物图标查看遗物说明；点击右上角「牌组」随时浏览完整牌组；战斗中将鼠标悬停于己方角色或任意怪物上方，即可弹出悬浮详情窗查看能力状态、敌人即将释放的招式机制与减益详情。

### 6.3 自动化测试与运行验证记录
- **无头核心测试 (`spire_tests.exe`)**：**20 大测试套件全部通过**（输出 `ALL 20 TEST SUITES PASSED!`，退出码 `0`）：
  1. `testGenericFoundation`：覆盖全部泛型模块（`StrongId`、`TypedEventBus`、`GenericRegistry`、`GenericStateMachine`、`ModifierPipeline`、`ActionPipeline`、`ObjectPool`、`ScopedRng`）。
  2. `testContentDatabaseLoaded`：验证全部 JSON 配置表（当前已扩充至 193 张卡牌、70 种怪物、41 件遗物、10 瓶药水、21 个事件）解析完整。
  3. `testDamageAndBlockMath`：验证力量/敏捷/虚弱/易伤/脆弱/纸蛙/鸟居及向下取整精度。
  4. `testCombatMechanicsAndCards`：验证抽弃洗循环、能力生效、邪教徒首回合仪式与第 3 回合力量增长时机。
  5. `testElitesAndBosses`：验证地精大块头激怒、乐加维林受击早醒、史莱姆老大 `<= 50%` 生命分裂（含动态数组重分配安全）、六火亡魂生命比例六火分身。
  6. `testMapGeneratorInvariants`：连续 50 组随机种子验证地图连通性（第 1 层可达 Boss）、房间约束与零交叉边不变量。
  7. `testShopRestEventsAndSaveLoad`：验证篝火 30% 回复、商店 5 折卡与删牌递增（75 → 100）、JSON 存档往返一致性。
  8. `testFullSimulatedCombatPlaytest`：自动打通前 3 层随机节点（含战斗选牌交互），验证状态流转无死锁与崩溃。
  9. `testSilentCharacterMechanics`：验证静谧猎手初始 70 HP/12 卡/蛇之戒指首回合抽 7 牌、剧毒与异蛇头骨/催化剂叠加及回合初穿透结算、小刀+精准+腕刃(12 伤)与消耗、残影保留格挡、纸鹤 40% 虚弱减伤、尖啸与人工制品交互、弃牌后偷袭回能及存档职业持久化。
  10. `testPlayerChoiceCardsWikiAuditAndTooltip`：验证「生存者」「早有准备+」「头槌（含不自选验证）」「武装/武装+」「坚毅/坚毅+」「战吼」等玩家自主选牌流程；验证「火焰屏障」回合反伤、「完美打击」在途自计、「闪躲翻滚」敏捷加成、人工制品阻挡「致命毒药」、「赤牛」加成「顺劈斩」、「凌迟」不触发「涂毒/尖刺护壳」、「狂宴」不误触发史莱姆分裂、`BlockClearedEvent` 回合初格挡清零与「壁垒」保留机制；并验证 `StatusInspector` 对能力卡、怪物意图预估与减益分类描述的正确性。
  11. `testSaveResumeExactRoomAndSettings`：验证 `UserSettings` JSON 序列化往返、战斗中暂离读档恢复至进战快照与原怪物名单并可正常出牌、`PostCombatReward`/`ShopScreen`/`RestSite`/`TreasureRoom`/`EventRoom` 关卡状态及已领/已购标记精确还原。
  12. `testNecrobinderMechanics`：验证亡灵契约师 66 HP/10 卡、束魂护符匣每回合开始召唤 1 点奥斯蒂、奥斯蒂被击杀后清零 `ostyHp` 与 `ostyMaxHp` 并从 0 重新召唤累计、奥斯蒂吸收未格挡伤害、「释放」伤害与骨笛触发、魂魄抽 2 消耗与「灵魂风暴」全堆叠增伤、厄运回合末处决与补书小刀回血、存档职业持久化。
  13. `testRegentMechanics`：验证星穹摄政王 75 HP/10 卡、星辰王冠 +3 星辰、星辰之子花星叠盾、击剑手册锻造 6 生成可保留的「君主之刃」、跨回合保留手牌与月光糕点每回合加星、征服者翻倍锻造、寻刃圣谕转群体与减费、存档职业持久化。
  14. `testSts2MonstersElitesAndBosses`：验证「仪祭巨兽」`<= 150 HP` 破防眩晕清空力量并施放限制单牌的【耳鸣咆哮】、「血裔祭司」死亡导致存活追随者立即撤退、「瀑布巨像」蒸汽蓄压死亡爆炸结算（含足以击杀未防御玩家的判定），以及全部 STS2 普通怪/精英 AI 意图合法性。
  15. `testSts2RelicsAndEvents`：验证「铜制鳞片」荆棘反伤、「百年积木」首掉血抽 3、「跳动残骸」单回合掉血上限 20、「孙子兵法」未出攻击加能量、「巨型蘑菇」+20 上限且首回合少抽 2 张、「紫晶茄果」战利品加金币、与 6 个 STS2 新增随机事件的选择效果与遗物授予。
  16. `testBalancedDeckColorlessAndNoRepeatEncounters`：验证均衡卡池计数（`Ironclad=48`、`Silent=44`、`Necrobinder=38`、`Regent=38`、`Colorless=16`、共 `189` 张与 `39` 种怪物）、商店 5/6 槽位无色卡及 `neow_colorless` 事件奖励、四职业新卡（含 `Haunt`/`LichForm`/`SadisticNature`/`EclipseBlade`/`Apotheosis`）战斗结算、12 种新怪物 AI 意图合法性、以及同层互异 `encounterId` + 整幕去重队列与 `SaveManager` JSON 往返一致性。
  17. `testSeedXCostOstyPotionAndMultiplayerInterfaces`：验证 `SeedCodec::parseSeedString` 数字与大小写无关字符串种子解析；5 张 X 费卡牌（`whirlwind`/`skewer`/`dirge`/`eradicate`/`malaise`）在 0 能量与 `cost: -1` 下仍合法可打；`blood_potion` 战外使用与战斗限定/被动药水拦截；单人卡池隔离 `multiplayerOnly` 联机牌；3 人联机战斗怪物血量 `3.5×` 缩放、`BeaconOfHope`/`Tank`/`Flanking`/`gang_up`/`legion_of_bone`、队友抛掷药水、`TurnSyncBarrier` 全员结束回合门槛、倒地不判负与战后 `20%` 复活、篝火 `applyRestMend`、地图投票 `MapVoteSession`、宝箱猜拳 `TreasureRpsDraft`、`LocalLoopbackTransport` / `GameCommand` JSON 往返 / `CommandDispatcher` / 联机 `SaveManager` 存档序列化。
  18. `testCardAnimationEventsAndEventCardChanges`：验证开局/续抽 `CardDrawnEvent`（`batchIndex`/`batchTotal`/`sourceZone`/`afterShuffle`）与空抽牌堆触发重洗 `DeckShuffledEvent`；验证回合末弃牌与虚无消耗 `CardDiscardedEvent`、玩家自主选牌弃牌/消耗（`survivor`）与 `headbutt` 弃牌回抽顶/临时塞牌 `CardAddedToPileEvent`；验证 `armaments+` 与 `apotheosis` 触发分区域 `CardUpgradedInCombatEvent`；以及 `shining_light` 事件 `EventExecutionResult::cardChanges` 与 `RunState::findMasterDeckCard` 升级/蜕变前后快照一致性。
  19. `testAct2Act3ProgressionAndDeveloperInterfaces`：验证 `MapGenerator::generateAct(2/3)` 16 层拓扑与 Act 2/3 Boss 池；验证三幕全通关状态推进（Act 1 Boss 战后奖励暂留 -> 全队满血转入 Act 2 -> Act 2 Boss -> Act 3 -> Act 3 Boss 触发 `RunPhase::Victory`）及 `SaveManager` 幕数与 `pendingActTransition` 往返持久化；验证觉醒者（`Curiosity` + `Unawakened` 二阶段重生）、时间吞噬者（`TimeWarp` 12 牌倒计时）、带甲寄生虫（`PlatedArmor`）及 Boss 遗物（`philosophers_stone`、`velvet_choker`）结算；验证 `example_custom_pack.json.sample` 声明式 Mod 加载执行，以及 `CardEffectRegistry` / `MonsterAIRegistry::registerCustomAI` / `RelicHookRegistry` 回调注册与清理重载。
  20. `testLanAndIpMultiplayerLobbyAndSync`：验证 `NetUtils::parseHostPort` 地址解析；验证真实本地 UDP 广播局域网房间自动发现（`LanDiscoveryScanner`）；验证 1 人时房主禁止进入选角、2–4 人通过 IP 直连入房与第 5 人满员拦截、人数降至 3 人后房主成功进入 `CharacterSelect`；验证全员未确认时房主禁止开始游戏（2/3 拦截、3/3 放行）；验证 3 端通过真实 TCP 帧下发 `CompleteNeow`、`VoteMapNode` 与 `SetTurnReady` 指令后全端状态哈希（`CommandDispatcher::computeRunStateHash`）完全一致。
- **图形化开发者工坊校验与运行时同步**：`python tools/dev_studio_web.py --validate` 输出 `VALIDATION ok=True cards=193 monsters=70 relics=41 events=21 activeMods=0`；本地 WebUI 服务（`/`、`/api/state`、`/api/validate`、`/images/...`）HTTP 200 探针通过。
- **Win32 游戏主程序构建与启动冒烟测试**：`SlayTheSpireCpp.exe` 编译链接通过，源码 `Resources` 与 Release `Resources` 目录全量 PIL 校验与 JSON 引用审计通过（`CARDS=193 MONSTERS=70 RELICS=41 EVENTS=21 MISSING_REFS=0 CORRUPT_PNGS=0`）；启动进程 3 秒存活检测通过（`SMOKE ALIVE=True`）。

### 6.4 统一美术风格重制管线（Nano Banana 3 多参考生图与后处理）
为解决前期美术素材拼贴与程序绘制造成的画风割裂，项目构建了基于 **Nano Banana 3** 多参考生图与自动化后处理管线 [remaster_pipeline.py](file:///e:/testspire2/tools/remaster_pipeline.py)，将全量 **283 张 PNG**（6 张场景背景、7 张事件插画、2 位主角 + 16 种 Act 1 怪物/Boss 立绘、20 件遗物、10 瓶药水、35 个状态能力图标、9 个敌人意图图标、9 枚羊皮纸地图印章、104 张卡牌卡面插画与全套 UI 框体材质）统一为“**粗墨炭笔手绘勾线 + 三阶赛璐珞厚涂光影 + 深靛蓝影调配炽金/猩红/翠玉高光**”的暗黑奇幻牌组构筑画风：
1. **双参考风格锁相（Dual-Reference Anchor Locking）**：以 `bg_title` 确立全作核心色调、线稿粗细与渲染质感，并将其作为第 1 参考图传入全部生图批次；8 组卡牌图集后续批次再将首批卡图 `cards_compact_01` 锁定为卡面画风锚点，确保 93 张独立卡面笔触与对比度高度一致。
2. **紧凑拼版降额生图与精确切分（Compact Sheet Batching）**：针对角色/怪物、遗物、能力与卡牌，按固定行列比预构建带纯黑或纯色分割线的参考拼版（角色 `3×2`、遗物/能力/卡图 `4×3`），结合外边界防溢出裁剪后高保真重采样至游戏运行时固定像素规格（卡图 `200×140`、能力 `48×48`、遗物/药水/意图 `64×64`、地图印章 `72×72` / Boss `128×128`）。
3. **双源洪水填充抠图与紫色保护（Dual-Seed Chroma Keying & Violet Protection）**：针对绿幕（`#00FF00`）与品红幕（`#FF00FF`）图标及立绘，采用“四边边界 + 内部高纯度孤岛镂空点”双源 BFS 泛洪消除闭合环内残留底色，并对 2px 边缘执行色溢消除与描边压暗；针对如 `power_dark_embrace` 一类带紫罗兰光晕的图标，启用 `magenta_strict` 通道均衡判定，防止紫色前景被误剔。
4. **羊皮纸墨印与手绘材质合成（Luminance-to-Alpha & UI Material Compositing）**：地图节点图标从白底炭墨稿按亮度映射直接生成棕褐透明墨印；卡框、能量球、血条外框及按钮则将生成的金属/羊皮纸/熔岩/翡翠笔触材质与原始透明镂空遮罩混合叠加，既保留高精度游戏裁切轮廓又注入手绘油画肌理。
5. **接触表全量视觉质检（QA Contact-Sheet Auditing）**：每轮切分后自动生成 `qa_sprites_on_dark.png`、`qa_icons_on_dark.png`、`qa_map_icons_on_parchment.png`、`qa_cards_grid_1/2.png` 与 `qa_cards_composited.png` 实景拼图审阅，确保零错位、零字符残留与零抠图残边。

### 6.5 《杀戮尖塔2》（Slay the Spire 2）内容扩展一览
参照《杀戮尖塔2》官方与 Wiki 设定，在不破坏既有第一幕玩法的前提下完成五大内容维度全栈扩展：
- **双新角色 + 36 张新卡牌**：
  - **亡灵契约师（Necrobinder，18 张牌）**：[CombatActions](file:///e:/testspire2/Classes/core/model/CombatActions.cpp) 新增 `SummonOstyAction` 与 `DoomCheckAction`，并在 `DamageAction` 内嵌奥斯蒂优先替伤挡刀逻辑；UI 层在 [CombatScene.cpp](file:///e:/testspire2/Classes/scenes/CombatScene.cpp) 战斗场地上新增奥斯蒂实时血条跟随组件。
  - **星穹摄政王（Regent，18 张牌）**：`CardDef` 新增 `starCost`/`upgradedStarCost` 字段；`CombatEngine` 支持星辰持久化、锻造（`ForgeAction`/`DoubleForgeAction`/`SummonForthAction`）、回合末 `Retain` 手牌保留与`寻刃圣谕`对`君主之刃`的实时减费+群体化重写；[CardNode.cpp](file:///e:/testspire2/Classes/ui/CardNode.cpp) 在费用球下方渲染专属 `★` 星辰消耗徽章。
- **8 种新怪物/精英/爪牙 + 3 位第一幕新首领**：
  - 包含 Overgrowth（`蔓生蹒跚者`、`迷雾蛙魔`、`裂颚兽`、`羽龙卫`）与 Underdocks（`蟹螯蛛`、`海盗畸客`、`珊瑚虫群`），以及 `仪祭巨兽`（破防眩晕+耳鸣限制每回合 1 牌）、`血裔祭司 + 2 追随者`（斩首退敌机制）与 `瀑布巨像`（蒸汽蓄压+死亡全额爆炸）。
- **15 件新遗物与 6 个新事件**：覆盖`荆棘`、`百年积木`、`跳动残骸`、`孙子兵法`、`骨笛`、`补书小刀`、`击剑手册`、`月光糕点`、`天选奶酪`、`巨型蘑菇`等遗物钩子，以及`脑髓水蛭`、`茶艺大师`、`奶酪密室`、`羽龙之巢`、`混沌幽香`、`真理石碑` 6 个高风险收益事件。
- **扩展美术资源管线**：已补齐全部 10 张《杀戮尖塔2》扩展 Nano Banana 3 高清原生图集（含 4 角色/召唤物、9 种扩展新怪物与 3 位 Boss 立绘、2 枚新职业选择徽章、6 张新事件插画、3 枚地图木刻 Boss 印章、15 件新遗物、8 枚新能力状态图标及双新职业全套 36 张卡牌插画），配合 [remaster_pipeline.py](file:///e:/testspire2/tools/remaster_pipeline.py) 合成的双职业紫晶/星穹卡框与能量球并经自适应分缝裁剪、地图墨印增强与 QA 审核，全部 381 项 `Resources/images/` 美术资源已 100% 统一为暗黑手绘粗墨风格并同步至发行目录，详见 [progress.json](file:///e:/testspire2/build-win32/remaster_raw/progress.json)。

### 6.6 鼠标滚轮交互、高帧率序列帧管线与战斗反馈升级
1. **全局鼠标滚轮交互 ([UiTheme.h](file:///e:/testspire2/Classes/ui/UiTheme.h), [UiTheme.cpp](file:///e:/testspire2/Classes/ui/UiTheme.cpp))**：
   - 新增通用滚动绑定 `UiTheme::enableMouseWheelScroll`（累积 `targetY`、按 `scrollY` 符号做 0.13s 顺滑缓动插值并调用 `stopPropagation()` 防止底层透传）与模态阻断 `UiTheme::blockMouseWheelPropagation`；
   - 已全面接入尖塔地图（[MapScene.cpp](file:///e:/testspire2/Classes/scenes/MapScene.cpp)）、牌组/图鉴/火堆/事件选牌/商店删牌与战斗弃牌抽牌弹窗（[DeckViewerOverlay.cpp](file:///e:/testspire2/Classes/ui/DeckViewerOverlay.cpp)），并在暂停菜单与战利品弹窗屏蔽背景滚轮穿透；
   - 在 [TitleScene.cpp](file:///e:/testspire2/Classes/scenes/TitleScene.cpp) 支持滚轮切换四名可选角色，在 [CombatScene.cpp](file:///e:/testspire2/Classes/scenes/CombatScene.cpp) 支持滚轮在未拖拽时快速轮巡高亮当前手牌。
2. **序列帧提取与脚底基线稳定管线 ([anim_pipeline.py](file:///e:/testspire2/tools/anim_pipeline.py))**：
   - 按 `6×3`（18 帧：`12 FPS` Ping-Pong 6 帧待机、`22 FPS` 6 帧爆发攻击、`18 FPS` 4 帧施法 + 2 帧受击）规格提供前景密度谷底自适应分缝切图、双源透明抠图、以待机中位身高统一缩放比例并对齐脚底基线 + 质心居中的无抖动稳定化输出；
   - 第一批优先生成 **星穹摄政王 18 帧动作序列图** [anim_hero_regent_1796997614047.jpg](file:///C:/Users/XMY/.gemini/antigravity/brain/a09e3d22-7d29-45b0-8edf-34da117c72d2/anim_hero_regent_1796997614047.jpg) 并导出 `1536×768` 运行时雪碧表 [hero_regent_sheet.png](file:///e:/testspire2/Resources/images/anims/hero_regent_sheet.png)（Alpha 覆盖 `24.6%..33.9%`）与配置文件 [animations.json](file:///e:/testspire2/Resources/data/animations.json)；随后因 Nano Banana 3 触发 `HTTP 429` 配额限制按规则暂止后续生图并完整记录于 [anim_progress.json](file:///e:/testspire2/build-win32/remaster_raw/anim_progress.json)。
3. **多样化战斗动作与交互反馈 ([SpriteAnimator.h](file:///e:/testspire2/Classes/ui/SpriteAnimator.h), [CombatantNode.cpp](file:///e:/testspire2/Classes/ui/CombatantNode.cpp))**：
   - `SpriteAnimLibrary` 自动解析 `data/animations.json`，为已导入雪碧表的角色（主菜单展示台与战斗场景）驱动高帧率序列帧播放，并在所有剩余 17 组图集配额恢复后即刻自动接管；
   - [CombatantNode.cpp](file:///e:/testspire2/Classes/ui/CombatantNode.cpp) 将角色与全部 27 种怪物细分为 `Hero / Slime / Floating / Beast / Caster / Titan` 六大动作原型：在 `60 FPS` `update()` 实时驱动差异化待机呼吸、弹跳压扁、悬浮影缩与沉重蓄势，并新增冲刺残影（Afterimage）、多段连击快闪、施法能量光环（区分增益/减益/能力卡）、四职业专属元素斩击特效与受击径向火星爆裂反馈。

### 6.7 职业牌库均衡、无色牌、星辰重制、防重遇与单动作 18 帧引擎升级
1. **卡池均衡化与无色牌体系 ([cards.json](file:///e:/testspire2/Resources/data/cards.json), [ShopModel.cpp](file:///e:/testspire2/Classes/core/model/ShopModel.cpp), [CardNode.cpp](file:///e:/testspire2/Classes/ui/CardNode.cpp))**：
   - 全作卡牌扩充至 **189 张**（`Ironclad 48`、`Silent 44`、`Necrobinder 38`、`Regent 38`、`Colorless 16`、`Status 4`、`Curse 1`）；新增 `Haunt`、`LichForm`、`Furnace`、`Genesis`、`NextTurnStars`、`SadisticNature`、`StarEmperor` 七项能力状态与配套动态预览；
   - 接入 16 张经典/STS2 无色牌，配套银灰金属卡框（`card_frame_colorless_{attack,skill,power}.png`）、商店第 5/6 固定无色槽位与涅奥赐福无色选项（`neow_colorless`）。
2. **星穹摄政王星辰 HUD 与消费角标重制 ([CombatScene.cpp](file:///e:/testspire2/Classes/scenes/CombatScene.cpp), [CardNode.cpp](file:///e:/testspire2/Classes/ui/CardNode.cpp))**：
   - 替换战斗左下角 `starHudRoot_` 与卡面 `starCostBadge_` 原先的 `DrawNode` 程序圆圈绘制，接入 Nano Banana 3 生成的高清 `ui_star_orb_bg.png` + 持续旋转星云层 `ui_star_orb_swirl.png` 与 `cost_star_orb.png` / `cost_orb_colorless.png`。
3. **12 种第一幕新怪物与防重遇遭遇系统 ([monsters.json](file:///e:/testspire2/Resources/data/monsters.json), [MapGenerator.cpp](file:///e:/testspire2/Classes/core/model/MapGenerator.cpp), [RunState.cpp](file:///e:/testspire2/Classes/core/model/RunState.cpp), [SaveManager.cpp](file:///e:/testspire2/Classes/core/model/SaveManager.cpp))**：
   - 新增经典奴隶主/地精小队（`blue_slaver`、`red_slaver`、`mad_gremlin`、`sneaky_gremlin`、`shield_gremlin`、`gremlin_wizard`）及 STS2 怪物/精英（`snapping_jaxfruit`、`shrinker_beetle`、`cubex_construct`、`fossil_stalker`、`bygone_effigy`、`terror_eel`），全怪物库增至 **39 种** 并按 `Floating / Caster / Titan / Beast` 分型；
   - 通过 `MapNode::encounterId` 与 `RunState::usedNormalEncounters_` / `usedEliteEncounters_` 实现同层节点零撞车、同幕不重复及 JSON 存档完整还原。
4. **单动作独立 18 帧引擎与粒子斩击升级 ([SpriteAnimator.h](file:///e:/testspire2/Classes/ui/SpriteAnimator.h), [anim_pipeline.py](file:///e:/testspire2/tools/anim_pipeline.py))**：
   - `SpriteClipSpec` 支持按动画片段覆盖 `texture`、`cols`、`rows`、`frameW`、`frameH`，兼容同一角色同时挂载 **18 帧 @ 12 FPS 独立待机表**（[hero_regent_idle_18f_sheet.png](file:///e:/testspire2/Resources/images/anims/hero_regent_idle_18f_sheet.png)）与原 6 帧攻击/施法/受击片段（[hero_regent_sheet.png](file:///e:/testspire2/Resources/images/anims/hero_regent_sheet.png)）；
   - 同步导入 `vfx_slash_fire`、`vfx_slash_poison`、`vfx_slash_necro` 三条 `18 FPS` 加法混合元素斩击条带（其余 17 项后续补全列表详见 [anim_progress.json](file:///e:/testspire2/build-win32/remaster_raw/anim_progress.json)）。

### 6.8 自定义种子、规则精度修正、交互优化与多人联机底层架构
1. **自定义种子与确定性解析 ([Random.h](file:///e:/testspire2/Classes/core/generic/Random.h), [TitleScene.cpp](file:///e:/testspire2/Classes/scenes/TitleScene.cpp))**：
   - 新增 `SeedCodec::parseSeedString`：纯数字直接解析为 64 位种子，字母/混合字符串经大小写无关 FNV-1a 哈希映射到非零 `uint64_t`；
   - 主界面新增可聚焦自定义种子输入框（闪烁光标与键盘监听），与自动生成种子无缝配合。
2. **X 费卡牌判定修复与展示统一 ([Card.cpp](file:///e:/testspire2/Classes/core/model/Card.cpp), [CardNode.cpp](file:///e:/testspire2/Classes/ui/CardNode.cpp))**：
   - 修复 `CardInstance::isPlayableType()` 未对 `d->xCost` 提前返回 `true` 导致 [cards.json](file:///e:/testspire2/Resources/data/cards.json) 中 `cost: -1` 的 `malaise`/`dirge`/`eradicate` 被误判为不可打出的问题，并统一 [CardNode.cpp](file:///e:/testspire2/Classes/ui/CardNode.cpp) 费用角标 `"X"` 显示与可打出着色分支。
3. **亡灵契约师初始遗物与奥斯蒂（Osty）死亡机制重修 ([Relic.cpp](file:///e:/testspire2/Classes/core/model/Relic.cpp), [CombatActions.cpp](file:///e:/testspire2/Classes/core/model/CombatActions.cpp), [CombatScene.cpp](file:///e:/testspire2/Classes/scenes/CombatScene.cpp))**：
   - 将 `bound_phylactery`（束魂护符匣）由开战一次性效果移至 `RelicHooks::onPlayerTurnStart`，每回合开始自动执行 `SummonOstyAction(1)`（并同步更新 [relics.json](file:///e:/testspire2/Resources/data/relics.json) 文案）；
   - `DamageAction` 扣减奥斯蒂生命归零时同步重置 `ostyHp = 0`、`ostyMaxHp = 0`，并在 [CombatScene.cpp](file:///e:/testspire2/Classes/scenes/CombatScene.cpp) 中隐藏奥斯蒂召唤物视图，确保后续再次召唤从 0 上限重新起算。
4. **药水二次确认气泡与战外使用 ([TopHudBar.h](file:///e:/testspire2/Classes/ui/TopHudBar.h), [TopHudBar.cpp](file:///e:/testspire2/Classes/ui/TopHudBar.cpp), [Potion.h](file:///e:/testspire2/Classes/core/model/Potion.h), [CombatScene.cpp](file:///e:/testspire2/Classes/scenes/CombatScene.cpp))**：
   - 初次点击顶栏药水槽位仅展开描述气泡框与底部的「使用」「丢弃」按钮；支持 `PotionExecutor::canUseOutsideCombat` / `PotionExecutor::useOutsideCombat`（如 `blood_potion` 在非战斗界面回复生命）与仅限战斗/被动药水提示区分。
5. **全界面文字与框体防溢出改造**：
   - 对 [TitleScene.cpp](file:///e:/testspire2/Classes/scenes/TitleScene.cpp)、[NeowScene.cpp](file:///e:/testspire2/Classes/scenes/NeowScene.cpp)、[EventScene.cpp](file:///e:/testspire2/Classes/scenes/EventScene.cpp)、[MapScene.cpp](file:///e:/testspire2/Classes/scenes/MapScene.cpp)、[ShopScene.cpp](file:///e:/testspire2/Classes/scenes/ShopScene.cpp)、[TopHudBar.cpp](file:///e:/testspire2/Classes/ui/TopHudBar.cpp)、[CardNode.cpp](file:///e:/testspire2/Classes/ui/CardNode.cpp)、[PauseMenuOverlay.cpp](file:///e:/testspire2/Classes/ui/PauseMenuOverlay.cpp)、[CombatTooltip.cpp](file:///e:/testspire2/Classes/ui/CombatTooltip.cpp) 及 [UiTheme.cpp](file:///e:/testspire2/Classes/ui/UiTheme.cpp) 统一施加 `Overflow::SHRINK`、行宽边界包裹测高、增大面板尺寸及悬浮提示窗口视口高度裁剪缩放，消除超框截断。
6. **STS2 多人联机接口与同步逻辑基础设施 ([MultiplayerTypes.h](file:///e:/testspire2/Classes/core/multiplayer/MultiplayerTypes.h), [IMultiplayerTransport.h](file:///e:/testspire2/Classes/core/multiplayer/IMultiplayerTransport.h), [CoopCoordinator.h](file:///e:/testspire2/Classes/core/multiplayer/CoopCoordinator.h), [CoopCoordinator.cpp](file:///e:/testspire2/Classes/core/multiplayer/CoopCoordinator.cpp))**：
   - **联机传输与命令协议**：定义 `SessionMode`、`CoopMemberSlot`（上限 `kMaxCoopPlayers = 4`）、`GameCommand`（JSON 编解码）、`IMultiplayerTransport` 接口与单机回环实现 `LocalLoopbackTransport`、`CommandDispatcher::apply` 及全状态哈希 `CommandDispatcher::computeRunStateHash`；
   - **全队战斗与同步机制**：`CombatEngine` 引入多 `PlayerCombatSlot` 与 `PlayerId` 全链路路由（保留单人默认兼容），实现人数缩放（`CoopScaling`：2/3/4 人对应敌人血量 `2.5× / 3.5× / 4.5×`）、`TurnSyncBarrier` 协同结束回合、队友倒地不判负直至全灭与战后 20% HP 复活（`CoopScaling::reviveHpAfterCombat`）、以及跨队友药水投掷（`supportsAllyThrow`）；
   - **协同卡牌体系与局外协调**：新增 `TargetType::SingleAlly` / `TargetType::AllAllies` 与 4 张 `multiplayerOnly` 联机牌（`gang_up`、`beacon_of_hope`、`coop_tank`、`coop_flanking`；`legion_of_bone` 改为强化全存活己方奥斯蒂），单人卡池默认过滤联机独占条目；[RunState.cpp](file:///e:/testspire2/Classes/core/model/RunState.cpp) 与 [SaveManager.cpp](file:///e:/testspire2/Classes/core/model/SaveManager.cpp) 扩展篝火「治疗队友」（`applyRestMend`）、`MapVoteSession` 路径投票、`TreasureRpsDraft` 宝箱猜拳决胜及多成员存档往返兼容。

### 6.9 事件驱动卡牌升级/蜕变与战斗抽弃洗动画系统
1. **核心领域事件扩展 ([GameEvents.h](file:///e:/testspire2/Classes/core/model/GameEvents.h), [CombatEngine.cpp](file:///e:/testspire2/Classes/core/model/CombatEngine.cpp))**：
   - 新增 `CardZone` 枚举及 5 个事件结构：`CardDrawnEvent`、`CardDiscardedEvent`、`CardAddedToPileEvent`、`DeckShuffledEvent` 与 `CardUpgradedInCombatEvent`，在状态变更前后按既定顺序向 `TypedEventBus` 发布（离手类事件在 `HandChangedEvent` 之前发布以便视图层保留实卡 `CardNode` 接力飞往目标牌堆；升级类事件在 `HandChangedEvent` 之后发布以在刷新后触发金光翻转）。
   - 局外变更扩展 [RunState::findMasterDeckCard](file:///e:/testspire2/Classes/core/model/RunState.cpp) 与 [EventExecutionResult::cardChanges](file:///e:/testspire2/Classes/core/model/EventModel.h)，为随机升级、选牌升级与蜕变事件提供精确的前后卡面快照。
2. **复用视觉特效库 ([CardAnimEffects.h](file:///e:/testspire2/Classes/ui/CardAnimEffects.h), [CardAnimEffects.cpp](file:///e:/testspire2/Classes/ui/CardAnimEffects.cpp))**：
   - **升级/蜕变特写弹窗**：`playCardUpgradeShowcase`（横向翻面切换、金光震荡环、钻石粒子飞溅后弧线飞入右上角牌组 HUD）与 `playCardTransformShowcase`（旋转魔阵吸入旧卡并喷涌绽放新卡），均支持多卡并行错峰展示、快速模式倍速与左键点击跳过。
   - **洗牌与跨区飞牌**：`playDeckShuffleEffect` 生成 3～10 张卡背微型牌按多重抛物线从弃牌堆旋飞至抽牌堆；`playCardFlyBetweenZones` 与 `playPilePulse` 驱动临时塞牌、弃牌回顶与牌堆接牌呼吸光环反馈。
3. **手牌扇区追踪与全场景集成 ([CardNode.cpp](file:///e:/testspire2/Classes/ui/CardNode.cpp), [HandView.cpp](file:///e:/testspire2/Classes/ui/HandView.cpp), [CombatScene.cpp](file:///e:/testspire2/Classes/scenes/CombatScene.cpp), [RestScene.cpp](file:///e:/testspire2/Classes/scenes/RestScene.cpp), [EventScene.cpp](file:///e:/testspire2/Classes/scenes/EventScene.cpp), [NeowScene.cpp](file:///e:/testspire2/Classes/scenes/NeowScene.cpp))**：
   - [HandView::updateLayout](file:///e:/testspire2/Classes/ui/HandView.cpp) 内置实时二阶贝塞尔入场轨迹插值，新抽卡牌在队列顺次延迟后自左下角抽牌堆（或重洗完毕后衔接）平滑划弧落入动态变化的扇形手牌实时目标位置，悬停或拖拽可无缝即时接管；[CardNode::playUpgradeEffect](file:///e:/testspire2/Classes/ui/CardNode.cpp) 仅作用于 `visualRoot_`，避免与扇区布局动作冲突。

### 6.10 第二、三幕扩展、升级/蜕变二次确认预览及图形化开发者工坊
1. **第二幕（「城市」）与第三幕（「终幕」）三幕制流程 ([RunState.h](file:///e:/testspire2/Classes/core/model/RunState.h), [MapGenerator.cpp](file:///e:/testspire2/Classes/core/model/MapGenerator.cpp), [RewardGenerator.cpp](file:///e:/testspire2/Classes/core/model/RewardGenerator.cpp), [SaveManager.cpp](file:///e:/testspire2/Classes/core/model/SaveManager.cpp))**：
   - 将单局上限扩展至 `kMaxActs = 3`，经 [actNameCn](file:///e:/testspire2/Classes/core/model/Types.h) 提供分幕中文命名，并支持多幕色温与顶栏/地图/战利品界面联动；第 1/2 幕击败 Boss 后进入 `PostCombatReward` 并生成 Boss 遗物池奖励（含 `philosophers_stone`、`slavers_collar`、`tiny_house`、`black_star`、`runic_cube`、`velvet_choker`，共 41 件遗物），点击推进后调用 `advanceToNextAct()` 全队回满生命生成下一幕 16 层地图，击败第 3 幕 Boss 方可触发 `RunPhase::Victory`。
   - 新增 8 种状态能力（`PlatedArmor`、`Curiosity`、`TimeWarp`、`Unawakened`、`Fading`、`Explosive`、`Hex`、`Intangible`），补全 16 种第 2 幕与 15 种第 3 幕怪物/精英/Boss（总计 70 种怪物，含铜制机械人偶、收藏家、第一勇士、觉醒者、时间吞噬者、八体与甜圈等核心 AI）及 8 个分幕随机事件（共 21 个事件）；支持基于配置字段 `"tint": [R, G, B]` 的精灵着色（[CombatantNode.cpp](file:///e:/testspire2/Classes/ui/CombatantNode.cpp)）与分幕奖励升级率缩放（Act 2 25% / Act 3 50%）。
2. **卡牌升级与蜕变二次确认预览窗 ([DeckViewerOverlay.h](file:///e:/testspire2/Classes/ui/DeckViewerOverlay.h), [DeckViewerOverlay.cpp](file:///e:/testspire2/Classes/ui/DeckViewerOverlay.cpp))**：
   - 在 `PickToUpgrade` 与 `PickToTransform` 选牌模式下，首次点击卡牌不再立即永久变更牌组，而是弹出居中预览模态弹窗：升级模式并排渲染「当前卡面 → 升级后卡面（`+`）及数值/费用变动摘要」；蜕变模式渲染「当前卡面 → 随机神秘卡面（`?`）及移除/抽取说明」，提供「`确认升级` / `确认蜕变`」与「`返回重选`」按钮。
3. **图形化 WebUI 开发者工坊、声明式 Mod 与热重载接口 ([DeveloperApi.h](file:///e:/testspire2/Classes/core/model/DeveloperApi.h), [dev_studio_web.py](file:///e:/testspire2/tools/dev_studio_web.py), [index.html](file:///e:/testspire2/tools/dev_studio_ui/index.html), [DEVELOPER_GUIDE.md](file:///e:/testspire2/docs/DEVELOPER_GUIDE.md))**：
   - **C++ 注册表与声明式执行引擎**：`GenericTable::upsert` 支持按 `id` 覆写或热插拔；新增 `CardEffectRegistry`、`RelicHookRegistry`、`MonsterAIRegistry::registerCustomAI` 及 `DeclarativeMonsterAI`（`cycle` / `weighted`）、18 种卡牌操作码 `effects[]` 与 5 阶段遗物触发器 `triggers[]`，启动与按 **`F5`**（或暂停菜单「开发者：热重载配置与 Mod (F5)」）时自动加载 `Resources/mods/*.json`（仓库内提供 `Resources/mods/example_custom_pack.json.sample`）。
   - **零依赖 WebUI 开发者工坊**：通过 `tools/launch_dev_studio.bat` 或 `python tools/dev_studio_web.py` 启动本地浏览器界面，内置**卡牌工坊**（卡框+卡画及普通/升级对比实时预览与 `effects[]` 编排）、**怪物工坊**（Canvas RGB `tint` 实时着色预览与 `startPowers[]`/`moves[]` AI 编排）、**遗物工坊**（`triggers[]` 编排）以及 **Mod 打包导出 / 启停 / 一键 Schema+贴图校验 / 运行目录同步**。

### 6.11 2-4 人局域网 / IP 多人联机系统
1. **原生 TCP/UDP 网络传输与房间自动发现 ([NetTransport.h](file:///e:/testspire2/Classes/core/multiplayer/NetTransport.h), [NetTransport.cpp](file:///e:/testspire2/Classes/core/multiplayer/NetTransport.cpp), [MultiplayerTypes.h](file:///e:/testspire2/Classes/core/multiplayer/MultiplayerTypes.h))**：
   - 将 Winsock2（`ws2_32`）与适配器枚举（`iphlpapi`）隔离于 `NetTransport.cpp` 内部，保持核心头文件可移植。TCP 采用 4 字节大端长度前缀的 UTF-8 JSON 分帧协议（默认端口 `27555`，开启 `TCP_NODELAY`），支持 2–4 人连接、满员（4/4）与中途加入拦截、以及非阻塞握手超时保护。
   - 房主处于 `WaitingRoom` 阶段时每 0.8s 向 `255.255.255.255` 及 `127.0.0.1` 发送 `MYSPIRE_LAN_V1` UDP 广播（默认端口 `27556`），客户端通过 `LanDiscoveryScanner` 自动发现并维护局域网房间列表。
2. **三阶段联机大厅与房主门控 ([MultiplayerLobbyScene.h](file:///e:/testspire2/Classes/scenes/MultiplayerLobbyScene.h), [MultiplayerLobbyScene.cpp](file:///e:/testspire2/Classes/scenes/MultiplayerLobbyScene.cpp), [TitleScene.cpp](file:///e:/testspire2/Classes/scenes/TitleScene.cpp))**：
   - **入口与浏览（`EntryBrowser`）**：支持昵称/端口/可选种子设置、本机局域网 IP 展示、创建房间、局域网房间一键加入以及 IP/IP:端口直连（支持 `Ctrl+V` / 一键粘贴剪贴板）。
   - **等待房间（`WaitingRoom`）**：实时展示 4 个槽位连接状态与当前人数 `X/4`；房主「进入游戏 (选择角色)」按钮严格门控为 **`connectedCount > 1`**（服务器端与 UI 双重校验）。
   - **同步选角与确认（`CharacterSelect`）**：所有玩家从 4 大职业中独立选择并点击「确认角色」（确认期间锁定职业徽章，支持取消重选），右侧实时刷新 `已确认 X/N` 队伍列表；房主「开始游戏」按钮严格门控为 **全员已确认（`>= 2` 人且 `ready == true`）**，通过后下发 `start_run` 同步随机种子与成员列表进入局内。
3. **房主定序帧同步与全场景本地视角适配 ([SceneNavigator.cpp](file:///e:/testspire2/Classes/scenes/SceneNavigator.cpp), [CoopCoordinator.cpp](file:///e:/testspire2/Classes/core/multiplayer/CoopCoordinator.cpp), [RunState.cpp](file:///e:/testspire2/Classes/core/model/RunState.cpp), [CombatScene.cpp](file:///e:/testspire2/Classes/scenes/CombatScene.cpp), [MapScene.cpp](file:///e:/testspire2/Classes/scenes/MapScene.cpp))**：
   - 所有局内操作统一封装为 `GameCommand`（含 `CompleteNeow`、`VoteMapNode`、`PlayCard`、`UsePotion`、`DiscardPotion`、`ResolveCardChoice`、`SetTurnReady`、`ClaimReward`、`ShopAction`、`RestHeal`/`RestSmith`/`RestMendAlly`、`TreasurePickRelic`/`TreasureRpsChoice`、`VoteEventChoice`、`RoomReady`、`AbandonRun`），由房主验证身份并赋予全局递增 `sequence` 后广播至全体客户端按序执行；执行战斗指令前若动画队列未空自动 `flushActions()`，消除帧率与快进差异导致的失步，并在关键节点自动上报状态哈希校验。
   - [TopHudBar.cpp](file:///e:/testspire2/Classes/ui/TopHudBar.cpp)、[HandView.cpp](file:///e:/testspire2/Classes/ui/HandView.cpp) 及全部房间场景切换至 `localPlayer()` / `localDeck()` 视角：战斗内呈现本方与 1–3 名队友阵型、支持 `SingleAlly` 队友选目标与协同回合结束屏障；地图支持全队投票实时徽章；非战斗房间与战利品支持各自独立领取/休整（含篝火「治疗队友」），通过「准备前进」全员同步推进。
