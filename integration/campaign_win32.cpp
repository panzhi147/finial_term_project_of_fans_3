#include "run/logic/core/multiplayer/CoopAuthority.h"
#include "application/AppDelegate.h"
#include "run/logic/core/model/SaveManager.h"
#include "run/logic/core/multiplayer/RunStateSnapshot.h"
#include "run/rendering/ui/DeckViewerOverlay.h"
#include "application/scenes/SceneNavigator.h"
#include "battle/interaction/scenes/ServiceCombatScene.h"
#include "global/rendering/scenes/TitleScene.h"
#include "global/rendering/scenes/MultiplayerLobbyScene.h"
#include "run/rendering/scenes/NeowScene.h"
#include "run/rendering/scenes/MapScene.h"
#include "run/rendering/route_map.hpp"
#include "run/rendering/scenes/TreasureScene.h"
#include "run/rendering/scenes/ShopScene.h"
#include "run/rendering/scenes/EventScene.h"
#include "run/rendering/scenes/RestScene.h"
#include "run/rendering/scenes/GameOverScene.h"
#include "run/rendering/ui/RewardOverlay.h"
#include "battle/rendering/battle_renderer.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace spire::render { std::size_t testEventPanels(); }
namespace {
using namespace cocos2d;
using namespace spire;
using Mouse = EventMouse;
using Type = Mouse::MouseEventType;
#define REQUIRE(e) do { if (!(e)) throw std::runtime_error(#e); } while (false)
Director* director;
Scene* scene() { return director->getRunningScene(); }
void frames(int count = 14) {
    while (count-- > 0) director->mainLoop(.05f);
}
void skipAnimations() {
    EventKeyboard key(EventKeyboard::KeyCode::KEY_SPACE, true);
    director->getEventDispatcher()->dispatchEvent(&key);
    frames(2);
}
void capture(const std::string& name) {
    if (!std::getenv("SPIRE_QA_CAPTURE")) return;
    auto success = std::make_shared<bool>(false);
    utils::captureScreen([success](bool ok, const std::string&) { *success = ok; }, name + ".png");
    for (int i = 0; i < 200 && !*success; ++i) frames(1);
    REQUIRE(*success);
}
void mouse(Type type, Vec2 p) {
    Mouse e(type);
    e.setCursorPosition(p.x, p.y);
    e.setMouseButton(Mouse::MouseButton::BUTTON_LEFT);
    director->getEventDispatcher()->dispatchEvent(&e);
}
void click(Vec2 p) {
    mouse(Type::MOUSE_DOWN, p);
    mouse(Type::MOUSE_UP, p);
    frames(2);
}
const render::BattleRenderer& uiBoard() {
    auto* r = battlePresentation(scene());
    REQUIRE(r);
    return *r;
}
Vec2 point(const Rect& box) {
    return uiBoard().canvas()->convertToWorldSpace({box.getMidX(), box.getMidY()});
}
void button(const std::string& name) { click(point(uiBoard().layout().buttons.at(name))); }

void touch(float x, float y) {
    std::intptr_t id = 0;
    auto* view = director->getOpenGLView();
    y = 720.f - y;
    view->handleTouchesBegin(1, &id, &x, &y);
    view->handleTouchesEnd(1, &id, &x, &y);
    frames(2);
}

void selectionChecks() {
    RunState original;
    original.startNewRun(7);
    auto& card = original.masterDeck().front();
    card.minPick = 0;
    card.maxPick = 2;
    RunState restored;
    REQUIRE(SaveManager::deserializeFromJson(SaveManager::serializeToJson(original), restored));
    REQUIRE(restored.masterDeck().front().minPick == 0 && restored.masterDeck().front().maxPick == 2);
    REQUIRE(!restored.masterDeck().back().minPick);
    StateSnapshotEnvelope packet;
    packet.stateJson = RunStateSnapshot::serializeStateJson(original);
    RunState client;
    REQUIRE(RunStateSnapshot::applySnapshot(client, packet));
    REQUIRE(client.masterDeck().front().minPick == 0 && client.masterDeck().front().maxPick == 2);
    REQUIRE(!SaveManager::deserializeFromJson(R"({"deck":[{"minPick":2,"maxPick":1}]})", restored));
    packet.stateJson = R"({"deck":[{"maxPick":2}]})";
    REQUIRE(!RunStateSnapshot::applySnapshot(client, packet));

    std::vector<CardInstance> cards(original.masterDeck().begin(), original.masterDeck().begin() + 3);
    for (int count : {0, 1, 2}) {
        int submitted = -1;
        auto* choice = DeckViewerOverlay::createCombatChoice("Choice", cards, {0, 2},
            [&](const auto& ids) { submitted = static_cast<int>(ids.size()); });
        REQUIRE(choice);
        scene()->addChild(choice, 100);
        frames(2);
        for (int i = 0; i < count; ++i) touch(260 + i * 250.f, 446);
        if (count == 2) touch(760, 446);
        touch(640, 46);
        REQUIRE(submitted == count);
    }
}

bool hasText(Node* node, const std::string& text) {
    if (!node->isVisible()) return false;
    if (auto* label = dynamic_cast<Label*>(node))
        if (label->getString().find(text) != std::string::npos) return true;
    for (auto* child : node->getChildren())
        if (hasText(child, text)) return true;
    return false;
}

void exercise() {
    auto& nav = SceneNavigator::instance();
    auto& run = nav.run();
    frames();
    REQUIRE(dynamic_cast<TitleScene*>(scene()));
    REQUIRE(run.presets().size() == 4);
    std::string reload;
    REQUIRE(nav.reloadContent(reload));
    capture("01-title");
    REQUIRE(render::testEventPanels() == ContentDatabase::instance().allEvents().size());
    selectionChecks();
    std::cerr << "title ready" << std::endl;
    nav.startNewRun(41, CharacterClass::Ironclad);
    frames();
    REQUIRE(dynamic_cast<NeowScene*>(scene()));
    capture("01-blessing");
    REQUIRE(run.masterDeck().size() == run.presets().at("ironclad").startingDeck.size());
    const auto beforeBlessing = run.player().maxHp();
    touch(889, 350); // First blessing grants eight maximum HP
    frames();
    REQUIRE(dynamic_cast<MapScene*>(scene()));
    REQUIRE(run.player().maxHp() == beforeBlessing + 8);
    capture("02-map");
    const auto next = run.map().reachableNextNodes(run.currentNodeId());
    REQUIRE(!next.empty());
    auto* route = dynamic_cast<render::RouteMap*>(scene()->getChildByName("route_map"));
    REQUIRE(route && route->focus(std::to_string(next.front().value())));
    auto node = route->nodePosition(std::to_string(next.front().value()));
    REQUIRE(node && route->hitRoute(*node) == std::to_string(next.front().value()));
    touch(node->x, node->y);
    REQUIRE(run.currentNodeId() == next.front());
    frames();
    skipAnimations();
    REQUIRE(run.battleService());
    REQUIRE(!nav.reloadContent(reload));
    capture("03-battle");
    std::cerr << "battle ready" << std::endl;
    click(point(uiBoard().layout().piles.at(battle::PileType::Draw)));
    REQUIRE(uiBoard().viewingDeck());
    click({55, 690});
    REQUIRE(!uiBoard().viewingDeck());
    button("DeckButton");
    REQUIRE(uiBoard().viewingDeck());
    click({322, 624});
    REQUIRE(uiBoard().viewingDeck());
    click({55, 690});
    button("MapButton");
    REQUIRE(scene()->getChildByName("route_preview"));
    click({55, 115});
    REQUIRE(!scene()->getChildByName("route_preview"));
    button("PauseButton");
    REQUIRE(scene()->getChildByName("pause_overlay"));
    capture("03-pause");
    nav.togglePauseMenu(scene());
    frames(2);

    // Resume a real combat entry from the profile created by this test.
    nav.saveAndReturnToTitle();
    frames();
    REQUIRE(nav.hasSavedRun() && nav.continueSavedRun());
    frames();
    skipAnimations();
    REQUIRE(run.battleService());
    std::cerr << "resume ready" << std::endl;
    int played = 0;
    for (int n = 0; n < 60 && run.battleService(); ++n) {
        auto& s = *run.battleService();
        const auto actor = s.view().party.at(0).id;
        REQUIRE(s.view().party.front().hp == run.player().hp());
        const auto options = s.options(actor);
        const auto& board = uiBoard().layout();
        bool didPlay = false;
        for (const auto& a : options) {
            if (a.kind != battle::ActionKind::PlayCard) continue;
            const auto it = std::find_if(board.cards.begin(), board.cards.end(),
                                         [&](const auto& v) { return v.id == a.itemUid; });
            REQUIRE(it != board.cards.end());
            auto origin = point(it->bounds);
            REQUIRE(uiBoard().hitCard(origin) == a.itemUid);
            auto dest = a.needsTarget ? point(board.units.at(a.targets.at(0))) : Vec2(640, 420);
            const auto size = s.view().party.front().hand.size();
            mouse(Type::MOUSE_DOWN, origin);
            mouse(Type::MOUSE_MOVE, dest);
            mouse(Type::MOUSE_UP, dest);
            REQUIRE(s.finished() || s.view().party.front().hand.size() < size);
            ++played;
            didPlay = true;
            break;
        }
        if (!didPlay) {
            const auto round = s.view().round;
            button("EndTurnButton");
            REQUIRE(!run.battleService() || s.finished() || s.view().round > round);
        }
        skipAnimations();
    }
    frames();
    REQUIRE(played > 0 && run.battleService() == nullptr && run.combat() == nullptr);
    REQUIRE(run.phase() == RunPhase::PostCombatReward);
    REQUIRE(dynamic_cast<RewardOverlay*>(scene()->getChildByName("modal_overlay")));
    capture("04-reward");
    std::cerr << "reward reached after " << played << " cards" << std::endl;
    const int gold = run.player().gold;
    const int amount = run.pendingRewards().gold;
    touch(640, 557);
    REQUIRE(amount > 0 && run.player().gold == gold + amount);
    touch(640, 108);
    frames();
    REQUIRE(run.phase() == RunPhase::MapScreen);
    for (auto type : {RoomType::Rest, RoomType::Shop, RoomType::Treasure, RoomType::Event}) {
        // Force a room type only on the test map; keep the real path and room logic.
        auto choices = run.map().reachableNextNodes(run.currentNodeId());
        REQUIRE(!choices.empty());
        auto* node = run.map().findNode(choices.front());
        node->type = type;
        REQUIRE(run.enterMapNode(node->id));
        nav.enterCurrentRoom();
        frames();
        capture("05-room-" + std::to_string(static_cast<int>(type)));
        if (type == RoomType::Rest) REQUIRE(dynamic_cast<RestScene*>(scene()));
        if (type == RoomType::Shop) REQUIRE(dynamic_cast<ShopScene*>(scene()));
        if (type == RoomType::Treasure) REQUIRE(dynamic_cast<TreasureScene*>(scene()));
        if (type == RoomType::Event) REQUIRE(dynamic_cast<EventScene*>(scene()));
        run.completeNonCombatRoomAndOpenMap();
        nav.gotoMap();
        frames();
    }
    nav.abandonRun();
    frames();
    REQUIRE(dynamic_cast<GameOverScene*>(scene()) && !nav.hasSavedRun());
    nav.gotoTitle();
    frames();
    touch(608, 148); // Silent crest
    touch(212, 452); // New run
    frames();
    REQUIRE(dynamic_cast<NeowScene*>(scene()));
    REQUIRE(run.player().characterClass == CharacterClass::Silent);
    REQUIRE(run.masterDeck().size() == run.presets().at("silent").startingDeck.size());
    REQUIRE(!run.battleService());
    // Use a small deterministic hand to exercise actual QA choice hitboxes.
    auto& deck = run.masterDeck();
    auto survivor = std::find_if(deck.begin(), deck.end(), [](const CardInstance& c) {
        return c.defId == "survivor";
    });
    REQUIRE(survivor != deck.end());
    std::iter_swap(deck.begin(), survivor);
    deck.resize(5);
    deck.front().minPick = 1;
    deck.front().maxPick = 2;
    run.completeNeowAndOpenMap();
    REQUIRE(run.enterMapNode(run.map().reachableNextNodes(run.currentNodeId()).at(0)));
    nav.enterCurrentRoom();
    frames();
    skipAnimations();
    auto& cards = uiBoard().layout().cards;
    const auto choiceCard = std::find_if(cards.begin(), cards.end(), [&](const auto& a) {
        return a.id == deck.front().uid.value();
    });
    REQUIRE(choiceCard != cards.end());
    mouse(Type::MOUSE_DOWN, point(choiceCard->bounds));
    mouse(Type::MOUSE_MOVE, {640, 420});
    mouse(Type::MOUSE_UP, {640, 420});
    skipAnimations();
    auto prompt = run.battleService()->pendingChoice();
    REQUIRE(prompt && prompt->minPick == 1 && prompt->maxPick == 2);
    auto proxyClick = [](const std::string& name) {
        auto* owner = uiBoard().canvas()->getParent();
        auto* proxy = owner->getChildByName(name);
        REQUIRE(proxy);
        const Rect bounds = proxy->getBoundingBox();
        click(owner->convertToWorldSpace({bounds.getMidX(), bounds.getMidY()}));
    };
    for (int i = 0; i < 2; ++i)
        proxyClick("ChoiceOption_" + std::to_string(prompt->options.at(i).id));
    capture("06-choice");
    proxyClick("ChoiceConfirmButton");
    skipAnimations();
    REQUIRE(!run.battleService()->pendingChoice());
    REQUIRE(run.battleService()->view().party.front().hand.size() == 2);
    std::cerr << "second run and range choice passed" << std::endl;
    nav.abandonRun();
    frames();
    REQUIRE(!nav.hasSavedRun());

    // A non-Ironclad boss drop and a shop purchase must use the displayed card.
    nav.startNewRun(47, CharacterClass::Regent);
    frames();
    run.completeNeowAndOpenMap();
    run.setCurrentRoomType(RoomType::Boss);
    run.finishCombat(true);
    nav.enterCurrentRoom();
    frames();
    REQUIRE(run.phase() == RunPhase::PostCombatReward);
    const auto& drops = run.localRewards();
    REQUIRE(drops.cardChoices.size() == 3);
    for (const auto& c : drops.cardChoices)
        REQUIRE(c.def() && (c.def()->cardClass == "Regent" || c.def()->cardClass == "Colorless"));
    const auto expected = drops.cardChoices[0].defId;
    const auto count = run.localDeck().size();
    touch(640, drops.relicId.empty() ? 502 : 448);
    capture("08-boss-offers");
    touch(350, 370);
    REQUIRE(run.localDeck().size() == count + 1 && run.localDeck().back().defId == expected);
    touch(640, 108);
    frames();
    REQUIRE(run.phase() == RunPhase::MapScreen);
    auto nextRoom = run.map().reachableNextNodes(run.currentNodeId());
    REQUIRE(!nextRoom.empty());
    run.map().findNode(nextRoom[0])->type = RoomType::Shop;
    REQUIRE(run.enterMapNode(nextRoom[0]));
    run.localPlayer().gold = 1000;
    nav.enterCurrentRoom();
    frames();
    auto& stock = run.localShop().cards;
    REQUIRE(stock.size() == 7 && stock[0].card.def()->cardClass == "Regent");
    REQUIRE(stock[5].card.def()->cardClass == "Colorless");
    capture("09-shop");
    nav.settings().showHoverTooltip = true;
    const auto goldBeforeHover = run.localPlayer().gold;
    auto hover = [](float x,float y) {
        mouse(Type::MOUSE_MOVE,{x,y});
        frames(1);
        auto* tip = scene()->getChildByName("ShopDetails");
        if (tip) {
            auto bounds = tip->getBoundingBox();
            REQUIRE(bounds.getMinX() >= 0 && bounds.getMaxX() <= 1280);
            REQUIRE(bounds.getMinY() >= 0 && bounds.getMaxY() <= 720);
        }
        return tip;
    };
    REQUIRE(hover(1046,472));
    REQUIRE(hasText(scene()->getChildByName("ShopDetails"),stock[6].card.displayName()));
    capture("11-hover-card");
    REQUIRE(hover(250,232));
    REQUIRE(hasText(scene()->getChildByName("ShopDetails"),"遗物"));
    capture("12-hover-relic");
    REQUIRE(hover(670,232));
    REQUIRE(hasText(scene()->getChildByName("ShopDetails"),"药水"));
    capture("13-hover-potion");
    REQUIRE(!hover(10,20) && run.localPlayer().gold==goldBeforeHover);
    REQUIRE(hover(230,472));
    touch(230, 472);
    REQUIRE(!scene()->getChildByName("ShopDetails"));
    REQUIRE(stock[0].sold && run.localDeck().back().defId == stock[0].card.defId);
    touch(910, 472);
    REQUIRE(stock[5].sold && run.localDeck().back().defId == stock[5].card.defId);
    auto& goods = run.localShop();
    run.localPlayer().gold=0;
    REQUIRE(hover(250,232));
    touch(250,232);
    REQUIRE(!goods.relics[0].sold && run.localPlayer().gold==0);
    run.localPlayer().gold=1000;
    const int cost=goods.relics[0].price+goods.potions[0].price;
    touch(250,232);
    REQUIRE(goods.relics[0].sold && !hover(250,232));
    REQUIRE(hover(670,232));
    touch(670,232);
    REQUIRE(goods.potions[0].sold && !hover(670,232));
    REQUIRE(run.localPlayer().gold==1000-cost);
    nav.abandonRun();
    frames();
    std::cerr << "boss reward and shop UI passed" << std::endl;

    // Exercise the same scene with a second player, without opening a network port.
    std::vector<CoopMemberSlot> members = {
        {PlayerId(1), "Host", CharacterClass::Ironclad, true, true},
        {PlayerId(2), "Guest", CharacterClass::Silent, true, true}
    };
    run.startNewCoopRun(41, members, SessionMode::CoopHost, PlayerId(2));
    // The same notification twice in one tick, then a new destination while
    // the first fade is running. Only the final room may own input callbacks.
    nav.enterCurrentRoom();
    REQUIRE(nav.isSceneTransitioning());
    nav.enterCurrentRoom();
    frames(1);
    REQUIRE(dynamic_cast<TransitionScene*>(scene()) && nav.isSceneTransitioning());
    nav.enterCurrentRoom();
    run.completeNeowAndOpenMap();
    nav.enterCurrentRoom();
    nav.enterCurrentRoom();
    frames(20);
    REQUIRE(!nav.isSceneTransitioning());
    REQUIRE(dynamic_cast<MapScene*>(scene()) && scene()->isRunning());
    auto* settled = scene();
    frames(10);
    REQUIRE(scene() == settled);
    std::cerr << "co-op transition re-entry and buffered room change passed" << std::endl;
    auto shopNode=run.map().reachableNextNodes(run.currentNodeId()).front();
    run.map().findNode(shopNode)->type=RoomType::Shop;
    REQUIRE(run.enterMapNode(shopNode));
    run.localPlayer().gold=1000;
    nav.enterCurrentRoom();
    frames();
    REQUIRE(hover(230,472) && hover(250,232) && hover(670,232));
    REQUIRE(run.localPlayer().gold==1000);
    const auto& coShop=run.localShop();
    const int spent=coShop.cards[0].price+coShop.relics[0].price+coShop.potions[0].price;
    touch(230,472);
    touch(250,232);
    touch(670,232);
    REQUIRE(coShop.cards[0].sold && coShop.relics[0].sold && coShop.potions[0].sold);
    REQUIRE(run.localPlayer().gold==1000-spent);
    run.completeNonCombatRoomAndOpenMap();
    Monster monster;
    monster.uid = MonsterInstanceId(1);
    monster.defId = "cultist";
    monster.initHp(80, 80);
    run.startCustomCombat({monster}, false, false);
    run.combat()->flushActions();
    nav.enterCurrentRoom();
    frames();
    auto* service = run.battleService();
    REQUIRE(service && service->view().readyActors == std::vector<battle::EntityId>{2});
    std::vector<GameCommand> requests;
    auto send = [&](const GameCommand& command) { requests.push_back(command); return true; };
    run.syncNetworkBattle(send);
    REQUIRE(uiBoard().layout().cards.size() == service->view().party.back().hand.size());
    capture("07-coop");
    for (bool ready : {true,false}) {
        GameCommand teammate;
        teammate.type=CoopCommandType::SetTurnReady;
        teammate.actorId=PlayerId(1);
        teammate.readyFlag=ready;
        REQUIRE(CoopAuthority::executeCommand(run,teammate).applied);
        run.syncNetworkBattle(send);
        frames();
        REQUIRE(hasText(scene(),"已结束")==ready);
        if (ready) capture("15-remote-ready");
    }
    for (bool ready : {true, false}) {
        button("EndTurnButton");
        REQUIRE(requests.size() == 1 && requests.front().actorId == PlayerId(2));
        REQUIRE(requests.front().type == CoopCommandType::SetTurnReady && requests.front().readyFlag == ready);
        auto result = CoopAuthority::executeCommand(run, requests.front());
        REQUIRE(result.applied);
        requests.clear();
        run.syncNetworkBattle(send);
        frames();
        REQUIRE(service->view().party.back().endedTurn == ready);
        if (ready) capture("14-team-ready");
    }
    run.syncNetworkBattle({});
    nav.disconnectMultiplayer(true);
    frames();
    REQUIRE(dynamic_cast<TitleScene*>(scene()));
    std::cerr << "coop input and ready/undo passed" << std::endl;
    nav.settings().cloudServer = "127.0.0.1:28793";
    nav.gotoMultiplayerLobby();
    frames();
    REQUIRE(dynamic_cast<MultiplayerLobbyScene*>(scene()));
    REQUIRE(nav.settings().cloudServer == "127.0.0.1:28793");
    touch(463.f, 405.f);
    REQUIRE(nav.settings().cloudServer == "127.0.0.1:27555");
    capture("10-lobby");
    nav.gotoTitle();
    frames();
    REQUIRE(dynamic_cast<TitleScene*>(scene()));
}
} // namespace

int main() {
    static_assert(sizeof(void*) == 4);
    try {
        AppDelegate app;
        director = cocos2d::Director::getInstance();
        REQUIRE(std::string(cocos2d::cocos2dVersion()) == "cocos2d-x-3.17");
        auto profile = std::filesystem::absolute("qa-profile");
        std::filesystem::create_directories(profile);
        cocos2d::FileUtils::getInstance()->setWritablePath(profile.generic_u8string() + "/");
        REQUIRE(app.applicationDidFinishLaunching());
        exercise();
        director->end();
        director->mainLoop();
        std::cout << "Win32 campaign smoke passed" << std::endl;
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Campaign failure: " << e.what() << std::endl;
        return 1;
    }
}
