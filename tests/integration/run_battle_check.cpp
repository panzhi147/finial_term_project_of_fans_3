#include "run/logic/match.hpp"
#include <spire/battle/content_loader.hpp>
#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace b = spire::battle;
using namespace spire;

static void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

static void checkReplay(MatchConfig config, const b::ContentRegistry& db, const b::EffectLibrary& effects) {
    auto& deck = config.party.front().character.deck;
    auto it = std::find_if(deck.begin(), deck.end(), [&](const auto& c) { return c.defId == db.cardId("survivor"); });
    check(it != deck.end(), "survivor missing");
    it->minPick = 0;
    it->maxPick = 2;
    Match run(db, effects, config);
    std::stringstream bytes;
    check(run.writeReplay(bytes), "writeReplay failed");
    MatchConfig restored;
    std::vector<Command> inputs;
    check(Match::readReplay(bytes, restored, inputs), "readReplay failed");
    const auto& after = restored.party.at(0).character.deck.at(it - deck.begin());
    check(after.uid == it->uid && after.defId == it->defId, "replay card identity changed");
    check(after.minPick == it->minPick && after.maxPick == it->maxPick,
          "replay lost the survivor instance override [0,2] during Match::writeReplay/readReplay");
}

static void checkSettlement(const MatchConfig& config, const b::ContentRegistry& db, const b::EffectLibrary& effects) {
    Match run(db, effects, config);
    const auto id = config.party.front().character.id;
    const auto deckSize = config.party.front().character.deck.size();
    check(run.page() == Page::Route && !run.battle(), "unexpected initial page");
    check(run.apply({CommandType::Route, id, 0}), "cannot enter first route");
    check(run.page() == Page::Battle && run.battle(), "no battle");
    check(run.finishBattle() == run::Settlement::Pending, "premature settlement");
    auto& service = *run.battle();
    auto events = service.pollEvents().size();
    for (int steps = 0; !service.finished() && steps < 400; ++steps) {
        if (auto q = service.pendingChoice()) {
            std::vector<b::EntityId> picks;
            for (int i = 0; i < q->minPick; ++i) picks.push_back(q->options.at(i).id);
            check(service.submitChoice(q->requestId, q->actor, picks).accepted, "selection rejected");
        } else {
            const auto options = service.options(id);
            auto card = std::find_if(options.begin(), options.end(), [](const auto& o) {
                return o.kind == b::ActionKind::PlayCard && o.needsTarget;
            });
            if (card == options.end())
                card = std::find_if(options.begin(), options.end(), [](const auto& o) {
                    return o.kind == b::ActionKind::PlayCard;
                });
            b::IntentRequest action{b::ActionKind::EndTurn,id,0,0};
            if (card != options.end()) action = {card->kind,id,card->itemUid,card->needsTarget ? card->targets.at(0) : 0};
            check(service.submit(action).accepted, "advertised action rejected");
        }
        events += service.pollEvents().size();
    }
    check(run.battleFinished() && service.outcome().victory && events, "battle not won or no events");
    const auto hp = service.view().party.at(0).hp;
    check(run.finishBattle() == run::Settlement::Applied, "settlement failed");
    check(!run.battle() && run.page() == Page::Reward && run.party().at(0).character.hp == hp, "outcome not applied");
    check(run.finishBattle() == run::Settlement::NoBattle && run.battlesSettled() == 1, "duplicate settlement");
    check(run.apply({CommandType::Reward,id,0}), "reward rejected");
    check(!run.apply({CommandType::Reward,id,0}) && run.page() == Page::Route &&
          run.party().at(0).character.deck.size() == deckSize + 1, "reward not applied exactly once");
}

int main(int argc, char** argv) {
    try {
        check(argc == 3, "expected data directory and check name");
        b::ContentRegistry db;
        b::EffectLibrary effects;
        std::unordered_map<std::string,b::CharacterPreset> heroes;
        std::string error;
        if (!b::ContentLoader::loadFromDirectory(argv[1],db,heroes,&error)) throw std::runtime_error(error);
        const std::string mode = argv[2];
        MatchConfig config;
        config.seed = 41;
        config.party.push_back({b::ContentLoader::buildSnapshotFromPreset(
            heroes.at(mode == "replay" ? "silent" : "ironclad"),11).party.at(0)});
        if (mode == "replay") checkReplay(config,db,effects);
        else if (mode == "settlement") checkSettlement(config,db,effects);
        else throw std::runtime_error("unknown check");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
