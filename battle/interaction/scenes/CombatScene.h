#pragma once
#include "application/scenes/SceneNavigator.h"
#include "battle/rendering/playback.hpp"
#include "run/rendering/route_map.hpp"
namespace spire {
// RunState owns the combat and its service. The scene only owns the input and
// the renderer. Playback consumes each event batch once, even on fast-forward.
class CombatScene final : public cocos2d::Scene, public battle::ui::IBattleSessionFlow,
                                 public battle::ui::IDeckViewData, public battle::ui::IGameFlowHandler {
public:
    CREATE_FUNC(CombatScene);
    static cocos2d::Scene* createScene();
    bool init() override;
    void update(float dt) override;
    void onExit() override;
    const render::BattleRenderer* presentation() const;
    bool closeRoutePreview();
    bool handleBackKey();
    void notifyBattleFinished() override;
    bool networked() const override { return run.isMultiplayer(); }
    void requestAbandonBattle() override;
    void onPauseRequested() override;
    void onResumeRequested() override;
    void onReturnToMenuRequested() override;
    void onRestartRequested() override;
    void onRouteRequested() override;
    std::vector<battle::BattleCardView> getDeckCards() const override;

private:
    bool paused();
    void detach();
    void recordBattleEvents(const std::vector<battle::BattleEvent>& events);
    std::vector<battle::BattleEnemyView> previousEnemies;
    SceneNavigator& nav = SceneNavigator::instance();
    RunState& run = nav.run();
    battle::ui::BattleInteractionLayer* layer = nullptr;
    std::unique_ptr<render::BattleRenderer> renderer;
    std::unique_ptr<render::Playback> playback;
    render::RouteMap* route = nullptr;
    cocos2d::Label* notice = nullptr;
    std::uint64_t version = 0, noticeSeq = 0;
    float playingElapsed_ = 0.0f;
    bool skip = false, finished = false, suspended = false;
};
} // namespace spire
