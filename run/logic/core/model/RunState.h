#pragma once

#include <spire/battle/content_loader.hpp>
#include "run/logic/RunPlayer.hpp"
#include <spire/battle/battle_service_api.hpp>
#include "core/generic/EventBus.h"
#include "core/generic/Random.h"
#include "core/generic/StateMachine.h"
#include "core/generic/StrongId.h"
#include "core/model/Card.h"
#include "core/model/CombatEngine.h"
#include "core/model/Combatant.h"
#include "run/logic/core/model/EventModel.h"
#include "run/logic/core/model/MapGenerator.h"
#include "run/logic/core/model/RewardGenerator.h"
#include "run/logic/core/model/ShopModel.h"
#include "core/multiplayer/CoopCoordinator.h"
#include "shared/core/multiplayer/IMultiplayerTransport.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace spire {

struct RunStats {
    int monstersSlain = 0;
    int elitesSlain = 0;
    int totalDamageDealt = 0;
    int cardsPlayed = 0;
    int goldEarned = 0;
};

struct SavedMonsterSpec {
    std::string defId;
    int maxHp = 30;
};

struct CombatEntrySnapshot {
    bool valid = false;
    int hp = 80;
    int maxHp = 80;
    int gold = 99;
    std::vector<RelicInstance> relics;
    std::vector<PotionInstance> potions;
    bool isElite = false;
    bool isBoss = false;
    std::vector<SavedMonsterSpec> monsters;
};

/**
 * @brief Top-level Slay the Spire run state & room/encounter coordinator.
 */
namespace run { class RunSession; }
class RunState {
    friend class run::RunSession;
    friend class RunStateSnapshot;
public:
    static constexpr int kMaxActs = 3;

    RunState();

    void startNewRun(std::uint64_t seed, CharacterClass heroClass = CharacterClass::Ironclad);
    void startNewCoopRun(std::uint64_t seed,
                         const std::vector<CoopMemberSlot>& members,
                         SessionMode mode = SessionMode::CoopHost,
                         PlayerId localId = PlayerId(1));

    // Multiplayer & Party helpers
    SessionMode sessionMode() const noexcept { return sessionMode_; }
    void setSessionMode(SessionMode m) noexcept { sessionMode_ = m; }
    bool isMultiplayer() const noexcept { return !allies_.empty() || sessionMode_ != SessionMode::SinglePlayer; }
    std::vector<Player*> partyPlayers();
    std::vector<const Player*> partyPlayers() const;
    Player* findPlayerById(PlayerId id);
    const Player* findPlayerById(PlayerId id) const;
    std::vector<Player>& allies() noexcept { return allies_; }
    const std::vector<Player>& allies() const noexcept { return allies_; }
    std::vector<std::vector<CardInstance>>& allyDecks() noexcept { return allyDecks_; }
    const std::vector<std::vector<CardInstance>>& allyDecks() const noexcept { return allyDecks_; }
    MapVoteSession& mapVote() noexcept { return mapVote_; }
    TreasureRpsDraft& treasureDraft() noexcept { return treasureDraft_; }
    IMultiplayerTransport* transport() noexcept { return transport_.get(); }
    void setTransport(std::unique_ptr<IMultiplayerTransport> t) { transport_ = std::move(t); }
    void addMemberDeckCard(PlayerId pid, const std::string& defId, bool upgraded = false);
    bool grantPotionForPlayer(PlayerId pid, const std::string& potionId);
    bool discardPotionForPlayer(PlayerId pid, int slot);
    bool applyRestMend(PlayerId healerId, PlayerId targetAllyId);

    // Local-player & per-player co-op helpers
    PlayerId localPlayerId() const noexcept { return localPlayerId_; }
    void setLocalPlayerId(PlayerId id) noexcept { localPlayerId_ = id.isValid() ? id : PlayerId(1); }
    Player& localPlayer();
    const Player& localPlayer() const;
    std::vector<CardInstance>& deckForPlayer(PlayerId pid);
    const std::vector<CardInstance>& deckForPlayer(PlayerId pid) const;
    std::vector<CardInstance>& localDeck() { return deckForPlayer(localPlayerId_); }
    const std::vector<CardInstance>& localDeck() const { return deckForPlayer(localPlayerId_); }

    CardInstanceId addCardToPlayerDeck(PlayerId pid, const std::string& defId, bool upgraded = false);
    bool removeCardFromPlayerDeck(PlayerId pid, CardInstanceId uid);
    bool upgradeCardInPlayerDeck(PlayerId pid, CardInstanceId uid);
    bool transformCardInPlayerDeck(PlayerId pid, CardInstanceId uid, std::string* outNewCardName = nullptr);
    int upgradeRandomCardsForPlayer(PlayerId pid, int count, std::vector<CardInstanceId>* outUpgradedUids = nullptr);
    const CardInstance* findPlayerDeckCard(PlayerId pid, CardInstanceId uid) const;
    void grantRelicForPlayer(PlayerId pid, const std::string& relicId);
    std::string pickUnownedRelicIdForPlayer(PlayerId pid, RelicTier preferredTier);
    std::string grantRandomRelicForPlayer(PlayerId pid, RelicTier preferredTier);

