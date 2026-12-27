#include "shared/EventLog.h"
#include "global/rendering/scenes/MultiplayerLobbyScene.h"
#include "core/generic/Random.h"
#include "application/scenes/SceneNavigator.h"
#include "global/rendering/ui/SpriteAnimator.h"
#include "global/interaction/ui/TouchInputField.h"
#include "global/rendering/ui/UiTheme.h"
#include <cctype>
#include <chrono>
#include <sstream>
#include <thread>

USING_NS_CC;

namespace spire {

namespace {

std::string heroRelicPath(CharacterClass cls) {
    switch (cls) {
        case CharacterClass::Ironclad:    return "images/relics/relic_burning_blood.png";
        case CharacterClass::Silent:      return "images/relics/relic_ring_of_the_snake.png";
        case CharacterClass::Necrobinder: return "images/relics/relic_bound_phylactery.png";
        case CharacterClass::Regent:      return "images/relics/relic_crown_of_stars.png";
    }
    return "images/relics/relic_burning_blood.png";
}

Color3B heroColor(CharacterClass cls) {
    switch (cls) {
        case CharacterClass::Ironclad:    return theme::kGoldText;
        case CharacterClass::Silent:      return theme::kGreenText;
        case CharacterClass::Necrobinder: return Color3B(206, 152, 255);
        case CharacterClass::Regent:      return Color3B(130, 214, 255);
    }
    return theme::kCreamText;
}

const char* heroShortDesc(CharacterClass cls) {
    switch (cls) {
        case CharacterClass::Ironclad:    return "80 HP · 燃烧之血：战后回 6 血。擅长力量爆发与高额格挡。";
        case CharacterClass::Silent:      return "70 HP · 蛇之戒指：首回合多抽 2 牌。擅长剧毒与小刀连击。";
        case CharacterClass::Necrobinder: return "66 HP · 束魂护符匣：每回合召唤奥斯蒂。擅长厄运与召唤护主。";
        case CharacterClass::Regent:      return "75 HP · 星辰王冠：开局获 3 星辰。擅长星辰资源与锻造兵器。";
    }
    return "";
}

} // namespace

Scene* MultiplayerLobbyScene::createScene() {
    return MultiplayerLobbyScene::create();
}

bool MultiplayerLobbyScene::init() {
    if (!Scene::init()) return false;

    const auto tag = static_cast<unsigned int>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count() % 9000 + 1000);
    nickname_ = "Player" + std::to_string(tag);
    portInput_ = std::to_string(kDefaultMultiplayerPort);
    ipInput_ = "127.0.0.1:" + portInput_;
    const std::string& savedCloud = SceneNavigator::instance().settings().cloudServer;
    cloudServerInput_ = savedCloud.empty() ? std::string(kDefaultCloudServerAddress) : savedCloud;
    cloudFetch_ = std::make_shared<CloudFetchState>();
    lanScan_ = std::make_shared<LanScanState>();
    cloudTab_ = true;

    auto* bg = UiTheme::makeSpriteOrFallback("images/bg/bg_title.png", Size(1280, 720), Color4B(14, 16, 28, 255));
    bg->setPosition(Vec2(640.0f, 360.0f));
    bg->setColor(Color3B(165, 175, 200));
    addChild(bg, 0);

    auto* headerShadow = UiTheme::makeLabel("多人联机大厅 (2-4人)", 38.0f, Color3B(12, 10, 14));
    headerShadow->setPosition(Vec2(642.0f, 666.0f));
    addChild(headerShadow, 1);

    auto* header = UiTheme::makeLabel("多人联机大厅 (2-4人)", 38.0f, theme::kGoldText);
    header->setPosition(Vec2(640.0f, 668.0f));
    addChild(header, 2);

    auto* divider = UiTheme::makeSpriteOrFallback("images/ui/title_divider.png", Size(520, 30), Color4B(240, 200, 90, 180));
    divider->setScale(0.86f);
    divider->setPosition(Vec2(640.0f, 630.0f));
    addChild(divider, 2);

    contentLayer_ = Node::create();
    addChild(contentLayer_, 5);

    statusLabel_ = UiTheme::makeLabel("支持远程云服务器联机 (房间号/公开列表)，也可切换局域网/IP 直连。", 16.0f, theme::kCreamText);
    statusLabel_->setDimensions(1120.0f, 28.0f);
    statusLabel_->setHorizontalAlignment(TextHAlignment::CENTER);
    statusLabel_->setVerticalAlignment(TextVAlignment::CENTER);
    statusLabel_->setOverflow(Label::Overflow::SHRINK);
    statusLabel_->setPosition(Vec2(640.0f, 44.0f));
    addChild(statusLabel_, 10);

    net_ = SceneNavigator::instance().netTransport();
    if (!net_ || !net_->isConnected()) {
        net_.reset();
        scanner_.start(kDefaultLanDiscoveryPort);
        requestCloudRoomsRefresh();
    }

    rebuildCurrentView();
    scheduleUpdate();
    return true;
}

void MultiplayerLobbyScene::setStatus(const std::string& msg, bool isError) {
    statusText_ = msg;
    statusIsError_ = isError;
    if (statusLabel_) {
        statusLabel_->setString(msg);
        statusLabel_->setColor(isError ? theme::kRedText : theme::kGoldText);
    }
}


std::string MultiplayerLobbyScene::buildLobbySignature(const LobbyState& st) const {
    std::ostringstream oss;
    oss << st.lobbyVersion << '|' << static_cast<int>(st.phase) << '|' << st.roomCode << '|' << st.roomName << '|' << st.port << '|' << st.seed << '|';
    for (const auto& m : st.members) {
        oss << m.playerId.value() << ',' << m.displayName << ',' << static_cast<int>(m.heroClass)
            << ',' << (m.connected ? 1 : 0) << ',' << (m.ready ? 1 : 0) << ';';
    }
    return oss.str();
}

std::string MultiplayerLobbyScene::buildLanSignature(const std::vector<DiscoveredLanRoom>& rooms) const {
    std::ostringstream oss;
    for (const auto& r : rooms) {
        oss << r.hostIp << ':' << r.port << '|' << r.roomName << '|' << r.playerCount << '|' << (r.joinable ? 1 : 0) << ';';
    }
    return oss.str();
}


