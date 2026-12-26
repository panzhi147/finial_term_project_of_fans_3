# 渲染层 Win32 联调

NineLayers-241-Parts 的渲染源文件位于 battle/rendering、run/rendering 和 global/rendering。请在九层整合工程中编译，使用工程根目录和战斗逻辑 include 作为头文件搜索路径，保留 application 和 shared 依赖。

## 旧版 SpireCamp 联调入口

以下步骤只回归旧版，读取本地 SpireCamp/Source/render，不验证九层版本。

使用 MSVC、C++17、Cocos2d-x 3.17 和 **Win32（x86）Release**。战斗静态库从源码编译，引擎导入库与运行时 DLL 也需要使用 x86 版本。

在分支根目录运行以下命令，将示例路径替换为本地整合工程的 Source 目录。

```powershell
cmake -S integration -B ../build-render32 -A Win32 -DSPIRE_SOURCE="D:/SpireCamp/Source"
cmake --build ../build-render32 --config Release --parallel 4
Set-Location ../build-render32/Game
./Spire.exe --test
```

本分支保留 Resources 和旧版联调入口。SPIRE_SOURCE 下需有 battle（含 CMakeLists.txt）、run、interaction 与 sdk。同级 Game 目录提供 data 和运行时 DLL。使用战斗层 bfdaec6、单局层 2596226 的整合目录及本地 QA 交互接口。联调入口自行处理桌面输入，避免同时注册两套监听。可选音乐和选牌音效缺失时保持静音。

自测结果见 Game/spire-test.log。百科按卡牌、遗物定义生成，每页七行。测试检查所有页面的实际文本、药水与遗物说明以及缺失翻译时的显示。事件面板只读取 EventDef，自测单独遍历事件目录，正式路线由单局层提供。
