#pragma once
#include "battle_layer_api.hpp"

namespace spire::battle {
// The two native ID domains overlap. Tag a nonzero monster when crossing
// between the command protocol and BattleView. The same operation reverses it.
constexpr EntityId toggleNetworkMonsterId(EntityId id) {
    return id ? id ^ 0x80000000u : id;
}
}