void MultiplayerLobbyScene::rebuildCurrentView() {
    contentLayer_->removeAllChildren();
    nickField_ = nullptr;
    cloudServerField_ = nullptr;
    roomCodeField_ = nullptr;
    portField_ = nullptr;
    seedField_ = nullptr;
    ipField_ = nullptr;
    lanListNode_ = nullptr;
    cloudListNode_ = nullptr;
    heroShowcase_ = nullptr;
    heroNameLabel_ = nullptr;
    heroMetaLabel_ = nullptr;
    starterRelicIcon_ = nullptr;
    starterRelicLabel_ = nullptr;
    charDescLabel_ = nullptr;
    crestRing_ = nullptr;

    if (!net_ || !net_->isConnected()) {
        renderedPhase_ = LobbyPhase::Disconnected;
        buildEntryBrowser();
        return;
    }

    const LobbyState st = net_->lobbyState();
    renderedPhase_ = st.phase;
    lastLobbySig_ = buildLobbySignature(st);
    std::string roster = st.phase == LobbyPhase::CharacterSelect ? "选角" :
                         st.phase == LobbyPhase::InGame ? "游戏中" : "等待";
    for (const auto& m : st.members) {
        roster += "；" + m.displayName + " " + characterNameCn(m.heroClass) +
                  (!m.connected ? " 已断开" : m.ready ? " 已准备" : " 未准备");
    }
    journal::write("【联机】" + roster + "；种子 " + std::to_string(st.seed));
    if (st.phase == LobbyPhase::CharacterSelect) {
        buildCharacterSelect(st);
    } else {
        buildWaitingRoom(st);
    }
}

void MultiplayerLobbyScene::buildEntryBrowser() {
    auto unfocusAll = [this]() {
        if (nickField_) nickField_->setFocused(false);
        if (cloudServerField_) cloudServerField_->setFocused(false);
        if (roomCodeField_) roomCodeField_->setFocused(false);
        if (portField_) portField_->setFocused(false);
        if (seedField_) seedField_->setFocused(false);
        if (ipField_) ipField_->setFocused(false);
    };

    // 2-Tab Mode Selector above the panels
    auto* cloudTabBtn = UiTheme::makeButton("远程云服务器联机 (推荐)", Size(290.0f, 38.0f), [this]() { switchToCloud(); }, cloudTab_, 15.5f);
    cloudTabBtn->setPosition(Vec2(486.0f, 598.0f));
    contentLayer_->addChild(cloudTabBtn, 4);

    auto* lanTabBtn = UiTheme::makeButton("局域网 / IP 直连", Size(290.0f, 38.0f), [this]() { switchToLan(); }, !cloudTab_, 15.5f);
    lanTabBtn->setPosition(Vec2(794.0f, 598.0f));
    contentLayer_->addChild(lanTabBtn, 4);

    if (cloudTab_) {
        buildCloudEntryContent(unfocusAll);
    } else {
        buildLanEntryContent(unfocusAll);
    }
}

void MultiplayerLobbyScene::buildCloudEntryContent(std::function<void()> unfocusAll) {
    // Left Panel: Identity + Cloud Create + Room Code Join (x = 58..524, y = 78..572)
    auto* leftPanel = UiTheme::makePanel(Size(466.0f, 494.0f));
    leftPanel->setPosition(Vec2(291.0f, 325.0f));
    leftPanel->setOpacity(232);
    contentLayer_->addChild(leftPanel, 1);

    auto* leftTitle = UiTheme::makeLabel("远程联机 (云服务器中继)", 21.0f, theme::kGoldText);
    leftTitle->setPosition(Vec2(291.0f, 544.0f));
    contentLayer_->addChild(leftTitle, 3);

    auto* nickLbl = UiTheme::makeLabel("玩家昵称", 14.5f, theme::kCreamText);
    nickLbl->setAnchorPoint(Vec2(0.0f, 0.5f));
    nickLbl->setPosition(Vec2(88.0f, 506.0f));
    contentLayer_->addChild(nickLbl, 3);

    nickField_ = TouchInputField::create(Size(290.0f, 34.0f), "输入玩家昵称...", 16,
                                         TouchInputField::FilterMode::AnySingleLine, 15.0f);
    nickField_->setPosition(Vec2(88.0f, 460.0f));
    nickField_->setText(nickname_);
    nickField_->setOnChanged([this](const std::string& v) { nickname_ = v; });
    contentLayer_->addChild(nickField_, 3);

    auto* randNickBtn = UiTheme::makeButton("随机昵称", Size(106.0f, 34.0f), [this]() { randomizeNickname(); }, false, 14.0f);
    randNickBtn->setPosition(Vec2(438.0f, 477.0f));
    contentLayer_->addChild(randNickBtn, 3);

    auto* srvLbl = UiTheme::makeLabel("云服务器地址 (自动保存)", 14.5f, theme::kCreamText);
    srvLbl->setAnchorPoint(Vec2(0.0f, 0.5f));
    srvLbl->setPosition(Vec2(88.0f, 434.0f));
    contentLayer_->addChild(srvLbl, 3);

    cloudServerField_ = TouchInputField::create(Size(234.0f, 34.0f), kDefaultCloudServerAddress, 48,
                                                TouchInputField::FilterMode::HostPort, 14.5f);
    cloudServerField_->setPosition(Vec2(88.0f, 388.0f));
    cloudServerField_->setText(cloudServerInput_);
    cloudServerField_->setOnChanged([this](const std::string& v) { setCloudServer(v, false); });
    contentLayer_->addChild(cloudServerField_, 3);

    // The lobby queries its saved server on entry. Keep first launch local
    // and make the MySpire v2.4.1 relay an explicit choice.
    auto* upstream = UiTheme::makeButton("MySpire 中继", Size(96.f, 34.f), [this, unfocusAll]() {
        unfocusAll();
        setCloudServer(kMySpireCloudServerAddress, true);
    }, false, 13.5f);
    upstream->setPosition(Vec2(378.f, 405.f));
    contentLayer_->addChild(upstream, 3);
    auto* local = UiTheme::makeButton("本机", Size(58.f, 34.f), [this, unfocusAll]() {
        unfocusAll();
        setCloudServer(kDefaultCloudServerAddress, true);
    }, false, 13.5f);
    local->setPosition(Vec2(463.f, 405.f));
    contentLayer_->addChild(local, 3);

    auto* seedLbl = UiTheme::makeLabel("冒险种子 (可选)", 14.5f, theme::kCreamText);
    seedLbl->setAnchorPoint(Vec2(0.0f, 0.5f));
    seedLbl->setPosition(Vec2(88.0f, 362.0f));
    contentLayer_->addChild(seedLbl, 3);

    seedField_ = TouchInputField::create(Size(404.0f, 34.0f), "留空则自动生成", 18,
                                         TouchInputField::FilterMode::SeedChars, 15.0f);
    seedField_->setPosition(Vec2(88.0f, 316.0f));
    seedField_->setText(seedInput_);
    seedField_->setOnChanged([this](const std::string& v) { seedInput_ = v; });
    contentLayer_->addChild(seedField_, 3);

    auto* createCloudBtn = UiTheme::makeButton("创建云端房间 (2-4人)", Size(404.0f, 44.0f), [this, unfocusAll]() { createCloudRoom(unfocusAll); }, true, 18.0f);
    createCloudBtn->setPosition(Vec2(291.0f, 276.0f));
    contentLayer_->addChild(createCloudBtn, 3);

    auto* sep = DrawNode::create();
    sep->drawLine(Vec2(84.0f, 240.0f), Vec2(498.0f, 240.0f), Color4F(0.65f, 0.54f, 0.34f, 0.45f));
    contentLayer_->addChild(sep, 2);

    auto* codeLbl = UiTheme::makeLabel("输入 6 位房间号加入", 14.5f, theme::kCreamText);
    codeLbl->setAnchorPoint(Vec2(0.0f, 0.5f));
    codeLbl->setPosition(Vec2(88.0f, 218.0f));
    contentLayer_->addChild(codeLbl, 3);

    roomCodeField_ = TouchInputField::create(Size(290.0f, 36.0f), "如 A7K9M2", 8,
                                             TouchInputField::FilterMode::SeedChars, 16.0f);
    roomCodeField_->setPosition(Vec2(88.0f, 170.0f));
    roomCodeField_->setText(roomCodeInput_);
    roomCodeField_->setOnChanged([this](const std::string& v) { roomCodeInput_ = v; });
    contentLayer_->addChild(roomCodeField_, 3);

#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    auto* codeAuxBtn = UiTheme::makeButton("清空", Size(106.0f, 36.0f), [this]() {
        roomCodeInput_.clear();
        if (roomCodeField_) roomCodeField_->setText("");
    }, false, 14.0f);
