# 项目文档

[仓库首页](../README.md) · [源码导读](../src/README.md) · [课程项目报告](项目文档.md) · [课程说明](2026年程序设计范式期末项目说明-1.pdf)

| 阅读目的 | 入口 |
| --- | --- |
| 答辩与代码走查 | [九层架构](ARCHITECTURE.md) · [实现说明](IMPLEMENTATION.md) · [类设计](CLASS-MAP.md) · [继承全图](class-map.svg) · [离线索引](class-atlas.html) |
| 小组协作 | [成员分工](team-responsibilities.md) · [集成验收](INTEGRATION-CHECKLIST.md) |
| 战斗开发 | [API](battle-layer-api.md) · [行为指南](battle-layer-behavior-guide.md) · [交互设计](battle-interaction-layer-design.md) · [内容配置](battle-content.md) |
| 单局开发 | [API](run-layer-api.md) · [行为指南](run-layer-behavior-guide.md) |
| 构建和运行 | [构建测试](BUILD.md) · [Win32 验证](QA-WIN32.md) · [桌面端试玩](WIN32-PLAY.md) · [手机端](MOBILE-PLAY.md) · [命令行](CLI.md) |
| 其他资料 | [上游资料](myspire/) · [课程附件](appendices/) |

## 从旧目录迁移

原来的 `battle/`、`global/`、`run/`、`shared/` 和 `application/` 下的正式源码移至 `src/`。旧的 `src/match.hpp` 和 `Classes/` 等转发头改放在 `compat/include/`。跨层测试从 `integration/` 移至 `tests/integration/`，QA 输入测试移至 `tests/qa/`，引擎准备工具移至 `tools/win32/`。

旧的独立战斗集成副本、补丁和重复文档可在 Git 版本 `3fa1588` 中查阅。切换到新目录布局后，请用新的构建目录重新运行 CMake。
