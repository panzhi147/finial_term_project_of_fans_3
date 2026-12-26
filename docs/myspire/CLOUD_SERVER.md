# MySpire 独立云端联机服务端部署与运维指南

`server/spire_cloud_server.py` 是零第三方依赖的 Python 3 `asyncio` 多房间中继服务器，与客户端现有 TCP 帧协议（4 字节大端长度头 + UTF-8 JSON，最大 1 MiB）完全兼容。

## 1. 端口说明

| 端口 | 协议 | 用途 |
| --- | --- | --- |
| `27555` | TCP | 联机游戏房间创建、加入、选角同步与指令中继 |
| `27557` | TCP (HTTP) | 健康检查接口（`GET /health` 或 `GET /`） |

> 默认云服务器地址：`47.111.227.221:27555`（可在游戏内联机大厅修改，自动保存到 `settings.json`）。

## 2. 阿里云 ECS 安全组配置

部署完成后，请在阿里云控制台 → **云服务器 ECS** → **安全组** → **入方向** 添加以下规则：

- 协议类型：`TCP`，端口范围：`27555/27555`，授权对象：`0.0.0.0/0`
- 协议类型：`TCP`，端口范围：`27557/27557`，授权对象：`0.0.0.0/0`

## 3. 一键部署（Ubuntu / Debian）

```bash
git clone --filter=blob:none --no-checkout https://github.com/xmycc/MySpire.git /opt/myspire
cd /opt/myspire
git sparse-checkout set server
git checkout main
bash /opt/myspire/server/deploy_linux.sh
```

脚本会自动完成：
1. 安装文件至 `/opt/myspire/server/`
2. 安装并启用 `systemd` 服务 `/etc/systemd/system/spire-server.service`
3. 若检测到 `ufw` 处于启用状态，自动放行 `27555/tcp` 与 `27557/tcp`
4. 输出服务状态、监听端口与本机 `/health` 检查结果

## 4. 常用运维命令

```bash
# 查看状态
sudo systemctl status spire-server

# 实时查看日志
sudo journalctl -u spire-server -f

# 重启 / 停止
sudo systemctl restart spire-server
sudo systemctl stop spire-server

# 健康检查
curl http://127.0.0.1:27557/health
```

## 5. 线协议摘要

- 帧格式：`[uint32 BE length][UTF-8 JSON]`
- 大厅查询：`list_rooms` → `room_list`（返回公开等待中的房间列表）
- 创建房间：`create_room` (`name`, `roomName`, `seed`, `isPublic`) → `welcome`（含 6 位 `roomCode`、`isHost: true`、`lobby`）
- 加入房间：`join_room` (`roomCode`, `name`) → `welcome`（并向房间广播 `lobby_state`）
- 房主控制：`host_enter_char_select`（需 >1 人）、`host_return_waiting`、`host_set_seed`、`host_start_game`（需 ≥2 人且全部 `ready=true`）
- 成员操作：`select_hero` (`0..3`，仅未确认时)、`set_ready` (`bool`)
- 对局同步：`game_cmd`（服务端强制覆盖 `actor` 并分配递增 `seq`，广播给**包括发送者在内的所有成员**）、`checksum`（不一致时广播 `checksum_mismatch`）
- 心跳与断开：`ping` → `pong`；大厅房主离开广播 `room_closed` 并解散房间；对局中断线标记 `connected=false`，全员断线后自动回收房间。

## 6. 本地自测

```bash
python server/test_cloud_server.py
```
