# 任务：为 cocos2d-x 3.17 构建 Windows x64 第三方预编译依赖库

## 背景

当前仓库：`D:\cxsjfs2026_assignment\assignment\slay_the_tower`

- cocos2d-x 3.17 源码位于：`cocos2dx/cocos2d-x`
- 当前 `cocos2dx/cocos2d-x/external` 只有 `config.json`，缺少第三方依赖
- 官方 `v3-deps-142` 的 Windows 桌面预编译库是 x86（Win32）架构，无法用于 x64 链接
- 目标是用 x64 编译 cocos2d-x，并最终链接 x64 的 `battle/integration` 的 `spire_battle.lib` 以及交互层、渲染层代码
- 环境：Windows，Visual Studio 18 2026，MSVC 14.52，CMake 位于：
  `C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`
- Python 3.11 无法运行官方 `download-deps.py`（脚本要求 Python 2）

## 目标

为 cocos2d-x 3.17 准备一套完整的 Windows x64 第三方预编译库，放到 cocos2d-x CMake 能够识别的位置，使以下命令能够成功构建 x64 的 `cocos2d` 目标：

```powershell
$cmake = "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"

& $cmake -S . -B build/cocos2d-x64 `
  -G "Visual Studio 18 2026" -A x64 `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 `
  -DUSE_BULLET=OFF `
  -DUSE_RECAST=OFF `
  -DUSE_CHIPMUNK=OFF `
  -DUSE_BOX2D=OFF `
  -DUSE_WEBP=OFF `
  -DUSE_TIFF=OFF

& $cmake --build build/cocos2d-x64 --config Release --target cocos2d --parallel 8
```

## 实施步骤

### 1. 补齐 external 基础目录和头文件

如果 `cocos2dx/cocos2d-x/external` 下没有依赖目录，下载官方依赖包作为头文件和目录结构参考：

```powershell
$zip = "$env:TEMP\cocos-deps.zip"
Invoke-WebRequest "https://github.com/cocos2d/cocos2d-x-3rd-party-libs-bin/archive/refs/tags/v3-deps-142.zip" -OutFile $zip
Expand-Archive $zip "$env:TEMP\cocos-deps" -Force
$src = Get-ChildItem "$env:TEMP\cocos-deps" -Directory | Select-Object -First 1
Copy-Item "$($src.FullName)\*" "cocos2dx\cocos2d-x\external" -Recurse -Force
```

不要使用 `external/*/prebuilt/win10/x64` 作为桌面 x64 依赖，那是 UWP/WinRT 目标使用的。

### 2. 构建 x64 第三方库

要求：

- 架构：x64
- 配置：Release
- CRT：`/MD`（与 cocos2d-x 的 Release 配置一致）
- 优先静态库；如果只能生成 DLL，同时保留对应的 import `.lib` 和 `.dll`
- 头文件版本必须与库版本匹配；优先参考 `external` 中现有头文件版本选择依赖版本
- 如果新版依赖 API 导致 cocos2d-x 3.17 编译失败，优先降级到兼容版本，不要随意改引擎源码
- 可以使用 vcpkg 获取源码或库（使用 `x64-windows`，不要用 `/MT` 的 `x64-windows-static`），但最终必须整理成 Cocos 期望的目录结构和文件名
- 不要修改 `battle/integration` 的架构，保持 x64 Release

在关闭 `BULLET/RECAST/CHIPMUNK/BOX2D/WEBP/TIFF` 后，需要提供以下 x64 依赖：

- freetype2
- libjpeg
- libpng
- zlib
- curl（启用 OpenSSL）
- OpenSSL（libssl / libcrypto）
- libwebsockets
- sqlite3
- glew
- glfw3
- openal-soft
- mpg123
- ogg / vorbis / vorbisfile

以下依赖由 cocos2d-x CMake 从源码编译，不需要预编译：

- tinyxml2
- unzip
- flatbuffers
- xxhash

### 3. 放置到 Cocos 期望的目录和文件名

`CocosPickLibs.cmake` 按以下目录和库名查找，必须保持名称一致：

