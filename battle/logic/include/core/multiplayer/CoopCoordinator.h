#pragma once

#include "core/generic/Random.h"
#include "core/multiplayer/MultiplayerTypes.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace spire {


class TurnSyncBarrier {
public:
    void reset(const std::vector<PlayerId>& livingPlayers);
    void setPlayerReady(PlayerId playerId, bool ready);
    bool isPlayerReady(PlayerId playerId) const;
    bool allLivingReady() const;
    void onPlayerDowned(PlayerId playerId);

private:
    std::unordered_map<std::uint32_t, bool> readyByPlayer_;
};

} // namespace spire
