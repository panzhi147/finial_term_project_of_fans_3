# 战斗逻辑层对外接口测试

这个程序把自己当成交互层、渲染层和单局层，直接调用工程里的 C++ `BattleService`。每次从指定的战前快照开始，提交真实请求，再核对返回值、视图、牌堆、事件和结算。运行过程不需要启动 Cocos2d-x。

测试器随战斗工程存放。默认从本目录的上一级查找 `include`、`src/battle`、`data` 和 `mods`。另一套工程可用 `--root` 指定。保留原有 60 项接口用例，新增 4 项区间选择用例，共 64 项。

## 第一次运行

1. 确认当前战斗工程在 `src\battle\logic`，其中有 `include\spire\battle\battle_service_api.hpp`、`src\battle`、`data` 和 `mods`。换了位置时按下节指定目录。
2. 在资源管理器中双击 [run.cmd](run.cmd)。首次运行需要编译。程序使用 Python 3.9 或更新版本，以及支持 C++17 的 `g++`。两者需要能在终端中直接运行，无须安装 Python 第三方包。
3. 浏览器会打开本机生成的报告 `reports/index.html`。若浏览器没有弹出，手动打开该文件，核对右上角的生成时间。编译失败时旧报告会保留，详情见 `build\compile.log`。
4. 先搜索 `ACT03` 看一个完整场景。敌人有 12 点生命和 3 点格挡，攻击造成 8 点伤害。它应先抵消 3 点，再扣 5 点生命，剩下 7 点。检查表还会核对角色能量、手牌和弃牌堆。
5. 若有失败项，点击“不符合”，选一个用例。先看第一处差异，再看上方的排查提示。表里的文件和行号指向测试断言，表示在哪里发现差异。修复战斗工程后，点击“复制命令”，粘贴到 PowerShell 回车，单独验证该场景。最后再双击 `run.cmd` 跑一遍全量。

> **如何理解一次失败**　假设 `COST03` 显示预期剩余能量为 1，实际为 2。角色原有 3 点能量，牌的基础费用为 1，实例的 `costDelta` 额外加 1。此时应扣 2 点。可以先查实际扣费路径，再用 `COST02` 和 `COST04` 检查显示与合法性判断是否采用同一费用。

## 在 PowerShell 中运行

从仓库根目录进入测试目录后，按需选择命令。带 `--open` 会自动打开报告。

```powershell
Set-Location .\battle\logic\battle-tests
python run_tests.py --open
python run_tests.py --list
python run_tests.py --case ACT03 --open
python run_tests.py --case PILE --seed 2026 --open
python run_tests.py --root "D:\Team\finial_term_project_of_fans_3\battle\logic" --rebuild
```

- `--root` 指向战斗工程根目录。也可先设置 `$env:SPIRE_ROOT = 'D:\Team\finial_term_project_of_fans_3\battle\logic'`。命令行参数优先。
- `--case` 按编号前缀匹配，忽略大小写。`--seed` 设置随机种子，默认 42。重演需要相同的工程、数据、种子和输入。
- 程序编译本目录与工程 `src/battle` 下的 `.cpp`。修改源码、头文件或路径后自动重编。更换工具链时可加 `--rebuild`。工程数据在每次启动时读取。
- 全量输出为 `reports/index.html`、`reports/results.json`。带 `--case` 的最近一次复测写入 `reports/filtered.html`、`reports/filtered.json`，保留全量报告。
- HTML 已内嵌检查数据，可离线查看。分享报告前留意其中的本地路径。提交测试源码时，保留 `report.html.in`，构建产物与本地报告已在 `.gitignore` 内排除。

## 结果判定

一个场景包含多个检查点。遇到首个差异就停止该场景，避免用错误的初始结果继续推断。后续场景使用独立进程，单个场景超过 5 秒会终止并记录。统计按场景计数，同一个实现缺口可能导致多项失败。

| 报告状态 | 含义 | 建议 |
| --- | --- | --- |
| 通过 | 该用例的全部检查点均与预期一致 | 结合具体输入判断已验证范围 |
| 不符合 | 实际值与约定的预期值有差异 | 对照断言、工程数据和接口约定，复测首个差异 |
| 未验证 | 当前输入不能构造所需的战斗状态 | 补齐触发条件后重跑 |
| 运行异常 | 进程异常退出、超时或缺少有效结果 | 先检查退出信息和最后完成的步骤 |

可用 PowerShell 的 `$LASTEXITCODE` 获取结果。全部通过返回 `0`，有不符合项返回 `1`，编译、参数、环境或运行异常返回 `2`，仅有未验证项和通过项且至少一项未验证时返回 `3`。多种情况并存时优先级为 `2 > 1 > 3 > 0`。`--list` 成功只说明用例清单可读。

