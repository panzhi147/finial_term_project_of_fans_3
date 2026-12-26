#include "global/logic/GameSession.h"
#include "shared/EventLog.h"
#include "run/logic/core/model/SaveManager.h"
namespace spire {
void GameSession::saveRun() const {
    if (run_.isMultiplayer()) return;
    if (isActiveRunPhase(run_.phase())) {
        SaveManager::saveToFile(run_, saveFilePath());
    }
}

void GameSession::clearSavedRun() const {
    if (run_.isMultiplayer()) return;
    SaveManager::deleteSaveFile(saveFilePath());
}

bool GameSession::hasSavedRun() const {
    return SaveManager::hasSaveFile(saveFilePath());
}

std::string GameSession::savedRunSummary() const {
    return SaveManager::peekSavedRunSummary(saveFilePath());
}

void GameSession::saveSettings() const {
    settings_.saveToFile(settingsFilePath());
}

bool GameSession::isActiveRunPhase(RunPhase phase) const noexcept {
    switch (phase) {
        case RunPhase::NeowBlessing:
        case RunPhase::MapScreen:
        case RunPhase::InCombat:
        case RunPhase::PostCombatReward:
        case RunPhase::RestSite:
        case RunPhase::ShopScreen:
        case RunPhase::TreasureRoom:
        case RunPhase::EventRoom:
            return true;
        default:
            return false;
    }
}

void GameSession::requestCoopResync() {
    if (!isMultiplayerActive() || !netTransport_->isConnected()) return;
    if (netTransport_->mode() == SessionMode::CoopClient) {
        netTransport_->requestStateSync(run_.stateVersion());
    }
}

bool GameSession::submitGameCommand(GameCommand cmd) {
    if (!run_.isMultiplayer() || !netTransport_) {
        cmd.actorId = run_.localPlayerId();
        return CommandDispatcher::apply(run_, cmd);
    }
    cmd.clientReqId = ++nextClientReqId_;
    cmd.actorId = netTransport_->localPlayerId();
    const bool sent = netTransport_->sendCommand(cmd);
    journal::command(cmd, sent ? "提交" : "发送失败");
    if (sent && cmd.type == CoopCommandType::AbandonRun) abandonRequest_ = cmd.clientReqId;
    return sent;
}

std::vector<NetVisualEvent> GameSession::drainCoopVisualEvents() {
    std::vector<NetVisualEvent> out;
    out.reserve(coopVisualEvents_.size());
    while (!coopVisualEvents_.empty()) {
        out.push_back(std::move(coopVisualEvents_.front()));
        coopVisualEvents_.pop_front();
    }
    return out;
}

void GameSession::clearCoopVisualEvents() {
    coopVisualEvents_.clear();
}

void GameSession::pushLocalCoopNotice(const std::string& text) {
    if (text.empty()) return;
    coopNoticeText_ = text;
    ++coopNoticeSeq_;
}

void GameSession::setNetTransport(std::shared_ptr<NetMultiplayerTransport> net) {
    if (netTransport_ && netTransport_ != net) {
        netTransport_->shutdown();
    }
    netTransport_ = std::move(net);
    coopDisconnectHandled_ = false;
}

bool GameSession::restoreAdventure() {
    std::string error;
    return SaveManager::loadFromFile(run_, saveFilePath(), &error) && run_.prepareLoadedRoom();
}
} // namespace spire
