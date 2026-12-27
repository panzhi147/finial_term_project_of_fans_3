#include "global/logic/GameSession.h"
#include <algorithm>
#include "shared/EventLog.h"
#include "run/logic/core/multiplayer/CoopAuthority.h"
#include "run/logic/core/multiplayer/RunStateSnapshot.h"

namespace spire {
/*
    endNetworkSession 关闭联机会话并返回主菜单。
*/
void GameSession::endNetworkSession() {
    if (netTransport_) {
        netTransport_->shutdown();
        netTransport_.reset();
    }
    coopDisconnectHandled_ = false;
    nextClientReqId_ = 0;
    coopVisualEvents_.clear();
    coopNoticeText_.clear();
    lastRoster_.clear();
    coopNoticeSeq_ = 0;
    run_.setSessionMode(SessionMode::SinglePlayer);
    run_.allies().clear();
    run_.allyDecks().clear();
    run_.setLocalPlayerId(PlayerId(1));
    run_.setPhase(RunPhase::MainMenu);
}

/*
    beginNetworkSession 按联机成员信息启动冒险。
    -seed      本局随机种子。
    -members   联机队伍的成员信息。
*/
void GameSession::beginNetworkSession(std::uint64_t seed, const std::vector<CoopMemberSlot>& members) {
    const SessionMode mode = netTransport_->mode();
    const PlayerId localId = netTransport_->localPlayerId();
    coopDisconnectHandled_ = false;
    coopVisualEvents_.clear();
    coopNoticeText_.clear();
    lastRoster_.clear();

    run_.startNewCoopRun(seed, members, mode, localId);
    abandonRequest_ = 0;
    networkAbandoned_ = false;
    journal::begin(run_, false, netTransport_->roomCode());
    journal::snapshot(run_);
    run_.setTransport(std::make_unique<SharedNetTransportAdapter>(netTransport_));
    if (mode == SessionMode::CoopHost) {
        run_.bumpStateVersion();
        const auto initSnap = CoopAuthority::captureSnapshot(run_, true, 0, localId, {});
        journal::envelope(initSnap);
        netTransport_->broadcastStateSnapshot(initSnap);
    } else if (mode == SessionMode::CoopClient) {
        netTransport_->requestStateSync(0);
    }
}

/*
    processNetworkCommands 处理联机请求和快照，跳过过期状态。
    返回 本轮有操作或快照生效时为 true。
*/
bool GameSession::processNetworkCommands() {
    const auto previousNotice = coopNoticeSeq_;
    const RunPhase startPhase = run_.phase();
    bool anyApplied = false;
    auto queueEvents = [this](auto& events) {
        for (auto& ev : events) coopVisualEvents_.push_back(std::move(ev));
    };

    // Compare stable IDs rather than the number of sockets. Each edge is
    // announced once, including when several snapshots arrive in one poll.
    auto offlineIds = [this]() {
        std::unordered_set<std::uint32_t> ids;
        for (auto* p : run_.partyPlayers()) if (run_.offline(p->uid)) ids.insert(p->uid.value());
        return ids;
    };
    auto announce = [this](const auto& before) {
        std::string message;
        for (auto* p : run_.partyPlayers()) {
            if (p->uid == run_.localPlayerId() || bool(before.count(p->uid.value())) == run_.offline(p->uid)) continue;
            if (!message.empty()) message += " · ";
            message += p->name() + (run_.offline(p->uid) ? " 已离线" : " 已重新连接");
        }
        if (!message.empty()) {
            journal::write(message);
            pushLocalCoopNotice(message);
        }
    };
    if (netTransport_->mode() == SessionMode::CoopHost) {
        auto members = netTransport_->connectedMembers();
        const auto same = [](const auto& a, const auto& b) {
            return a.playerId == b.playerId && a.connected == b.connected;
        };
        if (!members.empty() && !std::equal(members.begin(), members.end(),
                                            lastRoster_.begin(), lastRoster_.end(), same)) {
            lastRoster_ = std::move(members);
            const auto before = offlineIds();
            VisualEventRecorder recorder(run_.bus());
            if (run_.reconcileMembers(lastRoster_)) {
                announce(before);
                run_.bumpStateVersion();
                auto full = CoopAuthority::captureSnapshot(run_, true, 0, PlayerId::invalid(), recorder.takeEvents());
                journal::envelope(full);
                netTransport_->broadcastStateSnapshot(full);
                queueEvents(full.visualEvents);
                anyApplied = true;
                if (run_.phase() == RunPhase::Defeat || run_.phase() == RunPhase::Victory)
                    journal::finish(run_, false);
            }
        }
        // Serve full-state resync requests from clients first
        const auto syncReqs = netTransport_->pollSyncRequests();
        for (PlayerId targetPid : syncReqs) {
            if (!targetPid.isValid()) continue;
            const auto fullSnap = CoopAuthority::captureSnapshot(run_, true, 0, PlayerId::invalid(), {});
            journal::envelope(fullSnap);
            netTransport_->sendStateSnapshotTo(targetPid, fullSnap);
        }

        // Execute incoming command requests authoritatively on Host
        const auto cmds = netTransport_->pollIncomingCommands();
        for (const auto& cmd : cmds) {
            const RunPhase beforeCmdPhase = run_.phase();
            AuthoritativeCommandResult res = CoopAuthority::executeCommand(run_, cmd);
            if (!res.applied) {
                CommandRejection rej;
                rej.clientReqId = cmd.clientReqId;
                rej.actorId = cmd.actorId;
                rej.reason = res.rejectReason.empty() ? "当前无法执行该操作" : res.rejectReason;
                rej.currentStateVersion = run_.stateVersion();
                journal::command(cmd, "拒绝：" + rej.reason);
                netTransport_->sendCommandRejection(rej);
                continue;
            }
            anyApplied = true;
            networkAbandoned_ = cmd.type == CoopCommandType::AbandonRun;
            journal::command(cmd, "成功");
            journal::envelope(res.snapshot);
            if (run_.phase() == RunPhase::Victory || run_.phase() == RunPhase::Defeat)
                journal::finish(run_, cmd.type == CoopCommandType::AbandonRun);
            netTransport_->broadcastStateSnapshot(res.snapshot);
            if (beforeCmdPhase == RunPhase::InCombat && !res.snapshot.visualEvents.empty()) {
                queueEvents(res.snapshot.visualEvents);
            }
        }

        // Surface any rejections targeting the Host player
        const auto rejs = netTransport_->pollCommandRejections();
        for (const auto& rej : rejs) {
            journal::write("【操作失败】" + rej.reason);
            pushLocalCoopNotice(rej.reason);
        }
    } else if (netTransport_->mode() == SessionMode::CoopClient) {
        const auto rejs = netTransport_->pollCommandRejections();
        for (const auto& rej : rejs) {
            journal::write("【操作失败】" + rej.reason);
            pushLocalCoopNotice(rej.reason);
        }

        auto snaps = netTransport_->pollIncomingSnapshots();
        for (auto& env : snaps) {
            journal::envelope(env);
            if (run_.stateVersion() > 0 && env.stateVersion <= run_.stateVersion()) {
                continue;
            }
            if (env.mapVersion != run_.mapVersion() && env.mapJson.empty()) {
                netTransport_->requestStateSync(run_.stateVersion());
                break;
            }
            const RunPhase beforeSnapPhase = run_.phase();
            const auto before = offlineIds();
            if (RunStateSnapshot::applySnapshot(run_, env)) {
                announce(before);
                if (run_.phase() == RunPhase::Defeat) {
                    for (const auto* player : run_.partyPlayers())
                        if (player->isAlive()) networkAbandoned_ = true;
                }
                if (run_.phase() == RunPhase::Victory || run_.phase() == RunPhase::Defeat)
                    journal::finish(run_, abandonRequest_ && env.appliedReqId == abandonRequest_ && env.appliedActorId == run_.localPlayerId());
                anyApplied = true;
                if (beforeSnapPhase == RunPhase::InCombat && !env.visualEvents.empty()) {
                    queueEvents(env.visualEvents);
                }
            }
        }
    }

    if (anyApplied || previousNotice != coopNoticeSeq_) {
        if (startPhase == RunPhase::InCombat || run_.phase() == RunPhase::InCombat)
            run_.syncNetworkBattle([this](const GameCommand& cmd){ return submitGameCommand(cmd); });
    }
    return anyApplied;
}
} // namespace spire
