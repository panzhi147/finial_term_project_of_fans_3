#include "shared/EventLog.h"
#include "global/rendering/scenes/MultiplayerLobbyScene.h"
#include "core/generic/Random.h"
#include "application/scenes/SceneNavigator.h"
#include "global/rendering/ui/SpriteAnimator.h"
#include "global/interaction/ui/TouchInputField.h"
#include "global/rendering/ui/UiTheme.h"
#include <cctype>
#include <chrono>
#include <sstream>
#include <thread>

USING_NS_CC;

namespace spire {

void MultiplayerLobbyScene::leaveLobbyToEntry(const std::string& reason) {
    journal::write("【联机】" + (reason.empty() ? std::string("退出房间") : reason));
    if (net_) {
        net_->shutdown();
        net_.reset();
    }
    SceneNavigator::instance().setNetTransport(nullptr);
    scanner_.start(kDefaultLanDiscoveryPort);
    lastLobbySig_.clear();
    renderedPhase_ = LobbyPhase::Disconnected;
    if (!reason.empty()) {
        setStatus(reason, true);
    } else {
        setStatus("已退出房间。", false);
    }
    rebuildCurrentView();
    if (cloudTab_) {
        requestCloudRoomsRefresh();
    }
}

void MultiplayerLobbyScene::update(float dt) {
    if (SceneNavigator::instance().isSceneTransitioning()) return;
    if (net_) {
        if (!net_->isConnected()) {
            const std::string reason = net_->disconnectReason().empty() ? "连接已断开" : net_->disconnectReason();
            leaveLobbyToEntry(reason);
            return;
        }
        StartRunPayload sp;
        if (net_->consumeStartRun(sp) && sp.valid) {
            journal::write("【联机】开始游戏");
            scanner_.stop();
            SceneNavigator::instance().setNetTransport(net_);
            SceneNavigator::instance().startCoopRunFromNetwork(sp.seed, sp.members);
            return;
        }
        const LobbyState st = net_->lobbyState();
        const std::string sig = buildLobbySignature(st);
        if (sig != lastLobbySig_ || st.phase != renderedPhase_) {
            lastLobbySig_ = sig;
            rebuildCurrentView();
        }
    } else {
        if (cloudTab_) {
            bool updated = false;
            {
                std::lock_guard<std::mutex> lk(cloudFetch_->mutex);
                if (cloudFetch_->hasResult) {
                    cloudFetch_->hasResult = false;
                    if (cloudFetch_->ok) {
                        cachedCloudRooms_ = cloudFetch_->rooms;
                        cloudRoomsHint_ = cachedCloudRooms_.empty()
                                              ? "当前云服务器暂无公开等待中的房间\n\n点击左侧「创建云端房间」生成 6 位房间号，\n分享给好友即可远程联机！"
                                              : "";
                    } else {
                        cachedCloudRooms_.clear();
                        cloudRoomsHint_ = "无法获取云端房间列表：\n" + cloudFetch_->error;
                    }
                    updated = true;
                }
            }
            if (updated) {
                refreshCloudListUI();
            }
        } else {
            bool scanUpdated = false;
            {
                std::lock_guard<std::mutex> lk(lanScan_->mutex);
                if (lanScan_->hasResult) {
                    lanScan_->hasResult = false;
                    lanScanning_ = false;
                    scanner_.mergeScannedRooms(lanScan_->rooms, 20000);
                    scanUpdated = true;
                }
            }
            if (scanUpdated) {
                lastLanSig_.clear();
                refreshLanList();
            }
            lanRefreshTimer_ += dt;
            if (lanRefreshTimer_ >= 0.35f) {
                lanRefreshTimer_ = 0.0f;
                const auto rooms = scanner_.rooms();
                const std::string lsig = buildLanSignature(rooms);
                if (lsig != lastLanSig_) {
                    lastLanSig_ = lsig;
                    refreshLanList();
                }
            }
        }
    }
}

void MultiplayerLobbyScene::requestCloudRoomsRefresh() {
    std::string host;
    std::uint16_t port = kDefaultMultiplayerPort;
    if (!NetUtils::parseHostPort(cloudServerInput_, host, port, kDefaultMultiplayerPort)) {
        cachedCloudRooms_.clear();
        cloudRoomsHint_ = "云服务器地址格式无效\n示例：127.0.0.1:27555";
        refreshCloudListUI();
        return;
    }
    auto state = cloudFetch_;
    {
        std::lock_guard<std::mutex> lk(state->mutex);
        if (state->inFlight) return;
        state->inFlight = true;
        state->hasResult = false;
    }
    cloudRoomsHint_ = "正在查询云服务器房间列表...";
    refreshCloudListUI();

    std::thread([state, host, port]() {
        std::vector<CloudRoomSummary> rooms;
        std::string err;
        const bool ok = NetUtils::fetchCloudRooms(host, port, rooms, &err, 3000);
        {
            std::lock_guard<std::mutex> lk(state->mutex);
            state->ok = ok;
            state->rooms = std::move(rooms);
            state->error = std::move(err);
            state->hasResult = true;
            state->inFlight = false;
        }
    }).detach();
}

void MultiplayerLobbyScene::requestLanActiveScan() {
    auto state = lanScan_;
    if (!state) return;
    {
        std::lock_guard<std::mutex> lk(state->mutex);
        if (state->inFlight) return;
        state->inFlight = true;
        state->hasResult = false;
    }
    lanScanning_ = true;
    std::uint16_t scanPort = kDefaultMultiplayerPort;
    if (!portInput_.empty()) {
        const long pval = std::strtol(portInput_.c_str(), nullptr, 10);
        if (pval > 0 && pval <= 65535) scanPort = static_cast<std::uint16_t>(pval);
    }
    refreshLanList();
    std::thread([state, scanPort]() {
        auto rooms = NetUtils::scanLanRoomsActive(scanPort, kDefaultLanDiscoveryPort, 180);
        {
            std::lock_guard<std::mutex> lk(state->mutex);
            state->rooms = std::move(rooms);
            state->hasResult = true;
            state->inFlight = false;
        }
    }).detach();
}

void MultiplayerLobbyScene::switchToCloud() {
    if (!cloudTab_) {
        journal::view("云端房间");
        cloudTab_ = true;
        rebuildCurrentView();
        requestCloudRoomsRefresh();
    }
}

void MultiplayerLobbyScene::switchToLan() {
    if (cloudTab_) {
        journal::view("局域网房间");
        cloudTab_ = false;
        lastLanSig_.clear();
        rebuildCurrentView();
        requestLanActiveScan();
    }
}

void MultiplayerLobbyScene::randomizeNickname() {
    const auto tag = static_cast<unsigned int>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count() % 9000 + 1000);
    nickname_ = "Player" + std::to_string(tag);
    journal::write("【联机】昵称：" + nickname_);
    if (nickField_) nickField_->setText(nickname_);
}

