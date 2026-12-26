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
    void saveSettings() const;
    bool hasSavedRun() const;
    std::string savedRunSummary() const;
    void saveRun() const;
    void clearSavedRun() const;
    std::shared_ptr<NetMultiplayerTransport> netTransport() const { return netTransport_; }
    void setNetTransport(std::shared_ptr<NetMultiplayerTransport> net);
    bool isMultiplayerActive() const noexcept { return run_.isMultiplayer() && netTransport_ != nullptr; }
    bool submitGameCommand(GameCommand cmd);
    void requestCoopResync();
    std::vector<NetVisualEvent> drainCoopVisualEvents();
    void clearCoopVisualEvents();
    bool hasPendingCoopVisualEvents() const noexcept { return !coopVisualEvents_.empty(); }
    std::uint64_t coopNoticeSeq() const noexcept { return coopNoticeSeq_; }
    const std::string& coopNoticeText() const noexcept { return coopNoticeText_; }
    void pushLocalCoopNotice(const std::string& text);
    bool isActiveRunPhase(RunPhase phase) const noexcept;
protected:
    bool restoreAdventure();
    void beginNetworkSession(std::uint64_t seed, const std::vector<CoopMemberSlot>& members);
    void endNetworkSession();
    bool processNetworkCommands();
    virtual std::string saveFilePath() const = 0;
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
    std::deque<NetVisualEvent> coopVisualEvents_;
    std::string coopNoticeText_;
    std::uint64_t coopNoticeSeq_ = 0;
};
} // namespace spire
