#include "application/cli/Console.h"
#include <algorithm>
#include <sstream>

namespace spire::cli {
namespace {
const CoopMemberSlot* localMember(const LobbyState& state, PlayerId id) {
    for (const auto& member : state.members)
        if (member.playerId == id) return &member;
    return nullptr;
}

std::string roomText(const LobbyState& state, PlayerId local, int port) {
    std::ostringstream out;
    out << "阶段：";
    switch (state.phase) {
    case LobbyPhase::WaitingRoom: out << "等待"; break;
    case LobbyPhase::CharacterSelect: out << "选角"; break;
    case LobbyPhase::InGame: out << "进行中"; break;
    default: out << "未连接"; break;
    }
    out << "；房间号：" << (state.roomCode.empty() ? "无（局域网）" : state.roomCode)
        << "；端口：" << port << "；种子：" << state.seed;
    int index = 0;
    for (const auto& member : state.members) {
        out << "\na" << ++index << " " << member.displayName
            << (member.playerId == local ? "（你）" : "") << " " << heroName(member.heroClass)
            << (member.connected ? " 已连接" : " 已断开")
            << (member.ready ? " 已准备" : " 未准备");
    }
    return out.str();
}

bool updateLobby(Console& console, const LobbyState& state) {
    auto text = roomText(state, console.netTransport()->localPlayerId(), console.port);
    if (console.lobbyState == text) return false;
    console.lobbyState = text;
    std::replace(text.begin(), text.end(), '\n', ' ');
    journal::write("【联机】" + text);
    return true;
}

void returnToTitle(Console& console) {
    console.inLobby = false;
    console.lobbyState.clear();
    console.port = kDefaultMultiplayerPort;
    console.pending.clear();
    console.question.clear();
    console.apply = {};
    console.selected.clear();
}
} // namespace

void Console::showLobby() {
    std::cout << "【联机大厅】" << std::endl;
    if (!netTransport_) {
        std::cout << "阶段：等待建房或加入；房间号：无；默认端口：" << kDefaultMultiplayerPort
                  << "；种子：未设置；本地昵称：" << (nickname.empty() ? "Host（房主）/ Player（加入）" : nickname)
                  << std::endl
                  << "net name <昵称> | net host [端口] [种子] | net join <IP[:端口]>" << std::endl
                  << "net cloud-host [服务器[:端口]] [种子] | net cloud-join <服务器[:端口]> <房间号>"
                  << std::endl;
    } else {
        const auto state = netTransport_->lobbyState();
        const bool host = netTransport_->mode() == SessionMode::CoopHost;
        const auto* me = localMember(state, netTransport_->localPlayerId());
        updateLobby(*this, state);
        std::cout << lobbyState << std::endl << "本地昵称：" << (me ? me->displayName : nickname)
                  << (host ? "（房主）" : "（客户端）") << std::endl;
        if (state.phase == LobbyPhase::WaitingRoom) {
            std::cout << (host ? "net enter（至少两人连接后进入选角）" : "等待房主进入选角。") << std::endl;
        } else if (state.phase == LobbyPhase::CharacterSelect) {
            if (me && me->ready) {
                std::cout << "net ready off（取消确认后可重新选角）" << std::endl;
            } else {
                std::cout << "net hero <职业>（1 ironclad / 2 silent / 3 necrobinder / 4 regent）"
                          << " | net ready [on]（确认角色）" << std::endl;
            }
            if (host) std::cout << "net start（全员准备后开始）" << std::endl;
        }
    }
    std::cout << "net status | net leave | wait [秒] | help | quit" << std::endl;
}

void Console::lobby(const Args& args) {
    if (args.size() < 2 || args[0] != "net") throw std::runtime_error("请指定 net 子命令");
    const auto& action = args[1];
    const auto count = args.size();
    if (!inLobby && !isMultiplayerActive()) throw std::runtime_error("请先进入联机大厅");
    if (action == "leave") {
        if (count != 2) throw std::runtime_error("用法：net leave");
        const bool playing = isMultiplayerActive();
        const std::string message = !netTransport_ ? "退出联机大厅" :
            netTransport_->mode() == SessionMode::CoopHost ? "解散房间" : "离开房间";
        endNetworkSession();
        returnToTitle(*this);
        journal::write("【联机】" + message);
        if (playing) journal::leave("联机离开");
        std::cout << "已" << message << "，返回标题。" << std::endl;
        return;
    }
    if (action == "status") {
        if (count != 2) throw std::runtime_error("用法：net status");
        journal::view("查看联机大厅");
        if (!inLobby) showLobby(); // 主循环在大厅内会自动显示状态。
        return;
    }
    if (!inLobby) throw std::runtime_error("游戏已开始，仅可使用 net status 或 net leave");
    if (action == "name") {
        if (count != 3 || args[2].empty()) throw std::runtime_error("用法：net name <昵称>");
        if (netTransport_) throw std::runtime_error("请在创建或加入房间前设置昵称");
        nickname = args[2];
        journal::write("【联机】设置昵称：" + nickname);
        std::cout << "本地昵称已设为 " << nickname << std::endl;
        return;
    }

    const bool cloud = action == "cloud-host" || action == "cloud-join";
    const bool hosting = action == "host" || action == "cloud-host";
    if (hosting || action == "join" || action == "cloud-join") {
        if (netTransport_) throw std::runtime_error("已经在房间中");
        if (hosting && count > 4) throw std::runtime_error(cloud ?
            "用法：net cloud-host [服务器[:端口]] [种子]" : "用法：net host [端口] [种子]");
        if (action == "join" && count != 3) throw std::runtime_error("用法：net join <IP[:端口]>");
        if (action == "cloud-join" && (count != 4 || args[3].size() != 6 ||
            args[3].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != std::string::npos))
            throw std::runtime_error("用法：net cloud-join <服务器[:端口]> <6位房间号>");

        std::string host = "127.0.0.1";
        std::uint16_t tcp = kDefaultMultiplayerPort;
        if (count >= 3) {
            if (action == "host") tcp = static_cast<std::uint16_t>(number(args[2], 65535));
            else if (!NetUtils::parseHostPort(args[2], host, tcp))
                throw std::runtime_error("地址格式无效，示例：127.0.0.1:27555");
        }
        const std::string name = nickname.empty() ? (hosting ? "Host" : "Player") : nickname;
        auto net = std::make_shared<NetMultiplayerTransport>();
        std::string error;
        bool ok;
        if (hosting) {
            const auto value = count == 4 ? seed(args[3]) : seed();
            const auto roomName = name + " 的尖塔房间";
            ok = cloud ? net->createCloudRoom(host, tcp, name, roomName, value, true, &error)
                       : net->startHost(name, roomName, tcp, value, kDefaultLanDiscoveryPort, &error);
        } else {
            ok = cloud ? net->joinCloudRoom(host, tcp, args[3], name, &error)
                       : net->connectToHost(host, tcp, name, &error);
        }
        if (!ok) throw std::runtime_error((hosting ? "创建房间失败：" : "加入房间失败：") + error);
        setNetTransport(net);
        port = net->boundPort();
        lobbyState.clear();
        std::string message = hosting ? "创建房间：" : "加入房间：";
        message += hosting && !cloud ? "端口 " : host + ":";
        message += std::to_string(port);
        if (cloud) message += "；房间号 " + net->roomCode();
        journal::write("【联机】" + message);
        std::cout << "已" << message << std::endl;
        return;
    }

    if (!netTransport_) throw std::runtime_error("请先创建或加入房间");
    auto& net = *netTransport_;
    const bool host = net.mode() == SessionMode::CoopHost;
    if (action == "enter" || action == "start") {
        if (count != 2) throw std::runtime_error("用法：net " + action);
        if (!host) throw std::runtime_error("仅房主可执行此操作");
        if (action == "enter") {
            if (!net.hostEnterCharacterSelect()) throw std::runtime_error("须在等待阶段且至少两人已连接才能进入选角");
            journal::write("【联机】请求进入选角");
            std::cout << "已请求进入选角。" << std::endl;
        } else {
            if (!net.hostStartGame()) throw std::runtime_error("须在选角阶段且至少两人连接、全员确认角色才能开始");
            std::cout << "已请求开始游戏。" << std::endl;
        }
        return;
    }
    if (action != "hero" && action != "ready") throw std::runtime_error("未知的联机命令");
    const auto state = net.lobbyState();
    const auto* me = localMember(state, net.localPlayerId());
    if (state.phase != LobbyPhase::CharacterSelect || !me || !me->connected)
        throw std::runtime_error("仅可在选角阶段选择或确认角色");
    std::string message;
    if (action == "hero") {
        if (count != 3) throw std::runtime_error("用法：net hero <职业>");
        const auto cls = hero(args[2]);
        if (!net.setLocalHero(cls)) throw std::runtime_error("选择角色失败，请先用 net ready off 取消确认");
        message = "选择角色：" + heroName(cls);
    } else {
        if (count > 3 || (count == 3 && args[2] != "on" && args[2] != "off"))
            throw std::runtime_error("用法：net ready [on|off]");
        const bool ready = count == 2 || args[2] == "on";
        if (!net.setLocalReady(ready)) throw std::runtime_error("无法更改准备状态");
        message = (ready ? "确认角色：" : "取消确认角色：") + heroName(me->heroClass);
    }
    journal::write(message + "；");
    std::cout << message << (host && !net.isCloudRelay() ? "。" : "，已提交，等待房主确认...") << std::endl;
}

void Console::poll() {
    if (!netTransport_) return;
    const bool connected = netTransport_->isConnected();
    bool refresh = connected && updateLobby(*this, netTransport_->lobbyState());
    StartRunPayload start;
    if (connected && inLobby && netTransport_->consumeStartRun(start) && start.valid) {
        journal::write("【联机】开始游戏");
        beginNetworkSession(start.seed, start.members);
        inLobby = false;
        refresh = true;
        std::cout << "【联机】游戏开始，种子：" << start.seed << std::endl;
    } else if (refresh) {
        std::cout << "【联机】大厅状态已更新。" << std::endl;
        if (!inLobby) std::cout << lobbyState << std::endl;
    }

    // 最后一批快照可能和断开通知同时到达，先让 changed() 消费战斗事件。
    if (isMultiplayerActive() && (connected || netTransport_->mode() == SessionMode::CoopClient)) {
        const auto before = coopNoticeSeq();
        if (processNetworkCommands()) {
            std::cout << "【联机】已同步状态，版本 " << run_.stateVersion() << std::endl;
            refresh = true;
        }
        if (before != coopNoticeSeq()) {
            std::cout << "【联机】操作被拒绝：" << coopNoticeText() << std::endl;
            refresh = true;
        }
    }
    if (refresh || hasPendingCoopVisualEvents()) {
        changed();
        status();
    }
    if (!connected) {
        const auto reason = netTransport_->disconnectReason();
        const auto message = reason.empty() ? std::string("连接断开") : "连接断开：" + reason;
        const bool playing = isMultiplayerActive();
        endNetworkSession();
        returnToTitle(*this);
        journal::write("【联机】" + message);
        if (playing) journal::leave(message);
        std::cout << "【联机】" << message << "，已返回标题。" << std::endl;
        changed();
        status();
    }
}
} // namespace spire::cli
