#include "core/multiplayer/CoopCoordinator.h"
namespace spire {
void TurnSyncBarrier::reset(const std::vector<PlayerId>& livingPlayers) {
    readyByPlayer_.clear();
    for (const PlayerId pid : livingPlayers) {
        readyByPlayer_[pid.value()] = false;
    }
}

void TurnSyncBarrier::setPlayerReady(PlayerId playerId, bool ready) {
    if (readyByPlayer_.find(playerId.value()) != readyByPlayer_.end()) {
        readyByPlayer_[playerId.value()] = ready;
    }
}

bool TurnSyncBarrier::isPlayerReady(PlayerId playerId) const {
    auto it = readyByPlayer_.find(playerId.value());
    return it != readyByPlayer_.end() && it->second;
}

bool TurnSyncBarrier::allLivingReady() const {
    if (readyByPlayer_.empty()) return false;
    for (const auto& kv : readyByPlayer_) {
        if (!kv.second) return false;
    }
    return true;
}

void TurnSyncBarrier::onPlayerDowned(PlayerId playerId) {
    readyByPlayer_.erase(playerId.value());
}

} // namespace spire