```text
external/freetype2/prebuilt/win32/freetype.lib
external/jpeg/prebuilt/win32/libjpeg.lib
external/png/prebuilt/win32/libpng.lib
external/curl/prebuilt/win32/libcurl.lib
external/openssl/prebuilt/win32/libssl.lib
external/openssl/prebuilt/win32/libcrypto.lib
external/websockets/prebuilt/win32/libwebsockets.lib
external/sqlite3/prebuilt/win32/sqlite3.lib
external/glfw3/prebuilt/win32/glfw3.lib

external/win32-specific/gles/prebuilt/win32/glew32.lib
external/win32-specific/OpenalSoft/prebuilt/win32/OpenAL32.lib
external/win32-specific/MP3Decoder/prebuilt/win32/libmpg123.lib
external/win32-specific/OggDecoder/prebuilt/win32/libogg.lib
external/win32-specific/OggDecoder/prebuilt/win32/libvorbis.lib
external/win32-specific/OggDecoder/prebuilt/win32/libvorbisfile.lib
external/win32-specific/zlib/prebuilt/win32/libzlib.lib
```

如果库是动态库，同时把对应 `.dll` 放在同一目录或 cocos2d-x 构建系统能够复制到的位置（例如 `zlib1.dll`、`libcurl.dll` 等）。

注意：`prebuilt/win32` 是 cocos2d-x 对 Windows 桌面平台的目录命名，不代表库必须是 32 位；该目录内必须放 x64 库。

### 4. 验证每个库的架构

对每个生成的 `.lib` 执行：

```powershell
dumpbin /headers <path-to-lib> | findstr /i machine
```

必须显示：

```text
8664 machine (x64)
```

不能出现 `14C machine (x86)`。

### 5. 验证 cocos2d-x x64 构建

如果仓库根目录还没有 CMake 入口，创建一个最小 `CMakeLists.txt`（或使用已有的宿主 CMake）：

```cmake
cmake_minimum_required(VERSION 3.16)
project(SlayTheTower LANGUAGES C CXX)

set(COCOS2DX_ROOT_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cocos2dx/cocos2d-x")
set(CMAKE_MODULE_PATH "${COCOS2DX_ROOT_PATH}/cmake/Modules")

include(CocosBuildSet)
add_subdirectory(${COCOS2DX_ROOT_PATH}/cocos ${ENGINE_BINARY_PATH}/cocos/core)
```

执行前面的 x64 配置和构建命令，确认：

- CMake 配置阶段没有找不到依赖的错误
- `cocos2d` 目标链接成功
- 生成 `build/cocos2d-x64/lib/Release/cocos2d.lib`
- `dumpbin` 检查生成的 `cocos2d.lib` 也是 x64
- 如有必要，用一个小测试目标 `#include "cocos2d.h"` 并链接 `cocos2d` 验证可编译链接

## 验收标准

1. 上述所有必需依赖均存在于 Cocos 期望路径，文件名为 Cocos CMake 期望名称。
2. 所有 `.lib` 经 `dumpbin /headers` 检查均为 `8664 machine (x64)`。
3. 使用 `-A x64 -DCMAKE_BUILD_TYPE=Release` 和关闭可选模块的参数，`cocos2d` 目标构建成功。
4. 没有混用任何官方 x86 预编译库，也没有使用 `win10/x64` UWP 库冒充桌面依赖。
5. `battle/integration` 保持 x64 Release，且最终可以与 `cocos2d` 一起链接。

## 交付物

1. 构建好的 x64 第三方库及正确的 `external` 目录结构。
2. 可重复执行的构建脚本，例如 `cocos2dx/scripts/build_x64_external.ps1`，包含每个依赖的版本、源码来源、CMake 参数和安装/复制步骤。
3. 说明文档，例如 `cocos2dx/README-x64.md`，记录：
   - 每个依赖的版本和来源
   - 使用的编译参数
   - 生成文件清单
   - `dumpbin` 校验结果
   - cocos2d-x x64 构建命令和结果
4. 如果修改了 cocos2d-x 的 CMake 文件或依赖源码，列出修改的文件和原因。

## 禁止事项

- 不要继续使用官方 `external/*/prebuilt/win32` 中的 x86 库进行 x64 链接。
- 不要将 `battle/integration` 改成 Win32 来绕过问题，除非任务明确要求切换为 32 位方案。
- 不要修改交互层、渲染层和战斗逻辑业务代码。
- 不要手工伪造 `.lib` 或从不可信来源复制二进制文件；必须能说明每个库的构建来源。
