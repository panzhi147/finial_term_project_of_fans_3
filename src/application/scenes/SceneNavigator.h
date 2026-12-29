#pragma once

#include "cocos2d.h"
#include "global/logic/GameSession.h"
#include "run/logic/core/model/RunState.h"
#include "global/logic/core/model/UserSettings.h"
#include "shared/core/multiplayer/NetTransport.h"
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace spire {

class SceneNavigator : public GameSession {
public:
    static SceneNavigator& instance();


    bool reloadContent(std::string& summary);
    void setContentDataDir(std::string dir) { contentDataDir_ = std::move(dir); }
    const std::string& contentDataDir() const { return contentDataDir_; }
    void loadSettings();

    void startNewRun(std::uint64_t seed, CharacterClass heroClass = CharacterClass::Ironclad);
    void startCoopRunFromNetwork(std::uint64_t seed, const std::vector<CoopMemberSlot>& members);
    bool continueSavedRun();
    void saveAndReturnToTitle();
    void abandonRun();

    // Multiplayer session management
    void disconnectMultiplayer(bool returnToTitle = true);
    void completeDeferredCombatEndTransition();
    void setOnCoopStateUpdated(std::function<void()> cb) { onCoopStateUpdated_ = std::move(cb); }
    void pollMultiplayerCommands(float dt);

    bool isFullscreen() const;
    void toggleFullscreen();
    void togglePauseMenu(cocos2d::Scene* scene);
    void openSettingsMenu(cocos2d::Scene* scene);

    void gotoTitle();
    void gotoMultiplayerLobby();
    void gotoNeow();
    void gotoMap();
    void enterCurrentRoom();
    void gotoGameOver(bool victory);
    bool isSceneTransitioning() const;

private:
    SceneNavigator() = default;
    std::string saveFilePath() const override;
    std::string settingsFilePath() const override;
    void replaceWith(cocos2d::Scene* scene);
    void attachGlobalHotkeys(cocos2d::Scene* scene);
    void ensureCoopScheduler();
    void stopCoopScheduler();
    void showCoopDisconnectModal(const std::string& reason);

    std::function<void()> onCoopStateUpdated_;
    std::string contentDataDir_ = "Resources/data";
    bool coopSchedulerActive_ = false;
    bool combatEndTransitionDeferred_ = false;
    std::optional<unsigned> transitionFrame_;
    std::optional<RunPhase> roomInFlight_;
    cocos2d::RefPtr<cocos2d::Scene> queuedScene_;
};

} // namespace spire
