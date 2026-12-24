# 游戏分层合并与联调清单

**2026-12-24 · 暂缓交付可玩 Demo**

6 个远端分支均已合入本地分支 `codex/layer-check-1224`，合并节点为 `0784e3a`。当前可以在无窗口测试中完成一场战斗并领取奖励。仓库还缺游戏启动目标、场景调度和正式交互适配。用任一现存交互版本都无法直接组成可玩的战斗界面。

验收范围采用[项目分工与联合用例 A01～A06](team-responsibilities.md#42-联合验收用例)。本次保留各分支实现，另在 [integration](integration/) 中放置本地检查。没有用测试场景、假回调或录制画面替代可玩版本。

## 1. 上轮问题复查

| 检查项 | 本次结果 | 证据 |
| --- | --- | --- |
| 战斗与单局逻辑 | **66 / 67 通过** | 65 项原有战斗检查全部通过。两项跨层检查中，结算通过，回放失败 |
| 战斗胜利与领奖 | 通过 | 铁甲战士、角色 11、种子 41。首条路线开战、战后生命回写、领奖、返回选路成功，提前结算、重复结算及重复领奖被拒绝 |
| 旧版单局显示接口 | 已解决 | [run_visuals](render/run_visuals.hpp) 使用角色预设和正式内容库，不再调用缺失的 `Match::view()`、`takeEvents()` 等接口 |
| 缺失的战斗事件枚举 | 原编译错误已解决 | [playback.cpp](render/playback.cpp) 已去掉对 `RelicTriggered`、`EnergyGain` 的依赖。当前无须为解决该编译问题给 B-L 添加这两个事件 |
| 动态路线地图 | 已有绘制、点击检测和标记组件 | [RouteMap](render/route_map.hpp#L35) 已实现。尚未发现将点击转为单局路线命令的正式调用方 |
| 角色和卡牌资源 | 静态核对通过 | 4 名角色立绘均存在。193 张牌均有描述记录，非空卡图引用均能找到文件。名称表覆盖 168 张牌，其余由 [battleAppearance](render/run_visuals.cpp#L42) 回退到卡表名称，未验证实机效果 |
| 触摸事件 | 仅 QA 副本修复 | 正式目录仍调用 `setSwallowed`，QA 副本已使用 `setSwallowTouches` |
| 卡牌实例回放 | 仍失败 | [跨层回放测试](integration/run_battle_check.cpp#L16) 找到 `RUN2` 丢失选择数量覆盖的问题 |

## 2. 必须先补齐的可玩流程

以下按依赖关系排列。模块归属沿用[分工矩阵](team-responsibilities.md#1-分工矩阵)。

- [ ] **P0-1 · 交互负责人 B-I，统一两套交互源码。** [battle/interaction](battle/interaction/battle_interaction_input.cpp#L51) 调用真实引擎中不存在的 `setSwallowed(true)`，两个版本都报 C2039。只有 [battle/QA](battle/QA/battle_interaction_input.cpp#L73) 已改成 `setSwallowTouches(true)`。建议将验证过的改动归入正式模块，测试也编译同一套源码。两套目录定义相同类，不能同时链接。正式构建应统一引用 `battle/logic/include/spire/battle`，排除根目录旧头和 `tests/stubs`。
- [ ] **P0-2 · B-I 与渲染负责人 B-R，统一选牌高亮接口。** QA 版 [IBattleUiFeedback](battle/QA/battle_interaction_api.hpp#L195) 要求实现 `setChoiceSelection(const std::vector<EntityId>&)`。[BattleRenderer](render/battle_renderer.hpp#L56) 仅提供带请求号的 `setChoiceHighlights`。两者组合时 [实际构造检查](integration/bridge_check.cpp#L6) 报 C2259，渲染器仍是抽象类。若沿用 QA 接口，可在当前选牌窗口内使用活动请求号转交已有高亮逻辑。验收勾选、取消、清空和连续请求切换。拖牌预览的 `setDragPreview` 已有实现。
- [ ] **P0-3 · 建议由兼任 G-L 的单局负责人牵头，补游戏工程与启动入口。** 合并的分支只提供战斗库、各层源码和测试入口。缺少游戏可执行目标、应用启动逻辑、初始场景及资源部署。建立 Win32 游戏目标，绑定选定版本的 Cocos2d-x，配置 `Resources` 搜索路径和 `battle/logic/data` 真实读取路径，初始化内容库与效果库。启动后应能进入主菜单。
- [ ] **P0-4 · G-L、G-I、G-R，完成新游戏和返回菜单。** [globalPage](render/global_pages.hpp#L21) 能生成页面，尚缺正式控制器将按钮连接到角色选择、队伍快照、种子、`MatchConfig`、`Match` 创建和结果订阅。验收从菜单新建一局、结束后返回并再次开局，旧回调不再触发。
- [ ] **P0-5 · R-L、R-I、R-R，接通路线与房间。** 将 `Match::routes()` 转为 `RouteView`。地图 [hitRoute](render/route_map.hpp#L40) 返回字符串 ID，交互层 [hitMapNode](battle/QA/battle_interaction_api.hpp#L239) 使用数字节点 ID，单局 [apply](src/match.cpp#L117) 接收路线下标。三者需要明确映射。验收队首点击一个可达节点只产生一场战斗，非法点击不改变单局。
- [ ] **P0-6 · B-I、B-R、R-L，补战斗场景与服务绑定。** 交互和渲染应借用同一份 `match.battle()`。创建并绑定交互、渲染、播放对象，接入鼠标或触摸、牌堆命中、角色切换、暂停与放弃。已提供 [showPile](render/run_visuals.hpp#L25)，还需将点击和页签切换接到 `pile(actor,type)`。正式播放由 [Playback](render/playback.cpp) 独占取事件。验收取消和出牌、三类牌堆、区间选牌、跳过动画及最后一次致命伤害。
- [ ] **P0-7 · R-L、R-I、R-R 与 B-I，补结算、领奖和结果页。** [交互结束回调](battle/QA/battle_interaction_service.cpp#L135) 在胜利时尝试显示奖励。应先收齐最后一批事件，播完或跳过，解除所有借用，再调用 [finishBattle](src/match.cpp#L212)。仅当返回 `Applied` 且进入 `Page::Reward` 时显示奖励并按角色提交下标。失败或最终战进入结果页。交互提供跳过按钮，单局仅支持路线和领奖命令，需实现跳过规则或隐藏入口。

## 3. 独立缺陷与后续范围

- [ ] **R-L 负责，B-L 复核回放。** 给静谧猎手的一张“生存者”实例指定 `[0,2]`，在选路页调用 `writeReplay` 再用 `readReplay` 读回。[写入](src/match.cpp#L281)和[读取](src/match.cpp#L325)只处理编号、升级和费用，实例的 `minPick`、`maxPick` 均丢失。区分未设置与显式的 0，定义旧版记录处理方式。验收时 `cross_layer_replay` 应通过。此缺陷独立于普通结算。
- [ ] **B-I 修正 QA 环境和数据路径。** [准备脚本](battle/QA/prepare_cocos_win32.py#L11)要求仓库下的 `cocos2dx/cocos2d-x-cocos2d-x-3.17/cocos2d-x-cocos2d-x-3.17`，当前合并树未提供。[测试第 162 行](battle/QA/tests/interaction_win32.cpp#L162)使用不存在的 `battle/integration/data`。改为可配置的 SDK 路径与实际的 `battle/logic/data`。同步修订 [QA 说明](battle/QA/WIN32.md)及 [v2 交互文档](file/battle-interaction-layer-design.md)。测试中的 [Fixture](battle/QA/tests/interaction_win32.cpp#L45) 代替了若干其他层，独立测试通过也需要重新验证真实组合。
- [ ] **团队明确引擎版本。** 建议按交互文档统一为 Cocos2d-x 3.17 Win32。本轮在 3.17 上通过了渲染源码编译。若改用 4.0，还需处理 [playback.cpp 第 165 行](render/playback.cpp#L165) 的音频命名空间差异，4.0 使用 `cocos2d::AudioEngine`。
- [ ] **完整项目范围。** 按[分工规范](team-responsibilities.md#22-单局)另行验收商店、事件、休息、局内存档、档案与解锁等功能。地图已有房间图标，当前 [Match](src/match.hpp#L20) 的命令只覆盖选路与领奖。以上扩展与首轮可玩流程分开跟踪。

## 4. 实际编译结果

Visual Studio 2026、Win32 Release、C++17。采用真实 SDK 头文件，分别编译两套交互源码，检查渲染器能否实现各自的接口。下表只记录编译结果，未链接完整图形引擎，未启动窗口或执行 QA 的鼠标触摸用例。

| 检查目标 | Cocos2d-x 3.17 | Cocos2d-x 4.0 |
| --- | --- | --- |
| `check_interaction` 正式交互源码 | 失败，C2039 | 失败，C2039 |
| `check_qa` QA 交互和测试源码 | 通过 | 通过 |
| `check_rendering` 渲染源码，正式交互头 | 通过 | 失败，音频命名空间 |
| `check_bridge` 正式交互头与渲染器构造 | 通过 | 通过 |
| `check_qa_bridge` QA 交互头与渲染器构造 | 失败，C2259 | 失败，C2259 |

3.17 使用官方引擎标签 `cocos2d-x-3.17`（`5c381d8`）和依赖 `v3-deps-142`（`5f8bf9a`）。检查目标启用 MSVC 的 `_HAS_AUTO_PTR_ETC=1`，使原版 3.17 的 `CCString.h` 可以使用旧的 `std::binary_function`。未修改引擎源码。4.0 使用本机 SDK。构建产物和日志分开保存在 `E:\co-game\build\layer-check-1224-317` 和 `E:\co-game\build\layer-check-1224-40`。

## 5. 本地复测

在合并目录中使用能找到 CMake 的开发者 PowerShell。无窗口测试独立于 SDK，只运行一次。界面目标分开构建，以便其中一项失败时继续定位其他问题。

```powershell
$build = 'E:/co-game/build/layer-check-1224-40'
cmake -S integration -B $build -G "Visual Studio 18 2026" -A Win32 -DCOCOS_ROOT=E:/cocos2d-x-4.0
cmake --build $build --config Release --parallel 4
ctest --test-dir $build -C Release --output-on-failure

$legacy = 'E:/co-game/build/layer-check-1224-317'
cmake -S integration -B $legacy -G "Visual Studio 18 2026" -A Win32 -DCOCOS_317=ON -DCOCOS_ROOT=E:/co-game/build/sdk-317 -DCOCOS_DEPS=E:/co-game/build/headers-v3-deps-142
foreach ($dir in $legacy,$build) {
    foreach ($target in 'check_interaction','check_qa','check_rendering','check_bridge','check_qa_bridge') {
        cmake --build $dir --config Release --target $target
    }
}
```

**合并基线**　`main@247a370` 已含 `docs/team-responsibilities@9ba6d42`。`interaction_slayer@b7872c9` 已含 `battle_layer@bfdaec6`，并与 `run_layer@2596226`、`rendering_layer@4672bcc` 一起合入。本轮未修改任何远端分支。
