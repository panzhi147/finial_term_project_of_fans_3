#include "shared/EventLog.h"
#include "run/logic/core/model/SaveManager.h"
#include "core/model/GameEvents.h"
#include "run/interaction/RoomJournal.h"
#include "application/scenes/SceneNavigator.h"
#include "battle/interaction/scenes/CombatScene.h"
#include "run/rendering/scenes/EventScene.h"
#include "run/rendering/scenes/GameOverScene.h"
#include "run/rendering/scenes/MapScene.h"
#include "global/rendering/scenes/MultiplayerLobbyScene.h"
#include "run/rendering/scenes/NeowScene.h"
#include "run/rendering/scenes/RestScene.h"
#include "run/rendering/scenes/ShopScene.h"
#include "global/rendering/scenes/TitleScene.h"
#include "run/rendering/scenes/TreasureScene.h"
#include "global/rendering/ui/PauseMenuOverlay.h"
#include "global/rendering/ui/UiTheme.h"

USING_NS_CC;

namespace spire {

SceneNavigator& SceneNavigator::instance() {
    static SceneNavigator nav;
    // These notifications have no BattleEvent counterpart. Keep subscriptions
    // shorter-lived than the navigator's event bus and independent of scene fades.
    static auto relic = nav.run_.bus().subscribe<RelicTriggeredEvent>([](const auto& e) {
        if (!nav.run_.isMultiplayer())
            journal::write("【遗物触发】玩家" + std::to_string(e.playerId.value()) + " " + rooms::relicName(e.relicId));
    });
    static auto spawn = nav.run_.bus().subscribe<MonsterSpawnedEvent>([](const auto& e) {
        if (nav.run_.isMultiplayer()) return;
        const auto* combat = nav.run_.combat();
        const auto* monster = combat ? combat->findMonster(e.monsterUid) : nullptr;
        journal::write("【召唤】" + (monster ? monster->name() : std::to_string(e.monsterUid.value())));
    });
    static auto revive = nav.run_.bus().subscribe<PlayerRevivedEvent>([](const auto& e) {
        if (!nav.run_.isMultiplayer())
            journal::write("【复活】玩家" + std::to_string(e.playerId.value()) + " 生命 " + std::to_string(e.revivedHp));
    });
    return nav;
}

std::string SceneNavigator::saveFilePath() const {
    return FileUtils::getInstance()->getWritablePath() + "save_run.json";
}

std::string SceneNavigator::settingsFilePath() const {
    return FileUtils::getInstance()->getWritablePath() + "settings.json";
}

bool SceneNavigator::reloadContent(std::string& summary) {
    auto* title = dynamic_cast<TitleScene*>(Director::getInstance()->getRunningScene());
    if (!title || netTransport_) {
        summary = "请返回主菜单后重载，避免改变进行中的战斗或联机数据。";
        return false;
    }
    if (!run_.loadTeamCatalog("Resources/data", summary)) return false;
    title->refreshCharacter();
    summary = "已重载角色、卡牌、怪物、遗物、药水、事件和遭遇配置";
    return true;
}

void SceneNavigator::loadSettings() {
    settings_.loadFromFile(settingsFilePath());
    if (settings_.fullscreen && !isFullscreen()) {
        toggleFullscreen();
    }
}

void SceneNavigator::startNewRun(std::uint64_t seed, CharacterClass heroClass) {
    setNetTransport(nullptr);
    stopCoopScheduler();
    coopDisconnectHandled_ = false;
    run_.startNewRun(seed, heroClass);
    journal::begin(run_);
    journal::write(std::string("【新局】开始新局：") + characterNameCn(heroClass) + "；种子：" + std::to_string(seed));
    journal::snapshot(run_);
    saveRun();
    gotoNeow();
}

void SceneNavigator::disconnectMultiplayer(bool returnToTitle) {
    stopCoopScheduler();
    onCoopStateUpdated_ = nullptr;
    combatEndTransitionDeferred_ = false;
    const bool leaving = run_.isMultiplayer() && !coopDisconnectHandled_;
    endNetworkSession();
    if (leaving) journal::leave("联机离开");
    if (returnToTitle) {
        gotoTitle();
    }
}

void SceneNavigator::startCoopRunFromNetwork(std::uint64_t seed, const std::vector<CoopMemberSlot>& members) {
    if (!netTransport_) return;
    combatEndTransitionDeferred_ = false;
    beginNetworkSession(seed, members);
    ensureCoopScheduler();
    gotoNeow();
}

void SceneNavigator::completeDeferredCombatEndTransition() {
    if (!combatEndTransitionDeferred_ || isSceneTransitioning()) return;
    combatEndTransitionDeferred_ = false;
    if (run_.phase() != RunPhase::InCombat) {
        enterCurrentRoom();
    }
}

void SceneNavigator::ensureCoopScheduler() {
    if (coopSchedulerActive_) return;
    coopSchedulerActive_ = true;
    Director::getInstance()->getScheduler()->schedule(
        [this](float dt) { pollMultiplayerCommands(dt); },
        this, 0.0f, false, "coop_net_poll");
}

void SceneNavigator::stopCoopScheduler() {
    if (!coopSchedulerActive_) return;
    coopSchedulerActive_ = false;
    Director::getInstance()->getScheduler()->unschedule("coop_net_poll", this);
}

void SceneNavigator::pollMultiplayerCommands(float) {
    // One owner for all six room transitions. The transport buffers packets
    // during a fade. Do not apply a snapshot to the outgoing scene's widgets.
    if (!netTransport_ || !run_.isMultiplayer() || isSceneTransitioning()) return;
    if (!netTransport_->isConnected()) {
        if (!coopDisconnectHandled_) {
            coopDisconnectHandled_ = true;
            const std::string reason = netTransport_->disconnectReason().empty()
                                           ? "与房主的连接已断开"
                                           : netTransport_->disconnectReason();
            journal::leave("连接断开：" + reason);
            showCoopDisconnectModal(reason);
        }
        return;
    }

    if (combatEndTransitionDeferred_) return;
    const auto startPhase = run_.phase();
    if (!processNetworkCommands()) return;

    if (run_.phase() != startPhase) {
        if (startPhase == RunPhase::InCombat && !coopVisualEvents_.empty()) {
            combatEndTransitionDeferred_ = true;
            if (onCoopStateUpdated_) {
                auto cb = onCoopStateUpdated_;
                cb();
            }
        } else {
            combatEndTransitionDeferred_ = false;
            enterCurrentRoom();
        }
    } else if (onCoopStateUpdated_) {
        auto cb = onCoopStateUpdated_;
        cb();
    }
}

bool SceneNavigator::continueSavedRun() {
    setNetTransport(nullptr);
    stopCoopScheduler();
    if (!restoreAdventure()) {
        journal::write("【操作失败】继续游戏失败");
        return false;
    }
    journal::begin(run_, true);
    enterCurrentRoom();
    return true;
}

void SceneNavigator::saveAndReturnToTitle() {
    if (run_.isMultiplayer()) {
        disconnectMultiplayer(true);
        return;
    }
    if (isActiveRunPhase(run_.phase()) && SaveManager::saveToFile(run_, saveFilePath()))
        journal::leave("保存并暂离");
    else
        journal::write("【操作失败】保存进度失败");
    gotoTitle();
}

void SceneNavigator::abandonRun() {
    if (run_.sessionMode() == SessionMode::CoopClient) {
        saveAndReturnToTitle();
        return;
    }
    if (run_.isMultiplayer()) {
        GameCommand cmd;
        cmd.type = CoopCommandType::AbandonRun;
        submitGameCommand(cmd);
        return;
    }
    clearSavedRun();
    run_.setPhase(RunPhase::Defeat);
    journal::snapshot(run_);
    journal::finish(run_, true);
    gotoGameOver(false);
}

bool SceneNavigator::isFullscreen() const {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) || (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
    auto* glview = dynamic_cast<GLViewImpl*>(Director::getInstance()->getOpenGLView());
    return glview && glview->isFullscreen();
#else
    return false;
#endif
}

void SceneNavigator::toggleFullscreen() {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) || (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
    auto* director = Director::getInstance();
    auto* glview = dynamic_cast<GLViewImpl*>(director->getOpenGLView());
    if (!glview) return;

    if (glview->isFullscreen()) {
        glview->setWindowed(1280, 720);
    } else {
        glview->setFullscreen();
    }
    glview->setDesignResolutionSize(1280.0f, 720.0f, ResolutionPolicy::SHOW_ALL);
    director->setViewport();
    if (director->getRunningScene()) journal::view("切换全屏");
    settings_.fullscreen = isFullscreen();
    saveSettings();
    director->getEventDispatcher()->dispatchCustomEvent(GLViewImpl::EVENT_WINDOW_RESIZED, nullptr);
#endif
}

void SceneNavigator::togglePauseMenu(Scene* scene) {
    if (!scene) return;
    if (auto* existing = scene->getChildByName("pause_overlay")) {
        if (auto* menu = dynamic_cast<PauseMenuOverlay*>(existing)) menu->logClose();
        existing->removeFromParent();
        return;
    }
    const bool inRun = isActiveRunPhase(run_.phase()) && (dynamic_cast<TitleScene*>(scene) == nullptr);
    journal::view(inRun ? "打开暂停菜单" : "打开设置");
    auto* ov = PauseMenuOverlay::create(inRun);
    scene->addChild(ov, 80);
}

void SceneNavigator::openSettingsMenu(Scene* scene) {
    if (!scene) return;
    if (auto* existing = scene->getChildByName("pause_overlay")) {
        if (auto* menu = dynamic_cast<PauseMenuOverlay*>(existing)) menu->logClose();
        existing->removeFromParent();
        return;
    }
    journal::view("打开设置");
    auto* ov = PauseMenuOverlay::create(false);
    scene->addChild(ov, 80);
}

bool SceneNavigator::isSceneTransitioning() const {
    auto* dir = Director::getInstance();
    // Director installs the next scene at frame end. Include the scheduling
    // frame so two notifications in a single tick cannot start two fades.
    return queuedScene_ || (transitionFrame_ && *transitionFrame_ == dir->getTotalFrames()) ||
           dynamic_cast<TransitionScene*>(dir->getRunningScene()) != nullptr;
}

void SceneNavigator::replaceWith(Scene* scene) {
    if (!scene) return;
    attachGlobalHotkeys(scene);
    auto* dir = Director::getInstance();
    if (!dir->getRunningScene()) {
        dir->runWithScene(scene);
        return;
    }
    if (isSceneTransitioning()) {
        // In Cocos 3.17 replacing a running transition with a fresh scene
        // skips onEnter on that scene. Wait for the current fade to finish,
        // then install only the most recent destination, without a second fade.
        const bool scheduled = queuedScene_ != nullptr;
        queuedScene_ = scene;
        if (scheduled) return;
        dir->getScheduler()->schedule([this, dir](float) {
            if (dynamic_cast<TransitionScene*>(dir->getRunningScene()) ||
                (transitionFrame_ && *transitionFrame_ == dir->getTotalFrames())) return;
            dir->getScheduler()->unschedule("finish_scene_switch", this);
            transitionFrame_ = dir->getTotalFrames();
            dir->replaceScene(queuedScene_.get());
            queuedScene_ = nullptr;
        }, this, 0.f, false, "finish_scene_switch");
        return;
    }
    transitionFrame_ = dir->getTotalFrames();
    dir->replaceScene(TransitionFade::create(0.25f, scene));
}

void SceneNavigator::gotoTitle() {
    roomInFlight_ = std::nullopt;
    onCoopStateUpdated_ = nullptr;
    replaceWith(TitleScene::createScene());
}

void SceneNavigator::gotoMultiplayerLobby() {
    roomInFlight_ = std::nullopt;
    onCoopStateUpdated_ = nullptr;
    replaceWith(MultiplayerLobbyScene::createScene());
}

void SceneNavigator::gotoNeow() {
    roomInFlight_ = RunPhase::NeowBlessing;
    saveRun();
    onCoopStateUpdated_ = nullptr;
    replaceWith(NeowScene::createScene());
}

void SceneNavigator::gotoMap() {
    journal::view("查看地图");
    if (!run_.isMultiplayer()) journal::snapshot(run_);
    roomInFlight_ = RunPhase::MapScreen;
    saveRun();
    onCoopStateUpdated_ = nullptr;
    replaceWith(MapScene::createScene());
}

void SceneNavigator::enterCurrentRoom() {
    if (run_.isMultiplayer() && isSceneTransitioning() && roomInFlight_ == run_.phase()) return;
    roomInFlight_ = run_.phase();
    if (isActiveRunPhase(run_.phase())) {
        saveRun();
    }
    onCoopStateUpdated_ = nullptr;
    if (!run_.isMultiplayer() && isActiveRunPhase(run_.phase()) && run_.phase() != RunPhase::MapScreen) {
        if (run_.phase() != RunPhase::NeowBlessing && run_.phase() != RunPhase::PostCombatReward)
            journal::write("【进入房间】第" + std::to_string(run_.currentFloor()) + "层 " +
                           roomTypeNameCn(run_.currentRoomType()) + " (#" + std::to_string(run_.currentNodeId().value()) + ")");
        journal::snapshot(run_);
    }
    if (!run_.isMultiplayer() && (run_.phase() == RunPhase::Victory || run_.phase() == RunPhase::Defeat)) {
        journal::snapshot(run_);
        journal::finish(run_);
    }
    switch (run_.phase()) {
        case RunPhase::NeowBlessing:
            replaceWith(NeowScene::createScene());
            break;
        case RunPhase::InCombat:
            if (run_.isMultiplayer())
                run_.syncNetworkBattle([this](const GameCommand& cmd){ return submitGameCommand(cmd); });
            replaceWith(CombatScene::createScene());
            break;
        case RunPhase::PostCombatReward:
            journal::view("查看奖励");
            replaceWith(MapScene::createScene());
            break;
        case RunPhase::RestSite:
            journal::view("查看休息状态");
            replaceWith(RestScene::createScene());
            break;
        case RunPhase::ShopScreen:
            journal::view("查看商店");
            replaceWith(ShopScene::createScene());
            break;
        case RunPhase::TreasureRoom:
            journal::view("查看宝箱");
            replaceWith(TreasureScene::createScene());
            break;
        case RunPhase::EventRoom:
            journal::view("查看事件");
            replaceWith(EventScene::createScene());
            break;
        case RunPhase::Victory:
            gotoGameOver(true);
            break;
        case RunPhase::Defeat:
            gotoGameOver(false);
            break;
        default:
            gotoMap();
            break;
    }
}

void SceneNavigator::gotoGameOver(bool victory) {
    roomInFlight_ = run_.phase();
    onCoopStateUpdated_ = nullptr;
    if (run_.isMultiplayer()) {
        stopCoopScheduler();
        if (netTransport_) {
            netTransport_->shutdown();
            netTransport_.reset();
        }
    } else {
        clearSavedRun();
    }
    replaceWith(GameOverScene::createScene(victory));
}

} // namespace spire