    int restHealAmountForPlayer(PlayerId pid) const;
    bool applyRestHealForPlayer(PlayerId pid);
    bool hasPlayerTakenRestAction(PlayerId pid) const;
    void markPlayerRestAction(PlayerId pid);
    bool hasPlayerResolvedEvent(PlayerId pid) const;
    void markPlayerResolvedEvent(PlayerId pid);
    const std::string& eventSummaryForPlayer(PlayerId pid) const;
    void setPlayerEventSummary(PlayerId pid, const std::string& summary);
    const std::string& restSummaryForPlayer(PlayerId pid) const;
    void setPlayerRestSummary(PlayerId pid, const std::string& summary);

    // Per-player rewards, shops & pity counters
    bool canReceiveOfferedCard(PlayerId pid, const std::string& defId) const;
    bool claimCardReward(PlayerId pid, int index);
    CombatRewards& pendingRewardsForPlayer(PlayerId pid);
    const CombatRewards& pendingRewardsForPlayer(PlayerId pid) const;
    CombatRewards& localRewards() { return pendingRewardsForPlayer(localPlayerId_); }
    const CombatRewards& localRewards() const { return pendingRewardsForPlayer(localPlayerId_); }

    ShopInventory& shopForPlayer(PlayerId pid);
    const ShopInventory& shopForPlayer(PlayerId pid) const;
    ShopInventory& localShop() { return shopForPlayer(localPlayerId_); }
    const ShopInventory& localShop() const { return shopForPlayer(localPlayerId_); }

    int shopRemovalsUsedForPlayer(PlayerId pid) const;
    void incrementShopRemovalsForPlayer(PlayerId pid);
    int cardRarityPityForPlayer(PlayerId pid) const;
    void bumpCardRarityPityForPlayer(PlayerId pid, int delta);
    void resetCardRarityPityForPlayer(PlayerId pid);
    int potionDropChanceForPlayer(PlayerId pid) const;
    void adjustPotionDropChanceForPlayer(PlayerId pid, int delta);

    void clearRoomReady();
    void setPlayerRoomReady(PlayerId pid, bool ready = true);
    bool isPlayerRoomReady(PlayerId pid) const;
    int roomReadyCount() const;
    int requiredRoomReadyCount() const;
    bool allPlayersRoomReady() const;

    // Reward claim kinds: 0=gold, 1=relic, 2=extraRelic, 3=potion, 4=card
    void clearPerPlayerRewards();
    bool hasClaimedReward(PlayerId pid, int kind) const;
    void markClaimedReward(PlayerId pid, int kind);

    // Map & Room flow
    bool enterMapNode(MapNodeId nodeId);
    void completeNeowAndOpenMap();
    void completeNonCombatRoomAndOpenMap();
    void finishCombat(bool victory);
    void advanceToNextAct();

    // Deck & Inventory helpers
    CardInstanceId addCardToMasterDeck(const std::string& defId, bool upgraded = false);
    bool removeCardFromMasterDeck(CardInstanceId uid);
    bool upgradeCardInMasterDeck(CardInstanceId uid);
    bool transformCardInMasterDeck(CardInstanceId uid, std::string* outNewCardName = nullptr);
    int upgradeRandomCards(int count, std::vector<CardInstanceId>* outUpgradedUids = nullptr);
    const CardInstance* findMasterDeckCard(CardInstanceId uid) const;

    void grantRelic(const std::string& relicId);
    std::string pickUnownedRelicId(RelicTier preferredTier);
    std::string grantRandomRelic(RelicTier preferredTier);
    bool grantPotion(const std::string& potionId);
    bool discardPotion(int slot);

    // Rest site
    int restHealAmount() const;
    bool applyRestHeal();

    // Accessors
    RunPhase phase() const noexcept { return fsm_.currentState(); }
    void setPhase(RunPhase p) { fsm_.transitionTo(p); }
    void setPhaseSilent(RunPhase p) noexcept { fsm_.forceState(p); }
    std::uint64_t stateVersion() const noexcept { return stateVersion_; }
    void setStateVersion(std::uint64_t v) noexcept { stateVersion_ = v; }
    std::uint64_t bumpStateVersion() noexcept { return ++stateVersion_; }
    std::uint64_t mapVersion() const noexcept { return mapVersion_; }
    void setMapVersion(std::uint64_t v) noexcept { mapVersion_ = v; }
    std::uint64_t bumpMapVersion() noexcept { return ++mapVersion_; }

