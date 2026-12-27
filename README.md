# 团队游戏工程 · 九层协作版

[项目文档](项目文档.md) · [架构说明](docs/ARCHITECTURE.md) · [实现说明](docs/IMPLEMENTATION.md) · [命令行与日志](docs/CLI.md) · [试玩说明](docs/WIN32-PLAY.md) · [九模块接入、来源与缺项](INTEGRATION-CHECKLIST.md) · [战斗 API](battle-layer-api.md) · [QA 接入](battle/QA/WIN32.md) · [团队分工](team-responsibilities.md)

桌面目标 `SpireCampaign` 使用 Cocos2d-x 3.17、Win32 x86 和 C++17。[应用入口](application/win32/main.cpp) 创建客户端，[SceneNavigator](application/scenes/SceneNavigator.cpp) 切换场景。单人和联机共用同一个 [CombatScene](battle/interaction/scenes/CombatScene.cpp)、QA 输入、战斗服务和渲染器。联机操作由房主裁定。默认启动图形客户端；带 `--bycmd` 启动 Win32 文字模式，两种模式共用逻辑层、存档、设置与事件日志。

## 代码归属

| 范围 | 逻辑 | 交互 | 渲染 |
| --- | --- | --- | --- |
| 战斗 | [规则、行动、选择和结算](battle/logic/) | [出牌、选目标和选牌](battle/interaction/) | [战场、卡牌、动画和提示](battle/rendering/) |
| 单局 | [地图、房间、队伍、奖励和存读档](run/logic/) | [选路、交易、事件、休息和领奖](run/interaction/) | [地图、房间、牌组和结算画面](run/rendering/) |
| 全局 | [会话、设置、续局和联机调度](global/logic/) | [标题、大厅、快捷键和暂停菜单](global/interaction/) | [菜单、通用控件和窗口布局](global/rendering/) |

`application/` 负责平台启动、窗口和场景装配。`shared/` 提供网络传输、通用工具及旧内容目录兼容入口。新增业务代码放进表中对应目录。旧路径下的转发头可以继续包含，修改实现请从表中进入。

## 构建和测试

以下命令在项目根目录的 Visual Studio 2026 开发者 PowerShell 中执行。安装 MSVC x86 工具链、Windows SDK、支持该生成器的 CMake 和 Python 3。图形测试需要 OpenGL 2.0 及可交互桌面。

已有 Cocos2d-x 3.17 Win32 Release 构建时，将 `COCOS317_STAGE` 指向包含 `cocos`、`extensions`、`external` 和 `Release.win32/libcocos2d.lib` 的目录。编译时需要使用同版本 DLL 和外部依赖。

```powershell
$env:COCOS317_STAGE = 'E:\co-game\build\engine317'
cmake -S . -B build/campaign317 -G "Visual Studio 18 2026" -A Win32 "-Dsdk=$env:COCOS317_STAGE"
cmake --build build/campaign317 --config Release --parallel 4
# 运行 ctest 前确认 Release 目录已备齐 x86 运行库。
$missing = @('msvcr100.dll', 'msvcr110.dll', 'msvcr120.dll', 'msvcp140.dll', 'vcruntime140.dll') |
    Where-Object { -not (Test-Path "build/campaign317/Release/$_") }
if ($missing) { throw "缺少 Win32 x86 DLL：$($missing -join ', ')" }
ctest --test-dir build/campaign317 -C Release --output-on-failure
cmake --install build/campaign317 --config Release --prefix build/NineLayers-Win32
.\build\NineLayers-Win32\SpireCampaign.exe
```

只有引擎源码时，可在上述构建前使用 QA 的准备脚本。将示例路径改为包含 `cocos/2d/libcocos2d.vcxproj` 的目录。此步骤下载并校验固定版本的 v3-deps-142 依赖。随后从上方的 `cmake -S` 命令开始。

```powershell
$env:COCOS317_SOURCE = 'E:\SDK\cocos2d-x-3.17'
python battle/QA/prepare_cocos_win32.py
$env:COCOS317_STAGE = (Resolve-Path build/qa32).Path
```

