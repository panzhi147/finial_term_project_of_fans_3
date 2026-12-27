#include "run/interaction/RoomActions.h"
#include "run/rendering/event_panel.hpp"
#include "ui/CocosGUI.h"
#include "run/rendering/scenes/NeowScene.h"
#include "run/logic/core/model/EventModel.h"
#include "application/scenes/SceneNavigator.h"
#include "run/rendering/ui/CardAnimEffects.h"
#include "run/rendering/ui/DeckViewerOverlay.h"
#include "run/rendering/ui/TopHudBar.h"
#include "global/rendering/ui/UiTheme.h"

USING_NS_CC;

namespace spire {

Scene* NeowScene::createScene() {
    return NeowScene::create();
}

bool NeowScene::init() {
    if (!Scene::init()) return false;

    auto& run = SceneNavigator::instance().run();

    auto* hud = TopHudBar::create(run);
    hud->setOnDeckClicked([this, &run]() {
        auto* ov = DeckViewerOverlay::create("当前牌组", run.localDeck());
        ov->setName("modal_overlay");
        addChild(ov, 30);
    });
    addChild(hud, 15);

    const EventDef* neow = run.activeEvent();
    EventDef fallback;
    fallback.id = "fallback";
    fallback.title = "涅奥的赐福";
    fallback.body = "选择你的起始赐福。";
    fallback.image = "event_neow";
    auto panel = render::buildEventPanel(this, neow ? *neow : fallback, true);
    auto* choiceContainer = panel.choices;


    auto* waitLabel = UiTheme::makeLabel("", 18.0f, theme::kGreenText, TextHAlignment::CENTER, 600.0f);
    waitLabel->setPosition(Vec2(845.0f, 240.0f));
    waitLabel->setVisible(false);
    addChild(waitLabel, 4);

    Label* coopRosterLbl = nullptr;
    Label* coopNoticeLbl = nullptr;
    if (run.isMultiplayer()) {
        coopRosterLbl = UiTheme::makeLabel("", 14.0f, theme::kCreamText, TextHAlignment::CENTER, 610.0f);
        coopRosterLbl->setPosition(Vec2(845.0f, 102.0f));
        addChild(coopRosterLbl, 5);

        coopNoticeLbl = UiTheme::makeLabel("", 14.0f, theme::kRedText, TextHAlignment::CENTER, 610.0f);
        coopNoticeLbl->setPosition(Vec2(845.0f, 134.0f));
        addChild(coopNoticeLbl, 5);
    }

    auto refreshCoop = [&run, hud, choiceContainer, waitLabel, coopRosterLbl]() {
        if (hud) hud->refresh();
        if (!run.isMultiplayer()) return;
        const bool chosen = run.hasPlayerResolvedEvent(run.localPlayerId());
        if (chosen) {
            choiceContainer->setVisible(false);
            waitLabel->setVisible(true);
            const std::string& sum = run.eventSummaryForPlayer(run.localPlayerId());
            std::string txt = sum.empty() ? "已选择赐福！" : sum;
            txt += "\n等待队友完成 (" + std::to_string(run.roomReadyCount()) + "/" +
                   std::to_string(run.requiredRoomReadyCount()) + ")...";
            waitLabel->setString(txt);
        }
        if (coopRosterLbl) {
            std::string roster;
            for (const Player* p : run.partyPlayers()) {
                if (!p) continue;
                if (!roster.empty()) roster += "   |   ";
                const bool done = run.hasPlayerResolvedEvent(p->uid) || run.isPlayerRoomReady(p->uid);
                roster += p->name() + (run.offline(p->uid) ? " [离线]" : done ? " [已选]" : " [选择中]");
            }
            coopRosterLbl->setString(roster);
        }
    };

    if (run.isMultiplayer()) {
        SceneNavigator::instance().setOnCoopStateUpdated(refreshCoop);
        rooms::watchNotice(coopNoticeLbl);
    }

    if (neow && !neow->choices.empty()) {
        rooms::bindChoices(choiceContainer, *neow,
            [this, &run, hud, refreshCoop](const EventChoiceDef& ch) {
                chooseBlessing(run, hud, ch, refreshCoop);
            });
    }

    refreshCoop();
    return true;
}

} // namespace spire
