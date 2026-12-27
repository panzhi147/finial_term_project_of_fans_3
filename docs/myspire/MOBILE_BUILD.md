# 移动端适配与多平台构建指南

本项目基于 **Cocos2d-x 4.0 + C++17** 构建，已完成 **Windows / Android / iOS / macOS / Linux** 多平台适配，支持 **2-4 人跨平台局域网 / IP 联机**（Windows ↔ Android 可同局域网直接联机）。

---

## 一、触屏与移动端交互适配说明

- **战斗出牌（统一触屏事件）**：
  - **单体指向卡**：按住拖动至敌人/队友松手打出；或点击选中后再点击目标释放；点击空白区域或右上角「取消选择」按钮取消。
  - **自身 / 群体卡**：按住上滑超过手牌区（`y > 235`）直接打出；在移动端首次点击会抬起放大预览卡面文字，再次点击或点击战场空白处即可打出。
  - **防遮挡偏移**：移动端拖拽非指向卡时自动上偏 `44px`，避免手指遮挡卡面。
- **状态查看（替代鼠标悬停）**：
  - 点击己方角色、队友或任意敌人即可弹出/固定状态详情窗（查看已拥有能力牌、意图伤害、增益与减益）；再次点击或点空白处关闭。
- **药水使用**：
  - 点击顶部药水图标查看说明与「使用 / 丢弃」按钮；指向型药水点击「使用」后再点击目标敌人或点「取消选择」。
- **软键盘输入**：
  - `TouchInputField` 在 Android/iOS 上自动使用原生 `ui::EditBox`，点击自定义种子、联机昵称、端口、IP 输入框即可呼出系统软键盘。
- **返回键与界面优化**：
  - 移动端自动隐藏桌面端「全屏/窗口」与 `F11 / F5` 提示，放大顶部「地图 / 牌组 / 暂停」触控热区。
  - Android 实体/手势返回键自动关闭弹窗、打开暂停菜单或从联机大厅返回标题界面。
- **动画跳过**：
  - 卡牌升级/蜕变动画支持任意位置轻触跳过。

---

## 二、Android APK 构建步骤

### 环境要求
- JDK 11 / 17（`JAVA_HOME`）
- Android SDK `platforms;android-33` 与 `build-tools;33.0.2`（`ANDROID_HOME`）
- Android NDK `21.4.7075529`（Cocos2d-x 4.0 推荐 LTS 版本）与 CMake `3.22.1`
- Cocos2d-x 4.0 源码（默认路径 `E:/cocos2d-x-4.0`，可通过环境变量 `COCOS2DX_ROOT_PATH` 指定）

### 一键打包脚本 (Windows PowerShell)
```powershell
powershell -ExecutionPolicy Bypass -File tools/build_android_apk.ps1 `
  -Version "2.0.0" `
  -VersionCode 2 `
  -CocosRoot "E:/cocos2d-x-4.0" `
  -KeystorePath "C:\path\to\release.jks" `
  -KeystorePassword "<password>" `
  -KeyAlias "<alias>" `
  -KeyPassword "<password>"
```
产物输出：`dist/SlayTheSpireCpp-2.0.0-android.apk`（同时包含 `arm64-v8a` 与 `armeabi-v7a` 双架构 `.so`），并自动更新 `dist/SHA256SUMS.txt`。

### Android 联机权限与局域网发现
- `AndroidManifest.xml` 已声明 `INTERNET`、`ACCESS_NETWORK_STATE`、`ACCESS_WIFI_STATE`、`CHANGE_WIFI_MULTICAST_STATE`。
- `AppActivity.java` 在前台自动持有 `WifiManager.MulticastLock`，保障 UDP `27556` 局域网自动发现房间可用。
- `NetUtils::getLocalLanIpv4Addresses()` 在 POSIX/Android 上通过 `getifaddrs` + UDP 路由探测获取真实 Wi-Fi IP，便于房主告知队友直连地址。

---

## 三、iOS / macOS / Linux 构建

### iOS (macOS + Xcode)
```bash
cmake -S . -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS \
  -DCOCOS2DX_ROOT_PATH=/path/to/cocos2d-x-4.0
open build-ios/SlayTheSpireCpp.xcodeproj
```
`proj.ios_mac/ios/Info.plist` 已锁定横屏，并配置 `NSLocalNetworkUsageDescription` 与 `NSBonjourServices` 以支持 iOS 14+ 局域网联机权限弹窗。

### macOS
```bash
cmake -S . -B build-mac -G Xcode -DCOCOS2DX_ROOT_PATH=/path/to/cocos2d-x-4.0
cmake --build build-mac --config Release
```

### Linux
```bash
cmake -S . -B build-linux -DCOCOS2DX_ROOT_PATH=/path/to/cocos2d-x-4.0
cmake --build build-linux --config Release
```

### Windows Release 打包
```powershell
powershell -ExecutionPolicy Bypass -File tools/build_release_installer.ps1 -Version "2.0.0"
```

---

## 四、跨平台联机说明 (PC ↔ 手机)
1. 确保房主与加入者处于同一 Wi-Fi / 局域网（或公网端口映射可达）。
2. 默认 TCP 联机端口 `27555`，UDP 局域网发现端口 `27556`。
3. 如使用 Windows 作为房主，首次启动时请在 Windows Defender 防火墙中允许 `SlayTheSpireCpp.exe` 访问专用网络。
4. 联机大厅支持 **自动扫描局域网房间** 或 **直接输入房主 `IP:端口`** 加入。
5. 所有客户端使用一致的确定性 C++17 核心逻辑与 JSON 数据表，保证跨架构（x86 / ARM64 / ARMv7）状态完全同步。
