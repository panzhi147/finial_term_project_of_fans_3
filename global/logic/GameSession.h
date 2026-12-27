#pragma once


#include "run/logic/core/model/RunState.h"
#include "global/logic/core/model/UserSettings.h"
#include "shared/core/multiplayer/NetTransport.h"
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace spire {
// Persistent session state and commands only. Platform paths come from the application.
class GameSession {
public:
    virtual ~GameSession() = default;
    RunState& run() noexcept { return run_; }
    const RunState& run() const noexcept { return run_; }
    UserSettings& settings() noexcept { return settings_; }
    const UserSettings& settings() const noexcept { return settings_; }
    /*
        saveSettings 将当前偏好设置写入应用指定的文件。
    */
    void saveSettings() const;
    /*
        hasSavedRun 检查是否可打开单局存档。
    */
    bool hasSavedRun() const;
    /*
        savedRunSummary 获取继续游戏页面使用的存档摘要。
    */
    std::string savedRunSummary() const;
    /*
        saveRun 仅在单人冒险的有效阶段写入存档。
    */
    void saveRun() const;
    /*
        clearSavedRun 删除单人存档，联机时跳过。
    */
    void clearSavedRun() const;
    std::shared_ptr<NetMultiplayerTransport> netTransport() const { return netTransport_; }
    /*
        setNetTransport 切换网络连接，替换时先关闭原连接。
        -net   新的网络连接对象。
    */
    void setNetTransport(std::shared_ptr<NetMultiplayerTransport> net);
    bool isMultiplayerActive() const noexcept { return run_.isMultiplayer() && netTransport_ != nullptr; }
    /*
        submitGameCommand 提交本机操作，单机直接执行，联机时向网络层发送。
        -cmd   玩家提交的操作指令。
        返回 单机返回执行结果，联机返回发送结果。
    */
    bool submitGameCommand(GameCommand cmd);
    /*
        requestCoopResync 已连接的客户端按本地版本请求状态同步。
    */
    void requestCoopResync();
    /*
        drainCoopVisualEvents 按顺序取出并清空待播放的联机事件。
    */
    std::vector<NetVisualEvent> drainCoopVisualEvents();
    /*
        clearCoopVisualEvents 丢弃待播放的联机事件。
    */
    void clearCoopVisualEvents();
    bool hasPendingCoopVisualEvents() const noexcept { return !coopVisualEvents_.empty(); }
    std::uint64_t coopNoticeSeq() const noexcept { return coopNoticeSeq_; }
    const std::string& coopNoticeText() const noexcept { return coopNoticeText_; }
    /*
        pushLocalCoopNotice 更新本机联机提示并递增提示编号，空文本忽略。
        -text   本机显示的提示文字。
    */
    void pushLocalCoopNotice(const std::string& text);
    /*
        isActiveRunPhase 判断当前阶段是否属于可存档的冒险流程。
        -phase   要判断的单局阶段。
    */
    bool isActiveRunPhase(RunPhase phase) const noexcept;
protected:
    /*
        restoreAdventure 加载单局存档并恢复所在房间。
        返回 读档和准备房间均成功时为 true。
    */
    bool restoreAdventure();
    /*
        beginNetworkSession 按联机成员信息启动冒险。
        -seed      本局随机种子。
        -members   联机队伍的成员信息。
    */
    void beginNetworkSession(std::uint64_t seed, const std::vector<CoopMemberSlot>& members);
    /*
        endNetworkSession 关闭联机会话并返回主菜单。
    */
    void endNetworkSession();
    /*
        processNetworkCommands 处理联机请求和快照，跳过过期状态。
        返回 本轮有操作或快照生效时为 true。
    */
    bool processNetworkCommands();
    /*
        saveFilePath 由应用提供单局存档路径。
    */
    virtual std::string saveFilePath() const = 0;
    /*
        settingsFilePath 由应用提供偏好设置路径。
    */
    virtual std::string settingsFilePath() const = 0;
    RunState run_;
    TypedEventBus::ScopedSubscription played_ = run_.bus().subscribe<CardPlayedEvent>(
        [this](const CardPlayedEvent&) { ++run_.stats().cardsPlayed; });
    bool networkAbandoned_ = false;
    UserSettings settings_;
    std::shared_ptr<NetMultiplayerTransport> netTransport_;
    std::uint64_t abandonRequest_ = 0;
    bool coopDisconnectHandled_ = false;
    std::uint64_t nextClientReqId_ = 0;
    std::vector<CoopMemberSlot> lastRoster_;
    std::deque<NetVisualEvent> coopVisualEvents_;
    std::string coopNoticeText_;
    std::uint64_t coopNoticeSeq_ = 0;
};
} // namespace spire
