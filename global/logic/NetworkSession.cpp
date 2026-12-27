#include "global/logic/GameSession.h"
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

    run_.startNewCoopRun(seed, members, mode, localId);
    run_.setTransport(std::make_unique<SharedNetTransportAdapter>(netTransport_));
    if (mode == SessionMode::CoopHost) {
        run_.bumpStateVersion();
        const auto initSnap = CoopAuthority::captureSnapshot(run_, true, 0, localId, {});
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

    if (netTransport_->mode() == SessionMode::CoopHost) {
        // Serve full-state resync requests from clients first
        const auto syncReqs = netTransport_->pollSyncRequests();
        for (PlayerId targetPid : syncReqs) {
            if (!targetPid.isValid()) continue;
            const auto fullSnap = CoopAuthority::captureSnapshot(run_, true, 0, PlayerId::invalid(), {});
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
                netTransport_->sendCommandRejection(rej);
                continue;
            }
            anyApplied = true;
            netTransport_->broadcastStateSnapshot(res.snapshot);
            if (beforeCmdPhase == RunPhase::InCombat && !res.snapshot.visualEvents.empty()) {
                queueEvents(res.snapshot.visualEvents);
            }
        }

        // Surface any rejections targeting the Host player
        const auto rejs = netTransport_->pollCommandRejections();
        for (const auto& rej : rejs) {
            pushLocalCoopNotice(rej.reason);
        }
    } else if (netTransport_->mode() == SessionMode::CoopClient) {
        const auto rejs = netTransport_->pollCommandRejections();
        for (const auto& rej : rejs) {
            pushLocalCoopNotice(rej.reason);
        }

        auto snaps = netTransport_->pollIncomingSnapshots();
        for (auto& env : snaps) {
            if (run_.stateVersion() > 0 && env.stateVersion <= run_.stateVersion()) {
                continue;
            }
            if (env.mapVersion != run_.mapVersion() && env.mapJson.empty()) {
                netTransport_->requestStateSync(run_.stateVersion());
                break;
            }
            const RunPhase beforeSnapPhase = run_.phase();
            if (RunStateSnapshot::applySnapshot(run_, env)) {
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
