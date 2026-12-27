#pragma once

#include "core/model/Types.h"
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace spire {

inline constexpr int kMaxCoopPlayers = 4;
inline constexpr int kMultiplayerProtocolVersion = 2;
inline constexpr std::uint16_t kDefaultMultiplayerPort = 27555;
inline constexpr std::uint16_t kDefaultLanDiscoveryPort = 27556;
inline constexpr const char* kDefaultCloudServerAddress = "127.0.0.1:27555";

enum class SessionMode {
    SinglePlayer = 0,
    CoopHost,
    CoopClient
};

enum class LobbyPhase {
    Disconnected = 0,
    WaitingRoom,
    CharacterSelect,
    InGame
};

enum class RpsMove {
    None = 0,
    Rock,
    Paper,
    Scissors
};

struct CoopMemberSlot {
    PlayerId playerId = PlayerId(1);
    std::string displayName = "玩家1";
    CharacterClass heroClass = CharacterClass::Ironclad;
    bool connected = true;
    bool ready = false;
};

struct DiscoveredLanRoom {
    std::string hostIp;
    std::uint16_t port = kDefaultMultiplayerPort;
    std::string roomName;
    std::string hostName;
    int playerCount = 1;
    int maxPlayers = kMaxCoopPlayers;
    bool joinable = true;
    std::uint64_t lastSeenMs = 0;
};

struct CloudRoomSummary {
    std::string roomCode;
    std::string roomName;
    std::string hostName;
    int playerCount = 1;
    int maxPlayers = kMaxCoopPlayers;
    bool joinable = true;
    LobbyPhase phase = LobbyPhase::WaitingRoom;
};

struct LobbyState {
    std::string roomCode;
    std::string roomName;
    LobbyPhase phase = LobbyPhase::Disconnected;
    std::uint64_t seed = 0;
    std::uint64_t lobbyVersion = 0;
    std::uint16_t port = kDefaultMultiplayerPort;
    std::vector<CoopMemberSlot> members;
};

struct StartRunPayload {
    bool valid = false;
    std::uint64_t seed = 0;
    std::vector<CoopMemberSlot> members;
};

class CoopScaling {
public:
    static float enemyHpMultiplier(int partySize) noexcept {
        switch (partySize) {
            case 2:  return 2.5f;
            case 3:  return 3.5f;
            case 4:  return 4.5f;
            default: return (partySize <= 1) ? 1.0f : (1.0f + static_cast<float>(partySize) * 0.9f);
        }
    }

    static int scaleEnemyHp(int baseHp, int partySize) noexcept {
        return std::max(1, static_cast<int>(static_cast<float>(baseHp) * enemyHpMultiplier(partySize) + 0.5f));
    }

    static int reviveHpAfterCombat(int maxHp) noexcept {
        return std::max(1, (maxHp * 20) / 100);
    }
};

enum class CoopCommandType {
    PlayCard = 0,
    UsePotion,
    DiscardPotion,
    ResolveCardChoice,
    SetTurnReady,
    VoteMapNode,
    MapPing,
    RestHeal,
    RestSmith,
    RestMendAlly,
    TreasurePickRelic,
    TreasureRpsChoice,
    VoteEventChoice,
    CompleteNeow,
    EnterMapNode,
    ClaimReward,
    ShopAction,
    RoomReady,
    AbandonRun
};

struct GameCommand {
    std::uint64_t sequence = 0;
    std::uint64_t clientReqId = 0;
    PlayerId actorId = PlayerId(1);
    CoopCommandType type = CoopCommandType::SetTurnReady;
    CardInstanceId cardUid;
    std::vector<CardInstanceId> chosenCardUids;
    MonsterInstanceId targetMonster;
    PlayerId targetAlly;
    MapNodeId mapNodeId;
    int slotIndex = -1;
    bool readyFlag = true;
    float pingX = 0.0f;
    float pingY = 0.0f;
    RpsMove rpsMove = RpsMove::None;
    std::string choiceId;
    std::string extraParam;
};

enum class NetVisualEventKind {
    TurnChanged = 0,
    CardPlayStarted,
    CardPlayed,
    CardDrawn,
    CardDiscarded,
    CardAddedToPile,
    DeckShuffled,
    CardUpgradedInCombat,
    MonsterAttackAnim,
    DamageDealt,
    BlockGained,
    BlockCleared,
    Healed,
    PowerChanged,
    MonsterDied,
    MonsterSpawned,
    PotionUsed,
    PlayerTurnReady,
    PlayerDowned,
    PlayerRevived,
    CardChoiceRequested,
    CardChoiceResolved,
    CombatEnded,
    RelicTriggered
};

struct NetVisualEvent {
    NetVisualEventKind kind = NetVisualEventKind::TurnChanged;
    PlayerId playerId = PlayerId(1);
    MonsterInstanceId targetMonster;
    MonsterInstanceId sourceMonster;
    CardInstanceId cardUid;
    std::string strA;
    int intA = 0;
    int intB = 0;
    int intC = 0;
    bool boolA = false;
    bool boolB = false;
    float delaySec = 0.0f;
};

struct StateSnapshotEnvelope {
    std::uint64_t stateVersion = 0;
    std::uint64_t mapVersion = 0;
    std::uint64_t appliedReqId = 0;
    PlayerId appliedActorId = PlayerId::invalid();
    std::string stateJson;
    std::string mapJson;
    std::vector<NetVisualEvent> visualEvents;
};

struct CommandRejection {
    std::uint64_t clientReqId = 0;
    PlayerId actorId = PlayerId::invalid();
    std::string reason;
    std::uint64_t currentStateVersion = 0;
};

std::string serializeCommandToJson(const GameCommand& cmd);
bool deserializeCommandFromJson(const std::string& jsonText, GameCommand& outCmd);
std::string serializeVisualEventsToJson(const std::vector<NetVisualEvent>& events);
bool deserializeVisualEventsFromJson(const std::string& jsonText, std::vector<NetVisualEvent>& outEvents);
std::string serializeSnapshotEnvelopeToJson(const StateSnapshotEnvelope& env);
bool deserializeSnapshotEnvelopeFromJson(const std::string& jsonText, StateSnapshotEnvelope& outEnv);

} // namespace spire
