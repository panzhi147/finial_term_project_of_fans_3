#include "global/logic/GameSession.h"
#include "shared/EventLog.h"
#include "run/logic/core/model/SaveManager.h"
namespace spire {
/*
    saveRun 仅在单人冒险的有效阶段写入存档。
*/
void GameSession::saveRun() const {
    if (run_.isMultiplayer()) return;
    if (isActiveRunPhase(run_.phase())) {
        SaveManager::saveToFile(run_, saveFilePath());
    }
}

/*
    clearSavedRun 删除单人存档，联机时跳过。
*/
void GameSession::clearSavedRun() const {
    if (run_.isMultiplayer()) return;
    SaveManager::deleteSaveFile(saveFilePath());
}

/*
    hasSavedRun 检查是否可打开单局存档。
*/
bool GameSession::hasSavedRun() const {
    return SaveManager::hasSaveFile(saveFilePath());
}

/*
    savedRunSummary 获取继续游戏页面使用的存档摘要。
*/
std::string GameSession::savedRunSummary() const {
    return SaveManager::peekSavedRunSummary(saveFilePath());
}

/*
    saveSettings 将当前偏好设置写入应用指定的文件。
*/
void GameSession::saveSettings() const {
    settings_.saveToFile(settingsFilePath());
}

/*
    isActiveRunPhase 判断当前阶段是否属于可存档的冒险流程。
    -phase   要判断的单局阶段。
*/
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

/*
    requestCoopResync 已连接的客户端按本地版本请求状态同步。
*/
void GameSession::requestCoopResync() {
    if (!isMultiplayerActive() || !netTransport_->isConnected()) return;
    if (netTransport_->mode() == SessionMode::CoopClient) {
        netTransport_->requestStateSync(run_.stateVersion());
    }
}

/*
    submitGameCommand 提交本机操作，单机直接执行，联机时向网络层发送。
    -cmd   玩家提交的操作指令。
    返回 单机返回执行结果，联机返回发送结果。
*/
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

/*
    drainCoopVisualEvents 按顺序取出并清空待播放的联机事件。
*/
std::vector<NetVisualEvent> GameSession::drainCoopVisualEvents() {
    std::vector<NetVisualEvent> out;
    out.reserve(coopVisualEvents_.size());
    while (!coopVisualEvents_.empty()) {
        out.push_back(std::move(coopVisualEvents_.front()));
        coopVisualEvents_.pop_front();
    }
    return out;
}

/*
    clearCoopVisualEvents 丢弃待播放的联机事件。
*/
void GameSession::clearCoopVisualEvents() {
    coopVisualEvents_.clear();
}

/*
    pushLocalCoopNotice 更新本机联机提示并递增提示编号，空文本忽略。
    -text   本机显示的提示文字。
*/
void GameSession::pushLocalCoopNotice(const std::string& text) {
    if (text.empty()) return;
    coopNoticeText_ = text;
    ++coopNoticeSeq_;
}

/*
    setNetTransport 切换网络连接，替换时先关闭原连接。
    -net   新的网络连接对象。
*/
void GameSession::setNetTransport(std::shared_ptr<NetMultiplayerTransport> net) {
    if (netTransport_ && netTransport_ != net) {
        netTransport_->shutdown();
    }
    netTransport_ = std::move(net);
    coopDisconnectHandled_ = false;
}

/*
    restoreAdventure 加载单局存档并恢复所在房间。
    返回 读档和准备房间均成功时为 true。
*/
bool GameSession::restoreAdventure() {
    std::string error;
    return SaveManager::loadFromFile(run_, saveFilePath(), &error) && run_.prepareLoadedRoom();
}
} // namespace spire