void MultiplayerLobbyScene::setCloudServer(const std::string& address, bool refresh) {
    // A detached query to the previous server must not populate this list.
    if (address != cloudServerInput_) {
        cloudFetch_ = std::make_shared<CloudFetchState>();
        cachedCloudRooms_.clear();
        cloudRoomsHint_ = "地址已变更，请刷新列表";
        refreshCloudListUI();
    }
    cloudServerInput_ = address;
    if (refresh && cloudServerField_) cloudServerField_->setText(address);
    if (!address.empty()) {
        SceneNavigator::instance().settings().cloudServer = address;
        SceneNavigator::instance().saveSettings();
    }
    if (refresh) requestCloudRoomsRefresh();
}

void MultiplayerLobbyScene::createCloudRoom(std::function<void()> unfocusAll) {
    unfocusAll();
    std::string host;
    std::uint16_t port = kDefaultMultiplayerPort;
    if (!NetUtils::parseHostPort(cloudServerInput_, host, port, kDefaultMultiplayerPort)) {
        journal::write("【操作失败】云服务器地址无效");
        setStatus("云服务器地址无效，示例：127.0.0.1:27555", true);
        return;
    }
    SceneNavigator::instance().settings().cloudServer = cloudServerInput_;
    SceneNavigator::instance().saveSettings();

    std::uint64_t seed = static_cast<std::uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count() & 0xFFFFFFFFULL);
    SeedCodec::parseSeedString(seedInput_, seed);

    auto net = std::make_shared<NetMultiplayerTransport>();
    std::string err;
    const std::string name = nickname_.empty() ? "Host" : nickname_;
    setStatus("正在云服务器创建房间...", false);
    if (!net->createCloudRoom(host, port, name, name + " 的尖塔房间", seed, true, &err)) {
        journal::write("【操作失败】创建云端房间失败：" + err);
        setStatus("创建云端房间失败：" + err, true);
        return;
    }
    scanner_.stop();
    net_ = net;
    SceneNavigator::instance().setNetTransport(net_);
    journal::write("【联机】创建云端房间：" + net_->roomCode() + "；昵称：" + name);
    setStatus("已创建云端房间 " + net_->roomCode() + "，分享房间号给队友即可加入！", false);
    rebuildCurrentView();
}

void MultiplayerLobbyScene::joinByCode(const std::string& address) {
    std::string host;
    std::uint16_t port = kDefaultMultiplayerPort;
    if (!NetUtils::parseHostPort(cloudServerInput_, host, port, kDefaultMultiplayerPort)) {
        journal::write("【操作失败】云服务器地址无效");
        setStatus("云服务器地址无效，示例：127.0.0.1:27555", true);
        return;
    }
    SceneNavigator::instance().settings().cloudServer = cloudServerInput_;
    SceneNavigator::instance().saveSettings();

    auto net = std::make_shared<NetMultiplayerTransport>();
    std::string err;
    const std::string name = nickname_.empty() ? "Player" : nickname_;
    if (!net->joinCloudRoom(host, port, address, name, &err)) {
        journal::write("【操作失败】加入云端房间失败：" + err);
        setStatus("加入云端房间失败：" + err, true);
        return;
    }
    scanner_.stop();
    net_ = net;
    SceneNavigator::instance().setNetTransport(net_);
    journal::write("【联机】加入云端房间：" + address + "；昵称：" + name);
    setStatus("已加入云端房间 " + net_->roomCode() + "！等待房主进入选角。", false);
    rebuildCurrentView();
}