#else
    auto* codeAuxBtn = UiTheme::makeButton("粘贴房间号", Size(106.0f, 36.0f), [this]() {
        const std::string clip = TouchInputField::readClipboardText();
        if (!clip.empty()) {
            roomCodeInput_ = TouchInputField::sanitize(clip, TouchInputField::FilterMode::SeedChars, 8);
            if (roomCodeField_) roomCodeField_->setText(roomCodeInput_);
        }
    }, false, 13.5f);
#endif
    codeAuxBtn->setPosition(Vec2(438.0f, 188.0f));
    contentLayer_->addChild(codeAuxBtn, 3);

    auto* joinCodeBtn = UiTheme::makeButton("通过房间号加入", Size(404.0f, 42.0f), [this, unfocusAll]() { unfocusAll(); joinByCode(roomCodeInput_); }, false, 17.0f);
    joinCodeBtn->setPosition(Vec2(291.0f, 138.0f));
    contentLayer_->addChild(joinCodeBtn, 3);

    auto* backBtn = UiTheme::makeButton("返回主菜单", Size(210.0f, 34.0f), [this]() { backToMenu(); }, false, 15.0f);
    backBtn->setPosition(Vec2(291.0f, 96.0f));
    contentLayer_->addChild(backBtn, 3);

    // Right Panel: Cloud Public Room Browser (x = 550..1224, y = 78..572)
    auto* rightPanel = UiTheme::makePanel(Size(674.0f, 494.0f));
    rightPanel->setPosition(Vec2(887.0f, 325.0f));
    rightPanel->setOpacity(232);
    contentLayer_->addChild(rightPanel, 1);

    auto* rightTitle = UiTheme::makeLabel("云端公开房间列表", 21.5f, theme::kGoldText);
    rightTitle->setPosition(Vec2(790.0f, 544.0f));
    contentLayer_->addChild(rightTitle, 3);

    auto* refreshBtn = UiTheme::makeButton("刷新列表", Size(124.0f, 34.0f), [this]() {
        journal::view("刷新云端房间列表");
        requestCloudRoomsRefresh();
    }, false, 14.5f);
    refreshBtn->setPosition(Vec2(1134.0f, 544.0f));
    contentLayer_->addChild(refreshBtn, 3);

    cloudListNode_ = Node::create();
    contentLayer_->addChild(cloudListNode_, 3);
    refreshCloudListUI();
}

