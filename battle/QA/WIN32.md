# Win32 交互层验证

在仓库根目录使用 PowerShell 运行。构建使用 Visual Studio 2026 的 MSVC v145 x86 工具链、Windows 10 SDK、Python 3 和 Release 动态运行库。运行测试需要桌面 OpenGL 2.0 环境和 VC++ 2012、2013 的 x86 运行库。

```powershell
python battle/QA/prepare_cocos_win32.py
battle/QA/verify_win32.cmd
build/qa32/Release.win32/interaction_win32.exe
```

第一步将仓库中的 Cocos2d-x 3.17 复制到 `build/qa32`，下载或复用 `deps.zip` 并校验 SHA-256，按引擎配置使用 v3-deps-142，执行 Win32 Release Rebuild。引擎和依赖未改动时可复用产物。`cocos_win32.props` 仅用于旧版引擎和随附第三方工程，列出了兼容性警告排除项。原引擎目录不写入构建产物。

第二步用 C++17、`/MD /O2 /W4 /WX` 编译四个交互层实现和测试。Cocos 头文件按外部头处理。静态库和测试程序均指定 `/machine:x86`，链接器启用 `/WX`。测试链接本目录提供的 `spire_battle.lib` 和第一步生成的 `libcocos2d.lib`。程序通过 `dumpbin` 检查 x86 标记。

第三步短暂打开真实 Cocos 场景，读取 `battle/integration/data`，通过事件分发器及 GLView 注入鼠标、触摸事件。成功时打印 `Win32 Cocos interaction tests passed` 并返回 0。测试中的布局、反馈和单局回调仅用于验证跨层契约。

## 接入

使用 `BattleInteractionLayer::create()` 创建节点，按设计文档在其下挂载按钮和候选节点。渲染层需实现 `setChoiceSelection` 和 `setDragPreview`。所有借用接口在解绑及其清理回调完成前保持有效。结束或放弃时，交互层在通知前断开服务引用，允许单局层在回调内释放服务或绑定下一场战斗。