    Player& player() noexcept { return player_; }
    const Player& player() const noexcept { return player_; }
    TypedEventBus& bus() noexcept { return bus_; }
    ScopedRng& rng() noexcept { return rng_; }
    const ScopedRng& rng() const noexcept { return rng_; }

    SpireMap& map() noexcept { return map_; }
    const SpireMap& map() const noexcept { return map_; }
    MapNodeId currentNodeId() const noexcept { return currentNodeId_; }
    void setCurrentNodeId(MapNodeId id) noexcept { currentNodeId_ = id; }
    int currentAct() const noexcept { return currentAct_; }
    void setCurrentAct(int act) noexcept { currentAct_ = std::clamp(act, 1, kMaxActs); }
    bool isPendingActTransition() const noexcept { return pendingActTransition_; }
    void setPendingActTransition(bool pending) noexcept { pendingActTransition_ = pending; }
    int totalFloor() const noexcept { return (currentAct_ - 1) * SpireMap::kBossFloor + currentFloor_; }
    int currentFloor() const noexcept { return currentFloor_; }
    void setCurrentFloor(int f) noexcept { currentFloor_ = f; }
    RoomType currentRoomType() const noexcept { return currentRoomType_; }
    void setCurrentRoomType(RoomType t) noexcept { currentRoomType_ = t; }

    std::vector<CardInstance>& masterDeck() noexcept { return masterDeck_; }
    const std::vector<CardInstance>& masterDeck() const noexcept { return masterDeck_; }
    IdGenerator<CardTag>& deckIdGen() noexcept { return deckIdGen_; }

    // The desktop client supplies the team catalog once. Tests and network
    // snapshots can still use native MySpire commands without a local UI.
    bool loadTeamCatalog(const std::string& directory, std::string& error);
    void appendNetworkEvents(const std::vector<NetVisualEvent>& batch);
    void syncNetworkBattle(std::function<bool(const GameCommand&)> sender);
    battle::BattleService* battleService() const { return localBattle_.get(); }
    const auto& catalog() const { return content_; }
    const battle::CharacterPreset& characterPreset(CharacterClass hero) const;
    const auto& presets() const { return presets_; }
    CombatEngine* combat() noexcept { return combat_.get(); }
    const CombatEngine* combat() const noexcept { return combat_.get(); }

    CombatRewards& pendingRewards() noexcept { return pendingRewards_; }
    const CombatRewards& pendingRewards() const noexcept { return pendingRewards_; }
    ShopInventory& activeShop() noexcept { return activeShop_; }
    const ShopInventory& activeShop() const noexcept { return activeShop_; }
    const EventDef* activeEvent() const noexcept { return activeEvent_; }
    void setActiveEvent(const EventDef* ev) noexcept {
        activeEvent_ = ev;
        activeEventId_ = ev ? ev->id : std::string();
    }
    const std::string& activeEventId() const noexcept { return activeEventId_; }
    void setActiveEventId(const std::string& id) { activeEventId_ = id; }

    CombatEntrySnapshot& combatSnapshot() noexcept { return combatSnapshot_; }
    const CombatEntrySnapshot& combatSnapshot() const noexcept { return combatSnapshot_; }

    bool isRestActionTaken() const noexcept { return restActionTaken_; }
    void setRestActionTaken(bool taken) noexcept { restActionTaken_ = taken; }
    bool isTreasureOpened() const noexcept { return treasureOpened_; }
    void setTreasureOpened(bool opened) noexcept { treasureOpened_ = opened; }
    bool isEventResolved() const noexcept { return eventResolved_; }
    const std::string& eventSummary() const noexcept { return eventSummary_; }
    void setEventResolved(bool resolved, std::string summary = "") {
        eventResolved_ = resolved;
        eventSummary_ = std::move(summary);
    }

    int normalFightCount() const noexcept { return normalFightCount_; }
    void setNormalFightCount(int c) noexcept { normalFightCount_ = c; }
    int eliteFightCount() const noexcept { return eliteFightCount_; }
    void setEliteFightCount(int c) noexcept { eliteFightCount_ = c; }
    const std::vector<int>& usedNormalEncounters() const noexcept { return usedNormalEncounters_; }
    void setUsedNormalEncounters(std::vector<int> v) { usedNormalEncounters_ = std::move(v); }
    const std::vector<int>& usedEliteEncounters() const noexcept { return usedEliteEncounters_; }
    void setUsedEliteEncounters(std::vector<int> v) { usedEliteEncounters_ = std::move(v); }

    bool prepareLoadedRoom();

    RunStats& stats() noexcept { return stats_; }
    const RunStats& stats() const noexcept { return stats_; }

