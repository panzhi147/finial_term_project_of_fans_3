#include "core/multiplayer/CoopCoordinator.h"
#include "core/model/CombatEngine.h"
#include "run/logic/core/model/EventModel.h"
#include "core/model/Potion.h"
#include "run/logic/core/model/RunState.h"
#include "run/logic/core/model/ShopModel.h"
#include "json/document.h"
#include "json/stringbuffer.h"
#include "json/writer.h"
#include <algorithm>

namespace spire {

namespace {

/*
    rpsOutcome 比较两名玩家的出拳。
    -a   第一名玩家的出拳。
    -b   第二名玩家的出拳。
    返回 第一名获胜返回正数，落败返回负数，平局或未出拳返回零。
*/
int rpsOutcome(RpsMove a, RpsMove b) noexcept {
    if (a == b || a == RpsMove::None || b == RpsMove::None) return 0;
    if ((a == RpsMove::Rock && b == RpsMove::Scissors) ||
        (a == RpsMove::Paper && b == RpsMove::Rock) ||
        (a == RpsMove::Scissors && b == RpsMove::Paper)) {
        return 1;
    }
    return -1;
}

std::uint64_t hashU64(std::uint64_t h, std::uint64_t v) noexcept {
    for (int i = 0; i < 8; ++i) {
        h ^= ((v >> (i * 8)) & 0xFFULL);
        h *= 1099511628211ULL;
    }
    return h;
}

std::uint64_t hashStr(std::uint64_t h, const std::string& s) noexcept {
    for (unsigned char c : s) {
        h ^= static_cast<std::uint64_t>(c);
        h *= 1099511628211ULL;
    }
    return h;
}

} // namespace

/*
    serializeCommandToJson 将玩家指令编码为 JSON。
    -cmd   玩家提交的操作指令。
*/
std::string serializeCommandToJson(const GameCommand& cmd) {
    rapidjson::StringBuffer sb;
    rapidjson::Writer<rapidjson::StringBuffer> w(sb);
    w.StartObject();
    w.Key("seq"); w.Uint64(cmd.sequence);
    w.Key("reqId"); w.Uint64(cmd.clientReqId);
    w.Key("actor"); w.Uint(cmd.actorId.value());
    w.Key("type"); w.Int(static_cast<int>(cmd.type));
    w.Key("cardUid"); w.Uint(cmd.cardUid.value());
    w.Key("chosenCardUids");
    w.StartArray();
    for (const auto& cid : cmd.chosenCardUids) w.Uint(cid.value());
    w.EndArray();
    w.Key("targetMonster"); w.Uint(cmd.targetMonster.value());
    w.Key("targetAlly"); w.Uint(cmd.targetAlly.value());
    w.Key("mapNodeId"); w.Uint(cmd.mapNodeId.value());
    w.Key("slotIndex"); w.Int(cmd.slotIndex);
    w.Key("ready"); w.Bool(cmd.readyFlag);
    w.Key("pingX"); w.Double(cmd.pingX);
    w.Key("pingY"); w.Double(cmd.pingY);
    w.Key("rpsMove"); w.Int(static_cast<int>(cmd.rpsMove));
    w.Key("choiceId"); w.String(cmd.choiceId.c_str());
    w.Key("extraParam"); w.String(cmd.extraParam.c_str());
    w.EndObject();
    return sb.GetString();
}

/*
    deserializeCommandFromJson 解析收到的玩家指令。
    -jsonText   待读取的 JSON 文本。
    -outCmd     接收解析出的操作指令。
*/
bool deserializeCommandFromJson(const std::string& jsonText, GameCommand& outCmd) {
    rapidjson::Document doc;
    doc.Parse(jsonText.c_str());
    if (doc.HasParseError() || !doc.IsObject()) return false;

    outCmd = GameCommand{};
    if (doc.HasMember("seq") && doc["seq"].IsUint64()) outCmd.sequence = doc["seq"].GetUint64();
    if (doc.HasMember("reqId") && doc["reqId"].IsUint64()) outCmd.clientReqId = doc["reqId"].GetUint64();
    if (doc.HasMember("actor") && doc["actor"].IsUint()) outCmd.actorId = PlayerId(doc["actor"].GetUint());
    if (doc.HasMember("type") && doc["type"].IsInt()) outCmd.type = static_cast<CoopCommandType>(doc["type"].GetInt());
    if (doc.HasMember("cardUid") && doc["cardUid"].IsUint()) outCmd.cardUid = CardInstanceId(doc["cardUid"].GetUint());
    if (doc.HasMember("chosenCardUids") && doc["chosenCardUids"].IsArray()) {
        for (const auto& c : doc["chosenCardUids"].GetArray()) {
            if (c.IsUint()) outCmd.chosenCardUids.push_back(CardInstanceId(c.GetUint()));
        }
    }
    if (doc.HasMember("targetMonster") && doc["targetMonster"].IsUint()) outCmd.targetMonster = MonsterInstanceId(doc["targetMonster"].GetUint());
    if (doc.HasMember("targetAlly") && doc["targetAlly"].IsUint()) outCmd.targetAlly = PlayerId(doc["targetAlly"].GetUint());
    if (doc.HasMember("mapNodeId") && doc["mapNodeId"].IsUint()) outCmd.mapNodeId = MapNodeId(doc["mapNodeId"].GetUint());
    if (doc.HasMember("slotIndex") && doc["slotIndex"].IsInt()) outCmd.slotIndex = doc["slotIndex"].GetInt();
    if (doc.HasMember("ready") && doc["ready"].IsBool()) outCmd.readyFlag = doc["ready"].GetBool();
    if (doc.HasMember("pingX") && doc["pingX"].IsNumber()) outCmd.pingX = static_cast<float>(doc["pingX"].GetDouble());
    if (doc.HasMember("pingY") && doc["pingY"].IsNumber()) outCmd.pingY = static_cast<float>(doc["pingY"].GetDouble());
    if (doc.HasMember("rpsMove") && doc["rpsMove"].IsInt()) outCmd.rpsMove = static_cast<RpsMove>(doc["rpsMove"].GetInt());
    if (doc.HasMember("choiceId") && doc["choiceId"].IsString()) outCmd.choiceId = doc["choiceId"].GetString();
    if (doc.HasMember("extraParam") && doc["extraParam"].IsString()) outCmd.extraParam = doc["extraParam"].GetString();
    return true;
}

/*
    writeVisualEventsArray 写入联机表现事件数组。
    -w        JSON 写入器。
    -events   随快照发送的表现事件。
*/
static void writeVisualEventsArray(rapidjson::Writer<rapidjson::StringBuffer>& w,
                                   const std::vector<NetVisualEvent>& events) {
    w.StartArray();
    for (const auto& ev : events) {
        w.StartObject();
        w.Key("k"); w.Int(static_cast<int>(ev.kind));
        w.Key("p"); w.Uint(ev.playerId.value());
        if (ev.targetMonster.isValid()) { w.Key("tm"); w.Uint(ev.targetMonster.value()); }
        if (ev.sourceMonster.isValid()) { w.Key("sm"); w.Uint(ev.sourceMonster.value()); }
        if (ev.cardUid.isValid()) { w.Key("c"); w.Uint(ev.cardUid.value()); }
        if (!ev.strA.empty()) { w.Key("s"); w.String(ev.strA.c_str()); }
        if (ev.intA != 0) { w.Key("a"); w.Int(ev.intA); }
        if (ev.intB != 0) { w.Key("b"); w.Int(ev.intB); }
        if (ev.intC != 0) { w.Key("i"); w.Int(ev.intC); }
        if (ev.boolA) { w.Key("ba"); w.Bool(true); }
        if (ev.boolB) { w.Key("bb"); w.Bool(true); }
        if (ev.delaySec > 0.0f) { w.Key("d"); w.Double(static_cast<double>(ev.delaySec)); }
        w.EndObject();
    }
    w.EndArray();
}

/*
    readVisualEventsArray 读取联机表现事件数组。
    -arr         表现事件数组。
    -outEvents   接收解析出的表现事件。
*/
static void readVisualEventsArray(const rapidjson::Value& arr, std::vector<NetVisualEvent>& outEvents) {
    outEvents.clear();
    if (!arr.IsArray()) return;
    for (const auto& v : arr.GetArray()) {
        if (!v.IsObject()) continue;
        NetVisualEvent ev;
        if (v.HasMember("k") && v["k"].IsInt()) ev.kind = static_cast<NetVisualEventKind>(v["k"].GetInt());
        if (v.HasMember("p") && v["p"].IsUint()) ev.playerId = PlayerId(v["p"].GetUint());
        if (v.HasMember("tm") && v["tm"].IsUint()) ev.targetMonster = MonsterInstanceId(v["tm"].GetUint());
        if (v.HasMember("sm") && v["sm"].IsUint()) ev.sourceMonster = MonsterInstanceId(v["sm"].GetUint());
        if (v.HasMember("c") && v["c"].IsUint()) ev.cardUid = CardInstanceId(v["c"].GetUint());
        if (v.HasMember("s") && v["s"].IsString()) ev.strA = v["s"].GetString();
        if (v.HasMember("a") && v["a"].IsInt()) ev.intA = v["a"].GetInt();
        if (v.HasMember("b") && v["b"].IsInt()) ev.intB = v["b"].GetInt();
        if (v.HasMember("i") && v["i"].IsInt()) ev.intC = v["i"].GetInt();
        if (v.HasMember("ba") && v["ba"].IsBool()) ev.boolA = v["ba"].GetBool();
        if (v.HasMember("bb") && v["bb"].IsBool()) ev.boolB = v["bb"].GetBool();
        if (v.HasMember("d") && v["d"].IsNumber()) ev.delaySec = static_cast<float>(v["d"].GetDouble());
        outEvents.push_back(std::move(ev));
    }
}

/*
    serializeVisualEventsToJson 将表现事件编码为 JSON。
    -events   随快照发送的表现事件。
*/
std::string serializeVisualEventsToJson(const std::vector<NetVisualEvent>& events) {
    rapidjson::StringBuffer sb;
    rapidjson::Writer<rapidjson::StringBuffer> w(sb);
    writeVisualEventsArray(w, events);
    return sb.GetString();
}

/*
    deserializeVisualEventsFromJson 解析表现事件列表。
    -jsonText    待读取的 JSON 文本。
    -outEvents   接收解析出的表现事件。
*/
bool deserializeVisualEventsFromJson(const std::string& jsonText, std::vector<NetVisualEvent>& outEvents) {
    rapidjson::Document doc;
    doc.Parse(jsonText.c_str());
    if (doc.HasParseError() || !doc.IsArray()) return false;
    readVisualEventsArray(doc, outEvents);
    return true;
}

/*
    serializeSnapshotEnvelopeToJson 将快照包编码为 JSON。
    -env   主机发送的快照包。
*/
std::string serializeSnapshotEnvelopeToJson(const StateSnapshotEnvelope& env) {
    rapidjson::StringBuffer sb;
    rapidjson::Writer<rapidjson::StringBuffer> w(sb);
    w.StartObject();
    w.Key("type"); w.String("state_snapshot");
    w.Key("stateVersion"); w.Uint64(env.stateVersion);
    w.Key("mapVersion"); w.Uint64(env.mapVersion);
    w.Key("appliedReqId"); w.Uint64(env.appliedReqId);
    w.Key("appliedActor"); w.Uint(env.appliedActorId.value());
    w.Key("state"); w.String(env.stateJson.c_str(), static_cast<rapidjson::SizeType>(env.stateJson.size()));
    if (!env.mapJson.empty()) {
        w.Key("map"); w.String(env.mapJson.c_str(), static_cast<rapidjson::SizeType>(env.mapJson.size()));
    }
    w.Key("events");
    writeVisualEventsArray(w, env.visualEvents);
    w.EndObject();
    return sb.GetString();
}

/*
    deserializeSnapshotEnvelopeFromJson 解析主机发送的快照包。
    -jsonText   待读取的 JSON 文本。
    -outEnv     接收解析出的快照包。
*/
bool deserializeSnapshotEnvelopeFromJson(const std::string& jsonText, StateSnapshotEnvelope& outEnv) {
    rapidjson::Document doc;
    doc.Parse(jsonText.c_str());
    if (doc.HasParseError() || !doc.IsObject()) return false;
    outEnv = StateSnapshotEnvelope{};
    if (doc.HasMember("stateVersion") && doc["stateVersion"].IsUint64()) outEnv.stateVersion = doc["stateVersion"].GetUint64();
    if (doc.HasMember("mapVersion") && doc["mapVersion"].IsUint64()) outEnv.mapVersion = doc["mapVersion"].GetUint64();
    if (doc.HasMember("appliedReqId") && doc["appliedReqId"].IsUint64()) outEnv.appliedReqId = doc["appliedReqId"].GetUint64();
    if (doc.HasMember("appliedActor") && doc["appliedActor"].IsUint()) outEnv.appliedActorId = PlayerId(doc["appliedActor"].GetUint());
    if (doc.HasMember("state") && doc["state"].IsString()) outEnv.stateJson.assign(doc["state"].GetString(), doc["state"].GetStringLength());
    if (doc.HasMember("map") && doc["map"].IsString()) outEnv.mapJson.assign(doc["map"].GetString(), doc["map"].GetStringLength());
    if (doc.HasMember("events") && doc["events"].IsArray()) {
        readVisualEventsArray(doc["events"], outEnv.visualEvents);
    }
    return !outEnv.stateJson.empty();
}

/*
    clear 清空地图投票记录。
*/
void MapVoteSession::clear() {
    votes_.clear();
}

/*
    clearVote 撤回指定玩家的地图投票。
    -playerId   投票或操作的玩家 ID。
*/
void MapVoteSession::clearVote(PlayerId playerId) {
    votes_.erase(playerId.value());
}

/*
    castVote 记录玩家选择的地图节点。
    -playerId   投票或操作的玩家 ID。
    -nodeId     要前往的地图节点 ID。
*/
void MapVoteSession::castVote(PlayerId playerId, MapNodeId nodeId) {
    votes_[playerId.value()] = nodeId;
}

/*
    hasMajorityOrFull 检查已投票人数是否达到传入人数。
    -livingOrConnectedCount   当前存活或在线人数。
    返回 人数为正且投票数达到该人数时为 true。
*/
bool MapVoteSession::hasMajorityOrFull(int livingOrConnectedCount) const {
    if (livingOrConnectedCount <= 0) return false;
    return static_cast<int>(votes_.size()) >= livingOrConnectedCount;
}

/*
    hasUnanimousChoice 检查参与者是否一致选择同一个可达节点。
    -requiredPlayers       需要参与表决的玩家。
    -reachableCandidates   当前可到达的节点。
    -outChosen             接收一致选出的节点 ID。
    返回 全员选择一致且节点可达时为 true。
*/
bool MapVoteSession::hasUnanimousChoice(const std::vector<PlayerId>& requiredPlayers,
                                        const std::vector<MapNodeId>& reachableCandidates,
                                        MapNodeId& outChosen) const {
    outChosen = MapNodeId::invalid();
    if (requiredPlayers.empty() || reachableCandidates.empty()) return false;
    MapNodeId common = MapNodeId::invalid();
    for (PlayerId pid : requiredPlayers) {
        auto it = votes_.find(pid.value());
        if (it == votes_.end() || !it->second.isValid()) return false;
        if (std::find(reachableCandidates.begin(), reachableCandidates.end(), it->second) == reachableCandidates.end()) {
            return false;
        }
        if (!common.isValid()) {
            common = it->second;
        } else if (common != it->second) {
            return false;
        }
    }
    outChosen = common;
    return common.isValid();
}

/*
    hasDisagreement 判断玩家选择的路线是否有分歧。
*/
bool MapVoteSession::hasDisagreement() const {
    MapNodeId first = MapNodeId::invalid();
    for (const auto& kv : votes_) {
        if (!kv.second.isValid()) continue;
        if (!first.isValid()) first = kv.second;
        else if (first != kv.second) return true;
    }
    return false;
}

/*
    resolveTarget 从可达节点中确定投票结果。
    -reachableCandidates   当前可到达的节点。
    -rng                   本次使用的随机数流。
*/
MapNodeId MapVoteSession::resolveTarget(const std::vector<MapNodeId>& reachableCandidates, RngStream& rng) const {
    if (reachableCandidates.empty()) return MapNodeId::invalid();
    std::unordered_map<std::uint32_t, int> counts;
    for (const auto& kv : votes_) {
        if (std::find(reachableCandidates.begin(), reachableCandidates.end(), kv.second) != reachableCandidates.end()) {
            counts[kv.second.value()] += 1;
        }
    }
    int bestCount = 0;
    std::vector<MapNodeId> tied;
    for (const auto& cand : reachableCandidates) {
        const int c = counts[cand.value()];
        if (c > bestCount) {
            bestCount = c;
            tied = {cand};
        } else if (c > 0 && c == bestCount) {
            tied.push_back(cand);
        }
    }
    if (tied.empty()) return reachableCandidates.front();
    if (tied.size() == 1) return tied.front();
    return tied[static_cast<std::size_t>(rng.nextInt(0, static_cast<int>(tied.size()) - 1))];
}

/*
    begin 初始化宝箱遗物分配。
    -players         参与分配的玩家。
    -offeredRelics   可供选择的遗物。
*/
void TreasureRpsDraft::begin(const std::vector<PlayerId>& players, std::vector<std::string> offeredRelics) {
    players_ = players;
    relics_ = std::move(offeredRelics);
    pickedIndex_.clear();
    claimedBySlot_.clear();
    rpsMoves_.clear();
    awarded_.clear();
    resolved_ = false;
}

/*
    claimExclusiveRelic 尝试领取尚未被占用的遗物。
    -playerId     投票或操作的玩家 ID。
    -relicIndex   遗物下标。
    -outRelicId   接收领取的遗物 ID。
    返回 领取成功时为 true。
*/
bool TreasureRpsDraft::claimExclusiveRelic(PlayerId playerId, int relicIndex, std::string* outRelicId) {
    if (relicIndex < 0 || relicIndex >= static_cast<int>(relics_.size())) return false;
    if (std::find(players_.begin(), players_.end(), playerId) == players_.end()) return false;
    if (hasPlayerClaimed(playerId)) return false;
    if (claimedBySlot_.find(relicIndex) != claimedBySlot_.end()) return false;

    claimedBySlot_[relicIndex] = playerId;
    pickedIndex_[playerId.value()] = relicIndex;
    awarded_[playerId.value()] = relics_[static_cast<std::size_t>(relicIndex)];
    resolved_ = (awarded_.size() >= players_.size());
    if (outRelicId) *outRelicId = awarded_[playerId.value()];
    return true;
}

/*
    hasPlayerClaimed 判断玩家是否已领取遗物。
    -pid   目标玩家 ID。
*/
bool TreasureRpsDraft::hasPlayerClaimed(PlayerId pid) const {
    return awarded_.find(pid.value()) != awarded_.end();
}

/*
    ownerOfSlot 查询指定位置的遗物归属。
    -relicIndex   遗物下标。
*/
PlayerId TreasureRpsDraft::ownerOfSlot(int relicIndex) const {
    auto it = claimedBySlot_.find(relicIndex);
    return (it != claimedBySlot_.end()) ? it->second : PlayerId::invalid();
}

/*
    claimedRelicOf 查询玩家已领取的遗物。
    -pid   目标玩家 ID。
*/
std::string TreasureRpsDraft::claimedRelicOf(PlayerId pid) const {
    auto it = awarded_.find(pid.value());
    return (it != awarded_.end()) ? it->second : std::string();
}

/*
    claimedCount 统计已领取遗物的玩家数。
*/
int TreasureRpsDraft::claimedCount() const {
    return static_cast<int>(awarded_.size());
}

/*
    totalParticipants 统计参与遗物分配的人数。
*/
int TreasureRpsDraft::totalParticipants() const {
    return static_cast<int>(players_.size());
}

/*
    pickRelic 记录玩家选择的遗物。
    -playerId     投票或操作的玩家 ID。
    -relicIndex   遗物下标。
    返回 已结算、下标越界或玩家未参与时返回 false。
*/
bool TreasureRpsDraft::pickRelic(PlayerId playerId, int relicIndex) {
    if (resolved_ || relicIndex < 0 || relicIndex >= static_cast<int>(relics_.size())) return false;
    if (std::find(players_.begin(), players_.end(), playerId) == players_.end()) return false;
    pickedIndex_[playerId.value()] = relicIndex;
    return true;
}

/*
    submitRps 提交玩家的猜拳选择。
    -playerId   投票或操作的玩家 ID。
    -move       本次出拳。
    返回 已经结算或未出拳时返回 false。
*/
bool TreasureRpsDraft::submitRps(PlayerId playerId, RpsMove move) {
    if (resolved_ || move == RpsMove::None) return false;
    rpsMoves_[playerId.value()] = move;
    return true;
}

/*
    needsRpsTiebreak 判断遗物选择冲突是否需要猜拳。
*/
bool TreasureRpsDraft::needsRpsTiebreak() const {
    if (resolved_) return false;
    std::unordered_map<int, int> counts;
    for (const auto& kv : pickedIndex_) {
        if (awarded_.find(kv.first) == awarded_.end()) {
            counts[kv.second] += 1;
            if (counts[kv.second] > 1) return true;
        }
    }
    return false;
}

/*
    tryResolve 尝试解决选择冲突并分配遗物。
    -fallbackRelics   备选遗物列表。
    -rng              本次使用的随机数流。
    返回 分配完成时为 true，仍需等待时为 false。
*/
bool TreasureRpsDraft::tryResolve(const std::vector<std::string>& fallbackRelics, RngStream& rng) {
    if (resolved_) return true;
    if (players_.empty()) {
        resolved_ = true;
        return true;
    }
    // Wait until every active player picks a relic
    for (PlayerId pid : players_) {
        if (pickedIndex_.find(pid.value()) == pickedIndex_.end() &&
            awarded_.find(pid.value()) == awarded_.end()) {
            return false;
        }
    }

    // Group remaining undecided players by picked relic index
    std::unordered_map<int, std::vector<PlayerId>> contenders;
    for (PlayerId pid : players_) {
        if (awarded_.find(pid.value()) != awarded_.end()) continue;
        contenders[pickedIndex_[pid.value()]].push_back(pid);
    }

    std::size_t fallbackCursor = 0;
    auto nextFallback = [&](const std::string& avoid) -> std::string {
        while (fallbackCursor < fallbackRelics.size()) {
            const std::string cand = fallbackRelics[fallbackCursor++];
            if (cand != avoid) return cand;
        }
        return relics_.empty() ? std::string("vajra") : relics_.front();
    };

    std::vector<int> contenderKeys;
    contenderKeys.reserve(contenders.size());
    for (const auto& kv : contenders) contenderKeys.push_back(kv.first);
    std::sort(contenderKeys.begin(), contenderKeys.end());

    for (int keyIdx : contenderKeys) {
        const std::string& wantedRelic = relics_[static_cast<std::size_t>(keyIdx)];
        const auto& group = contenders[keyIdx];
        if (group.size() == 1) {
            awarded_[group.front().value()] = wantedRelic;
            continue;
        }
        // Contested relic: check all contenders submitted RPS
        for (PlayerId pid : group) {
            auto it = rpsMoves_.find(pid.value());
            if (it == rpsMoves_.end() || it->second == RpsMove::None) {
                return false;
            }
        }
        // Determine RPS winner; if draw, deterministic RNG breaks tie
        PlayerId winner = group.front();
        bool tied = false;
        for (std::size_t i = 1; i < group.size(); ++i) {
            const int cmp = rpsOutcome(rpsMoves_[group[i].value()], rpsMoves_[winner.value()]);
            if (cmp > 0) {
                winner = group[i];
                tied = false;
            } else if (cmp == 0) {
                tied = true;
            }
        }
        if (tied) {
            winner = group[static_cast<std::size_t>(rng.nextInt(0, static_cast<int>(group.size()) - 1))];
        }
        for (PlayerId pid : group) {
            if (pid == winner) {
                awarded_[pid.value()] = wantedRelic;
            } else {
                awarded_[pid.value()] = nextFallback(wantedRelic);
            }
        }
    }

    resolved_ = (awarded_.size() >= players_.size());
    return resolved_;
}

/*
    apply 根据单局阶段和指令类型执行玩家操作。
    -run               当前单局状态。
    -cmd               玩家提交的操作指令。
    -outRejectReason   可选输出，接收拒绝原因。
    返回 操作被拒绝时返回 false。
*/
bool CommandDispatcher::apply(RunState& run, const GameCommand& cmd, std::string* outRejectReason) {
    auto reject = [outRejectReason](const std::string& msg) -> bool {
        if (outRejectReason) *outRejectReason = msg;
        return false;
    };
    switch (cmd.type) {
        case CoopCommandType::PlayCard: {
            auto* ce = run.combat();
            if (!ce) return reject("当前不在战斗中");
            if (!ce->actions().isIdle() && !ce->hasAnyPendingCardChoice()) {
                ce->flushActions();
            }
            if (ce->isCombatOver()) return reject("战斗已结束");
            std::string reason;
            if (!ce->canPlayCardAs(cmd.actorId, cmd.cardUid, cmd.targetMonster, cmd.targetAlly, &reason)) {
                return reject(reason.empty() ? "当前无法打出此牌" : reason);
            }
            return ce->playCardAs(cmd.actorId, cmd.cardUid, cmd.targetMonster, cmd.targetAlly)
                       ? true
                       : reject("出牌失败");
        }
        case CoopCommandType::UsePotion: {
            if (auto* ce = run.combat()) {
                if (!ce->actions().isIdle() && !ce->hasAnyPendingCardChoice()) {
                    ce->flushActions();
                }
                if (ce->isCombatOver()) return reject("战斗已结束");
                if (ce->isPlayerTurnReady(cmd.actorId)) return reject("你已结束回合，取消结束后可使用药水");
                if (ce->hasPendingCardChoice(cmd.actorId)) return reject("请先完成卡牌选择");
                if (ce->phase() != CombatPhase::PlayerInput) return reject("当前不是玩家回合");
                return ce->usePotionAs(cmd.actorId, cmd.slotIndex, cmd.targetMonster, cmd.targetAlly)
                           ? true
                           : reject("当前无法使用该药水");
            }
            return PotionExecutor::useOutsideCombatForPlayer(run, cmd.actorId, cmd.slotIndex, cmd.targetAlly)
                       ? true
                       : reject("当前无法使用该药水");
        }
        case CoopCommandType::DiscardPotion:
            return run.discardPotionForPlayer(cmd.actorId, cmd.slotIndex) ? true : reject("无法丢弃该药水");
        case CoopCommandType::ResolveCardChoice: {
            auto* ce = run.combat();
            if (!ce) return reject("当前不在战斗中");
            std::size_t steps = 0;
            while (!ce->actions().isIdle() && !ce->hasPendingCardChoice(cmd.actorId) && !ce->isCombatOver() && steps < 4096) {
                ce->actions().stepOne(*ce);
                ++steps;
            }
            return ce->resolvePendingCardChoiceAs(cmd.actorId, cmd.chosenCardUids)
                       ? true
                       : reject("卡牌选择无效或已过期");
        }
        case CoopCommandType::SetTurnReady: {
            auto* ce = run.combat();
            if (!ce) return reject("当前不在战斗中");
            if (!ce->actions().isIdle() && !ce->hasAnyPendingCardChoice()) {
                ce->flushActions();
            }
            if (ce->isCombatOver()) return reject("战斗已结束");
            if (ce->hasPendingCardChoice(cmd.actorId)) return reject("请先完成当前卡牌选择");
            if (!cmd.readyFlag && ce->isPlayerTurnForcedEnded(cmd.actorId)) return reject("时间扭曲强制结束，无法取消");
            return ce->setPlayerTurnReady(cmd.actorId, cmd.readyFlag) ? true : reject("当前无法切换结束回合状态");
        }
        case CoopCommandType::VoteMapNode: {
            if (run.phase() != RunPhase::MapScreen) return reject("当前不在地图界面");
            if (!cmd.mapNodeId.isValid()) {
                run.mapVote().clearVote(cmd.actorId);
                return true;
            }
            run.mapVote().castVote(cmd.actorId, cmd.mapNodeId);
            if (run.isMultiplayer() && run.phase() == RunPhase::MapScreen) {
                std::vector<PlayerId> required;
                for (Player* p : run.partyPlayers()) {
                    if (p) required.push_back(p->uid);
                }
                const auto reachable = run.map().reachableNextNodes(run.currentNodeId());
                MapNodeId chosen;
                if (run.mapVote().hasUnanimousChoice(required, reachable, chosen)) {
                    run.enterMapNode(chosen);
                }
            }
            return true;
        }
        case CoopCommandType::EnterMapNode: {
            return run.enterMapNode(cmd.mapNodeId) ? true : reject("无法进入目标节点");
        }
        case CoopCommandType::RestHeal: {
            if (run.phase() != RunPhase::RestSite) return reject("当前不在篝火房间");
            if (run.hasPlayerTakenRestAction(cmd.actorId)) return reject("你已执行过休整操作");
            const int amt = run.restHealAmountForPlayer(cmd.actorId);
            if (!run.applyRestHealForPlayer(cmd.actorId)) return reject("无法休息");
            run.setPlayerRestSummary(cmd.actorId, "你安稳地休息了一会儿，回复了 " + std::to_string(amt) + " 点生命！");
            return true;
        }
        case CoopCommandType::RestSmith: {
            if (run.phase() != RunPhase::RestSite) return reject("当前不在篝火房间");
            if (run.hasPlayerTakenRestAction(cmd.actorId)) return reject("你已执行过休整操作");
            const CardInstance* before = run.findPlayerDeckCard(cmd.actorId, cmd.cardUid);
            const std::string cName = before ? before->displayName() : "卡牌";
            const bool ok = run.upgradeCardInPlayerDeck(cmd.actorId, cmd.cardUid);
            if (ok) {
                run.markPlayerRestAction(cmd.actorId);
                run.setPlayerRestSummary(cmd.actorId, "铁锤落下，【" + cName + "】已完成强化升级！");
                return true;
            }
            return reject("该卡牌无法升级");
        }
        case CoopCommandType::RestMendAlly: {
            if (run.phase() != RunPhase::RestSite) return reject("当前不在篝火房间");
            if (run.hasPlayerTakenRestAction(cmd.actorId)) return reject("你已执行过休整操作");
            Player* target = run.findPlayerById(cmd.targetAlly);
            if (!target || target->uid == cmd.actorId || !target->isAlive()) return reject("无效的队友目标");
            const int healAmt = std::max(1, static_cast<int>(target->maxHp() * 0.30f));
            target->heal(healAmt);
            run.markPlayerRestAction(cmd.actorId);
            run.setPlayerRestSummary(cmd.actorId, "你照料了队友 " + target->name() + "，为其回复了 " + std::to_string(healAmt) + " 点生命！");
            return true;
        }
        case CoopCommandType::TreasurePickRelic: {
            if (run.phase() != RunPhase::TreasureRoom) return reject("当前不在宝箱房间");
            std::string pickedRelic;
            if (run.treasureDraft().claimExclusiveRelic(cmd.actorId, cmd.slotIndex, &pickedRelic)) {
                run.grantRelicForPlayer(cmd.actorId, pickedRelic);
                run.setTreasureOpened(true);
                return true;
            }
            if (run.treasureDraft().hasPlayerClaimed(cmd.actorId)) return reject("你已选定遗物，无法更改");
            return reject("该遗物已被其他队友选走");
        }
        case CoopCommandType::TreasureRpsChoice: {
            const bool ok = run.treasureDraft().submitRps(cmd.actorId, cmd.rpsMove);
            if (ok && run.treasureDraft().tryResolve({}, run.rng().stream(RngChannel::Relic))) {
                for (const auto& kv : run.treasureDraft().awardedRelics()) {
                    run.grantRelicForPlayer(PlayerId(kv.first), kv.second);
                }
                run.setTreasureOpened(true);
            }
            return ok ? true : reject("猜拳选择无效");
        }
        case CoopCommandType::CompleteNeow: {
            if (run.phase() != RunPhase::NeowBlessing) return reject("当前不在涅奥房间");
            const EventDef* neow = run.activeEvent();
            if (neow && !run.hasPlayerResolvedEvent(cmd.actorId)) {
                for (const auto& ch : neow->choices) {
                    if (ch.id == cmd.choiceId) {
                        const auto res = EventModel::applyChoiceForPlayer(run, cmd.actorId, ch);
                        std::string summary = res.summaryText;
                        if (res.needsCardSelectionForUpgrade && cmd.cardUid.isValid()) {
                            const CardInstance* prev = run.findPlayerDeckCard(cmd.actorId, cmd.cardUid);
                            const std::string cName = prev ? prev->displayName() : "卡牌";
                            if (run.upgradeCardInPlayerDeck(cmd.actorId, cmd.cardUid)) {
                                summary = "已升级【" + cName + "】！";
                            }
                        } else if (res.needsCardSelectionForRemove && cmd.cardUid.isValid()) {
                            const CardInstance* prev = run.findPlayerDeckCard(cmd.actorId, cmd.cardUid);
                            const std::string cName = prev ? prev->displayName() : "卡牌";
                            if (run.removeCardFromPlayerDeck(cmd.actorId, cmd.cardUid)) {
                                summary = "已移除【" + cName + "】！";
                            }
                        } else if (res.needsCardSelectionForTransform && cmd.cardUid.isValid()) {
                            std::string newName;
                            if (run.transformCardInPlayerDeck(cmd.actorId, cmd.cardUid, &newName)) {
                                summary = "卡牌蜕变为了【" + newName + "】！";
                            }
                        }
                        run.setPlayerEventSummary(cmd.actorId, summary);
                        run.markPlayerResolvedEvent(cmd.actorId);
                        break;
                    }
                }
            }
            if (!run.isMultiplayer() || run.allPlayersRoomReady()) {
                run.completeNeowAndOpenMap();
            } else {
                run.setPlayerRoomReady(cmd.actorId, true);
                if (run.allPlayersRoomReady()) {
                    run.completeNeowAndOpenMap();
                }
            }
            return true;
        }
        case CoopCommandType::VoteEventChoice: {
            if (run.phase() != RunPhase::EventRoom) return reject("当前不在事件房间");
            const EventDef* ev = run.activeEvent();
            if (!ev) return reject("事件数据缺失");
            if (run.hasPlayerResolvedEvent(cmd.actorId)) return reject("你已完成事件抉择");
            for (const auto& ch : ev->choices) {
                if (ch.id == cmd.choiceId) {
                    if (!EventModel::isChoiceAvailableForPlayer(run, cmd.actorId, ch)) {
                        return reject("金币不足，无法选择该项");
                    }
                    const auto res = EventModel::applyChoiceForPlayer(run, cmd.actorId, ch);
                    std::string summary = res.summaryText;
                    if (res.needsCardSelectionForUpgrade && cmd.cardUid.isValid()) {
                        const CardInstance* prev = run.findPlayerDeckCard(cmd.actorId, cmd.cardUid);
                        const std::string cName = prev ? prev->displayName() : "卡牌";
                        if (run.upgradeCardInPlayerDeck(cmd.actorId, cmd.cardUid)) {
                            summary = "选中的【" + cName + "】已完成强化升级！";
                        }
                    } else if (res.needsCardSelectionForRemove && cmd.cardUid.isValid()) {
                        const CardInstance* prev = run.findPlayerDeckCard(cmd.actorId, cmd.cardUid);
                        const std::string cName = prev ? prev->displayName() : "卡牌";
                        if (run.removeCardFromPlayerDeck(cmd.actorId, cmd.cardUid)) {
                            summary = "选中的【" + cName + "】已从牌组永久移除！";
                        }
                    } else if (res.needsCardSelectionForTransform && cmd.cardUid.isValid()) {
                        std::string newName;
                        if (run.transformCardInPlayerDeck(cmd.actorId, cmd.cardUid, &newName)) {
                            summary = "卡牌蜕变为了【" + newName + "】！";
                        }
                    }
                    run.setPlayerEventSummary(cmd.actorId, summary);
                    run.markPlayerResolvedEvent(cmd.actorId);
                    bool anyAlive = false;
                    for (const Player* p : run.partyPlayers()) {
                        if (p && p->isAlive()) {
                            anyAlive = true;
                            break;
                        }
                    }
                    if (!anyAlive) {
                        run.setPhase(RunPhase::Defeat);
                    }
                    return true;
                }
            }
            return reject("无效的事件选项");
        }
        case CoopCommandType::ClaimReward: {
            if (run.isMultiplayer() && run.phase() == RunPhase::InCombat && run.combat()) {
                auto* ce = run.combat();
                if (!ce->hasAnyPendingCardChoice()) ce->flushActions();
                if (ce->isCombatOver()) run.finishCombat(ce->isVictory());
            }
            Player* p = run.findPlayerById(cmd.actorId);
            if (!p) return reject("找不到玩家数据");
            const auto& rw = run.pendingRewardsForPlayer(cmd.actorId);
            const std::string& kind = cmd.choiceId;
            if (kind == "gold" && !run.hasClaimedReward(cmd.actorId, 0) && rw.gold > 0) {
                p->gold += rw.gold;
                run.stats().goldEarned += rw.gold;
                run.markClaimedReward(cmd.actorId, 0);
                return true;
            }
            if (kind == "relic" && !run.hasClaimedReward(cmd.actorId, 1) && !rw.relicId.empty()) {
                run.grantRelicForPlayer(cmd.actorId, rw.relicId);
                run.markClaimedReward(cmd.actorId, 1);
                return true;
            }
            if (kind == "extra_relic" && !run.hasClaimedReward(cmd.actorId, 2) && !rw.extraRelicId.empty()) {
                run.grantRelicForPlayer(cmd.actorId, rw.extraRelicId);
                run.markClaimedReward(cmd.actorId, 2);
                return true;
            }
            if (kind == "potion" && !run.hasClaimedReward(cmd.actorId, 3) && !rw.potionId.empty()) {
                if (run.grantPotionForPlayer(cmd.actorId, rw.potionId)) {
                    run.markClaimedReward(cmd.actorId, 3);
                    return true;
                }
                return reject("药水栏已满，请先丢弃药水");
            }
            if (kind == "card") {
                return run.claimCardReward(cmd.actorId, cmd.slotIndex)
                    ? true : reject("卡牌奖励无效、已领取或不属于该角色");
            }
            return reject("该奖励已领取或不可用");
        }
        case CoopCommandType::ShopAction: {
            if (run.phase() != RunPhase::ShopScreen) return reject("当前不在商店");
            const std::string& op = cmd.choiceId;
            auto& shop = run.shopForPlayer(cmd.actorId);
            if (op == "buy_card") {
                return ShopModel::buyCardForPlayer(run, cmd.actorId, shop, cmd.slotIndex) ? true : reject("金币不足或商品已售");
            }
            if (op == "buy_relic") {
                return ShopModel::buyRelicForPlayer(run, cmd.actorId, shop, cmd.slotIndex) ? true : reject("金币不足或商品已售");
            }
            if (op == "buy_potion") {
                return ShopModel::buyPotionForPlayer(run, cmd.actorId, shop, cmd.slotIndex) ? true : reject("金币不足或药水栏已满");
            }
            if (op == "remove_card") {
                return ShopModel::removeCardForPlayer(run, cmd.actorId, shop, cmd.cardUid) ? true : reject("金币不足或本次已删牌");
            }
            return reject("未知的商店操作");
        }
        case CoopCommandType::RoomReady: {
            if (run.isMultiplayer() && run.phase() == RunPhase::InCombat && run.combat()) {
                auto* ce = run.combat();
                if (!ce->hasAnyPendingCardChoice()) ce->flushActions();
                if (ce->isCombatOver()) run.finishCombat(ce->isVictory());
            }
            run.setPlayerRoomReady(cmd.actorId, cmd.readyFlag);
            if (run.allPlayersRoomReady()) {
                if (run.phase() == RunPhase::NeowBlessing) {
                    run.completeNeowAndOpenMap();
                } else {
                    run.completeNonCombatRoomAndOpenMap();
                }
            }
            return true;
        }
        case CoopCommandType::AbandonRun: {
            run.setPhase(RunPhase::Defeat);
            return true;
        }
        case CoopCommandType::MapPing:
            return true;
    }
    return reject("未知指令");
}

/*
    computeRunStateHash 计算单局状态摘要，供联机比对。
    -run   当前单局状态。
*/
std::uint64_t CommandDispatcher::computeRunStateHash(const RunState& run) {
    std::uint64_t h = 14695981039346656037ULL;
    h = hashU64(h, run.rng().masterSeed());
    h = hashU64(h, static_cast<std::uint64_t>(run.phase()));
    h = hashU64(h, static_cast<std::uint64_t>(run.currentFloor()));
    for (const Player* p : run.partyPlayers()) {
        if (!p) continue;
        h = hashU64(h, p->uid.value());
        h = hashU64(h, static_cast<std::uint64_t>(p->hp()));
        h = hashU64(h, static_cast<std::uint64_t>(p->maxHp()));
        h = hashU64(h, static_cast<std::uint64_t>(p->block()));
        h = hashU64(h, static_cast<std::uint64_t>(p->gold));
        h = hashU64(h, static_cast<std::uint64_t>(p->energy));
        h = hashU64(h, static_cast<std::uint64_t>(p->ostyHp));
        for (const auto& r : p->relics) {
            h = hashStr(h, r.defId);
        }
    }
    if (const auto* ce = run.combat()) {
        h = hashU64(h, static_cast<std::uint64_t>(ce->turnNumber()));
        for (const auto& m : ce->monsters()) {
            h = hashU64(h, m.uid.value());
            h = hashU64(h, static_cast<std::uint64_t>(m.hp()));
            h = hashU64(h, static_cast<std::uint64_t>(m.block()));
        }
    }
    return h;
}

} // namespace spire
