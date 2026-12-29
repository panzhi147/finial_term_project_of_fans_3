# Win32 交互层验证

[根工程](../README.md) 选用 [src/battle/interaction](../src/battle/interaction/) 下的 QA 交互实现。[验证脚本](../tools/win32/)和[测试源码](../tests/qa/)分别维护。客户端、QA 输入测试和窗口流程测试都链接同一个 `campaign_ui`，使用同一份从源码生成的战斗静态库。

## 运行

先按根目录说明设置 `COCOS317_STAGE`。在已配置 CMake、Visual Studio 2026 和 Python 3 的开发者 PowerShell 中运行下列命令。

```powershell
.\tools\win32\verify_win32.cmd
```

脚本默认使用 `build/campaign317`。可用 `SPIRE_BUILD_DIR` 指定独立构建目录。运行 `qa_input` 和 `campaign_win32` 时会创建真实 Cocos2d-x 窗口。后者在可执行文件目录的 `qa-profile` 读写测试存档。设置 `SPIRE_QA_CAPTURE=1` 可同时保存检查截图。测试文件夹不要用于存放个人存档。

## 接入约定

- 通过 `BattleInteractionLayer::create()` 创建节点，将渲染器、服务和场景回调交给 `bind`。节点在模式切换和场景退出时清理交互状态。释放服务之前调用 `unbind`。
- 由 `IBattleLayoutQuery::hitPile` 命中牌堆，交互层调用服务的 `pile` 查询，只把只读副本传给 `presentPile`。空堆由渲染器提示。`deckClick` 处理排序和升级预览。
- `setChoiceSelection` 同步本次请求的高亮，确认按钮按闭区间判断。选牌和拖牌共用真实战斗服务。查看地图通过 `onRouteRequested` 进入只读预览。
- 宿主在播放动画或打开覆盖层时调用 `setInputSuspended(true)`，恢复时传 `false`。暂停会清理触点、鼠标按下状态和拖牌过程，保留已打开的选择窗口。
- 交互层只发出战斗结束通知。宿主等动画结束后解绑，再交给单局层结算。事件只由 `Playback` 轮询。

联机窗口用例使用同一场景和模拟命令发送器。运行完整 CTest 还会执行联机战斗服务、快照同步和本机网络测试。
