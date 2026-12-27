#include "shared/EventLog.h"
#include "run/rendering/scenes/GameOverScene.h"
#include "application/scenes/SceneNavigator.h"
#include "global/rendering/ui/UiTheme.h"
#include <chrono>

USING_NS_CC;

namespace spire {

void GameOverScene::playAgain(const RunState& run) {
    journal::write("【结算】再来一局");
    const auto seed = static_cast<std::uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count() & 0xFFFFFFFFULL);
    SceneNavigator::instance().startNewRun(seed, run.localPlayer().characterClass);
}

void GameOverScene::returnToMenu() {
    journal::view("返回标题");
    SceneNavigator::instance().gotoTitle();
}

} // namespace spire