void MultiplayerLobbyScene::buildLanEntryContent(std::function<void()> unfocusAll) {
    // Left Panel: Create Room + Direct IP Join (x = 58..524, y = 78..572)
    auto* leftPanel = UiTheme::makePanel(Size(466.0f, 494.0f));
    leftPanel->setPosition(Vec2(291.0f, 325.0f));
    leftPanel->setOpacity(232);
    contentLayer_->addChild(leftPanel, 1);

    auto* leftTitle = UiTheme::makeLabel("局域网 / IP 直连", 21.0f, theme::kGoldText);
    leftTitle->setPosition(Vec2(291.0f, 544.0f));
    contentLayer_->addChild(leftTitle, 3);

    auto* nickLbl = UiTheme::makeLabel("玩家昵称", 14.5f, theme::kCreamText);
    nickLbl->setAnchorPoint(Vec2(0.0f, 0.5f));
    nickLbl->setPosition(Vec2(88.0f, 506.0f));
    contentLayer_->addChild(nickLbl, 3);

    nickField_ = TouchInputField::create(Size(290.0f, 34.0f), "输入玩家昵称...", 16,
                                         TouchInputField::FilterMode::AnySingleLine, 15.0f);
    nickField_->setPosition(Vec2(88.0f, 460.0f));
    nickField_->setText(nickname_);
    nickField_->setOnChanged([this](const std::string& v) { nickname_ = v; });
    contentLayer_->addChild(nickField_, 3);

    auto* randNickBtn = UiTheme::makeButton("随机昵称", Size(106.0f, 34.0f), [this]() { randomizeNickname(); }, false, 14.0f);
    randNickBtn->setPosition(Vec2(438.0f, 477.0f));
    contentLayer_->addChild(randNickBtn, 3);

    // Host Room Section
    auto* hostSec = DrawNode::create();
    hostSec->drawLine(Vec2(84.0f, 444.0f), Vec2(498.0f, 444.0f), Color4F(0.65f, 0.54f, 0.34f, 0.45f));
    contentLayer_->addChild(hostSec, 2);

    auto* portLbl = UiTheme::makeLabel("监听端口", 14.5f, theme::kCreamText);
    portLbl->setAnchorPoint(Vec2(0.0f, 0.5f));
    portLbl->setPosition(Vec2(88.0f, 420.0f));
    contentLayer_->addChild(portLbl, 3);

    portField_ = TouchInputField::create(Size(124.0f, 34.0f), "27555", 5,
                                         TouchInputField::FilterMode::DigitsOnly, 15.0f);
    portField_->setPosition(Vec2(88.0f, 374.0f));
    portField_->setText(portInput_);
    portField_->setOnChanged([this](const std::string& v) { portInput_ = v; });
    contentLayer_->addChild(portField_, 3);

    auto* seedLbl = UiTheme::makeLabel("冒险种子 (可选)", 14.5f, theme::kCreamText);
    seedLbl->setAnchorPoint(Vec2(0.0f, 0.5f));
    seedLbl->setPosition(Vec2(230.0f, 420.0f));
    contentLayer_->addChild(seedLbl, 3);

    seedField_ = TouchInputField::create(Size(262.0f, 34.0f), "留空则自动生成", 18,
                                         TouchInputField::FilterMode::SeedChars, 15.0f);
    seedField_->setPosition(Vec2(230.0f, 374.0f));
    seedField_->setText(seedInput_);
    seedField_->setOnChanged([this](const std::string& v) { seedInput_ = v; });
    contentLayer_->addChild(seedField_, 3);

    const auto ips = NetUtils::getLocalLanIpv4Addresses();
    std::string ipLine = "本机局域网 IP: ";
    for (std::size_t i = 0; i < ips.size() && i < 2; ++i) {
        if (i > 0) ipLine += " / ";
        ipLine += ips[i];
    }
    auto* myIpLbl = UiTheme::makeLabel(ipLine, 13.5f, theme::kBlueText);
    myIpLbl->setDimensions(404.0f, 22.0f);
    myIpLbl->setHorizontalAlignment(TextHAlignment::LEFT);
    myIpLbl->setOverflow(Label::Overflow::SHRINK);
    myIpLbl->setAnchorPoint(Vec2(0.0f, 0.5f));
    myIpLbl->setPosition(Vec2(88.0f, 346.0f));
    contentLayer_->addChild(myIpLbl, 3);

    auto* hostBtn = UiTheme::makeButton("创建局域网房间 (2-4人)", Size(404.0f, 44.0f), [this, unfocusAll]() { hostLanRoom(unfocusAll); }, true, 17.5f);
    hostBtn->setPosition(Vec2(291.0f, 298.0f));
    contentLayer_->addChild(hostBtn, 3);

    // Direct IP Join Section
    auto* ipSec = DrawNode::create();
    ipSec->drawLine(Vec2(84.0f, 254.0f), Vec2(498.0f, 254.0f), Color4F(0.65f, 0.54f, 0.34f, 0.45f));
    contentLayer_->addChild(ipSec, 2);

    auto* ipLbl = UiTheme::makeLabel("通过 IP 直连 (格式: IP 或 IP:端口)", 14.5f, theme::kCreamText);
    ipLbl->setAnchorPoint(Vec2(0.0f, 0.5f));
    ipLbl->setPosition(Vec2(88.0f, 232.0f));
    contentLayer_->addChild(ipLbl, 3);

    ipField_ = TouchInputField::create(Size(290.0f, 36.0f), "如 192.168.1.10:27555", 40,
                                       TouchInputField::FilterMode::HostPort, 15.0f);
    ipField_->setPosition(Vec2(88.0f, 184.0f));
    ipField_->setText(ipInput_);
    ipField_->setOnChanged([this](const std::string& v) { ipInput_ = v; });
    contentLayer_->addChild(ipField_, 3);

#if (CC_TARGET_PLATFORM == CC_PLATFORM_ANDROID) || (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    auto* pasteBtn = UiTheme::makeButton("清空地址", Size(106.0f, 36.0f), [this]() {
        ipInput_.clear();
        if (ipField_) ipField_->setText("");
    }, false, 14.0f);
#else
    auto* pasteBtn = UiTheme::makeButton("粘贴地址", Size(106.0f, 36.0f), [this]() {
        const std::string clip = TouchInputField::readClipboardText();
        if (!clip.empty()) {
            ipInput_ = TouchInputField::sanitize(clip, TouchInputField::FilterMode::HostPort, 40);
            if (ipField_) ipField_->setText(ipInput_);
        }
    }, false, 14.0f);
#endif
    pasteBtn->setPosition(Vec2(438.0f, 202.0f));
    contentLayer_->addChild(pasteBtn, 3);

    auto* joinIpBtn = UiTheme::makeButton("通过 IP 连接房间", Size(404.0f, 42.0f), [this, unfocusAll]() { unfocusAll(); joinByAddress(ipInput_); }, false, 17.0f);
    joinIpBtn->setPosition(Vec2(291.0f, 144.0f));
    contentLayer_->addChild(joinIpBtn, 3);

    auto* backBtn = UiTheme::makeButton("返回主菜单", Size(210.0f, 34.0f), [this]() { backToMenu(); }, false, 15.0f);
    backBtn->setPosition(Vec2(291.0f, 96.0f));
    contentLayer_->addChild(backBtn, 3);

    // Right Panel: LAN Auto-Discovery Room Browser (x = 550..1224, y = 78..572)
    auto* rightPanel = UiTheme::makePanel(Size(674.0f, 494.0f));
    rightPanel->setPosition(Vec2(887.0f, 325.0f));
    rightPanel->setOpacity(232);
    contentLayer_->addChild(rightPanel, 1);

    auto* rightTitle = UiTheme::makeLabel("局域网房间列表 (被动监听 + 主动扫描)", 20.0f, theme::kGoldText);
    rightTitle->setPosition(Vec2(820.0f, 544.0f));
    contentLayer_->addChild(rightTitle, 3);

    auto* refreshBtn = UiTheme::makeButton("扫描局域网", Size(128.0f, 34.0f), [this]() {
        journal::view("刷新局域网房间列表");
        requestLanActiveScan();
    }, false, 14.5f);
    refreshBtn->setPosition(Vec2(1134.0f, 544.0f));
    contentLayer_->addChild(refreshBtn, 3);

    lanListNode_ = Node::create();
    contentLayer_->addChild(lanListNode_, 3);

    refreshLanList();
}


