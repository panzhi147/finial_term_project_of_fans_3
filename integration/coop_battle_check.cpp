#include "run/logic/core/model/RunState.h"
#include "run/logic/core/multiplayer/CoopAuthority.h"
#include "run/logic/core/multiplayer/RunStateSnapshot.h"
#include <iostream>
#include <stdexcept>

using namespace spire;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)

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
    std::cout << "OK: client projection, target IDs, authority, ready/undo, combat exit\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
