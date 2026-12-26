#pragma once

#include "core/generic/Random.h"
#include "core/multiplayer/MultiplayerTypes.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace spire {

class RunState;

class TurnSyncBarrier {
    friend class RunStateSnapshot;
public:
    void reset(const std::vector<PlayerId>& livingPlayers);
    void setPlayerReady(PlayerId playerId, bool ready);
    bool isPlayerReady(PlayerId playerId) const;
    bool allLivingReady() const;
    void onPlayerDowned(PlayerId playerId);

private:
    std::unordered_map<std::uint32_t, bool> readyByPlayer_;
};

class MapVoteSession {
    friend class RunStateSnapshot;
public:
    void clear();
    void clearVote(PlayerId playerId);
    void castVote(PlayerId playerId, MapNodeId nodeId);
    bool hasMajorityOrFull(int livingOrConnectedCount) const;
    bool hasUnanimousChoice(const std::vector<PlayerId>& requiredPlayers,
                            const std::vector<MapNodeId>& reachableCandidates,
                            MapNodeId& outChosen) const;
    bool hasDisagreement() const;
    MapNodeId resolveTarget(const std::vector<MapNodeId>& reachableCandidates, RngStream& rng) const;
    const std::unordered_map<std::uint32_t, MapNodeId>& votes() const noexcept { return votes_; }

private:
    std::unordered_map<std::uint32_t, MapNodeId> votes_;
};

class TreasureRpsDraft {
    friend class RunStateSnapshot;
public:
    void begin(const std::vector<PlayerId>& players, std::vector<std::string> offeredRelics);
    bool pickRelic(PlayerId playerId, int relicIndex);
    bool submitRps(PlayerId playerId, RpsMove move);
    bool needsRpsTiebreak() const;
    bool isResolved() const noexcept { return resolved_; }
    const std::vector<std::string>& offeredRelics() const noexcept { return relics_; }
    const std::unordered_map<std::uint32_t, std::string>& awardedRelics() const noexcept { return awarded_; }

    // Exclusive shared pool claiming (no duplicates, locked once selected)
    bool claimExclusiveRelic(PlayerId playerId, int relicIndex, std::string* outRelicId = nullptr);
    bool hasPlayerClaimed(PlayerId pid) const;
    PlayerId ownerOfSlot(int relicIndex) const;
    std::string claimedRelicOf(PlayerId pid) const;
    int claimedCount() const;
    int totalParticipants() const;

    // Attempts resolution once all participants picked (and RpsMove submitted when contested).
    bool tryResolve(const std::vector<std::string>& fallbackRelics, RngStream& rng);

private:
    std::vector<PlayerId> players_;
    std::vector<std::string> relics_;
    std::unordered_map<std::uint32_t, int> pickedIndex_;
    std::unordered_map<int, PlayerId> claimedBySlot_;
    std::unordered_map<std::uint32_t, RpsMove> rpsMoves_;
    std::unordered_map<std::uint32_t, std::string> awarded_;
    bool resolved_ = false;
};

class CommandDispatcher {
public:
    static bool apply(RunState& run, const GameCommand& cmd, std::string* outRejectReason = nullptr);
    static std::uint64_t computeRunStateHash(const RunState& run);
};

} // namespace spire