- 根目录 CMake 工程从源码构建各层。只运行无窗口测试时加 `-DSPIRE_DESKTOP=OFF` 并使用新的构建目录，仍须提供包含 RapidJSON 的 SDK 头文件。
- 正式构建把 `battle/logic/data` 复制进 `Release/Resources/data`，并装配 `Resources` 下的图片、字体和动画表。修改源数据后重新构建。请勿将个人配置和存档放进资源目录。
- Win32 构建和打包使用同一份 DLL 清单。旧版 VC++ 2010、2012、2013 x86 运行库默认从 `%SystemRoot%/SysWOW64` 取用。若该目录缺少 DLL，可将可信的 x86 运行库放在同一目录，并在配置 CMake 时传入 `-DSPIRE_WIN32_LEGACY_CRT_DIR=实际目录`。构建准备和安装阶段都会检查缺失的 DLL 并报出路径。
- 提交前检查安装目录是否包含 `SpireCampaign.exe`、DLL、`Resources/` 和引擎许可 `licenses/`。引擎许可从 `COCOS317_STAGE/licenses/` 安装。不同工具链构建的 EXE 或 DLL 哈希可能不同，验收时用实际提交包验证启动和游玩。
- 选牌与联机回归可运行 `ctest --test-dir build/campaign317 -C Release --output-on-failure -R "card_offers|coop_battle_bridge|myspire_core|relay_local|campaign_win32"`。测试使用独立的内容目录，正式牌池不加载战斗契约测试卡。
- 测试套件使用本机 TCP 端口 29555 和 29557。若需手动启动联调中继，可执行 `python server/spire_cloud_server.py --host 127.0.0.1 --port 27555 --health-port 27557`。进入大厅后可编辑服务器地址。
- 当前分支的集成测试从根目录运行。[上游资料](docs/myspire/) 留作规则和协议参考，涉及原版 Cocos 4.0 的构建步骤仅适用于上游。

## 命令行模式与日志

在 Release 目录执行 `.\SpireCampaign.exe --bycmd` 进入 Win32 文字模式。文字模式在创建 Cocos 应用前启动，不打开窗口，复用同一套逻辑层、内容表、存档与设置，支持逐行输入、管道脚本以及完整的单人/联机流程。

```powershell
& .\SpireCampaign.exe --bycmd
Get-Content script.txt | & .\SpireCampaign.exe --bycmd
```

常用命令包括 `help [命令]`、`status`、`new [职业] [种子]`、`continue`、`multiplayer`、`map [编号|all|cancel]`、`blessing 选项 [牌组编号]`、`play 手牌 [目标]`、`potion 编号 [目标]`、`end`、`choice [编号...|clear|confirm|skip]`、`reward ...`、`shop ...`、`rest ...`、`save`、`abandon`、`quit`。联机使用 `net name`、`net host`、`net join`、`net cloud-host`、`net cloud-join`、`net enter`、`net hero`、`net ready`、`net start`、`net leave`。完整命令表、示例与可见性规则见 [docs/CLI.md](docs/CLI.md)，设计说明见 [docs/CLI-DESIGN.md](docs/CLI-DESIGN.md)。

GUI 与文字模式都会在 exe 目录生成 `spire-yyyyMMdd-HHmmss-进程号.log`，目录不可写时写入 `%LOCALAPPDATA%\SpireCampaign\logs`。日志按 UTF-8 逐条刷新，记录新局/继续、地图、状态快照、房间操作、战斗事件、遗物触发、奖励、联机命令与结算。单局结束或返回标题只结束当前区段，同一进程后续对局继续写入同一文件；`quit`、窗口关闭或进程退出时释放文件。日志包含全体玩家状态，适合本地复盘与问题定位。

## 单局接口与回放

`Match` 和 `RunSession` 保留原调用方式，内部由 `RunState` 持有战斗服务。桌面冒险按实际地图推进，旧的 `RUN2` 回放仍按录制时的选路和领奖规则解释命令。两种入口各自创建单局实例，同一局只使用一个入口。