void MultiplayerLobbyScene::refreshCloudListUI() {
    if (!cloudListNode_) return;
    cloudListNode_->removeAllChildren();
    if (cachedCloudRooms_.empty()) {
        auto* emptyLbl = UiTheme::makeLabel(cloudRoomsHint_, 17.0f, theme::kMutedText, TextHAlignment::CENTER, 560.0f);
        emptyLbl->setPosition(Vec2(887.0f, 340.0f));
        cloudListNode_->addChild(emptyLbl);
        return;
    }

    float y = 482.0f;
    for (std::size_t i = 0; i < cachedCloudRooms_.size() && i < 6; ++i) {
        const auto& r = cachedCloudRooms_[i];
        auto* card = DrawNode::create();
        card->drawSolidRect(Vec2(582.0f, y - 30.0f), Vec2(1192.0f, y + 30.0f), Color4F(0.08f, 0.10f, 0.16f, 0.90f));
        card->drawRect(Vec2(582.0f, y - 30.0f), Vec2(1192.0f, y + 30.0f),
                       r.joinable ? Color4F(0.75f, 0.62f, 0.30f, 0.85f) : Color4F(0.45f, 0.45f, 0.48f, 0.65f));
        cloudListNode_->addChild(card, 0);

        auto* rName = UiTheme::makeLabel(r.roomName, 17.5f, theme::kGoldText);
        rName->setAnchorPoint(Vec2(0.0f, 0.5f));
        rName->setDimensions(330.0f, 26.0f);
        rName->setVerticalAlignment(TextVAlignment::CENTER);
        rName->setOverflow(Label::Overflow::SHRINK);
        rName->setPosition(Vec2(602.0f, y + 10.0f));
        cloudListNode_->addChild(rName, 1);

        const std::string meta = "房间号: " + r.roomCode +
                                 "  ·  房主: " + r.hostName +
                                 "  ·  人数: " + std::to_string(r.playerCount) + "/" + std::to_string(r.maxPlayers);
        auto* rMeta = UiTheme::makeLabel(meta, 13.5f, theme::kCreamText);
        rMeta->setAnchorPoint(Vec2(0.0f, 0.5f));
        rMeta->setPosition(Vec2(602.0f, y - 13.0f));
        cloudListNode_->addChild(rMeta, 1);

        auto* joinBtn = UiTheme::makeButton(r.joinable ? "加入" : "不可加入", Size(106.0f, 38.0f),
            [this, code = r.roomCode]() {
                joinByCode(code);
            }, r.joinable, 15.5f);
        joinBtn->setPosition(Vec2(1122.0f, y));
        joinBtn->setEnabled(r.joinable);
        if (!r.joinable) joinBtn->setOpacity(120);
        cloudListNode_->addChild(joinBtn, 2);

        y -= 68.0f;
    }
}


void MultiplayerLobbyScene::refreshLanList() {
    if (!lanListNode_) return;
    lanListNode_->removeAllChildren();
    const auto rooms = scanner_.rooms();
    if (rooms.empty()) {
        const std::string emptyText = lanScanning_
                                          ? "正在扫描局域网房间...\n\n同时检测本机与同网段 TCP 端口及 UDP 广播，请稍候。"
                                          : "暂未发现局域网房间\n\n提示：点击右上角「扫描局域网」可主动探测同网段主机；\n若跨网段或防火墙拦截，请在左侧直接输入 IP 连接。";
        auto* emptyLbl = UiTheme::makeLabel(emptyText, 17.0f, lanScanning_ ? theme::kGoldText : theme::kMutedText,
                                            TextHAlignment::CENTER, 560.0f);
        emptyLbl->setPosition(Vec2(887.0f, 355.0f));
        lanListNode_->addChild(emptyLbl);
        return;
    }

    float y = 482.0f;
    for (std::size_t i = 0; i < rooms.size() && i < 6; ++i) {
        const auto& r = rooms[i];
        auto* card = DrawNode::create();
        card->drawSolidRect(Vec2(582.0f, y - 30.0f), Vec2(1192.0f, y + 30.0f), Color4F(0.08f, 0.10f, 0.16f, 0.90f));
        card->drawRect(Vec2(582.0f, y - 30.0f), Vec2(1192.0f, y + 30.0f),
                       r.joinable ? Color4F(0.75f, 0.62f, 0.30f, 0.85f) : Color4F(0.45f, 0.45f, 0.48f, 0.65f));
        lanListNode_->addChild(card, 0);

        auto* rName = UiTheme::makeLabel(r.roomName, 17.5f, theme::kGoldText);
        rName->setAnchorPoint(Vec2(0.0f, 0.5f));
        rName->setDimensions(330.0f, 26.0f);
        rName->setVerticalAlignment(TextVAlignment::CENTER);
        rName->setOverflow(Label::Overflow::SHRINK);
        rName->setPosition(Vec2(602.0f, y + 10.0f));
        lanListNode_->addChild(rName, 1);

        const std::string meta = r.hostIp + ":" + std::to_string(r.port) +
                                 "  ·  房主: " + r.hostName +
                                 "  ·  人数: " + std::to_string(r.playerCount) + "/" + std::to_string(r.maxPlayers);
        auto* rMeta = UiTheme::makeLabel(meta, 13.5f, theme::kCreamText);
        rMeta->setAnchorPoint(Vec2(0.0f, 0.5f));
        rMeta->setPosition(Vec2(602.0f, y - 13.0f));
        lanListNode_->addChild(rMeta, 1);

        auto* joinBtn = UiTheme::makeButton(r.joinable ? "加入" : "不可加入", Size(106.0f, 38.0f),
            [this, hostIp = r.hostIp, port = r.port]() {
                joinByAddress(hostIp + ":" + std::to_string(port));
            }, r.joinable, 15.5f);
        joinBtn->setPosition(Vec2(1122.0f, y));
        joinBtn->setEnabled(r.joinable);
        if (!r.joinable) joinBtn->setOpacity(120);
        lanListNode_->addChild(joinBtn, 2);

        y -= 72.0f;
    }
}

