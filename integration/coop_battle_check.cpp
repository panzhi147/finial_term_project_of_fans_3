#include "run/logic/core/model/RunState.h"
#include "run/logic/core/multiplayer/CoopAuthority.h"
#include "run/logic/core/multiplayer/RunStateSnapshot.h"
#include <iostream>
#include <stdexcept>

using namespace spire;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)

#include "global/logic/GameSession.h"
#include <thread>
#include <chrono>

struct TestSession : GameSession {
    using GameSession::beginNetworkSession;
    using GameSession::processNetworkCommands;
    std::string saveFilePath() const override { return {}; }
    std::string settingsFilePath() const override { return {}; }
};

template<class F> bool waitFor(F predicate) {
    for (int i=0; i<400; ++i) {
        if (predicate()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

void disconnectChecks(const char* data, const Monster& monster) {
    const PlayerId host(1), guest(2);
    for (int scenario=0; scenario<4; ++scenario) {
        TestSession session;
        auto server = std::make_shared<NetMultiplayerTransport>();
        NetMultiplayerTransport client;
        std::string error;
        CHECK(session.run().loadTeamCatalog(data,error));
        CHECK(server->startHost("Host","QA",0,41,0,&error));
        CHECK(client.connectToHost("127.0.0.1",server->boundPort(),"Guest",&error));
        CHECK(waitFor([&]{return server->connectedCount()==2;}));
        CHECK(server->hostEnterCharacterSelect());
        CHECK(waitFor([&]{return client.lobbyState().phase==LobbyPhase::CharacterSelect;}));
        CHECK(server->setLocalReady(true) && client.setLocalReady(true));
        CHECK(waitFor([&]{return server->canHostStartGame();}));
        CHECK(server->hostStartGame(41));
        StartRunPayload sp;
        CHECK(waitFor([&]{return server->consumeStartRun(sp);}));
        CHECK(waitFor([&]{return client.consumeStartRun(sp);}));
        session.setNetTransport(server);
        session.beginNetworkSession(41,sp.members);
        auto& run = session.run();
        run.completeNeowAndOpenMap();
        run.startCustomCombat({monster},false,false);
        auto* ce = run.combat();
        ce->flushActions();
        if (scenario==1) CHECK(ce->endPlayerTurnAs(host));
        if (scenario==2) CHECK(ce->endPlayerTurnAs(guest));
        if (scenario==3) {
            ce->beginCardChoice(CardChoicePurpose::DiscardFromHand,{1,2},"QA",guest);
            CHECK(ce->hasPendingCardChoice(guest));
            CHECK(ce->endPlayerTurnAs(host));
        }
        const auto seq=session.coopNoticeSeq();
        client.suspendGuest();
        CHECK(waitFor([&]{session.processNetworkCommands();return run.offline(guest);}));
        CHECK(!ce->hasAnyPendingCardChoice());
        CHECK(run.partyPlayers().size()==2 && run.requiredRoomReadyCount()==1);
        for(int i=0;i<5;++i) session.processNetworkCommands();
        CHECK(session.coopNoticeSeq()==seq+1);
        for(int turn=ce->turnNumber(); turn<=3; ++turn) {
            CHECK(ce->endPlayerTurnAs(host));
            ce->flushActions();
            CHECK(ce->turnNumber()==turn+1);
        }
        CHECK(ce->turnNumber()==4);
        NetMultiplayerTransport stranger;
        CHECK(!stranger.connectToHost("127.0.0.1",server->boundPort(),"Guest",&error));
        CHECK(client.reconnect(&error) && client.localPlayerId()==guest);
        CHECK(waitFor([&]{session.processNetworkCommands();return !run.offline(guest);}));
        CHECK(session.coopNoticeSeq()==seq+2);
        RunState mirror;
        mirror.startNewCoopRun(41,sp.members,SessionMode::CoopClient,guest);
        CHECK(waitFor([&]{
            for (auto& env : client.pollIncomingSnapshots())
                if (env.stateVersion==run.stateVersion() && !env.mapJson.empty() &&
                    RunStateSnapshot::applySnapshot(mirror,env)) return true;
            return false;
        }));
        CHECK(mirror.combat() && mirror.combat()->turnNumber()==4 && !mirror.offline(guest));
        CHECK(!run.offline(guest) && run.requiredRoomReadyCount()==2);
        CHECK(ce->endPlayerTurnAs(host) && ce->turnNumber()==4);
        GameCommand end;
        end.type=CoopCommandType::SetTurnReady;
        end.readyFlag=true;
        CHECK(client.sendCommand(end));
        CHECK(waitFor([&]{session.processNetworkCommands();return ce->turnNumber()==5;}));
        server->shutdown();
        CHECK(waitFor([&]{return !client.isConnected();}));
    }
}

int main(int argc, char** argv) try {
    using A = battle::ActionKind;
    CHECK(argc == 2);
    std::string error;
    RunState host, client;
    CHECK(host.loadTeamCatalog(argv[1], error));
    CHECK(client.loadTeamCatalog(argv[1], error));
    const std::vector<CoopMemberSlot> members = {
        {PlayerId(1), "Host", CharacterClass::Ironclad, true, true},
        {PlayerId(2), "Guest", CharacterClass::Ironclad, true, true}
    };
    host.startNewCoopRun(41, members, SessionMode::CoopHost, PlayerId(1));
    client.startNewCoopRun(41, members, SessionMode::CoopClient, PlayerId(2));
    host.completeNeowAndOpenMap();
    Monster target;
    target.uid = MonsterInstanceId(1); // Same numeric ID as the host
    target.defId = "cultist";
    target.initHp(80, 80);
    host.startCustomCombat({target}, false, false);
    host.combat()->flushActions();
    CHECK(RunStateSnapshot::applySnapshot(client, CoopAuthority::captureSnapshot(host, true)));
    std::vector<GameCommand> sent;
    auto enqueue = [&](const GameCommand& cmd) { sent.push_back(cmd); return true; };
    client.syncNetworkBattle(enqueue);
    auto* api = client.battleService();
    CHECK(api && api->view().party.size() == 2 && api->view().enemies.size() == 1);
    CHECK(api->view().readyActors == std::vector<battle::EntityId>{2});
    CHECK(api->options(1).empty());
    CHECK(!api->submit({A::EndTurn, 1}).accepted && sent.empty());
    const int initialHp = host.combat()->monsters().front().hp();
    const auto enemy = api->view().enemies.front().id;
    CHECK(enemy != 1 && enemy != 2);
    auto deliver = [&] {
        CHECK(sent.size() == 1 && sent.front().actorId == PlayerId(2));
        auto result = CoopAuthority::executeCommand(host, sent.front());
        if (!result.applied) throw std::runtime_error(result.rejectReason);
        sent.clear();
        CHECK(RunStateSnapshot::applySnapshot(client, result.snapshot));
        client.syncNetworkBattle(enqueue);
        client.appendNetworkEvents(result.snapshot.visualEvents);
        CHECK(client.battleService() == api);
    };
    const auto options = api->options(2);
    auto attack = std::find_if(options.begin(), options.end(), [enemy](const auto& o) {
        return o.kind == A::PlayCard && o.needsTarget && !o.targets.empty() && o.targets.front() == enemy;
    });
    CHECK(attack != options.end());
    CHECK(!api->submit({A::PlayCard, 2, attack->itemUid, 1}).accepted);
    CHECK(api->previewCard(2, attack->itemUid, enemy));
    CHECK(api->submit({A::PlayCard, 2, attack->itemUid, enemy}).accepted);
    CHECK(sent.size() == 1 && sent.front().targetMonster == target.uid && !sent.front().targetAlly.isValid());
    CHECK(client.combat()->monsters().front().hp() == initialHp && api->view().enemies.front().hp == initialHp);
    deliver();
    CHECK(api->view().enemies.front().hp < initialHp);
    const auto events = api->pollEvents();
    CHECK(std::any_of(events.begin(), events.end(), [&](const auto& ev) {
        return ev.type == battle::BattleEventType::Damage && ev.target == enemy;
    }));
    CHECK(api->pollEvents().empty());
    for (bool ready : {true, false}) {
        CHECK(api->submit({A::EndTurn, 2}).accepted);
        CHECK(sent.size() == 1 && sent.front().readyFlag == ready);
        CHECK(client.combat()->isPlayerTurnReady(PlayerId(2)) != ready);
        deliver();
        CHECK(api->view().party.back().endedTurn == ready);
        if (ready) CHECK(api->options(2).size() == 1);
    }
    host.finishCombat(true);
    CHECK(RunStateSnapshot::applySnapshot(client, CoopAuthority::captureSnapshot(host, true)));
    client.syncNetworkBattle(enqueue);
    CHECK(client.battleService() == api && api->finished());
    CHECK(api->outcome().victory && api->outcome().stats.cardsPlayed == 1);
    CHECK(api->pile(2, battle::PileType::Draw).empty());
    CHECK(!api->submit({A::EndTurn, 2}).accepted);
    disconnectChecks(argv[1],target);
    auto left = members;
    left[1].connected = false;
    host.startNewCoopRun(41,members,SessionMode::CoopHost,PlayerId(1));
    GameCommand abandon;
    abandon.type = CoopCommandType::AbandonRun;
    abandon.actorId = PlayerId(2);
    CHECK(!CoopAuthority::executeCommand(host,abandon).applied);
    host.completeNeowAndOpenMap();
    auto node = host.map().reachableNextNodes(host.currentNodeId()).front();
    host.map().findNode(node)->type = RoomType::Shop;
    host.mapVote().castVote(PlayerId(1),node);
    CHECK(host.reconcileMembers(left));
    CHECK(host.phase()==RunPhase::ShopScreen);
    CHECK(RunStateSnapshot::applySnapshot(client,CoopAuthority::captureSnapshot(host,true)));
    CHECK(client.offline(PlayerId(2)) && client.requiredRoomReadyCount()==1);
    CHECK(host.reconcileMembers(members));
    host.setPlayerRoomReady(PlayerId(1),true);
    CHECK(host.reconcileMembers(left));
    CHECK(host.phase()==RunPhase::MapScreen);
    std::cout << "OK: client projection, target IDs, authority, ready/undo, combat exit\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
