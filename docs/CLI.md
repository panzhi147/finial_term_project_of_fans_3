# Win32 文字模式与游戏日志

在 Release 目录打开终端。普通启动仍打开游戏窗口。只有独立参数 `--bycmd` 会在创建 Cocos 应用之前进入文字模式。

```powershell
& .\SpireCampaign.exe --bycmd | Out-Host
```

在 cmd.exe 中也可以运行 `type script.txt | SpireCampaign.exe --bycmd`。脚本使用 UTF-8，每行一条命令。空行刷新状态，输入结束会保存进行中的单人游戏或断开联机，并关闭日志。程序自动切换到 exe 所在目录，读取 Resources/data，与 GUI 共用 %LOCALAPPDATA%\SpireCampaign 下的 save_run.json 和 settings.json。战斗存档沿用原游戏的恢复方式，读档会从战斗入口恢复。

## 单人示例

以下脚本可用于检查存档、战斗和确认流程。新局会覆盖已有单人存档。

```text
new silent 123
blessing 1
map all
map 1
preview 4 e1
play 4 e1
end
title
continue
abandon
n
quit
```

所有列表从 1 开始，操作后请按新列表选取编号。敌人用 e1、e2，队员用 a1、a2，本人标为“（你）”。命令用小写英文，以空格分隔。方括号表示可选参数。

| 阶段 | 命令及示例 |
|---|---|
| 通用 | `help [命令]`、`status`、`wait [秒]`（默认 1，最多 30）、`quit` 或 `exit` |
| 标题 | `new [职业] [种子]`、`continue`、`multiplayer`。职业按 1–4 依次为 ironclad、silent、necrobinder、regent，默认铁甲战士，省略种子时随机生成 |
| 本局 | `deck` 牌组、`party` 队伍、`relics` 遗物、`potions` 药水、`stats` 统计、`seed` 种子。单人 `save` 存档，`title` 保存或断开后回标题，`abandon` 放弃 |
| 涅奥与事件 | `blessing 1`、`event`、`event 2 3`。需选牌时第二个编号取自 deck。升级、蜕变和放弃需输入 y/yes 或 n/no，移除牌直接执行 |
| 地图 | `map` 查看可达节点，`map all` 查看全幕，`map 1` 进入或投票。联机再投同一节点或 `map cancel` 撤票 |
| 战斗 | `hand`、`preview 1 [e1]`、`play 1 [e1]`、`end`。预览可省略目标，出牌按提示指定目标并立即生效。联机重复 end 可取消非强制结束 |
| 选牌效果 | `choice` 查看，`choice 1 3` 替换所选，`choice clear` 清空，`choice confirm` 提交，允许零张时可 `choice skip` |
| 战斗查询 | `piles [draw|discard|exhaust]` 查看牌堆，抽牌堆按服务排序。`battlelog` 查看事件，`summary` 查看摘要 |
| 药水 | `potion 1 [目标]`、`discard-potion 1`。战斗外仅能使用允许的药水 |
| 战利品 | `reward`、`reward gold`、`reward relic`、`reward extra-relic`、`reward potion`、`reward card`、`reward card 1` |
| 商店 | `shop` 查看，`shop card 1`、`shop relic 1`、`shop potion 1` 购买，`shop remove 3` 移除牌组第 3 张 |
| 休息 | `rest`、`rest heal`、`rest smith 2` 后确认升级，联机 `rest mend a2` 治疗存活队友 |
| 宝箱 | `treasure` 查看，单人 `open` 后领取金币与遗物，联机 `treasure relic 1` 选择共享遗物，`reward gold` 领取个人金币 |
| 离开房间 | 完成必要操作后 `continue` 前进或准备，联机 `unready` 取消准备 |
| 结算 | `result`、`title`、单人 `again [职业] [种子]`，默认沿用本局职业 |

## 双人联机示例

两端分别启动程序，按表从上到下操作，等待大厅刷新后再进入下一步。

| 步骤 | 房主 | 队友 |
|---|---|---|
| 进入大厅 | `multiplayer` | `multiplayer` |
| 昵称 | `net name Alice` | `net name Bob` |
| 建房后加入 | `net host 27555 123` | `net join 127.0.0.1:27555`，跨机器时改用房主地址 |
| 两人连接后 | `net enter` | `net status` |
| 选择 | `net hero 1` | `net hero silent` |
| 确认 | `net ready` | `net ready on` |
| 全员准备后 | `net start` | 等待涅奥页面 |
| 祝福与投票 | `blessing 1`，进入地图后 `map 1` | `blessing 1`，进入地图后 `map 1` |

端口默认 27555。中继模式用 `net cloud-host 127.0.0.1:27555 123` 和 `net cloud-join 127.0.0.1:27555 123456`，替换为实际服务器与六位房间号。用 `net ready off` 取消确认，用 `net leave` 离开。提交请求后由房主裁定，等待输入时仍接收快照、拒绝及断开通知。

控制台显示地图、投票、队伍生命与行动状态、敌人意图、公共战斗事件、共享遗物池和各房间的准备情况。只有本人能看到自己的牌与牌堆、能量、金币、药水、遗物、选牌候选、个人奖励和商店，以及个人事件和休息结果。

## 复盘日志

GUI 和文字模式都在 exe 目录创建 `spire-yyyyMMdd-HHmmss-进程号.log`，目录不可写时尝试 %LOCALAPPDATA%\SpireCampaign\logs。UTF-8 文本逐条写入并刷新。仅以下区段边界带本地时间，示例如下。

```text
[2026-12-26 12:00:00] 开始单人游戏（静谧猎手；种子 123）
【查看】查看牌组
[2026-12-26 12:02:00] 中途退出游戏（保存并暂离）

[2026-12-26 12:03:00] 继续游戏（静谧猎手；种子 123）
放弃游戏；
取消放弃游戏；
```

联机以“开始N人联机游戏”开段。胜利、死亡或确认放弃后，“游戏结束”列出进度、每人的生命、金币、牌组与遗物数量，以及击杀、精英、累计伤害和种子。返回标题和结算只结束区段，之后的游戏在同一文件追加，进程退出才释放文件。

日志包含全体玩家的私有状态。分享前请注意其中的昵称和隐藏信息。联机快照中的 stateVersion、appliedActor、appliedReqId 可用于对应房主裁定，详细状态和事件采用游戏已有的序列化字段。其他玩家未提交的本地选择不会通过网络传播。查看、取消、操作失败均不带时间戳，日志不标记输入设备。
