#pragma once

#include "shared/core/multiplayer/IMultiplayerTransport.h"
#include "core/multiplayer/MultiplayerTypes.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace spire {

/**
 * @brief Cross-platform socket initialization, LAN IP enumeration, and host:port parsing helpers.
 */
class NetUtils {
public:
    static bool ensureSocketsInitialized();
    static std::vector<std::string> getLocalLanIpv4Addresses();
    static std::vector<std::string> getLocalBroadcastAddresses();
    static bool parseHostPort(const std::string& input,
                              std::string& outHost,
                              std::uint16_t& outPort,
                              std::uint16_t defaultPort = kDefaultMultiplayerPort);
    static std::vector<DiscoveredLanRoom> scanLanRoomsActive(
        std::uint16_t tcpPort = kDefaultMultiplayerPort,
        std::uint16_t discoveryPort = kDefaultLanDiscoveryPort,
        int connectTimeoutMs = 180);
    static bool fetchCloudRooms(const std::string& host,
                                std::uint16_t tcpPort,
                                std::vector<CloudRoomSummary>& outRooms,
                                std::string* outError = nullptr,
                                int timeoutMs = 2500);
    static std::uint64_t nowMs();
};

/**
 * @brief Background UDP LAN beacon scanner discovering joinable MySpire rooms on the local subnet.
 */
class LanDiscoveryScanner {
public:
    LanDiscoveryScanner();
    ~LanDiscoveryScanner();

    LanDiscoveryScanner(const LanDiscoveryScanner&) = delete;
    LanDiscoveryScanner& operator=(const LanDiscoveryScanner&) = delete;

    bool start(std::uint16_t discoveryPort = kDefaultLanDiscoveryPort);
    void stop();
    bool isRunning() const noexcept { return running_.load(); }
    void mergeScannedRooms(const std::vector<DiscoveredLanRoom>& scanned, std::uint64_t holdMs = 20000);
    std::vector<DiscoveredLanRoom> rooms() const;

private:
    void threadLoop(std::uint16_t discoveryPort);

    std::atomic<bool> running_{false};
    std::thread worker_;
    mutable std::mutex mutex_;
    std::vector<DiscoveredLanRoom> rooms_;
    std::unordered_map<std::string, std::uint64_t> expiresByKey_;
};

/**
 * @brief Real TCP + UDP LAN/IP multiplayer transport supporting 2-4 players, lobby state machine,
 *        Host >1 player gate, synchronized character select & confirmation, and Host-sequenced commands.
 */
class NetMultiplayerTransport final : public IMultiplayerTransport {
public:
    NetMultiplayerTransport();
    ~NetMultiplayerTransport() override;

    NetMultiplayerTransport(const NetMultiplayerTransport&) = delete;
    NetMultiplayerTransport& operator=(const NetMultiplayerTransport&) = delete;

    // Lifecycle
    bool startHost(const std::string& hostName,
                   const std::string& roomName,
                   std::uint16_t tcpPort = kDefaultMultiplayerPort,
                   std::uint64_t seed = 0,
                   std::uint16_t lanDiscoveryPort = kDefaultLanDiscoveryPort,
                   std::string* outError = nullptr);

    bool connectToHost(const std::string& hostIp,
                       std::uint16_t tcpPort,
                       const std::string& playerName,
                       std::string* outError = nullptr);

    bool createCloudRoom(const std::string& serverHost,
                         std::uint16_t serverPort,
                         const std::string& hostName,
                         const std::string& roomName,
                         std::uint64_t seed = 0,
                         bool isPublic = true,
                         std::string* outError = nullptr);

    bool joinCloudRoom(const std::string& serverHost,
                       std::uint16_t serverPort,
                       const std::string& roomCode,
                       const std::string& playerName,
                       std::string* outError = nullptr);

    void shutdown();
    // Session-only. Never use a display name to reclaim a disconnected slot.
    bool canReconnect() const { return !resume_.ticket.empty() && !isConnected(); }
    void suspendGuest();
    bool reconnect(std::string* outError = nullptr);

    // IMultiplayerTransport
    SessionMode mode() const noexcept override { return mode_.load(); }
    PlayerId localPlayerId() const noexcept override { return PlayerId(localPlayerIdVal_.load()); }
    bool isConnected() const noexcept override { return connected_.load(); }

    bool sendCommand(const GameCommand& cmd) override;
    std::vector<GameCommand> pollIncomingCommands() override;
    bool broadcastStateSnapshot(const StateSnapshotEnvelope& env) override;
    bool sendStateSnapshotTo(PlayerId targetPid, const StateSnapshotEnvelope& env) override;
    std::vector<StateSnapshotEnvelope> pollIncomingSnapshots() override;
    bool sendCommandRejection(const CommandRejection& rej) override;
    std::vector<CommandRejection> pollCommandRejections() override;
    bool requestStateSync(std::uint64_t knownVersion) override;
    std::vector<PlayerId> pollSyncRequests() override;
    void sendStateChecksum(std::uint64_t tick, std::uint64_t checksum) override;
    std::vector<CoopMemberSlot> connectedMembers() const override;

