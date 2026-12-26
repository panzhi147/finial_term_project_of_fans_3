#include "shared/EventLog.h"
#include "global/rendering/scenes/TitleScene.h"
#include "core/generic/Random.h"
#include "core/model/ContentDatabase.h"
#include "application/scenes/SceneNavigator.h"
#include "run/rendering/ui/DeckViewerOverlay.h"
#include "global/rendering/ui/SpriteAnimator.h"
#include "global/interaction/ui/TouchInputField.h"
#include "global/rendering/ui/UiTheme.h"
#include <chrono>
#include <cmath>
#include <cstdlib>

USING_NS_CC;

namespace spire {

void TitleScene::handleHomeAction(const std::string& id) {
    if (id == "Continue") resumeRun();
    else if (id == "NewRun") beginRun();
    else if (id == "Multiplayer") openLobby();
    else if (id == "Archive") showCompendium();
    else if (id == "Settings") openSettings();
    else if (id == "Quit") quitGame();
}

void TitleScene::resumeRun() {
    SceneNavigator::instance().continueSavedRun();
}

void TitleScene::beginRun() {
    std::uint64_t finalSeed = seed_;
    SeedCodec::parseSeedString(customSeedInput_, finalSeed);
    SceneNavigator::instance().startNewRun(finalSeed, selectedClass_);
}

void TitleScene::openLobby() {
    journal::view("进入联机大厅");
    SceneNavigator::instance().gotoMultiplayerLobby();
}

void TitleScene::showCompendium() {
    std::vector<CardInstance> allCards;
    std::uint32_t uid = 1;
    for (const auto& def : ContentDatabase::instance().allCards()) {
        CardInstance ci;
        ci.uid = CardInstanceId(uid++);
        ci.defId = def.id;
        allCards.push_back(std::move(ci));
    }
    auto* ov = DeckViewerOverlay::create("全卡牌图鉴 (" + std::to_string(allCards.size()) + " 张)", allCards);
    ov->setName("modal_overlay");
    addChild(ov, 25);
}

void TitleScene::openSettings() {
    SceneNavigator::instance().openSettingsMenu(this);
}

void TitleScene::quitGame() {
    journal::write("【标题】关闭游戏");
    Director::getInstance()->end();
}

void TitleScene::rerollSeed() {
    seed_ = (seed_ * 6364136223846793005ULL + 1442695040888963407ULL) & 0xFFFFFFFFULL;
    journal::write("【标题】随机种子：" + std::to_string(seed_));
    customSeedInput_.clear();
    if (seedField_) {
        seedField_->setText("");
        seedField_->setFocused(false);
    }
    refreshSeedUi();
}

} // namespace spire
