#pragma once

#include "cocos2d.h"
#include "shared/core/multiplayer/NetTransport.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace spire {

class TouchInputField;

class MultiplayerLobbyScene : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene();
    bool init() override;
    void update(float dt) override;
    CREATE_FUNC(MultiplayerLobbyScene);

private:
    void rebuildCurrentView();
    void buildEntryBrowser();
    void buildCloudEntryContent(std::function<void()> unfocusAll);
    void buildLanEntryContent(std::function<void()> unfocusAll);
    void buildWaitingRoom(const LobbyState& st);
    void buildCharacterSelect(const LobbyState& st);
    void refreshLanList();
    void requestLanActiveScan();
    void requestCloudRoomsRefresh();
    void refreshCloudListUI();
    void updateHeroShowcase(CharacterClass cls);
    void setStatus(const std::string& msg, bool isError = false);
    void leaveLobbyToEntry(const std::string& reason = "");
    std::string buildLobbySignature(const LobbyState& st) const;
    std::string buildLanSignature(const std::vector<DiscoveredLanRoom>& rooms) const;

    cocos2d::Node* contentLayer_ = nullptr;
    cocos2d::Label* statusLabel_ = nullptr;
    cocos2d::Node* lanListNode_ = nullptr;
    cocos2d::Node* cloudListNode_ = nullptr;

    std::shared_ptr<NetMultiplayerTransport> net_;
    LanDiscoveryScanner scanner_;

    struct CloudFetchState {
        std::mutex mutex;
        bool inFlight = false;
        bool hasResult = false;
        bool ok = false;
        std::vector<CloudRoomSummary> rooms;
        std::string error;
    };
    std::shared_ptr<CloudFetchState> cloudFetch_;
    struct LanScanState {
        std::mutex mutex;
        bool inFlight = false;
        bool hasResult = false;
        std::vector<DiscoveredLanRoom> rooms;
    };
    std::shared_ptr<LanScanState> lanScan_;
    bool lanScanning_ = false;
    std::vector<CloudRoomSummary> cachedCloudRooms_;
    std::string cloudRoomsHint_ = "点击「刷新列表」获取云端公开房间";
    bool cloudTab_ = true;

    LobbyPhase renderedPhase_ = LobbyPhase::Disconnected;
    std::string lastLobbySig_;
    std::string lastLanSig_;
    float lanRefreshTimer_ = 0.0f;

    std::string nickname_;
    std::string cloudServerInput_ = kDefaultCloudServerAddress;
    std::string roomCodeInput_;
    std::string ipInput_ = "127.0.0.1:27555";
    std::string portInput_ = "27555";
    std::string seedInput_;
    std::string statusText_;
    bool statusIsError_ = false;

    // Cross-platform touch-friendly input fields (EditBox on mobile, DrawNode+Label on desktop)
    TouchInputField* nickField_ = nullptr;
    TouchInputField* cloudServerField_ = nullptr;
    TouchInputField* roomCodeField_ = nullptr;
    TouchInputField* portField_ = nullptr;
    TouchInputField* seedField_ = nullptr;
    TouchInputField* ipField_ = nullptr;

    // Character select showcase refs
    cocos2d::Sprite* heroShowcase_ = nullptr;
    cocos2d::Label* heroNameLabel_ = nullptr;
    cocos2d::Label* heroMetaLabel_ = nullptr;
    cocos2d::Sprite* starterRelicIcon_ = nullptr;
    cocos2d::Label* starterRelicLabel_ = nullptr;
    cocos2d::Label* charDescLabel_ = nullptr;
    cocos2d::Sprite* crestRing_ = nullptr;
    CharacterClass localPreviewHero_ = CharacterClass::Ironclad;

private:
    // Implemented in the interaction layer.
    void switchToCloud();
    void switchToLan();
    void randomizeNickname();
    void setCloudServer(const std::string& address, bool refresh);
    void createCloudRoom(std::function<void()> unfocusAll);
    void joinByCode(const std::string& address);
    void backToMenu();
    void hostLanRoom(std::function<void()> unfocusAll);
    void joinByAddress(const std::string& address);
    void enterHeroSelect();
    void disband();
    void leaveRoom();
    void selectHero(CharacterClass cls);
    void toggleReady(bool myReady);
    void startCoop();
    void backToWaiting();
};

} // namespace spire