## 覆盖范围

验收依据为工程中的 `battle_service_api.hpp`、`battle_layer_api.hpp`、[战斗层 API 参考](../../../../docs/battle-layer-api.md) 和 [战斗层行为指南](../../../../docs/battle-layer-behavior-guide.md) 第 10 节。编译时核对 14 个公开方法的签名和禁止拷贝约定。运行时检查以下行为。

| 用例组 | 主要接口 | 核对内容 |
| --- | --- | --- |
| OPEN | `run`、`status`、`view`、`finished` | 构造后可操作、等待时不推进、遗物、实际数据表开战 |
| ACT、REJ | `options`、`checkCard`、`check`、`submit` | 拿起与指向、出牌、重复输入、错误原因、拒绝时状态与未取事件 |
| COST | `view`、`options`、`checkCard`、`submit` | 升级费用回退、临时改费、实际扣费和升级效果 |
| TEAM | `options`、`check`、`submit` | 分别结束行动、资源隔离、倒地角色、友方目标 |
| PILE | `pile`、`view`、`pollEvents` | 浏览顺序、实例信息、无效输入、副本独立性、重洗、查询无副作用 |
| POT | `checkPotion`、`options`、`submit`、`outcome` | 同种药水按槽位区分、拒绝原因、消耗与回写 |
| CHOICE | `pendingChoice`、`submitChoice` | 无请求拒绝、区间多选与零选、实例覆盖、候选不足、错误答案保留提示、有效答案只恢复一次 |
| EVENT | `pollEvents` | 事件读取后清空、出牌与伤害、弃牌重洗、状态、回合与结束 |
| END、REPLAY | `finished`、`outcome`、`run` | 胜负、统计和生命回写、放弃后重开、同种子逐步重演 |

### 测试条件和边界

- [fixture.hpp](fixture.hpp) 集中定义测试数据。默认角色 11 有 20 点生命和五张牌。`301` 与 `302` 是同一定义的两个不同实例。敌人编号从本次视图取得。`ACT03` 先让敌人正常获得 3 点格挡，第二轮先用 2 点能量再攻击，从而构造[团队验收 A03](../../../../docs/team-responsibilities.md)的计算条件。
- 内存定义的标签 1 至 4 依次为伤害、格挡、施加状态和抽牌。它们会转换成 `CombatEngine` 的行动。真实内容根据 JSON 定义与原生行为分派。
- `OPEN04` 使用 `ironclad` 预设与遭遇 1。`PILE07` 从 [验收扩展](../mods/contract.json) 读取能消耗自身的牌，按正常操作打出两张。缺少扩展时记为未验证。

- `CHOICE02` 尝试打出 `card.survivor.name`，要求进入单选弃牌流程。未能进入待选择状态时，报告会写明未验证。普通输入阶段拒绝选择答案由 `CHOICE01` 独立检查。
- `CHOICE03` 至 `CHOICE06` 覆盖区间两端与中间值、错误数量、重复编号、空答案、同名卡牌实例隔离、上限收窄和自动处理。在测试目录执行 `python run_tests.py --case CHOICE` 即可单独检查选择相关接口。
- 只验证公开调用能观察到的行为。无法据此证明所有卡牌组合、禁打规则、连续选择、跨版本重演、动画、网络同步或单局实际发奖均正确。接口筛选按用例涉及的主要调用归类，不能作为代码覆盖率。

## 独立的内容集成测试

按[战斗模块构建步骤](../README.md)运行 CTest，额外执行 `native_integration`。它检查全部预设与遭遇能否开战、原生怪物能否行动、卡牌基础及升级形态的调用、第二名队员触发选择、最后一击的持久奖励、目标预览、连续选牌、升级范围、旧版定量配置，以及模组与错误引用的处理。测试中的扩展文件写入构建目录。它与上面 64 个场景分开计数。

## 新增一个用例

在 [actions.cpp](actions.cpp)、[party_and_piles.cpp](party_and_piles.cpp) 或 [events_and_outcome.cpp](events_and_outcome.cpp) 的 `namespace test` 内增加唯一编号。下面的例子先通过公开视图查到敌人，再用一张攻击牌检查生命变化。

```cpp
TEST(DEMO01, "攻击一次后敌人剩 4 点生命", "submit view", "检查一次攻击是否只结算一次。") {
    Fixture f;
    auto s = f.open();
    const auto target = enemy(s).id;
    RESULT("提交攻击", R::None, s.submit(play(301, target)));
    EQ("受击后生命", 4, enemy(s).hp);
}
```

`RESULT` 同时核对受理标记与原因。`EQ` 的参数依次为检查项、预期值、实际值。提交后重新读取视图，避免继续使用旧引用。保存后执行 `python run_tests.py --case DEMO01`，无需手动维护用例列表。
