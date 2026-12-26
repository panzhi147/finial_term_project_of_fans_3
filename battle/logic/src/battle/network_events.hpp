#pragma once
#include "core/multiplayer/MultiplayerTypes.h"
#include "spire/battle/battle_service_api.hpp"
namespace spire::battle {
std::vector<battle::BattleEvent> decodeNetworkEvents(const std::vector<NetVisualEvent>& events,
                                                const battle::ContentRegistry& catalog);
}
