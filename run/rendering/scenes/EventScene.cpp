#include "run/rendering/event_panel.hpp"
#include "ui/CocosGUI.h"
#include "run/interaction/RoomActions.h"
#include "run/rendering/scenes/EventScene.h"
#include "run/logic/core/model/EventModel.h"
#include "application/scenes/SceneNavigator.h"
#include "run/rendering/ui/CardAnimEffects.h"
#include "run/rendering/ui/DeckViewerOverlay.h"
#include "run/rendering/ui/TopHudBar.h"
#include "global/rendering/ui/UiTheme.h"

USING_NS_CC;

namespace spire {

Scene* EventScene::createScene() {
    return EventScene::create();
}

bool EventScene::init() {
    if (!Scene::init()) return false;

    auto& run = SceneNavigator::instance().run();

    auto* hud = TopHudBar::create(run);
    hud->setOnDeckClicked([this, &run]() {
        addChild(DeckViewerOverlay::create("当前牌组", run.localDeck()), 30);
    });
    addChild(hud, 20);

    const EventDef* ev = run.activeEvent();
    EventDef fallback;
    fallback.id = "fallback";
    fallback.title = "未知事件";
    fallback.body = "前方的走廊寂静无声。";
    fallback.image = "event_big_fish";
    auto panel = render::buildEventPanel(this, ev ? *ev : fallback, true);
    auto* choiceContainer = panel.choices;
    auto* body = panel.body;


    auto* continueBtn = UiTheme::makeButton(run.isMultiplayer() ? "准备前进" : "继续前进", Size(270.0f, 50.0f), [] { rooms::leave(SceneNavigator::instance()); }, true, 19.0f);
    continueBtn->setPosition(Vec2(845.0f, 185.0f));
    continueBtn->setVisible(false);
    addChild(continueBtn, 5);

    auto showFinished = [&run, hud, body, choiceContainer, continueBtn](const std::string& summary) { finishEvent(run, hud, body, choiceContainer, continueBtn, summary); };

    std::function<void()> updateEventCoop;
    Label* coopRosterLbl = nullptr;
    if (run.isMultiplayer()) {
        coopRosterLbl = UiTheme::makeLabel("", 14.0f, theme::kCreamText, TextHAlignment::CENTER, 600.0f);
        coopRosterLbl->setPosition(Vec2(845.0f, 118.0f));
        addChild(coopRosterLbl, 5);

        updateEventCoop = [&run, hud, body, choiceContainer, continueBtn, coopRosterLbl]() {
            if (hud) hud->refresh();
            const PlayerId myId = run.localPlayerId();
            if (run.hasPlayerResolvedEvent(myId)) {
                choiceContainer->setVisible(false);
                const std::string& sum = run.eventSummaryForPlayer(myId);
                body->setString(sum.empty() ? "你已完成本次事件抉择，点击下方「准备前进」与队友同步继续。" : sum);
                continueBtn->setVisible(true);
                const bool meReady = run.isPlayerRoomReady(myId);
                const std::string prog = std::to_string(run.roomReadyCount()) + "/" + std::to_string(run.requiredRoomReadyCount());
                if (auto* lbl = dynamic_cast<Label*>(continueBtn->getChildByName("btn_label"))) {
                    lbl->setString(meReady ? ("等待队友 (" + prog + ") · 取消") : ("准备前进 (" + prog + ")"));
                }
            }
            if (coopRosterLbl) {
                std::string txt;
                for (const Player* p : run.partyPlayers()) {
                    if (!p) continue;
                    if (!txt.empty()) txt += "   ";
                    txt += p->name();
                    if (run.offline(p->uid)) txt += " [离线]";
                    else if (run.isPlayerRoomReady(p->uid)) txt += "[已准备]";
                    else if (run.hasPlayerResolvedEvent(p->uid)) txt += "[已抉择]";
                    else txt += "[选择中]";
                }
                coopRosterLbl->setString(txt);
            }
        };
        SceneNavigator::instance().setOnCoopStateUpdated(updateEventCoop);
        auto* noticeLbl = UiTheme::makeLabel("", 14.0f, theme::kRedText, TextHAlignment::CENTER, 600.0f);
        noticeLbl->setPosition(Vec2(845.0f, 146.0f));
        addChild(noticeLbl, 5);
        rooms::watchNotice(noticeLbl);
    }

    if (run.hasPlayerResolvedEvent(run.localPlayerId())) {
        const std::string& sum = run.eventSummaryForPlayer(run.localPlayerId());
        choiceContainer->setVisible(false);
        body->setString(sum.empty() ? "事件已完成，可以继续前进了。" : sum);
        continueBtn->setVisible(true);
    } else if (ev && !ev->choices.empty()) {
        rooms::bindChoices(choiceContainer, *ev,
            [this, &run, showFinished](const EventChoiceDef& ch) {
                chooseEvent(run, ch, showFinished);
            });
    } else {
        continueBtn->setVisible(true);
    }

    if (updateEventCoop) {
        updateEventCoop();
    }

    return true;
}

} // namespace spire