void MultiplayerLobbyScene::backToMenu() {
    journal::view("返回标题");
    scanner_.stop();
    SceneNavigator::instance().gotoTitle();
}

void MultiplayerLobbyScene::hostLanRoom(std::function<void()> unfocusAll) {
    unfocusAll();
    std::uint16_t port = kDefaultMultiplayerPort;
    if (!portInput_.empty()) {
        const long pval = std::strtol(portInput_.c_str(), nullptr, 10);
        if (pval > 0 && pval <= 65535) port = static_cast<std::uint16_t>(pval);
    }
    std::uint64_t seed = static_cast<std::uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count() & 0xFFFFFFFFULL);
    SeedCodec::parseSeedString(seedInput_, seed);

    auto net = std::make_shared<NetMultiplayerTransport>();
    std::string err;
    const std::string name = nickname_.empty() ? "Host" : nickname_;
    if (!net->startHost(name, name + " 的尖塔房间", port, seed, kDefaultLanDiscoveryPort, &err)) {
        journal::write("【操作失败】创建房间失败：" + err);
        setStatus("创建房间失败：" + err, true);
        return;
    }
    scanner_.stop();
    net_ = net;
    SceneNavigator::instance().setNetTransport(net_);
    journal::write("【联机】创建房间：端口 " + std::to_string(port) + "；昵称：" + name);
    setStatus("已创建局域网房间，等待至少 1 名队友连接后再进入选角。", false);
    rebuildCurrentView();
}

void MultiplayerLobbyScene::joinByAddress(const std::string& address) {
    std::string host;
    std::uint16_t port = kDefaultMultiplayerPort;
    if (!NetUtils::parseHostPort(address, host, port, kDefaultMultiplayerPort)) {
        journal::write("【操作失败】IP 地址格式无效");
        setStatus("IP 地址格式无效，请输入如 192.168.1.10 或 127.0.0.1:27555", true);
        return;
    }
    auto net = std::make_shared<NetMultiplayerTransport>();
    std::string err;
    setStatus("正在连接 " + host + ":" + std::to_string(port) + " ...", false);
    if (!net->connectToHost(host, port, nickname_.empty() ? "Player" : nickname_, &err)) {
        journal::write("【操作失败】连接失败：" + err);
        setStatus("连接失败：" + err, true);
        return;
    }
    scanner_.stop();
    net_ = net;
    SceneNavigator::instance().setNetTransport(net_);
    journal::write("【联机】加入房间：" + address + "；昵称：" + nickname_);
    setStatus("连接成功！等待房主进入角色选择。", false);
    rebuildCurrentView();
}

void MultiplayerLobbyScene::enterHeroSelect() {
    if (net_ && net_->hostEnterCharacterSelect()) {
        journal::write("【联机】请求进入选角");
        rebuildCurrentView();
    } else {
        journal::write("【操作失败】当前连接人数不足 2 人");
        setStatus("当前连接人数不足 2 人，无法进入游戏！", true);
    }
}

void MultiplayerLobbyScene::disband() {
    leaveLobbyToEntry("已解散房间。");
}

void MultiplayerLobbyScene::leaveRoom() {
    leaveLobbyToEntry("已离开房间。");
}

void MultiplayerLobbyScene::selectHero(CharacterClass cls) {
    if (net_ && net_->setLocalHero(cls)) {
        journal::write(std::string("选择角色：") + characterNameCn(cls) + "；");
        localPreviewHero_ = cls;
        updateHeroShowcase(cls);
        lastLobbySig_.clear();
    } else {
        journal::write("【操作失败】选择角色失败");
    }
}

void MultiplayerLobbyScene::toggleReady(bool myReady) {
    if (net_) {
        if (net_->setLocalReady(!myReady))
            journal::write(std::string(myReady ? "取消确认角色：" : "确认角色：") + characterNameCn(localPreviewHero_) + "；");
        else
            journal::write("【操作失败】更新准备状态失败");
        lastLobbySig_.clear();
    }
}

void MultiplayerLobbyScene::startCoop() {
    if (net_ && !net_->hostStartGame()) {
        journal::write("【操作失败】需所有已连接玩家确认角色后才能开始游戏");
        setStatus("需所有已连接玩家确认角色后才能开始游戏！", true);
    }
}

void MultiplayerLobbyScene::backToWaiting() {
    if (net_) {
        if (!net_->hostReturnToWaitingRoom()) journal::write("【操作失败】返回等待房间失败");
        rebuildCurrentView();
    }
}

} // namespace spire
