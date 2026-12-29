# 客户端源码导读

[回到仓库首页](../README.md) · [架构说明](../docs/ARCHITECTURE.md) · [类与函数](../docs/CLASS-MAP.md)

## 从入口到战场

1. [main.cpp](application/win32/main.cpp) 选择启动方式。默认进入图形端，`--bycmd` 使用[命令行客户端](application/cli/)。
2. [SceneNavigator](application/scenes/SceneNavigator.h) 和 [Console](application/cli/Console.h) 继承 [GameSession](global/logic/GameSession.h)。会话拥有当前冒险的 [RunState](run/logic/core/model/RunState.h)。
3. [RunState.cpp](run/logic/core/model/RunState.cpp) 的 `startCustomCombat()` 创建战斗状态。[CombatScene.cpp](battle/interaction/scenes/CombatScene.cpp) 的 `init()` 绑定已有服务、输入和渲染器。
4. [战斗服务](battle/logic/src/battle/battle_service.cpp) 的 `submit()` 检查操作。单机出牌由 [CombatEngine](battle/logic/src/battle/CombatEngine.cpp) 的 `playCardAs()` 处理，联机操作交给[房主裁定](run/logic/core/multiplayer/CoopAuthority.cpp)。
5. [ActionPipeline](battle/logic/include/core/generic/ActionPipeline.h) 的 `stepOne()` 调用具体动作的 `execute()`。[事件转换](battle/logic/src/battle/battle_events.cpp)把内部消息转成公共事件，[Playback](battle/rendering/playback.cpp) 读取并播放。

## 按功能查文件

| 功能 | 逻辑 | 交互 | 渲染 |
| --- | --- | --- | --- |
| 开局 | [会话](global/logic/GameSession.cpp) | [标题操作](global/interaction/TitleSceneActions.cpp) | [标题场景](global/rendering/scenes/TitleScene.cpp) |
| 地图 | [路线生成](run/logic/core/model/MapGenerator.cpp) | [地图输入](run/interaction/MapInput.cpp) | [地图场景](run/rendering/scenes/MapScene.cpp) |
| 商店 | [交易规则](run/logic/core/model/ShopModel.cpp) | [商品点击](run/interaction/ShopSceneActions.cpp) | [货架绘制](run/rendering/scenes/ShopScene.cpp) |
| 战斗 | [效果实现](battle/logic/src/battle/CombatActions.cpp) | [指针输入](battle/interaction/battle_interaction_input.cpp) | [战场绘制](battle/rendering/battle_renderer.cpp) |

战斗逻辑可以作为独立库构建，源码集中在 [battle/logic/src/battle/](battle/logic/src/battle/)。[内部模型](battle/logic/include/core/model/)、[公共接口](battle/logic/include/spire/battle/)和[数据表](battle/logic/data/)分开维护。[shared/](shared/) 包含网络传输、日志和共享工具。

## 修改约定

- 在对应模块内修改规则、输入或显示。场景的不同方法可能分布在两个目录，例如 ShopScene 的点击和绘制。
- 新代码按 `src/` 下的路径包含头文件，例如 `#include "global/logic/GameSession.h"`。使用 CMake 目标提供的包含目录。旧客户端可额外使用 `compat/include/`。
- 依赖、历史副本和编译结果不放入本目录。构建输出统一写入仓库外或根目录的 `build/`。
- 改动后从仓库根运行 `python -B tests/integration/check_layers.py`，再按[测试说明](../docs/BUILD.md)运行 CTest。