    int shopRemovalsUsed() const noexcept { return shopRemovalsUsed_; }
    void setShopRemovalsUsed(int v) noexcept { shopRemovalsUsed_ = v; }
    void incrementShopRemovals() noexcept { ++shopRemovalsUsed_; }

    int cardRarityPityOffset() const noexcept { return cardRarityPity_; }
    void bumpCardRarityPity(int delta) noexcept { cardRarityPity_ += delta; }
    void resetCardRarityPity() noexcept { cardRarityPity_ = -5; }
    void setCardRarityPity(int v) noexcept { cardRarityPity_ = v; }

    int potionDropChance() const noexcept { return potionDropChance_; }
    void adjustPotionDropChance(int delta) noexcept { potionDropChance_ += delta; }
    void setPotionDropChance(int v) noexcept { potionDropChance_ = v; }

    // Helper to build a combat encounter for tests or rooms
    std::vector<Monster> buildEncounter(RoomType type, int floor, int preferredEncounterId = -1);
    void startCustomCombat(std::vector<Monster> monsters, bool isElite = false, bool isBoss = false);

private:
    void initializeMember(Player& member, PlayerId id, const std::string& name,
                          CharacterClass hero, std::vector<CardInstance>& deck);
    void setupStateMachine();
    Monster makeMonster(const std::string& defId, std::uint32_t uidVal);

    // Only the RUN2 adapter uses snapshots as the party, including custom catalogs.
    // A desktop campaign instead borrows the native party from the live combat.
    std::vector<run::RunPlayer> snapshotParty_;
    bool beginSnapshot(battle::BattleSnapshot snapshot, battle::BattleConfig config,
                       const battle::ContentRegistry&, const battle::EffectLibrary&, std::string&);
    void closeSnapshot(RunPhase next);
    Player player_;
    TypedEventBus bus_;
    ScopedRng rng_;
    GenericStateMachine<RunState, RunPhase> fsm_;

    SpireMap map_;
    MapNodeId currentNodeId_;
    int currentAct_ = 1;
    bool pendingActTransition_ = false;
    int currentFloor_ = 0;
    RoomType currentRoomType_ = RoomType::Monster;

    std::vector<CardInstance> masterDeck_;
    IdGenerator<CardTag> deckIdGen_{1};

    battle::ContentRegistry content_;
    std::unordered_map<std::string, battle::CharacterPreset> presets_;
    std::unique_ptr<CombatEngine> combat_;
    std::unique_ptr<battle::BattleService> localBattle_;
    CombatRewards pendingRewards_;
    ShopInventory activeShop_;
    const EventDef* activeEvent_ = nullptr;
    std::string activeEventId_;
    CombatEntrySnapshot combatSnapshot_;
    bool restActionTaken_ = false;
    bool treasureOpened_ = false;
    bool eventResolved_ = false;
    std::string eventSummary_;

    RunStats stats_;
    int shopRemovalsUsed_ = 0;
    int cardRarityPity_ = -5;
    int potionDropChance_ = 40;
    int normalFightCount_ = 0;
    int eliteFightCount_ = 0;
    std::vector<int> usedNormalEncounters_;
    std::vector<int> usedEliteEncounters_;

    SessionMode sessionMode_ = SessionMode::SinglePlayer;
    PlayerId localPlayerId_ = PlayerId(1);
    std::vector<Player> allies_;
    std::vector<std::vector<CardInstance>> allyDecks_;
    MapVoteSession mapVote_;
    TreasureRpsDraft treasureDraft_;
    std::unique_ptr<IMultiplayerTransport> transport_;

    std::unordered_set<std::uint32_t> roomReadyPlayers_;
    std::unordered_set<std::uint32_t> restActionTakenByPlayer_;
    std::unordered_set<std::uint32_t> eventResolvedByPlayer_;
    std::unordered_map<std::uint32_t, std::string> eventSummaryByPlayer_;
    std::unordered_map<std::uint32_t, std::string> restSummaryByPlayer_;
    std::unordered_map<std::uint32_t, CombatRewards> rewardsByPlayer_;
    std::unordered_map<std::uint32_t, ShopInventory> shopsByPlayer_;
    std::unordered_map<std::uint32_t, int> shopRemovalsByPlayer_;
    std::unordered_map<std::uint32_t, int> cardRarityPityByPlayer_;
    std::unordered_map<std::uint32_t, int> potionDropChanceByPlayer_;
    std::unordered_set<std::uint32_t> rewardGoldClaimed_;
    std::unordered_set<std::uint32_t> rewardRelicClaimed_;
    std::unordered_set<std::uint32_t> rewardExtraRelicClaimed_;
    std::unordered_set<std::uint32_t> rewardPotionClaimed_;
    std::unordered_set<std::uint32_t> rewardCardClaimed_;
    std::uint64_t stateVersion_ = 0;
    std::uint64_t mapVersion_ = 0;
};

} // namespace spire