void MultiplayerLobbyScene::buildWaitingRoom(const LobbyState& st) {
    const bool isHost = (net_->mode() == SessionMode::CoopHost);
    const int connCount = net_->connectedCount();

    auto* panel = UiTheme::makePanel(Size(960.0f, 520.0f));
    panel->setPosition(Vec2(640.0f, 340.0f));
    panel->setOpacity(235);
    contentLayer_->addChild(panel, 1);

    auto* roomTitle = UiTheme::makeLabel("房间：" + st.roomName + (isHost ? "  [你是房主]" : "  [成员]"),
                                         25.0f, theme::kGoldText);
    roomTitle->setPosition(Vec2(640.0f, 558.0f));
    contentLayer_->addChild(roomTitle, 3);

    std::string addrInfo;
    if (net_->isCloudRelay()) {
        addrInfo = "云端房间号: " + st.roomCode + "   (分享给好友即可远程加入)";
    } else {
        const auto ips = NetUtils::getLocalLanIpv4Addresses();
        const std::string hostIp = ips.empty() ? "127.0.0.1" : ips[0];
        addrInfo = isHost
                       ? ("邀请IP: " + hostIp + ":" + std::to_string(st.port) + "   (同机测试可用 127.0.0.1:" + std::to_string(st.port) + ")")
                       : ("已连接端口: " + std::to_string(st.port));
    }
    addrInfo += "   ·   当前人数: " + std::to_string(connCount) + " / " + std::to_string(kMaxCoopPlayers);
    auto* infoLbl = UiTheme::makeLabel(addrInfo, net_->isCloudRelay() ? 18.0f : 15.5f,
                                       net_->isCloudRelay() ? theme::kGoldText : theme::kBlueText);
    infoLbl->setPosition(Vec2(640.0f, 520.0f));
    contentLayer_->addChild(infoLbl, 3);

    // 4 Player Slot Cards
    for (int i = 0; i < kMaxCoopPlayers; ++i) {
        const int col = i % 2;
        const int row = i / 2;
        const float cx = (col == 0) ? 420.0f : 860.0f;
        const float cy = (row == 0) ? 416.0f : 292.0f;
        const bool filled = i < static_cast<int>(st.members.size());

        auto* box = DrawNode::create();
        box->drawSolidRect(Vec2(cx - 196.0f, cy - 48.0f), Vec2(cx + 196.0f, cy + 48.0f),
                           filled ? Color4F(0.10f, 0.13f, 0.21f, 0.94f) : Color4F(0.06f, 0.08f, 0.12f, 0.72f));
        box->drawRect(Vec2(cx - 196.0f, cy - 48.0f), Vec2(cx + 196.0f, cy + 48.0f),
                      filled ? Color4F(0.86f, 0.70f, 0.30f, 0.92f) : Color4F(0.32f, 0.36f, 0.44f, 0.65f));
        contentLayer_->addChild(box, 2);

        if (filled) {
            const auto& m = st.members[static_cast<std::size_t>(i)];
            const bool slotIsHost = (m.playerId == PlayerId(1));
            const bool slotIsMe = (m.playerId == net_->localPlayerId());
            std::string tag = slotIsHost ? " [房主]" : "";
            if (slotIsMe) tag += " (你)";

            auto* nameLbl = UiTheme::makeLabel(m.displayName + tag, 20.0f, slotIsHost ? theme::kGoldText : theme::kCreamText);
            nameLbl->setAnchorPoint(Vec2(0.0f, 0.5f));
            nameLbl->setPosition(Vec2(cx - 172.0f, cy + 16.0f));
            contentLayer_->addChild(nameLbl, 3);

            auto* connLbl = UiTheme::makeLabel(m.connected ? "● 已连接 · 等待进入角色选择" : "○ 连接中断",
                                               14.5f, m.connected ? theme::kGreenText : theme::kRedText);
            connLbl->setAnchorPoint(Vec2(0.0f, 0.5f));
            connLbl->setPosition(Vec2(cx - 172.0f, cy - 16.0f));
            contentLayer_->addChild(connLbl, 3);
        } else {
            auto* emptyLbl = UiTheme::makeLabel("空位 #" + std::to_string(i + 1) + " · 等待队友加入...", 17.0f, theme::kMutedText);
            emptyLbl->setPosition(Vec2(cx, cy));
            contentLayer_->addChild(emptyLbl, 3);
        }
    }

    if (isHost) {
        const bool canEnter = net_->canHostEnterCharacterSelect();
        auto* gateHint = UiTheme::makeLabel(
            canEnter ? "人数已满足要求 (>1)，点击下方按钮进入角色选择！"
                     : "当前仅 1 人连接，至少需要 2 名玩家连接后房主才能进入游戏。",
            16.0f, canEnter ? theme::kGreenText : theme::kRedText);
        gateHint->setPosition(Vec2(640.0f, 204.0f));
        contentLayer_->addChild(gateHint, 3);

        auto* enterBtn = UiTheme::makeButton("进入游戏 (选择角色)", Size(290.0f, 52.0f), [this]() { enterHeroSelect(); }, canEnter, 19.5f);
        enterBtn->setPosition(Vec2(500.0f, 138.0f));
        enterBtn->setEnabled(canEnter);
        if (!canEnter) enterBtn->setOpacity(118);
        contentLayer_->addChild(enterBtn, 4);

        auto* closeBtn = UiTheme::makeButton("解散房间", Size(190.0f, 50.0f), [this]() { disband(); }, false, 18.0f);
        closeBtn->setPosition(Vec2(790.0f, 138.0f));
        contentLayer_->addChild(closeBtn, 4);
    } else {
        auto* waitLbl = UiTheme::makeLabel("已连接至房间，请等待房主点击「进入游戏」...", 17.0f, theme::kGoldText);
        waitLbl->setPosition(Vec2(640.0f, 204.0f));
        contentLayer_->addChild(waitLbl, 3);

        auto* leaveBtn = UiTheme::makeButton("离开房间", Size(220.0f, 48.0f), [this]() { leaveRoom(); }, false, 18.0f);
        leaveBtn->setPosition(Vec2(640.0f, 138.0f));
        contentLayer_->addChild(leaveBtn, 4);
    }
}

