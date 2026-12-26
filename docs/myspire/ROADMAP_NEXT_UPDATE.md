# 更新计划与交付记录（4 大迭代方向）

> 记录日期：2026-12-11 ｜ 落地验证：2026-12-16  
> 状态说明：**任务一（牌库均衡 + 无色牌）**、**任务二（储君星辰图标重制）**、**任务三（怪物扩充 + 同层/同幕防重遇）** 已全部完成；2026-12-15/16 已补充完成**自定义种子输入、X 费卡牌修复、亡灵契约师束魂护符匣与奥斯蒂死亡机制修正、药水二次确认气泡与战外使用、全界面防文本溢出、STS2 多人联机接口**（193 张卡牌，17 大测试套件全部通过）；**任务四（高密度单动作序列帧扩容）** 其余待生图条目因 Nano Banana 3 配额耗尽记录于 [anim_progress.json](file:///e:/testspire2/build-win32/remaster_raw/anim_progress.json)。

---

## 一、各职业牌库均衡补全 + 新增无色牌（Colorless）[已完成]

### 终版现状核对（[cards.json](file:///e:/testspire2/Resources/data/cards.json)，共 189 张）
| 职业 / 分类 | 扩充前 | 本轮新增 | 当前合计 |
| :--- | :---: | :---: | :---: |
| 铁甲战士 `Ironclad` | 48 | — | **48** |
| 静谧猎手 `Silent` | 40 | +4 | **44** |
| 亡灵契约师 `Necrobinder` | 18 | +20 | **38** |
| 星穹摄政王 / 储君 `Regent` | 18 | +20 | **38** |
| 状态 `Status` / 诅咒 `Curse` | 5 | — | **5**（4 状态 + 1 诅咒） |
| 无色牌 `Colorless` | 0 | +16 | **16** |

### 已落地内容
1. **四大卡池补全（+60 张含卡面插画）**：
   - 新增 20 张 `Necrobinder`（围绕 `Haunt`、`LichForm`、奥斯蒂护卫及 `RattleStrike` 等）、20 张 `Regent`（围绕 `Furnace`、`Genesis`、`NextTurnStars`、`StarEmperor` 与 `EclipseBlade` 等）、4 张 `Silent`（`terror`、`caltrops`、`malaise`、`alchemize`）与 16 张经典/STS2 `Colorless`（`apotheosis`、`hand_of_greed`、`sadistic_nature`、`mind_blast`、`discovery` 等）；
   - 通过 [remaster_pipeline.py](file:///e:/testspire2/tools/remaster_pipeline.py) 合成银灰金属 `Colorless` 卡框与能量球并接入 [CardNode.cpp](file:///e:/testspire2/Classes/ui/CardNode.cpp)，完成全部 60 张 `200×140` 卡面切片。
2. **商店、事件与测试**：[ShopModel.cpp](file:///e:/testspire2/Classes/core/model/ShopModel.cpp) 第 5/6 货架已固定上架「罕见无色 + 稀有无色」卡牌；[events.json](file:///e:/testspire2/Resources/data/events.json) 涅奥赐福新增 `neow_colorless` 稀有/无色选牌分支；[test_main.cpp](file:///e:/testspire2/tests/test_main.cpp) 第 16 测试套件全覆盖验证通过。

---

## 二、星穹摄政王（储君）星辰图标高清重制 [已完成]

### 已落地内容
1. 使用 Nano Banana 3 生成暗黑粗墨星辰视觉资源并切分导出：`ui_star_orb_bg.png`（`96×96`）、`ui_star_orb_swirl.png`（`96×96`）、`cost_star_orb.png`（`48×48`）及 `cost_orb_colorless.png`（`62×62`）。
2. 将 [CombatScene.cpp](file:///e:/testspire2/Classes/scenes/CombatScene.cpp) 的 `starHudRoot_` 与 [CardNode.cpp](file:///e:/testspire2/Classes/ui/CardNode.cpp) 的 `starCostBadge_` 从原 `DrawNode` 圆圈绘制替换为高清精灵图及星辰漩涡持续旋转动效。

---

## 三、扩充怪物种类 + 同层 / 连续防重遇机制 [已完成]

### 已落地内容
1. **扩充 12 种第一幕经典 & 《杀戮尖塔2》怪物/精英（[monsters.json](file:///e:/testspire2/Resources/data/monsters.json) 增至 39 种）**：
   - 包含 `blue_slaver`、`red_slaver`、`mad_gremlin`、`sneaky_gremlin`、`shield_gremlin`、`gremlin_wizard`、`snapping_jaxfruit`、`shrinker_beetle`、`cubex_construct`、`fossil_stalker`、`bygone_effigy`、`terror_eel`；全部完成 [MonsterAI.cpp](file:///e:/testspire2/Classes/core/model/MonsterAI.cpp) 意图/能力逻辑与透明切图（`465` 张全库 PNG `MISSING_REFS=0 CORRUPT_PNGS=0`）。
2. **同层与整幕防重遇 + 存档持久化**：
   - [MapGenerator.cpp](file:///e:/testspire2/Classes/core/model/MapGenerator.cpp) 在生成第一幕地图时为同层所有普通/精英房间分配两两互异的 `encounterId`；
   - [RunState.cpp](file:///e:/testspire2/Classes/core/model/RunState.cpp) 维护 `usedNormalEncounters_` / `usedEliteEncounters_`（覆盖 26 组普通遭遇 + 7 组精英遭遇），并在 [SaveManager.cpp](file:///e:/testspire2/Classes/core/model/SaveManager.cpp) 实现完整 JSON 读写往返。

---

## 四、高密度单动作序列帧动画扩容（[anim_progress.json](file:///e:/testspire2/build-win32/remaster_raw/anim_progress.json)）[引擎升级完成 / 部分图集待续生成]

### 已落地内容
- [SpriteAnimator.h](file:///e:/testspire2/Classes/ui/SpriteAnimator.h) / [SpriteAnimator.cpp](file:///e:/testspire2/Classes/ui/SpriteAnimator.cpp) 已支持 `SpriteClipSpec` 单动作独立贴图与行列/分辨率覆盖（`resolveClipLayout`）；
- [anim_pipeline.py](file:///e:/testspire2/tools/anim_pipeline.py) 已升级 `CLIP_18F_SPECS` 管线与 `18 FPS` 加法混合特效切片，导出 **星穹摄政王 18 帧高清待机图集**（`hero_regent_idle_18f_sheet.png`，`1536×768`，12 FPS 无缝循环，保留 `hero_regent_sheet.png` 攻击/施法/受击片段）及 **3 条核心元素斩击特效**（`vfx_slash_fire`、`vfx_slash_poison`、`vfx_slash_necro`）。
- 本轮随后因 Nano Banana 3 在 `anim_vfx_impacts_3x6` / `anim_hero_regent_attack_18f` 触发 `HTTP 429 / 503` 限流停止继续调用生图，待后续配额重置后可按 [anim_progress.json](file:///e:/testspire2/build-win32/remaster_raw/anim_progress.json) 记录的 17 项直接续跑。

---

## 五、卡牌视觉动效升级 [已完成]

> 完成日期：2026-12-16 ｜ 验证状态：`ALL 18 TEST SUITES PASSED!`，Win32 Release 构建与冒烟启动通过

1. **卡牌变化与升级动画 ([CardAnimEffects.h](file:///e:/testspire2/Classes/ui/CardAnimEffects.h), [CardAnimEffects.cpp](file:///e:/testspire2/Classes/ui/CardAnimEffects.cpp), [CardNode.cpp](file:///e:/testspire2/Classes/ui/CardNode.cpp))**：
   - 火堆锻造（[RestScene.cpp](file:///e:/testspire2/Classes/scenes/RestScene.cpp)）、事件单选/随机群升与蜕变（[EventScene.cpp](file:///e:/testspire2/Classes/scenes/EventScene.cpp)、[EventModel.cpp](file:///e:/testspire2/Classes/core/model/EventModel.cpp)）、以及涅奥赐福升级（[NeowScene.cpp](file:///e:/testspire2/Classes/scenes/NeowScene.cpp)）接入居中全屏升级/蜕变特写动画（`playCardUpgradeShowcase` / `playCardTransformShowcase`）：翻面/漩涡翻转过渡、冲击光环与钻石粒子爆发、新卡面显现并飞向右上角牌组图标，支持快速模式与左键跳过。
   - 战斗内即时升级（`armaments`、`apotheosis` 与选牌升级）接入 `CardUpgradedInCombatEvent`，在 [HandView.cpp](file:///e:/testspire2/Classes/ui/HandView.cpp) 中手牌就地执行 `CardNode::playUpgradeEffect` 翻面金光升级，抽/弃牌堆同步触发金光脉冲与 `+升级` 提示。
2. **卡牌抽牌、弃牌/消耗与重洗动画 ([GameEvents.h](file:///e:/testspire2/Classes/core/model/GameEvents.h), [CombatEngine.cpp](file:///e:/testspire2/Classes/core/model/CombatEngine.cpp), [HandView.cpp](file:///e:/testspire2/Classes/ui/HandView.cpp), [CombatScene.cpp](file:///e:/testspire2/Classes/scenes/CombatScene.cpp))**：
   - 新增 `CardDrawnEvent`、`CardDiscardedEvent`、`CardAddedToPileEvent`、`DeckShuffledEvent`、`CardUpgradedInCombatEvent`，完整覆盖逐张抽牌错峰飞入扇形手牌（动态贝塞尔追踪目标槽位）、出牌/弃牌/回合末/虚无消耗弧线飞往对应牌堆及堆叠冲击脉冲。
   - 抽牌堆见底重洗弃牌堆时播放 `playDeckShuffleEffect`（最多 10 张卡背微型牌弧线旋转飞回抽牌堆并带 `洗牌完毕` 提示，随后的新抽牌自动衔接延迟顺次抽出）；`headbutt`/`addTempCard` 等跨区移动通过 `playCardFlyBetweenZones` 完成牌堆间飞牌过渡。
