# 第三方依赖

- [cocos2d-x-3.17/](cocos2d-x-3.17/) 为随仓库保存的桌面引擎源码，保留原有许可与示例。Win32 构建使用准备好的 SDK，详见[构建说明](../docs/BUILD.md)。
- [rapidjson/include/json/](rapidjson/include/json/) 为独立战斗库使用的 RapidJSON 头文件子集，保留[许可证](rapidjson/include/json/LICENSE.txt)。完整客户端优先使用 SDK 的 external 头文件。
- Android 使用外部 Cocos2d-x 4.0，由 `COCOS2DX_ROOT_PATH` 指定。

团队维护的游戏源码见 [src/](../src/)。依赖库自带的示例和测试不属于游戏实现。