void MultiplayerLobbyScene::buildCharacterSelect(const LobbyState& st) {
    const bool isHost = (net_->mode() == SessionMode::CoopHost);
    const PlayerId myId = net_->localPlayerId();
    bool myReady = false;
    for (const auto& m : st.members) {
        if (m.playerId == myId) {
            localPreviewHero_ = m.heroClass;
            myReady = m.ready;
            break;
        }
    }

    int readyCount = 0;
    int totalConn = 0;
    for (const auto& m : st.members) {
        if (!m.connected) continue;
        ++totalConn;
        if (m.ready) ++readyCount;
    }

    // Left Panel: Local Hero Picker (x = 58..738, y = 78..602)
    auto* leftPanel = UiTheme::makePanel(Size(680.0f, 524.0f));
    leftPanel->setPosition(Vec2(398.0f, 340.0f));
    leftPanel->setOpacity(235);
    contentLayer_->addChild(leftPanel, 1);

    auto* leftTitle = UiTheme::makeLabel("选择你的角色", 24.0f, theme::kGoldText);
    leftTitle->setPosition(Vec2(398.0f, 566.0f));
    contentLayer_->addChild(leftTitle, 3);

    heroShowcase_ = UiTheme::makeSpriteOrFallback("images/sprites/hero_ironclad.png", Size(200, 220), Color4B::GRAY);
    heroShowcase_->setPosition(Vec2(210.0f, 404.0f));
    contentLayer_->addChild(heroShowcase_, 4);

    heroNameLabel_ = UiTheme::makeLabel("", 30.0f, theme::kGoldText);
    heroNameLabel_->setAnchorPoint(Vec2(0.0f, 0.5f));
    heroNameLabel_->setPosition(Vec2(342.0f, 472.0f));
    contentLayer_->addChild(heroNameLabel_, 4);

    heroMetaLabel_ = UiTheme::makeLabel("", 15.0f, theme::kCreamText, TextHAlignment::LEFT, 360.0f);
    heroMetaLabel_->setAnchorPoint(Vec2(0.0f, 0.5f));
    heroMetaLabel_->setPosition(Vec2(342.0f, 434.0f));
    contentLayer_->addChild(heroMetaLabel_, 4);

    starterRelicIcon_ = UiTheme::makeSpriteOrFallback("images/relics/relic_burning_blood.png", Size(64, 64), Color4B::RED);
    starterRelicIcon_->setScale(0.62f);
    starterRelicIcon_->setPosition(Vec2(364.0f, 386.0f));
    contentLayer_->addChild(starterRelicIcon_, 4);

    starterRelicLabel_ = UiTheme::makeLabel("", 14.5f, theme::kCreamText, TextHAlignment::LEFT, 300.0f);
    starterRelicLabel_->setAnchorPoint(Vec2(0.0f, 0.5f));
    starterRelicLabel_->setDimensions(300.0f, 44.0f);
    starterRelicLabel_->setVerticalAlignment(TextVAlignment::CENTER);
    starterRelicLabel_->setOverflow(Label::Overflow::SHRINK);
    starterRelicLabel_->setPosition(Vec2(396.0f, 386.0f));
    contentLayer_->addChild(starterRelicLabel_, 4);

    charDescLabel_ = UiTheme::makeLabel("", 14.5f, theme::kMutedText, TextHAlignment::LEFT, 360.0f);
    charDescLabel_->setAnchorPoint(Vec2(0.0f, 0.5f));
    charDescLabel_->setDimensions(360.0f, 52.0f);
    charDescLabel_->setVerticalAlignment(TextVAlignment::CENTER);
    charDescLabel_->setOverflow(Label::Overflow::SHRINK);
    charDescLabel_->setPosition(Vec2(342.0f, 330.0f));
    contentLayer_->addChild(charDescLabel_, 4);

    // 4 Hero Selection Crests
    static constexpr CharacterClass kClasses[4] = {
        CharacterClass::Ironclad,
        CharacterClass::Silent,
        CharacterClass::Necrobinder,
        CharacterClass::Regent
    };
    const char* kTex[4] = {
        "images/ui/char_btn_ironclad.png",
        "images/ui/char_btn_silent.png",
        "images/ui/char_btn_necrobinder.png",
        "images/ui/char_btn_regent.png"
    };
    const char* kLabels[4] = {"铁甲战士", "静谧猎手", "亡灵契约", "星穹摄政"};

    crestRing_ = UiTheme::makeSpriteOrFallback("images/map/map_ring.png", Size(88, 88), Color4B::YELLOW);
    crestRing_->setScale(0.84f);
    crestRing_->runAction(RepeatForever::create(RotateBy::create(12.0f, 360.0f)));
    contentLayer_->addChild(crestRing_, 3);

    for (int i = 0; i < 4; ++i) {
        const Vec2 pos(170.0f + i * 150.0f, 224.0f);
        auto* btn = ui::Button::create(kTex[i], kTex[i]);
        btn->setPosition(pos);
        btn->setScale(0.50f);
        btn->setEnabled(!myReady);
        if (myReady) btn->setOpacity(150);
        const CharacterClass cls = kClasses[i];
        btn->addClickEventListener([this, cls](Ref*) { selectHero(cls); });
        contentLayer_->addChild(btn, 4);

        auto* lbl = UiTheme::makeLabel(kLabels[i], 14.0f, heroColor(cls));
        lbl->setPosition(Vec2(pos.x, 174.0f));
        contentLayer_->addChild(lbl, 4);

        if (cls == localPreviewHero_) {
            crestRing_->setPosition(pos);
        }
    }

    auto* confirmBtn = UiTheme::makeButton(myReady ? "取消确认 (重新选角)" : "确认角色", Size(260.0f, 48.0f), [this, myReady]() { toggleReady(myReady); }, !myReady, 19.0f);
    confirmBtn->setPosition(Vec2(398.0f, 118.0f));
    contentLayer_->addChild(confirmBtn, 4);

    updateHeroShowcase(localPreviewHero_);

    // Right Panel: Party Ready Roster & Host Start Game Gate (x = 764..1224, y = 78..602)
    auto* rightPanel = UiTheme::makePanel(Size(460.0f, 524.0f));
    rightPanel->setPosition(Vec2(994.0f, 340.0f));
    rightPanel->setOpacity(235);
    contentLayer_->addChild(rightPanel, 1);

    auto* rosterTitle = UiTheme::makeLabel("队伍确认状态 (" + std::to_string(readyCount) + "/" + std::to_string(totalConn) + ")",
                                           22.0f, theme::kGoldText);
    rosterTitle->setPosition(Vec2(994.0f, 566.0f));
    contentLayer_->addChild(rosterTitle, 3);

    float ry = 492.0f;
    for (const auto& m : st.members) {
        auto* card = DrawNode::create();
        card->drawSolidRect(Vec2(790.0f, ry - 32.0f), Vec2(1198.0f, ry + 32.0f),
                            m.ready ? Color4F(0.08f, 0.20f, 0.13f, 0.92f) : Color4F(0.09f, 0.11f, 0.18f, 0.90f));
        card->drawRect(Vec2(790.0f, ry - 32.0f), Vec2(1198.0f, ry + 32.0f),
                       m.ready ? Color4F(0.32f, 0.85f, 0.45f, 0.92f) : Color4F(0.65f, 0.56f, 0.34f, 0.72f));
        contentLayer_->addChild(card, 2);

        const std::string tag = (m.playerId == PlayerId(1) ? " [房主]" : "") + std::string(m.playerId == myId ? " (你)" : "");
        auto* nm = UiTheme::makeLabel(m.displayName + tag, 16.5f, theme::kCreamText);
        nm->setAnchorPoint(Vec2(0.0f, 0.5f));
        nm->setPosition(Vec2(808.0f, ry + 11.0f));
        contentLayer_->addChild(nm, 3);

        auto* hr = UiTheme::makeLabel(characterNameCn(m.heroClass), 14.5f, heroColor(m.heroClass));
        hr->setAnchorPoint(Vec2(0.0f, 0.5f));
        hr->setPosition(Vec2(808.0f, ry - 14.0f));
        contentLayer_->addChild(hr, 3);

        auto* rd = UiTheme::makeLabel(!m.connected ? "已断开" : (m.ready ? "[已确认]" : "选择中..."),
                                      15.5f, !m.connected ? theme::kRedText : (m.ready ? theme::kGreenText : theme::kGoldText));
        rd->setAnchorPoint(Vec2(1.0f, 0.5f));
        rd->setPosition(Vec2(1182.0f, ry));
        contentLayer_->addChild(rd, 3);

        ry -= 76.0f;
    }

    if (isHost) {
        const bool canStart = net_->canHostStartGame();
        auto* startBtn = UiTheme::makeButton(
            canStart ? "开始游戏！" : ("等待确认 (" + std::to_string(readyCount) + "/" + std::to_string(totalConn) + ")"),
            Size(340.0f, 52.0f),
            [this]() { startCoop(); },
            canStart, 20.0f);
        startBtn->setPosition(Vec2(994.0f, 166.0f));
        startBtn->setEnabled(canStart);
        if (!canStart) startBtn->setOpacity(118);
        contentLayer_->addChild(startBtn, 4);

        auto* backWaitBtn = UiTheme::makeButton("返回等待房间", Size(220.0f, 40.0f), [this]() { backToWaiting(); }, false, 16.0f);
        backWaitBtn->setPosition(Vec2(994.0f, 108.0f));
        contentLayer_->addChild(backWaitBtn, 4);
    } else {
        auto* waitLbl = UiTheme::makeLabel(
            myReady ? "已确认角色！等待房主开始游戏..." : "请选择角色并点击左侧「确认角色」",
            15.5f, myReady ? theme::kGreenText : theme::kGoldText, TextHAlignment::CENTER, 390.0f);
        waitLbl->setPosition(Vec2(994.0f, 166.0f));
        contentLayer_->addChild(waitLbl, 3);

        auto* leaveBtn = UiTheme::makeButton("离开房间", Size(220.0f, 40.0f), [this]() { leaveRoom(); }, false, 16.0f);
        leaveBtn->setPosition(Vec2(994.0f, 108.0f));
        contentLayer_->addChild(leaveBtn, 4);
    }
}

