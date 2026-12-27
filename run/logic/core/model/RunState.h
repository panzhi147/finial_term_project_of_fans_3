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

    /*
        RunState 初始化单局状态和阶段切换规则。
    */
    RunState();

    /*
        startNewRun 按种子和职业开始单人冒险。
        -seed        本局随机种子。
        -heroClass   初始角色职业。
    */
    void startNewRun(std::uint64_t seed, CharacterClass heroClass = CharacterClass::Ironclad);
    /*
        startNewCoopRun 根据房间成员初始化联机冒险。
        -seed      本局随机种子。
        -members   联机队伍的成员信息。
        -mode      本机的联机模式。
        -localId   本机玩家 ID。
    */
    void startNewCoopRun(std::uint64_t seed,
                         const std::vector<CoopMemberSlot>& members,
                         SessionMode mode = SessionMode::CoopHost,
                         PlayerId localId = PlayerId(1));

    // Multiplayer & Party helpers
    SessionMode sessionMode() const noexcept { return sessionMode_; }
    void setSessionMode(SessionMode m) noexcept { sessionMode_ = m; }
    bool isMultiplayer() const noexcept { return !allies_.empty() || sessionMode_ != SessionMode::SinglePlayer; }
    /*
        partyPlayers 列出队伍中的玩家。
        返回 玩家指针列表。
    */
    std::vector<Player*> partyPlayers();
    /*
        partyPlayers 列出队伍中的玩家。
        返回 玩家指针列表。
    */
    std::vector<const Player*> partyPlayers() const;
    /*
        findPlayerById 查找队伍成员。
        -id   玩家 ID。
        返回 对应的玩家指针，未找到时返回 nullptr。
    */
    Player* findPlayerById(PlayerId id);
    /*
        findPlayerById 查找队伍成员。
        -id   玩家 ID。
        返回 对应的玩家指针，未找到时返回 nullptr。
    */
    const Player* findPlayerById(PlayerId id) const;
    std::vector<Player>& allies() noexcept { return allies_; }
    const std::vector<Player>& allies() const noexcept { return allies_; }
    std::vector<std::vector<CardInstance>>& allyDecks() noexcept { return allyDecks_; }
    const std::vector<std::vector<CardInstance>>& allyDecks() const noexcept { return allyDecks_; }
    MapVoteSession& mapVote() noexcept { return mapVote_; }
    TreasureRpsDraft& treasureDraft() noexcept { return treasureDraft_; }
    IMultiplayerTransport* transport() noexcept { return transport_.get(); }
    void setTransport(std::unique_ptr<IMultiplayerTransport> t) { transport_ = std::move(t); }
    /*
        addMemberDeckCard 向队员牌组添加一张卡牌。
        -pid        目标玩家 ID。
        -defId      内容库中的定义 ID。
        -upgraded   是否使用升级版卡牌。
    */
    void addMemberDeckCard(PlayerId pid, const std::string& defId, bool upgraded = false);
    /*
        grantPotionForPlayer 发放药水。
        -pid        目标玩家 ID。
        -potionId   药水定义 ID。
        返回 成功放入药水槽时为 true。
    */
    bool grantPotionForPlayer(PlayerId pid, const std::string& potionId);
    /*
        discardPotionForPlayer 丢弃指定槽位的药水。
        -pid    目标玩家 ID。
        -slot   药水槽下标。
        返回 成功移除时为 true。
    */
    bool discardPotionForPlayer(PlayerId pid, int slot);
    /*
        applyRestMend 在营火为队友治疗。
        -healerId       执行治疗的玩家 ID。
        -targetAllyId   接受治疗的队友 ID。
        返回 已行动、目标无效、目标为自己或目标已倒下时返回 false。
    */
    bool applyRestMend(PlayerId healerId, PlayerId targetAllyId);

    // Local-player & per-player co-op helpers
    PlayerId localPlayerId() const noexcept { return localPlayerId_; }
    void setLocalPlayerId(PlayerId id) noexcept { localPlayerId_ = id.isValid() ? id : PlayerId(1); }
    /*
        localPlayer 获取本机控制的角色。
        返回 角色引用。
    */
    Player& localPlayer();
    /*
        localPlayer 获取本机控制的角色。
        返回 角色引用。
    */
    const Player& localPlayer() const;
    /*
        deckForPlayer 获取指定玩家的牌组。
        -pid   目标玩家 ID。
        返回 牌组引用。
    */
    std::vector<CardInstance>& deckForPlayer(PlayerId pid);
    /*
        deckForPlayer 获取指定玩家的牌组。
        -pid   目标玩家 ID。
        返回 牌组引用。
    */
    const std::vector<CardInstance>& deckForPlayer(PlayerId pid) const;
    std::vector<CardInstance>& localDeck() { return deckForPlayer(localPlayerId_); }
    const std::vector<CardInstance>& localDeck() const { return deckForPlayer(localPlayerId_); }

    /*
        addCardToPlayerDeck 向指定玩家的牌组添加卡牌。
        -pid        目标玩家 ID。
        -defId      内容库中的定义 ID。
        -upgraded   是否使用升级版卡牌。
        返回 新卡牌的实例 ID。
    */
    CardInstanceId addCardToPlayerDeck(PlayerId pid, const std::string& defId, bool upgraded = false);
    /*
        removeCardFromPlayerDeck 从指定玩家的牌组删牌。
        -pid   目标玩家 ID。
        -uid   卡牌实例 ID。
        返回 成功移除时为 true。
    */
    bool removeCardFromPlayerDeck(PlayerId pid, CardInstanceId uid);
    /*
        upgradeCardInPlayerDeck 升级指定玩家的一张牌。
        -pid   目标玩家 ID。
        -uid   卡牌实例 ID。
        返回 成功升级时为 true。
    */
    bool upgradeCardInPlayerDeck(PlayerId pid, CardInstanceId uid);
    /*
        transformCardInPlayerDeck 转换指定玩家的一张牌。
        -pid              目标玩家 ID。
        -uid              卡牌实例 ID。
        -outNewCardName   可选输出，接收转换后的牌名。
        返回 成功替换时为 true。
    */
    bool transformCardInPlayerDeck(PlayerId pid, CardInstanceId uid, std::string* outNewCardName = nullptr);
    /*
        upgradeRandomCardsForPlayer 随机升级牌组中可升级的牌。
        -pid               目标玩家 ID。
        -count             数量。
        -outUpgradedUids   可选输出，接收已升级卡牌的实例 ID。
        返回 实际升级数量。
    */
    int upgradeRandomCardsForPlayer(PlayerId pid, int count, std::vector<CardInstanceId>* outUpgradedUids = nullptr);
    /*
        findPlayerDeckCard 按实例 ID 查找玩家的牌。
        -pid   目标玩家 ID。
        -uid   卡牌实例 ID。
        返回 未找到时返回 nullptr。
    */
    const CardInstance* findPlayerDeckCard(PlayerId pid, CardInstanceId uid) const;
    /*
        grantRelicForPlayer 将遗物交给玩家并处理获取效果。
        -pid       目标玩家 ID。
        -relicId   遗物定义 ID。
    */
    void grantRelicForPlayer(PlayerId pid, const std::string& relicId);
    /*
        pickUnownedRelicIdForPlayer 从尚未持有的遗物中抽取候选项。
        -pid             目标玩家 ID。
        -preferredTier   优先抽取的遗物等级。
        返回 选中的遗物 ID。
    */
    std::string pickUnownedRelicIdForPlayer(PlayerId pid, RelicTier preferredTier);
    /*
        grantRandomRelicForPlayer 抽取并发放一件遗物。
        -pid             目标玩家 ID。
        -preferredTier   优先抽取的遗物等级。
        返回 发放的遗物 ID。
    */
    std::string grantRandomRelicForPlayer(PlayerId pid, RelicTier preferredTier);

    /*
        restHealAmountForPlayer 计算营火休息的恢复量。
        -pid   目标玩家 ID。
        返回 可恢复的生命值。
    */
    int restHealAmountForPlayer(PlayerId pid) const;
    /*
        applyRestHealForPlayer 执行营火休息。
        -pid   目标玩家 ID。
        返回 休息成功时为 true。
    */
    bool applyRestHealForPlayer(PlayerId pid);
    /*
        hasPlayerTakenRestAction 判断玩家是否已在本次营火行动。
        -pid   目标玩家 ID。
    */
    bool hasPlayerTakenRestAction(PlayerId pid) const;
    /*
        markPlayerRestAction 记录玩家已完成营火行动。
        -pid   目标玩家 ID。
    */
    void markPlayerRestAction(PlayerId pid);
    /*
        hasPlayerResolvedEvent 判断玩家是否已处理当前事件。
        -pid   目标玩家 ID。
    */
    bool hasPlayerResolvedEvent(PlayerId pid) const;
    /*
        markPlayerResolvedEvent 标记玩家已处理当前事件。
        -pid   目标玩家 ID。
    */
    void markPlayerResolvedEvent(PlayerId pid);
    /*
        eventSummaryForPlayer 获取玩家的事件结果说明。
        -pid   目标玩家 ID。
    */
    const std::string& eventSummaryForPlayer(PlayerId pid) const;
    /*
        setPlayerEventSummary 保存玩家的事件结果说明。
        -pid       目标玩家 ID。
        -summary   供房间页面显示的结果说明。
    */
    void setPlayerEventSummary(PlayerId pid, const std::string& summary);
    /*
        restSummaryForPlayer 获取玩家的营火行动说明。
        -pid   目标玩家 ID。
    */
    const std::string& restSummaryForPlayer(PlayerId pid) const;
    /*
        setPlayerRestSummary 保存玩家的营火行动说明。
        -pid       目标玩家 ID。
        -summary   供房间页面显示的结果说明。
    */
    void setPlayerRestSummary(PlayerId pid, const std::string& summary);

    // Per-player rewards, shops & pity counters
    /*
        canReceiveOfferedCard 检查角色能否获得候选卡牌。
        -pid     目标玩家 ID。
        -defId   内容库中的定义 ID。
    */
    bool canReceiveOfferedCard(PlayerId pid, const std::string& defId) const;
    /*
        claimCardReward 领取指定位置的卡牌奖励。
        -pid     目标玩家 ID。
        -index   选项下标。
        返回 成功领取时为 true。
    */
    bool claimCardReward(PlayerId pid, int index);
    /*
        pendingRewardsForPlayer 获取玩家本次待领取的奖励。
        -pid   目标玩家 ID。
    */
    CombatRewards& pendingRewardsForPlayer(PlayerId pid);
    /*
        pendingRewardsForPlayer 获取玩家本次待领取的奖励。
        -pid   目标玩家 ID。
    */
    const CombatRewards& pendingRewardsForPlayer(PlayerId pid) const;
    CombatRewards& localRewards() { return pendingRewardsForPlayer(localPlayerId_); }
    const CombatRewards& localRewards() const { return pendingRewardsForPlayer(localPlayerId_); }

    /*
        shopForPlayer 获取玩家在当前商店的库存。
        -pid   目标玩家 ID。
    */
    ShopInventory& shopForPlayer(PlayerId pid);
    /*
        shopForPlayer 获取玩家在当前商店的库存。
        -pid   目标玩家 ID。
    */
    const ShopInventory& shopForPlayer(PlayerId pid) const;
    ShopInventory& localShop() { return shopForPlayer(localPlayerId_); }
    const ShopInventory& localShop() const { return shopForPlayer(localPlayerId_); }

    /*
        shopRemovalsUsedForPlayer 查询玩家累计在商店删牌的次数。
        -pid   目标玩家 ID。
    */
    int shopRemovalsUsedForPlayer(PlayerId pid) const;
    /*
        incrementShopRemovalsForPlayer 累加一次商店删牌记录。
        -pid   目标玩家 ID。
    */
    void incrementShopRemovalsForPlayer(PlayerId pid);
    /*
        cardRarityPityForPlayer 查询稀有卡牌的概率修正值。
        -pid   目标玩家 ID。
    */
    int cardRarityPityForPlayer(PlayerId pid) const;
    /*
        bumpCardRarityPityForPlayer 调整稀有卡牌的概率修正值。
        -pid     目标玩家 ID。
        -delta   调整量。
    */
    void bumpCardRarityPityForPlayer(PlayerId pid, int delta);
    /*
        resetCardRarityPityForPlayer 重置稀有卡牌的概率修正值。
        -pid   目标玩家 ID。
    */
    void resetCardRarityPityForPlayer(PlayerId pid);
    /*
        potionDropChanceForPlayer 查询玩家当前的药水掉落概率。
        -pid   目标玩家 ID。
    */
    int potionDropChanceForPlayer(PlayerId pid) const;
    /*
        adjustPotionDropChanceForPlayer 调整玩家的药水掉落概率。
        -pid     目标玩家 ID。
        -delta   调整量。
    */
    void adjustPotionDropChanceForPlayer(PlayerId pid, int delta);

    /*
        clearRoomReady 清空当前房间的准备记录。
    */
    void clearRoomReady();
    /*
        setPlayerRoomReady 更新玩家的准备状态。
        -pid     目标玩家 ID。
        -ready   是否已准备好。
    */
    void setPlayerRoomReady(PlayerId pid, bool ready = true);
    bool offline(PlayerId id) const { return offlinePlayers_.count(id.value()) != 0; }
    bool reconcileMembers(const std::vector<CoopMemberSlot>& members);
    void checkMapVotes();
    void checkRoomReady();
    /*
        isPlayerRoomReady 判断玩家在本房间是否已准备。
        -pid   目标玩家 ID。
    */
    bool isPlayerRoomReady(PlayerId pid) const;
    /*
        roomReadyCount 统计已准备的玩家人数。
    */
    int roomReadyCount() const;
    /*
        requiredRoomReadyCount 统计当前房间需要准备的玩家人数。
    */
    int requiredRoomReadyCount() const;
    /*
        allPlayersRoomReady 判断需要参与的玩家是否都已准备。
    */
    bool allPlayersRoomReady() const;

    // Reward claim kinds: 0=gold, 1=relic, 2=extraRelic, 3=potion, 4=card
    /*
        clearPerPlayerRewards 清理各玩家的房间奖励记录。
    */
    void clearPerPlayerRewards();
    /*
        hasClaimedReward 检查玩家是否已领取该类奖励。
        -pid    目标玩家 ID。
        -kind   奖励类别，依次为金币、遗物、额外遗物、药水和卡牌。
    */
    bool hasClaimedReward(PlayerId pid, int kind) const;
    /*
        markClaimedReward 记录玩家已领取该类奖励。
        -pid    目标玩家 ID。
        -kind   奖励类别，依次为金币、遗物、额外遗物、药水和卡牌。
    */
    void markClaimedReward(PlayerId pid, int kind);

    // Map & Room flow
    /*
        enterMapNode 校验路线并进入目标房间。
        -nodeId   要前往的地图节点 ID。
        返回 节点不存在或不可达时返回 false。
    */
    bool enterMapNode(MapNodeId nodeId);
    /*
        completeNeowAndOpenMap 结束开局祝福阶段并打开地图。
    */
    void completeNeowAndOpenMap();
    /*
        completeNonCombatRoomAndOpenMap 结束非战斗房间并返回地图。
    */
    void completeNonCombatRoomAndOpenMap();
    /*
        finishCombat 汇总战斗统计，根据胜负和存活情况进入奖励或结局阶段。
        -victory   本场战斗是否获胜。
    */
    void finishCombat(bool victory);
    /*
        advanceToNextAct 推进到下一幕并准备新地图。
    */
    void advanceToNextAct();

    // Deck & Inventory helpers
    /*
        addCardToMasterDeck 向主牌组添加卡牌。
        -defId      内容库中的定义 ID。
        -upgraded   是否使用升级版卡牌。
        返回 新卡牌的实例 ID。
    */
    CardInstanceId addCardToMasterDeck(const std::string& defId, bool upgraded = false);
    /*
        removeCardFromMasterDeck 从主牌组移除一张牌。
        -uid   卡牌实例 ID。
        返回 成功移除时为 true。
    */
    bool removeCardFromMasterDeck(CardInstanceId uid);
    /*
        upgradeCardInMasterDeck 升级主牌组中的一张牌。
        -uid   卡牌实例 ID。
        返回 成功升级时为 true。
    */
    bool upgradeCardInMasterDeck(CardInstanceId uid);
    /*
        transformCardInMasterDeck 替换主牌组中的一张牌。
        -uid              卡牌实例 ID。
        -outNewCardName   可选输出，接收转换后的牌名。
        返回 成功转换时为 true。
    */
    bool transformCardInMasterDeck(CardInstanceId uid, std::string* outNewCardName = nullptr);
    /*
        upgradeRandomCards 随机升级牌组中可升级的牌。
        -count             数量。
        -outUpgradedUids   可选输出，接收已升级卡牌的实例 ID。
        返回 实际升级数量。
    */
    int upgradeRandomCards(int count, std::vector<CardInstanceId>* outUpgradedUids = nullptr);
    /*
        findMasterDeckCard 在主牌组中查找卡牌实例。
        -uid   卡牌实例 ID。
        返回 未找到时返回 nullptr。
    */
    const CardInstance* findMasterDeckCard(CardInstanceId uid) const;

    /*
        grantRelic 将遗物交给玩家并处理获取效果。
        -relicId   遗物定义 ID。
    */
    void grantRelic(const std::string& relicId);
    /*
        pickUnownedRelicId 从尚未持有的遗物中抽取候选项。
        -preferredTier   优先抽取的遗物等级。
        返回 选中的遗物 ID。
    */
    std::string pickUnownedRelicId(RelicTier preferredTier);
    /*
        grantRandomRelic 抽取并发放一件遗物。
        -preferredTier   优先抽取的遗物等级。
        返回 发放的遗物 ID。
    */
    std::string grantRandomRelic(RelicTier preferredTier);
    /*
        grantPotion 发放药水。
        -potionId   药水定义 ID。
        返回 成功放入药水槽时为 true。
    */
    bool grantPotion(const std::string& potionId);
    /*
        discardPotion 丢弃指定槽位的药水。
        -slot   药水槽下标。
        返回 成功移除时为 true。
    */
    bool discardPotion(int slot);

    // Rest site
    /*
        restHealAmount 计算营火休息的恢复量。
        返回 可恢复的生命值。
    */
    int restHealAmount() const;
    /*
        applyRestHeal 执行营火休息。
        返回 休息成功时为 true。
    */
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
    /*
        loadTeamCatalog 加载团队共用的战斗内容库。
        -directory   内容库目录。
        -error       接收失败原因。
        返回 加载成功时为 true。
    */
    bool loadTeamCatalog(const std::string& directory, std::string& error);
    /*
        appendNetworkEvents 追加联机同步收到的表现事件。
        -batch   收到的表现事件列表。
    */
    void appendNetworkEvents(const std::vector<NetVisualEvent>& batch);
    /*
        syncNetworkBattle 根据当前战斗状态同步联机战斗服务。
        -sender   向主机提交战斗指令的回调。
    */
    void syncNetworkBattle(std::function<bool(const GameCommand&)> sender);
    battle::BattleService* battleService() const { return localBattle_.get(); }
    const auto& catalog() const { return content_; }
    /*
        characterPreset 查询职业的初始配置。
        -hero   角色职业。
    */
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

    /*
        prepareLoadedRoom 读档后恢复当前房间，战斗房按入场快照重建。
        返回 房间准备成功时为 true。
    */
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
    /*
        buildEncounter 按房间和楼层生成敌方阵容。
        -type                   房间类型。
        -floor                  所在楼层。
        -preferredEncounterId   优先使用的遭遇 ID，默认值为 -1。
        返回 本场参战的怪物列表。
    */
    std::vector<Monster> buildEncounter(RoomType type, int floor, int preferredEncounterId = -1);
    /*
        startCustomCombat 使用指定的怪物阵容开启战斗。
        -monsters   参战的怪物列表。
        -isElite    是否为精英战。
        -isBoss     是否为首领战。
    */
    void startCustomCombat(std::vector<Monster> monsters, bool isElite = false, bool isBoss = false);

