#include "battle/interaction/scenes/CombatScene.h"
#include "battle/interaction/scenes/ServiceCombatScene.h"
#include "global/rendering/ui/UiTheme.h"
#include "run/rendering/MapView.hpp"
#include "run/interaction/MapInput.h"
#include "run/rendering/run_visuals.hpp"

namespace spire {
namespace input = battle::ui;
using namespace cocos2d;
cocos2d::Scene* CombatScene::createScene() { return CombatScene::create(); }
cocos2d::Scene* createServiceCombatScene() { return CombatScene::createScene(); }
const render::BattleRenderer* battlePresentation(cocos2d::Scene* scene) {
    auto* s = dynamic_cast<CombatScene*>(scene);
    return s ? s->presentation() : nullptr;
}

bool CombatScene::init() {
    if (!Scene::init() || !run.battleService()) return false;
    layer = input::BattleInteractionLayer::create();
    if (!layer) return false;
    addChild(layer);
    auto style = render::battleAppearance(run.catalog(), run.presets());
    style.floor = run.totalFloor();
    style.goldCount = run.localPlayer().gold;
    style.deckSize = static_cast<int>(run.localDeck().size());
    renderer = std::make_unique<render::BattleRenderer>(*layer, std::move(style));
    playback = std::make_unique<render::Playback>(*renderer);
    playback->onShake = [this](Node* arena, float intensity) {
        if (nav.settings().screenShake) UiTheme::shake(arena, intensity);
    };
    if (run.isMultiplayer()) {
        notice = UiTheme::makeLabel("", 16.f, Color3B::YELLOW);
        notice->setPosition({640, 627});
        addChild(notice, 50);
        noticeSeq = nav.coopNoticeSeq();
        version = run.stateVersion();
    }
    playback->tick(*run.battleService(), 0);
    layer->bind(run.battleService(), renderer.get(), renderer.get(), this, this,
                nullptr, nullptr, nullptr, nullptr, this);
    layer->setMode(input::InteractionMode::Battle);

    auto* mouse = EventListenerMouse::create();
    mouse->onMouseMove = [this](EventMouse* e) {
        if (!renderer || paused() || !nav.settings().showHoverTooltip) return;
        Vec2 p(e->getCursorX(), e->getCursorY());
        if (!route) renderer->hoverAt(p);
    };
    mouse->onMouseDown = [this](EventMouse* e) {
        if (!route || paused()) return;
        auto* back = route->getChildByName("MapCloseButton");
        if (back && back->getBoundingBox().containsPoint({e->getCursorX(), e->getCursorY()})) {
            route->removeFromParent();
            route = nullptr;
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse, this);
    auto* keys = EventListenerKeyboard::create();
    keys->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
        if (code == EventKeyboard::KeyCode::KEY_SPACE && !paused() && !route) skip = true;
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, this);
    scheduleUpdate();
    return true;
}

void CombatScene::update(float dt) {
    auto* service = run.battleService();
    if (!service || !layer) return;
    if (notice && noticeSeq != nav.coopNoticeSeq()) {
        noticeSeq = nav.coopNoticeSeq();
        notice->setString(nav.coopNoticeText());
    }
    if (!paused() && !route) {
        playback->speed = nav.settings().fastMode ? 2.f : 1.f;
        if (run.isMultiplayer() && nav.hasPendingCoopVisualEvents())
            run.appendNetworkEvents(nav.drainCoopVisualEvents());
        playback->tick(*service, dt, skip);
        // A ready/undo snapshot can change the view without an animation.
        if (run.isMultiplayer() && !playback->playing() && version != run.stateVersion()) {
            version = run.stateVersion();
            renderer->present(service->view());
        }
        skip = false;
    }
    const bool locked = paused() || route || playback->playing();
    if (locked != suspended) {
        suspended = locked;
        layer->setInputSuspended(locked);
    }
    if (!locked && !nav.isSceneTransitioning() && (finished || service->finished())) {
        const bool victory = service->outcome().victory;
        // Never destroy the service from inside a QA input callback.
        detach();
        if (run.isMultiplayer()) {
            nav.completeDeferredCombatEndTransition();
            return;
        }
        run.finishCombat(victory);
        nav.enterCurrentRoom();
    }
}

void CombatScene::onExit() {
    detach();
    Scene::onExit();
}

const render::BattleRenderer* CombatScene::presentation() const { return renderer.get(); }

void CombatScene::notifyBattleFinished() { finished = true; }

void CombatScene::requestAbandonBattle() { nav.abandonRun(); }

void CombatScene::onPauseRequested() { if (!paused()) nav.togglePauseMenu(this); }

void CombatScene::onResumeRequested() { if (paused()) nav.togglePauseMenu(this); }

void CombatScene::onReturnToMenuRequested() { nav.saveAndReturnToTitle(); }

void CombatScene::onRestartRequested() {
    const auto seed = run.rng().masterSeed();
    const auto hero = run.localPlayer().characterClass;
    detach();
    nav.startNewRun(seed, hero);
}

void CombatScene::onRouteRequested() {
    if (route || paused()) return;
    route = render::RouteMap::create();
    route->setName("route_preview");
    addChild(route, 60);
    route->present(makeRouteView(run, true));
    rooms::bindMapInput(route, true);
    route->focus(std::to_string(run.currentNodeId().value()));
    layer->setInputSuspended(true);
    suspended = true;
}

std::vector<battle::BattleCardView> CombatScene::getDeckCards() const {
    std::vector<battle::BattleCardView> deck;
    for (const auto& c : run.localDeck()) {
        const auto& d = run.catalog().card(run.catalog().cardId(c.defId));
        auto& v = deck.emplace_back();
        v.uid = c.uid.value();
        v.defId = d.id;
        v.nameKey = d.key;
        v.upgraded = c.upgraded;
        v.type = d.type;
        v.target = d.target;
        v.cost = c.upgraded && d.upgradedCost >= 0 ? d.upgradedCost : d.cost;
        v.starCost = c.starCost();
        v.exhaust = c.isExhaust();
        v.ethereal = c.isEthereal();
        v.retain = c.isRetain();
        v.xCost = c.isXCost();
    }
    return deck;
}

bool CombatScene::paused() { return getChildByName("pause_overlay") || getChildByName("coop_disconnect_overlay"); }

void CombatScene::detach() {
    if (!layer) return;
    unscheduleUpdate();
    layer->unbind();
    playback.reset();
    renderer.reset();
    layer->removeFromParent();
    layer = nullptr;
}
} // namespace spire
