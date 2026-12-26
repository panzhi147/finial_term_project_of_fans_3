#pragma once

#include "core/multiplayer/MultiplayerTypes.h"
#include <cstdint>
#include <vector>

namespace spire {

class IMultiplayerTransport {
public:
    virtual ~IMultiplayerTransport() = default;

    virtual SessionMode mode() const noexcept = 0;
    virtual PlayerId localPlayerId() const noexcept = 0;
    virtual bool isConnected() const noexcept = 0;

    virtual bool sendCommand(const GameCommand& cmd) = 0;
    virtual std::vector<GameCommand> pollIncomingCommands() = 0;
    virtual bool broadcastStateSnapshot(const StateSnapshotEnvelope&) { return false; }
    virtual bool sendStateSnapshotTo(PlayerId, const StateSnapshotEnvelope&) { return false; }
    virtual std::vector<StateSnapshotEnvelope> pollIncomingSnapshots() { return {}; }
    virtual bool sendCommandRejection(const CommandRejection&) { return false; }
    virtual std::vector<CommandRejection> pollCommandRejections() { return {}; }
    virtual bool requestStateSync(std::uint64_t /*knownVersion*/) { return false; }
    virtual std::vector<PlayerId> pollSyncRequests() { return {}; }
    virtual void sendStateChecksum(std::uint64_t tick, std::uint64_t checksum) = 0;
    virtual std::vector<CoopMemberSlot> connectedMembers() const = 0;
};

class LocalLoopbackTransport final : public IMultiplayerTransport {
public:
    explicit LocalLoopbackTransport(SessionMode mode = SessionMode::SinglePlayer,
                                    PlayerId localId = PlayerId(1),
                                    std::vector<CoopMemberSlot> members = {})
        : mode_(mode), localPlayerId_(localId), members_(std::move(members)) {
        if (members_.empty()) {
            CoopMemberSlot solo;
            solo.playerId = localId;
            solo.displayName = "本地玩家";
            solo.connected = true;
            solo.ready = true;
            members_.push_back(std::move(solo));
        }
    }

    SessionMode mode() const noexcept override { return mode_; }
    PlayerId localPlayerId() const noexcept override { return localPlayerId_; }
    bool isConnected() const noexcept override { return true; }

    bool sendCommand(const GameCommand& cmd) override {
        GameCommand copy = cmd;
        if (copy.sequence == 0) {
            copy.sequence = ++nextSeq_;
        }
        queue_.push_back(std::move(copy));
        return true;
    }

    std::vector<GameCommand> pollIncomingCommands() override {
        std::vector<GameCommand> out;
        out.swap(queue_);
        return out;
    }

    void sendStateChecksum(std::uint64_t tick, std::uint64_t checksum) override {
        lastTick_ = tick;
        lastChecksum_ = checksum;
    }

    std::vector<CoopMemberSlot> connectedMembers() const override { return members_; }

    std::uint64_t lastTick() const noexcept { return lastTick_; }
    std::uint64_t lastChecksum() const noexcept { return lastChecksum_; }

private:
    SessionMode mode_ = SessionMode::SinglePlayer;
    PlayerId localPlayerId_ = PlayerId(1);
    std::vector<CoopMemberSlot> members_;
    std::vector<GameCommand> queue_;
    std::uint64_t nextSeq_ = 0;
    std::uint64_t lastTick_ = 0;
    std::uint64_t lastChecksum_ = 0;
};

} // namespace spire
