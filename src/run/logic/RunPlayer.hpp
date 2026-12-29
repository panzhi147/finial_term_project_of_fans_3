#pragma once
#include <spire/battle/battle_service_api.hpp>
namespace spire::run {
// 角色的跨战斗数据。金币只保存在 character.gold 中。
struct RunPlayer {
	battle::PlayerSnapshot character;
};

}