    // Lobby actions & host gates
    bool canHostEnterCharacterSelect() const;
    bool hostEnterCharacterSelect();
    bool hostReturnToWaitingRoom();
    void setSeed(std::uint64_t seed);

    bool setLocalHero(CharacterClass cls);
    bool setLocalReady(bool ready);

    bool allConnectedReady() const;
    bool canHostStartGame() const;
    bool hostStartGame(std::uint64_t overrideSeed = 0);

    // State accessors
    LobbyState lobbyState() const;
    int connectedCount() const;
    bool consumeStartRun(StartRunPayload& out);
    std::uint16_t boundPort() const noexcept { return boundPort_.load(); }
    bool isCloudRelay() const noexcept { return cloudRelay_.load(); }
    std::string roomCode() const;
    std::string statusMessage() const;
    std::string disconnectReason() const;
    bool hasChecksumMismatch() const noexcept { return checksumMismatch_.load(); }

private:
    void startClientIoLoop();
    struct ResumeInfo {
        std::string host, room, ticket;
        std::uint16_t port = 0;
        std::uint32_t player = 0;
    };
    ResumeInfo resume_;
    bool connectGuest(const std::string& host, std::uint16_t port, const std::string& room,
                      const std::string& name, const ResumeInfo* resume, std::string* error);


    struct Impl;
    std::unique_ptr<Impl> impl_;

    std::atomic<SessionMode> mode_{SessionMode::SinglePlayer};
    std::atomic<std::uint32_t> localPlayerIdVal_{1};
    std::atomic<bool> connected_{false};
    std::atomic<bool> cloudRelay_{false};
    std::atomic<std::uint16_t> boundPort_{0};
    std::atomic<bool> checksumMismatch_{false};
};

/**
 * @brief Lightweight adapter implementing IMultiplayerTransport by forwarding to a shared NetMultiplayerTransport.
 *        Keeps RunState::setTransport(std::unique_ptr<IMultiplayerTransport>) intact and prevents lifetime issues.
 */
class SharedNetTransportAdapter final : public IMultiplayerTransport {
public:
    explicit SharedNetTransportAdapter(std::shared_ptr<NetMultiplayerTransport> net)
        : net_(std::move(net)) {}

    SessionMode mode() const noexcept override { return net_ ? net_->mode() : SessionMode::SinglePlayer; }
    PlayerId localPlayerId() const noexcept override { return net_ ? net_->localPlayerId() : PlayerId(1); }
    bool isConnected() const noexcept override { return net_ && net_->isConnected(); }
    bool sendCommand(const GameCommand& cmd) override { return net_ && net_->sendCommand(cmd); }
    std::vector<GameCommand> pollIncomingCommands() override {
        return net_ ? net_->pollIncomingCommands() : std::vector<GameCommand>{};
    }
    bool broadcastStateSnapshot(const StateSnapshotEnvelope& env) override {
        return net_ && net_->broadcastStateSnapshot(env);
    }
    bool sendStateSnapshotTo(PlayerId targetPid, const StateSnapshotEnvelope& env) override {
        return net_ && net_->sendStateSnapshotTo(targetPid, env);
    }
    std::vector<StateSnapshotEnvelope> pollIncomingSnapshots() override {
        return net_ ? net_->pollIncomingSnapshots() : std::vector<StateSnapshotEnvelope>{};
    }
    bool sendCommandRejection(const CommandRejection& rej) override {
        return net_ && net_->sendCommandRejection(rej);
    }
    std::vector<CommandRejection> pollCommandRejections() override {
        return net_ ? net_->pollCommandRejections() : std::vector<CommandRejection>{};
    }
    bool requestStateSync(std::uint64_t knownVersion) override {
        return net_ && net_->requestStateSync(knownVersion);
    }
    std::vector<PlayerId> pollSyncRequests() override {
        return net_ ? net_->pollSyncRequests() : std::vector<PlayerId>{};
    }
    void sendStateChecksum(std::uint64_t tick, std::uint64_t checksum) override {
        if (net_) net_->sendStateChecksum(tick, checksum);
    }
    std::vector<CoopMemberSlot> connectedMembers() const override {
        return net_ ? net_->connectedMembers() : std::vector<CoopMemberSlot>{};
    }

private:
    std::shared_ptr<NetMultiplayerTransport> net_;
};

} // namespace spire
