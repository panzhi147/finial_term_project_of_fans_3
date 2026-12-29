# SpireCampaign

一款支持单人和联机的卡组构筑游戏。**[客户端 C++ 源码在 src/](src/)**，云端中继的 Python 源码在 [server/](server/spire_cloud_server.py)。

[程序入口](src/application/win32/main.cpp) · [核心战斗逻辑](src/battle/logic/src/battle/CombatEngine.cpp) · [类继承图](docs/class-map.svg) · [课程项目文档](docs/项目文档.md) · [构建与测试](docs/BUILD.md)

## 源码从哪里读

| 想了解什么 | 建议按顺序打开 |
| --- | --- |
| 程序如何启动 | [Win32 入口](src/application/win32/main.cpp) → [应用初始化](src/application/AppDelegate.cpp) → [场景导航](src/application/scenes/SceneNavigator.cpp) |
| 谁管理一局游戏 | [GameSession](src/global/logic/GameSession.h) → [RunState](src/run/logic/core/model/RunState.h) → [战斗服务接口](src/battle/logic/include/spire/battle/battle_service_api.hpp) |
| 一张牌如何结算 | [请求校验](src/battle/logic/src/battle/battle_service.cpp) → [引擎与回合](src/battle/logic/src/battle/CombatEngine.cpp) → [动作队列](src/battle/logic/include/core/generic/ActionPipeline.h) → [动作实现](src/battle/logic/src/battle/CombatActions.cpp) |
| 如何用继承和虚函数 | [战斗单位](src/battle/logic/include/core/model/Combatant.h) · [怪物策略接口](src/battle/logic/include/core/model/MonsterAI.h) · [策略实现](src/battle/logic/src/battle/MonsterAI.cpp) |
| 多人如何同步 | [传输接口](src/shared/core/multiplayer/IMultiplayerTransport.h) → [网络会话](src/global/logic/NetworkSession.cpp) → [房主裁定](src/run/logic/core/multiplayer/CoopAuthority.cpp) |

## 九个模块

每个链接直接打开对应源码目录。[源码导读](src/README.md)列出了各模块的代表类、方法和调用顺序。

| 范围 | 逻辑 | 交互 | 渲染 |
| --- | --- | --- | --- |
| 全局 | [会话与设置](src/global/logic/) | [菜单与大厅输入](src/global/interaction/) | [场景与通用控件](src/global/rendering/) |
| 单局 | [地图、商店、存档](src/run/logic/) | [选路、购买与领奖](src/run/interaction/) | [地图与房间画面](src/run/rendering/) |
| 战斗 | [规则与结算](src/battle/logic/) | [出牌与选目标](src/battle/interaction/) | [战场与动画](src/battle/rendering/) |

## 构建与验证

Windows 使用 C++17、Cocos2d-x 3.17 和 Win32。按[环境准备步骤](docs/BUILD.md)配置好 `COCOS317_STAGE` 后，在仓库根目录运行以下命令。

```powershell
cmake -S . -B build/win32 -G "Visual Studio 18 2026" -A Win32
cmake --build build/win32 --config Release --parallel 4
ctest --test-dir build/win32 -C Release --output-on-failure
```

Android 使用 Cocos2d-x 4.0，[构建脚本](tools/build_android_apk.ps1)和 [Gradle 工程](proj.android/)共用上述 C++ 源码。详见[手机端说明](docs/MOBILE-PLAY.md)。

## 其他目录

- [docs/](docs/) 收录项目报告、分工、API、架构图、构建和试玩说明。
- [tests/](tests/) 收录跨层和图形测试。[战斗契约测试](src/battle/logic/battle-tests/)随独立战斗库维护。
- [Resources/](Resources/) 存放图片、音效和字体。[游戏内容表](src/battle/logic/data/)是构建时复制到运行目录的 JSON 源文件。
- [tools/](tools/) 和 [cmake/](cmake/) 提供构建、制图和检查工具。
- [third_party/](third_party/) 单独存放第三方依赖。[compat/include/](compat/include/) 仅用于兼容旧的头文件路径。

[课程分工](docs/team-responsibilities.md) · [实现细节](docs/IMPLEMENTATION.md) · [命令行模式与日志](docs/CLI.md) · [Win32 试玩](docs/WIN32-PLAY.md) · [集成验收](docs/INTEGRATION-CHECKLIST.md)
