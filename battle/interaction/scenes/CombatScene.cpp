#include "shared/EventLog.h"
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
    journal::view("查看战斗状态");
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
    // Network envelopes already include the authoritative visual event batch.
    if (!run.isMultiplayer()) {
        previousEnemies = run.battleService()->view().enemies;
        playback->onBatch = [this](const auto& batch) { recordBattleEvents(batch); };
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
            closeRoutePreview();
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse, this);
    auto* skipTouch = EventListenerTouchOneByOne::create();
    skipTouch->setSwallowTouches(false);
    skipTouch->onTouchBegan = [this](Touch*, Event*) {
        if (playback && playback->playing() && playingElapsed_ >= 0.15f && !paused() && !route) {
            skip = true;
        }
        return false;
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(skipTouch, this);
    auto* keys = EventListenerKeyboard::create();
    keys->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
        if (code == EventKeyboard::KeyCode::KEY_SPACE && !paused() && !route) skip = true;
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, this);
    scheduleUpdate();
    return true;
}

void CombatScene::recordBattleEvents(const std::vector<battle::BattleEvent>& events) {
    using E = battle::BattleEventType;
    using std::to_string;
    const auto& service = *run.battleService();
    const auto& view = service.view();
    auto name = [&](battle::EntityId id) -> std::string {
        if (!id) return "系统";
        for (const auto& a : view.party)
            if (a.id == id) return "玩家" + to_string(id);
        for (const auto& e : view.enemies)
            if (e.id == id) return run.catalog().enemy(e.defId).name;
        return renderer->entityName(id);
    };
    bool snapshot = false;
    for (const auto& event : events) {
        const auto source = name(event.source);
        const auto target = name(event.target);
        const auto amount = to_string(event.amount);
        const auto payload = to_string(event.payload);
        auto card = [&] { return renderer->displayText("card." + payload); };
        std::string line;
        switch (event.type) {
        case E::BattleStarted:
            line = "【战斗开始】第" + to_string(view.round) + "回合；我方：";
            for (const auto& a : view.party)
                line += name(a.id) + " " + characterNameCn(run.localPlayer().characterClass) + " " +
                        to_string(a.hp) + "/" + to_string(a.maxHp);
            line += "；敌人：";
            for (const auto& e : view.enemies)
                line += name(e.id) + " " + to_string(e.hp) + "/" + to_string(e.maxHp) + " ";
            snapshot = true;
            break;
        case E::CardPlayed:
            line = "【打出卡牌】" + source + " " + card();
            if (event.target) line += " → " + target;
            break;
        case E::CardDrawn: line = "【抽牌】" + target + " 抽到【" + card() + "】"; break;
        case E::CardDiscarded: line = "【弃牌】" + target + " 弃掉【" + card() + "】"; break;
        case E::CardExhausted: line = "【消耗】" + target + " 消耗【" + card() + "】"; break;
        case E::DeckShuffled: line = "【洗牌】" + target + " 重洗 " + amount + " 张"; break;
        case E::PotionUsed: line = "【使用药水】" + source + " " + renderer->displayText("potion." + payload); break;
        case E::Damage:
            line = "【伤害】" + source + " 对 " + target + " 造成 " + amount +
                   " 点伤害（格挡 " + to_string(event.blocked) + "）";
            break;
        case E::Heal: line = "【治疗】" + target + " 回复 " + amount + " 点生命"; break;
        case E::BlockGain: line = "【格挡】" + target + " 获得 " + amount + " 点格挡"; break;
        case E::BlockCleared: line = "【格挡】" + target + " 清除 " + amount + " 点格挡"; break;
        case E::StatusApplied:
            line = "【状态】" + target + " " + powerNameCn(static_cast<PowerId>(event.payload - 1)) +
                   (event.amount > 0 ? " +" : " ") + amount;
            break;
        case E::Death: line = "【死亡】" + target + " 倒地"; break;
        case E::EnemyActed:
            line = "【敌人行动】" + source + " 使用招式 #" + payload;
            // The stable view already contains the next intent.
            for (const auto& e : previousEnemies) {
                if (e.id != event.source || e.intentMove != event.payload) continue;
                if (!e.intentName.empty()) line = "【敌人行动】" + source + " 使用 " + e.intentName;
                for (auto id : e.intentTargets) line += " → " + name(id);
            }
            break;
        case E::RoundStarted:
            line = "【回合开始】第" + amount + "回合";
            snapshot = true;
            break;
        case E::PlayerTurnEnded: line = "【回合结束】玩家阶段结束"; break;
        case E::BattleEnded: {
            const auto& stats = service.outcome().stats;
            line = std::string("【战斗结束】") + (event.amount ? "胜利" : "失败") + "；回合数 " +
                   to_string(view.round) + "；玩家1：出牌 " + to_string(stats.cardsPlayed) +
                   "、造成伤害 " + to_string(stats.damageDealt) + "、承受伤害 " +
                   to_string(stats.damageTaken) + "；随机种子 " + to_string(run.rng().masterSeed());
            snapshot = true;
            break;
        }
        }
        journal::write(line);
    }
    previousEnemies = view.enemies;
    if (snapshot) journal::snapshot(run);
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
    if (playback->playing() && !paused() && !route) {
        playingElapsed_ += dt;
    } else {
        playingElapsed_ = 0.0f;
    }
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

bool CombatScene::closeRoutePreview() {
    if (!route) return false;
    journal::view("关闭地图");
    route->removeFromParent();
    route = nullptr;
    if (layer && !paused() && (!playback || !playback->playing())) {
        suspended = false;
        layer->setInputSuspended(false);
    }
    return true;
}

bool CombatScene::handleBackKey() {
    if (closeRoutePreview()) return true;
    if (layer && layer->handleBackAction()) return true;
    return false;
}

void CombatScene::notifyBattleFinished() { finished = true; }

void CombatScene::requestAbandonBattle() { nav.abandonRun(); }

void CombatScene::onPauseRequested() { if (!paused()) nav.togglePauseMenu(this); }

void CombatScene::onResumeRequested() { if (paused()) nav.togglePauseMenu(this); }

void CombatScene::onReturnToMenuRequested() { nav.saveAndReturnToTitle(); }

void CombatScene::onRestartRequested() {
    const auto seed = run.rng().masterSeed();
    const auto hero = run.localPlayer().characterClass;
    if (!run.isMultiplayer()) journal::leave("重新开始");
    detach();
    nav.startNewRun(seed, hero);
}

void CombatScene::onRouteRequested() {
    if (route || paused()) return;
    journal::view("查看地图全貌");
    route = render::RouteMap::create();
    route->setName("route_preview");
    addChild(route, 60);
    route->present(makeRouteView(run, true));
    rooms::bindMapInput(route, true, [this]() { closeRoutePreview(); });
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
