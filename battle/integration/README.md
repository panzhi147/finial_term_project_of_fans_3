# 战斗逻辑层

独立的 C++17 静态库。单局层传入队伍快照和配置，交互层提交操作，渲染层消费事件。项目不依赖 Cocos2d-x 的场景、窗口或网络。实际游戏接入时使用 `spire_battle` 目标和 `spire::battle` 命名空间。

## 从这里开始

| 我需要做什么 | 入口 |
| --- | --- |
| 创建一场战斗，查询或调用接口 | [战斗层 API 参考](../../battle-layer-api.md) |
| 连接单局、交互和渲染模块 | [战斗层行为指南](../../battle-layer-behavior-guide.md) |
| 添加角色、卡牌、怪物、遭遇、事件或模组 | [内容配置和扩展](../../battle-content.md) |

## 构建

进入本模块目录（`battle/logic` 或 `battle/integration`）后执行以下命令。使用 CMake 3.16 或更高版本及 C++17 编译器。Windows 推荐在 Visual Studio 的开发者 PowerShell 中运行。

```powershell
cmake -S . -B build/local
cmake --build build/local --config Release --parallel 4
```

## 连接游戏工程

联调时统一使用本模块的 `include/spire/battle/` 头文件。检查宿主工程的包含路径，移除指向旧版战斗头文件的配置。同一个游戏目标只链接一套战斗实现。

以下示例假设宿主的 `CMakeLists.txt` 位于仓库根目录。将本目录作为子目录加入宿主项目，在创建游戏目标后链接静态库。`MyGame` 替换为宿主目标名。

```cmake
add_subdirectory(battle/logic)
target_link_libraries(MyGame PRIVATE spire_battle)
```

下文路径均相对于本模块目录。宿主复制 `data/` 到发布资源目录，把该目录的真实文件系统路径传给 `ContentLoader`。读取压缩包内资源时，宿主需提供可访问的文件目录。本模块不包含测试与验收目录，内容扩展由宿主按需提供。

## 源码边界

- `include/spire/battle/` 保存跨层声明。`src/battle/battle_service.cpp` 处理查询、校验、提交和状态转换，`battle_events.cpp` 负责表现事件与结算。
- `src/battle/CombatEngine.cpp`、`CombatActions.cpp`、`MonsterAI.cpp` 与 `include/core/` 下的组件来自团队提供的 `testspire2` 版本 `42e27fd`。保留行动队列、独立随机流、怪物 AI、状态和遗物规则。只抽取战斗需要的多人同步和药水能力，没有引入原工程的存档、界面或地图控制器。
- `ContentDatabase.cpp`、`content_loader.cpp` 和 `registry_bridge.cpp` 分别处理原生表、对外目录和内存定义适配。内置 RapidJSON 头来自 Cocos2d-x 4.0 的 `external/json`，许可见 [LICENSE.txt](include/json/LICENSE.txt)。为兼容 GCC 16，禁用了一个给只读成员赋值的私有赋值运算符。
- 程序不读取其他游戏工程，也不需要旧战斗实现。菜单、地图、剧情选项执行、奖励发放、网络传输、动画和美术资源由对应模块处理。

## 两种编号

`strike_r` 是内容编辑时的字符串 ID，数字 `CardId` 对应表中的 `apiId`。一张定义可以实例化多次。玩家打出哪一张牌由 `actor` 和 `uid` 共同指定。药水使用 `actor` 和槽位下标。战斗中生成的怪物编号始终从 `view().enemies` 获取。
