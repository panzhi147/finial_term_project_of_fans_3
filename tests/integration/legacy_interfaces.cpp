// Compile this file using the public include paths used by the pre-migration clients.
#include "src/match.hpp"
#include "run_session.hpp"
#include "battle_service_api.hpp"
#include "battle/content/battle_content_api.hpp"
#include "battle/QA/battle_interaction_api.hpp"
#include "battle/interaction/battle_interaction_api.hpp"
#include "render/battle_renderer.hpp"
#include "render/route_map.hpp"
#include "render/global_pages.hpp"
#include "Classes/core/model/RunState.h"
#include "Classes/scenes/SceneNavigator.h"
#include "Classes/scenes/CombatScene.h"
#include "Classes/scenes/ServiceCombatScene.h"
#include <type_traits>
#include <utility>

namespace spire {
using Service = battle::BattleService;
static_assert(std::is_same_v<decltype(std::declval<Match&>().battle()), Service*>);
static_assert(std::is_same_v<decltype(std::declval<run::RunSession&>().battle()), Service*>);
static_assert(std::is_same_v<decltype(std::declval<RunState&>().battleService()), Service*>);
static_assert(std::is_same_v<decltype(SceneNavigator::instance().run()), RunState&>);
static_assert(std::is_same_v<decltype(createServiceCombatScene()), decltype(CombatScene::createScene())>);
static_assert(std::is_base_of_v<battle::ui::IBattleUiFeedback, render::BattleRenderer>);
static_assert(std::is_base_of_v<battle::ui::IBattleLayoutQuery, render::BattleRenderer>);
}
