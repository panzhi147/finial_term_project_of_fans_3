#include "shared/EventLog.h"
#include "run/logic/core/model/RunState.h"
#include "run/logic/core/multiplayer/RunStateSnapshot.h"
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace spire::journal {
namespace {
std::string timestamp(const char* pattern = "[%Y-%m-%d %H:%M:%S] ") {
    auto t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[64]{};
    std::strftime(buf, sizeof buf, pattern, &tm);
    return buf;
}
struct Journal {
    std::mutex mutex;
    std::ofstream stream;
    bool active = false, started = false;
    void line(std::string text) {
        for (auto& c : text) if (c == '\n' || c == '\r') c = ' ';
        stream << text << '\n' << std::flush;
    }
    ~Journal() {
        if (active) line(timestamp() + "中途退出游戏（退出程序）");
    }
};
Journal& file() { static Journal log; return log; }
}
void open(bool console) {
    auto& log = file();
    std::lock_guard<std::mutex> lock(log.mutex);
    if (log.stream.is_open()) return;
    try {
#ifdef _WIN32
        const auto pid = _getpid();
#else
        const auto pid = getpid();
#endif
        auto name = "spire-" + timestamp("%Y%m%d-%H%M%S") + "-" + std::to_string(pid) + ".log";
        log.stream.open(name, std::ios::binary | std::ios::app);
        if (!log.stream) {
            if (console) std::cerr << "日志目录不可写，尝试本地应用数据目录。\n";
#ifdef _WIN32
            if (auto base = _wgetenv(L"LOCALAPPDATA")) {
                auto dir = std::filesystem::path(base) / "SpireCampaign" / "logs";
                std::filesystem::create_directories(dir);
                log.stream.open(dir / name, std::ios::binary | std::ios::app);
            }
#endif
        }
    } catch (const std::exception&) { if (console) std::cerr << "无法创建日志文件。\n"; }
}
void openInDirectory(const std::string& dir, bool console) {
    auto& log = file();
    std::lock_guard<std::mutex> lock(log.mutex);
    if (log.stream.is_open() || dir.empty()) return;
    try {
#ifdef _WIN32
        const auto pid = _getpid();
#else
        const auto pid = getpid();
#endif
        std::error_code ec;
        auto folder = std::filesystem::path(dir);
        std::filesystem::create_directories(folder, ec);
        if (ec) return;
        auto name = "spire-" + timestamp("%Y%m%d-%H%M%S") + "-" + std::to_string(pid) + ".log";
        log.stream.open(folder / name, std::ios::binary | std::ios::app);
    } catch (const std::exception&) { if (console) std::cerr << "无法创建日志文件。\n"; }
}
void write(const std::string& text) {
    auto& log = file();
    std::lock_guard<std::mutex> lock(log.mutex);
    if (log.stream.is_open()) log.line(text);
}
void view(const std::string& text) { write("【查看】" + text); }
void begin(const RunState& r, bool continued, const std::string& room) {
    auto& log = file();
    std::lock_guard<std::mutex> lock(log.mutex);
    if (!log.stream.is_open() || log.active) return;
    if (log.started) log.stream << '\n';
    log.active = log.started = true;
    auto players = r.partyPlayers();
    std::string kind = continued ? "继续游戏" : r.isMultiplayer() ?
        "开始" + std::to_string(players.size()) + "人联机游戏" : "开始单人游戏";
    std::ostringstream s;
    s << timestamp() << kind << "（";
    if (r.isMultiplayer()) s << (r.sessionMode()==SessionMode::CoopHost?"房主":"客户端")
        << "；房间号 " << (room.empty()?"局域网":room) << "；";
    for (auto p : players) {
        if (r.isMultiplayer()) s << p->name() << ' ';
        s << characterNameCn(p->characterClass) << "；";
    }
    s << "种子 " << r.rng().masterSeed() << "）";
    log.line(s.str());
    log.line("【地图】" + RunStateSnapshot::serializeMapJson(r.map()));
}
void leave(const std::string& reason) {
    auto& log = file();
    std::lock_guard<std::mutex> lock(log.mutex);
    if (!log.active) return;
    log.line(timestamp() + "中途退出游戏（" + reason + "）");
    log.line("");
    log.active = false;
}
void finish(const RunState& r, bool abandoned) {
    auto& log = file();
    std::lock_guard<std::mutex> lock(log.mutex);
    if (!log.active) return;
    std::ostringstream s;
    const auto& stats = r.stats();
    s << timestamp() << "游戏结束（" << (abandoned ? "放弃" : r.phase()==RunPhase::Victory ? "胜利" :
        r.isMultiplayer() && r.localPlayer().isAlive() ? "失败（放弃）" : "死亡")
      << "；到达进度：" << actNameCn(r.currentAct()) << " 第" << r.currentFloor() << "层";
    for (auto p : r.partyPlayers())
        s << "；" << p->name() << "：最终生命 " << p->hp() << '/' << p->maxHp() << "，持有金币 " << p->gold
          << "，牌组数量 " << r.deckForPlayer(p->uid).size() << "，遗物数量 " << p->relics.size();
    s << "；击杀怪物 " << stats.monstersSlain << "（精英 " << stats.elitesSlain << "）；累计伤害 "
      << stats.totalDamageDealt + (r.combat()?r.combat()->totalDamageDealt():0) << "；随机种子 " << r.rng().masterSeed() << "）";
    log.line(s.str());
    log.line("");
    log.active = false;
}
void snapshot(const RunState& r) {
    auto& log = file();
    std::lock_guard<std::mutex> lock(log.mutex);
    if (!log.active) return;
    log.line("【状态】stateVersion=" + std::to_string(r.stateVersion()) + "；种子=" +
        std::to_string(r.rng().masterSeed()) + "；" + RunStateSnapshot::serializeStateJson(r));
}
void envelope(const StateSnapshotEnvelope& e) {
    write("【状态】stateVersion=" + std::to_string(e.stateVersion) + "；appliedActor=" +
        std::to_string(e.appliedActorId.value()) + "；appliedReqId=" + std::to_string(e.appliedReqId) + "；" + e.stateJson);
    if (!e.mapJson.empty()) write("【地图】" + e.mapJson);
    if (!e.visualEvents.empty()) write("【战斗事件】" + serializeVisualEventsToJson(e.visualEvents));
}
void command(const GameCommand& c, const std::string& result) {
    static const char* names[] = {"出牌","使用药水","丢弃药水","卡牌选择","回合准备","地图投票","地图标记",
        "休息","锻造","治疗队友","选择遗物","猜拳","事件选择","涅奥祝福","进入节点","领取奖励","商店操作","房间准备","放弃游戏"};
    auto i = static_cast<unsigned>(c.type);
    std::ostringstream s;
    s << "【联机】" << result << "；actor=" << c.actorId.value() << "；" << (i<std::size(names)?names[i]:"未知操作")
      << "；reqId=" << c.clientReqId << "；卡牌=" << c.cardUid.value() << "；敌人=" << c.targetMonster.value()
      << "；队员=" << c.targetAlly.value() << "；节点=" << c.mapNodeId.value() << "；槽位=" << c.slotIndex
      << "；准备=" << c.readyFlag << "；选项=" << c.choiceId << "；参数=" << c.extraParam << "；猜拳=" << int(c.rpsMove);
    for (auto id : c.chosenCardUids) s << "；选牌=" << id.value();
    write(s.str());
}
}