[单局层 API 参考](run-layer-api.md) · [单局层行为指南](run-layer-behavior-guide.md) · [配套战斗层 API](battle-layer-api.md)

[分工文档第 3 节](team-responsibilities.md)规定战斗服务的所有权和事件读取顺序。[行为指导书第 3 节](battle-layer-behavior-guide.md)说明输入、结算与重演。

### 文件与依赖

- `run/logic/run_session.hpp / .cpp` 管理跨房间队伍、战斗服务、增量回写和结算通知。
- `run/logic/match.hpp / .cpp` 管理路线、房间、奖励和整局状态。单局层不依赖本地 `content.hpp`。
- 调用方传入同一版本的 `ContentRegistry`、`EffectLibrary` 和 `MatchConfig`。两个库须比单局对象活得更久。初始队伍按出战顺序放进 `config.party`，角色 ID 唯一且非零。

### 一场战斗

1. 整章模式由队首角色调用 `match.apply({CommandType::Route, id, index})`。单场模式在构造时开战。
2. B-I 和 B-R 通过 `match.battle()` 借用同一个服务。B-I 负责操作和选择，暂停时停止提交。B-R 独占事件队列，读取视图，分发表现事件。
3. 开场和操作后检查 `match.battleFinished()`。返回 true 后停止输入，服务仍存在，页面仍为 Battle。
4. B-R 播完收尾或明确跳过。交互层、渲染层解除回调并放弃所有借用引用后，由场景协调者调用 `match.finishBattle()`。借出的指针在成功结算后失效。
5. 单局层按角色 ID 在胜利和失败时都回写结果。成功时返回 Applied，普通胜利进入 Reward，失败或最终战进入 Result。重复调用返回 NoBattle。Pending 表示尚未结束。InvalidDelta 时恢复队伍，保留战斗服务，进入 Error。
6. 每名队员通过 `match.apply({CommandType::Reward, id, index})` 领取一次奖励。全部领取后推进关卡。全局层通过 `match.subscribe(...)` 接收已确认的结果，按事件中的统计更新档案。

未结束的战斗允许主动放弃。先解除场景引用，再调用 `match.abandonBattle()`，成功时进入 Abandoned，保留战前队伍，不读取结果或发布胜负事件。

### 单局记录与测试范围

`writeReplay` 和 `readReplay` 使用 RUN2，记录初始队伍、种子、模式、版本及选路、领奖操作。读取时由调用方核对内容版本和规则版本。战斗中禁止写入。完整重演还需外部提供战斗行动与选择记录。旧 RUN1、LIGHT1、LIGHT2 文件不兼容。

示例前两场从 1、2、4 号遭遇选路，第三场从内容库中选择第一幕的第一个首领。多人领奖按领奖者调用 `prizesFor(actor)`，只提供本职业和无色牌。回复量与首场遗物是示例规则。加载方须保证对应定义存在。

本地使用 MSVC C++17、Win32 x86 验证。使用当前分支的 battle/logic/include 和从源码构建的 spire_battle 静态库，内容从同一版本的 data 目录加载。请勿把旧的同名头文件放在官方路径之前。

### 官方战斗层接入

1. 使用 ContentLoader::loadFromDirectory 加载内容和预设，使用 buildSnapshotFromPreset 创建角色。将快照中的每个角色放入 RunPlayer::character。
2. 金币只读写 character.gold。Gold 增量是有符号变化量，药水增量按槽位更新，RelicCounter 写入新的计数。卡牌编号在所属角色的牌组内唯一。
3. RunSession 通过 BattleService::tryCreate 创建战斗，失败时读取 startError()。战斗交互层的 notifyBattleFinished 只表示逻辑结束，仍须等待渲染收尾和解除绑定。
4. 通过根工程链接 `spire_campaign`。该目标会带入 `spire_battle` 和必要的包含目录。修改公共头后请重新编译所有使用方。