private:
    /*
        initializeMember 按职业初始化玩家和起始牌组。
        -member   待初始化的玩家。
        -id       玩家 ID。
        -name     玩家名称。
        -hero     角色职业。
        -deck     接收初始牌组。
    */
    void initializeMember(Player& member, PlayerId id, const std::string& name,
                          CharacterClass hero, std::vector<CardInstance>& deck);
    /*
        setupStateMachine 注册单局阶段和切换时发布的事件。
    */
    void setupStateMachine();
    /*
        makeMonster 按定义创建怪物实例。
        -defId    内容库中的定义 ID。
        -uidVal   新怪物的实例编号。
    */
    Monster makeMonster(const std::string& defId, std::uint32_t uidVal);

    // Only the RUN2 adapter uses snapshots as the party, including custom catalogs.
    // A desktop campaign instead borrows the native party from the live combat.
    std::vector<run::RunPlayer> snapshotParty_;
    /*
        beginSnapshot 使用战前快照创建战斗服务。
        -snapshot   战前队伍快照。
        -config     本场战斗配置。
        -content    战斗内容库。
        -effects    战斗效果库。
        -error      接收失败原因。
        返回 已有战斗或创建失败时返回 false。
    */
    bool beginSnapshot(battle::BattleSnapshot snapshot, battle::BattleConfig config,
                       const battle::ContentRegistry&, const battle::EffectLibrary&, std::string&);
    /*
        closeSnapshot 释放快照战斗服务并切换单局阶段。
        -next   释放战斗服务后进入的阶段。
    */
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

    std::unordered_set<std::uint32_t> offlinePlayers_;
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