void MultiplayerLobbyScene::updateHeroShowcase(CharacterClass cls) {
    if (!heroShowcase_) return;
    heroShowcase_->stopAllActions();
    const std::string heroKey = characterSpriteKey(cls);
    bool animated = false;
    if (const auto* spec = SpriteAnimLibrary::instance().findActor(heroKey)) {
        if (auto* idleFrame = SpriteAnimLibrary::instance().buildIdleFrame(*spec)) {
            heroShowcase_->setSpriteFrame(idleFrame);
            heroShowcase_->setScale(0.76f * (224.0f / std::max(120.0f, spec->frameH)));
            if (auto* clip = SpriteAnimLibrary::instance().buildClipAction(*spec, "idle", 0.85f)) {
                heroShowcase_->runAction(RepeatForever::create(clip));
                animated = true;
            }
        }
    }
    if (!animated) {
        if (auto* tex = Director::getInstance()->getTextureCache()->addImage("images/sprites/" + heroKey + ".png")) {
            heroShowcase_->setTexture(tex);
            heroShowcase_->setTextureRect(Rect(Vec2::ZERO, tex->getContentSize()));
            heroShowcase_->setScale(0.72f);
        }
    }
    if (heroNameLabel_) {
        heroNameLabel_->setString(characterNameCn(cls));
        heroNameLabel_->setColor(heroColor(cls));
    }
    if (heroMetaLabel_) {
        heroMetaLabel_->setString("最大生命: " + std::to_string(characterMaxHp(cls)) + "  ·  初始金币: 99");
    }
    if (starterRelicIcon_) {
        if (auto* tex = Director::getInstance()->getTextureCache()->addImage(heroRelicPath(cls))) {
            starterRelicIcon_->setTexture(tex);
        }
    }
    if (starterRelicLabel_) {
        if (cls == CharacterClass::Ironclad) starterRelicLabel_->setString("燃烧之血：战后回复 6 HP");
        else if (cls == CharacterClass::Silent) starterRelicLabel_->setString("蛇之戒指：首回合多抽 2 张牌");
        else if (cls == CharacterClass::Necrobinder) starterRelicLabel_->setString("束魂护符匣：每回合召唤 1 点奥斯蒂");
        else starterRelicLabel_->setString("星辰王冠：战斗开始获 3 颗星辰");
    }
    if (charDescLabel_) {
        charDescLabel_->setString(heroShortDesc(cls));
    }
}

} // namespace spire
