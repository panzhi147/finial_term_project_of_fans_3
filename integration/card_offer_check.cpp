#include "run/logic/core/model/SaveManager.h"
#include "run/logic/core/multiplayer/CoopAuthority.h"
#include "run/logic/core/multiplayer/RunStateSnapshot.h"
#include "run/logic/match.hpp"
#include <array>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace spire;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::to_string(__LINE__) + ": " #x); } while (false)

namespace {
constexpr std::array<CharacterClass, 4> heroes{
    CharacterClass::Ironclad, CharacterClass::Silent, CharacterClass::Necrobinder, CharacterClass::Regent
};
const std::array<std::string, 4> slugs{"ironclad", "silent", "necrobinder", "regent"};
const std::array<std::string, 4> rares{"feed", "adrenaline", "reanimate", "big_bang"};

bool checkCards(const std::vector<CardInstance>& cards, CharacterClass hero, bool boss, bool coop) {
    CHECK(cards.size() == 3);
    std::set<std::string> seen;
    bool neutral = false;
    for (const auto& card : cards) {
        const auto* d = card.def();
        CHECK(d && seen.insert(d->id).second);
        CHECK(d->cardClass == characterClassKey(hero) || d->cardClass == "Colorless");
        CHECK(coop || !d->multiplayerOnly);
        CHECK(!boss || d->rarity == CardRarity::Rare);
        neutral |= d->cardClass == "Colorless";
    }
    return neutral;
}

void checkShop(const ShopInventory& shop, CharacterClass hero, bool coop) {
    CHECK(shop.cards.size() == 7);
    for (std::size_t i = 0; i < shop.cards.size(); ++i) {
        const auto* d = shop.cards[i].card.def();
        CHECK(d && (coop || !d->multiplayerOnly));
        CHECK(d->cardClass == (i < 5 ? characterClassKey(hero) : "Colorless"));
    }
}

void solo(RunState& run) {
    for (std::size_t i = 0; i < heroes.size(); ++i) {
        bool sawNeutral = false;
        for (unsigned seed = 1; seed <= 128; ++seed) {
            run.startNewRun(seed, heroes[i]);
            for (bool elite : {false, true})
                checkCards(RewardGenerator::generateCombatRewards(run, elite, false).cardChoices,
                           heroes[i], false, false);
            const auto shop = ShopModel::generate(run, run.rng().stream(RngChannel::Shop));
            checkShop(shop, heroes[i], false);
            run.setCurrentRoomType(RoomType::Boss);
            run.finishCombat(true);
            CHECK(run.phase() == RunPhase::PostCombatReward);
            sawNeutral |= checkCards(run.localRewards().cardChoices, heroes[i], true, false);
            const auto id = run.localRewards().cardChoices.front().defId;
            CHECK(run.claimCardReward(run.localPlayerId(), 0));
            CHECK(run.localDeck().back().defId == id);
            CHECK(!run.claimCardReward(run.localPlayerId(), 0));
        }
        CHECK(sawNeutral);

        run.startNewRun(34, heroes[i]);
        run.setPhase(RunPhase::PostCombatReward);
        const auto pid = run.localPlayerId();
        const auto wrong = rares[(i + 1) % heroes.size()];
        const auto before = run.localDeck().size();
        auto& choices = run.localRewards().cardChoices;
        choices.resize(3);
        choices[0].defId = wrong;
        choices[1].defId = "apotheosis";
        choices[2].defId = rares[i];
        auto& shop = run.localShop();
        shop.cards.resize(2);
        shop.cards[0].card.defId = wrong;
        shop.cards[1].card.defId = "apotheosis";
        const auto gold = run.localPlayer().gold;
        CHECK(!run.claimCardReward(pid, 0) && !run.claimCardReward(pid, 99));
        CHECK(!run.hasClaimedReward(pid, 4));
        CHECK(!ShopModel::buyCard(run, shop, 0));
        CHECK(run.localDeck().size() == before && run.localPlayer().gold == gold && !shop.cards[0].sold);
        CHECK(!run.canReceiveOfferedCard(pid, "missing_card"));
        CHECK(!run.canReceiveOfferedCard(pid, "coop_flanking"));
        RunState restored;
        CHECK(SaveManager::deserializeFromJson(SaveManager::serializeToJson(run), restored));
        CHECK(restored.localRewards().cardChoices.size() == 2);
        CHECK(restored.localRewards().cardChoices.front().defId == "apotheosis");
        CHECK(restored.localShop().cards.size() == 1 && restored.localShop().cards.front().card.defId == "apotheosis");
        CHECK(run.claimCardReward(pid, 1) && run.localDeck().back().defId == "apotheosis");
        CHECK(ShopModel::buyCard(run, shop, 1) && shop.cards[1].sold);
        CHECK(run.localPlayer().gold == gold - shop.cards[1].price);
    }
}

void multiplayer(RunState& host) {
    std::vector<CoopMemberSlot> members;
    for (unsigned i = 0; i < heroes.size(); ++i)
        members.push_back({PlayerId(i+1), slugs[i], heroes[i], true, true});
    host.startNewCoopRun(99, members, SessionMode::CoopHost, PlayerId(1));
    host.pendingRewards().cardChoices.resize(1);
    host.pendingRewards().cardChoices.front().defId = "feed";
    host.activeShop().cards.resize(1);
    host.activeShop().cards.front().card.defId = "feed";
    CHECK(host.pendingRewardsForPlayer(PlayerId(2)).cardChoices.empty());
    CHECK(host.shopForPlayer(PlayerId(2)).cards.empty());
    CHECK(RewardGenerator::rollCardRewardChoicesForPlayer(host, PlayerId(99)).empty());
    CHECK(ShopModel::generateForPlayer(host, PlayerId(99), host.rng().stream(RngChannel::Shop)).cards.empty());
    host.setCurrentRoomType(RoomType::Boss);
    host.finishCombat(true);
    for (const auto& m : members) {
        checkCards(host.pendingRewardsForPlayer(m.playerId).cardChoices, m.heroClass, true, true);
        auto& shop = host.shopForPlayer(m.playerId);
        shop = ShopModel::generateForPlayer(host, m.playerId, host.rng().stream(RngChannel::Shop));
        checkShop(shop, m.heroClass, true);
    }
    RunState client;
    client.startNewCoopRun(99, members, SessionMode::CoopClient, PlayerId(3));
    CHECK(RunStateSnapshot::applySnapshot(client, CoopAuthority::captureSnapshot(host, true)));
    checkCards(client.localRewards().cardChoices, heroes[2], true, true);
    checkShop(client.localShop(), heroes[2], true);

    const PlayerId pid(3);
    auto& player = *host.findPlayerById(pid);
    const auto cards = host.deckForPlayer(pid).size();
    const auto hostCards = host.masterDeck().size();
    GameCommand cmd;
    cmd.actorId = pid;
    cmd.type = CoopCommandType::ClaimReward;
    cmd.choiceId = "card";
    auto& offers = host.pendingRewardsForPlayer(pid).cardChoices;
    offers[0].defId = "feed";
    offers[1].defId = "reanimate";
    for (int slot : {-1, 0, 4}) {
        cmd.slotIndex = slot;
        CHECK(!CoopAuthority::executeCommand(host, cmd).applied);
        CHECK(!host.hasClaimedReward(pid, 4) && host.deckForPlayer(pid).size() == cards);
    }
    cmd.slotIndex = 1;
    CHECK(CoopAuthority::executeCommand(host, cmd).applied);
    CHECK(host.deckForPlayer(pid).back().defId == "reanimate");
    CHECK(!CoopAuthority::executeCommand(host, cmd).applied);
    host.setPhase(RunPhase::ShopScreen);
    cmd.type = CoopCommandType::ShopAction;
    cmd.choiceId = "buy_card";
    cmd.slotIndex = 0;
    auto& shop = host.shopForPlayer(pid);
    shop.cards.front().card.defId = "adrenaline";
    player.gold = 1000;
    CHECK(!CoopAuthority::executeCommand(host, cmd).applied);
    CHECK(!shop.cards.front().sold && player.gold == 1000 && host.deckForPlayer(pid).size() == cards + 1);
    cmd.slotIndex = 5;
    CHECK(CoopAuthority::executeCommand(host, cmd).applied);
    CHECK(host.deckForPlayer(pid).back().def()->cardClass == "Colorless");
    CHECK(host.masterDeck().size() == hostCards);
}

void checkProtocolContent() {
    auto& db = ContentDatabase::instance();
    const auto original = db.contentFingerprint();
    // Computed independently with the stock MySpire v2.4.1 database.
    CHECK(original == "d996842266a6c391");
    const auto prepared = *db.findCard("prepared");
    auto modified = prepared;
    modified.maxPick = 2;
    db.upsertCard(modified);
    CHECK(db.contentFingerprint() != original);
    modified = prepared;
    modified.upgradedMaxPick.reset();
    modified.upgradedMinPick.reset();
    db.upsertCard(modified);
    CHECK(db.contentFingerprint() != original);
    db.upsertCard(prepared);
    CHECK(db.contentFingerprint() == original);
}

void legacy(RunState& run) {
    MatchConfig cfg;
    cfg.seed = 41;
    for (unsigned i = 0; i < heroes.size(); ++i)
        cfg.party.push_back({battle::ContentLoader::buildSnapshotFromPreset(run.presets().at(slugs[i]), i+1).party.front()});
    battle::EffectLibrary effects;
    Match match(run.catalog(), effects, cfg);
    CHECK(match.prizes() == match.prizesFor(1));
    for (unsigned i = 0; i < heroes.size(); ++i) {
        const auto choices = match.prizesFor(i+1);
        CHECK(choices == match.prizesFor(i+1));
        for (auto id : choices) {
            const auto& def = run.catalog().card(id);
            CHECK(def.cardClass == characterClassKey(heroes[i]) || def.cardClass == "Colorless");
        }
    }
    CHECK(match.prizesFor(88).front() == 0);
}
}

int main(int argc, char** argv) try {
    CHECK(argc == 2);
    RunState run;
    std::string error;
    if (!run.loadTeamCatalog(argv[1], error)) throw std::runtime_error(error);
    checkProtocolContent();
    solo(run);
    multiplayer(run);
    legacy(run);
    std::cout << "Four heroes x 128 seeds, boss, loot, shops, old save, four-player authority, RUN2 OK\n";
    return 0;
} catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 1;
}
