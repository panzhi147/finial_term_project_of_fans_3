#include "shared/core/multiplayer/NetTransport.h"
#include "core/model/ContentDatabase.h"
#include "json/document.h"
#include "json/stringbuffer.h"
#include "json/writer.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#if defined(__APPLE__) || (defined(__linux__) && (!defined(__ANDROID__) || __ANDROID_API__ >= 24))
#include <ifaddrs.h>
#include <net/if.h>
#define SPIRE_HAS_GETIFADDRS 1
#endif
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <random>
#include <cstring>
#include <unordered_map>

namespace spire {

namespace {

#ifdef _WIN32
using NativeSocket = SOCKET;
inline constexpr NativeSocket kInvalidSocket = INVALID_SOCKET;
inline void closeNativeSocket(NativeSocket s) {
    if (s != INVALID_SOCKET) closesocket(s);
}
inline bool setNonBlocking(NativeSocket s) {
    u_long mode = 1;
    return ioctlsocket(s, FIONBIO, &mode) == 0;
}
inline bool wouldBlockError() {
    const int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS;
}
inline constexpr int kSendFlags = 0;
#else
using NativeSocket = int;
inline constexpr NativeSocket kInvalidSocket = -1;
inline void closeNativeSocket(NativeSocket s) {
    if (s >= 0) close(s);
}
inline bool setNonBlocking(NativeSocket s) {
    int flags = fcntl(s, F_GETFL, 0);
    return fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0;
}
inline bool wouldBlockError() {
    return errno == EWOULDBLOCK || errno == EAGAIN || errno == EINPROGRESS;
}
#ifdef MSG_NOSIGNAL
inline constexpr int kSendFlags = MSG_NOSIGNAL;
#else
inline constexpr int kSendFlags = 0;
#endif
#endif

inline constexpr std::size_t kMaxFrameBytes = 2 * 1024 * 1024;
inline constexpr const char* kLanBeaconMagic = "MYSPIRE_LAN_V1";
inline constexpr const char* kLanDiscoverMagic = "MYSPIRE_DISCOVER_V1";

void setTcpNoDelay(NativeSocket s) {
    int flag = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&flag), sizeof(flag));
    int keepAlive = 1;
    setsockopt(s, SOL_SOCKET, SO_KEEPALIVE, reinterpret_cast<const char*>(&keepAlive), sizeof(keepAlive));
#if defined(__APPLE__) && defined(SO_NOSIGPIPE)
    int noSig = 1;
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &noSig, sizeof(noSig));
#endif
}

std::string localContentFingerprint() {
    return ContentDatabase::instance().contentFingerprint();
}

std::string buildCmdRejectionJson(const CommandRejection& rej) {
    rapidjson::StringBuffer sb;
    rapidjson::Writer<rapidjson::StringBuffer> w(sb);
    w.StartObject();
    w.Key("type"); w.String("cmd_rejected");
    w.Key("targetId"); w.Uint(rej.actorId.value());
    w.Key("actorId"); w.Uint(rej.actorId.value());
    w.Key("clientReqId"); w.Uint64(rej.clientReqId);
    w.Key("reason"); w.String(rej.reason.c_str());
    w.Key("currentStateVersion"); w.Uint64(rej.currentStateVersion);
    w.EndObject();
    return sb.GetString();
}

std::string buildStateSnapshotFrameJson(const StateSnapshotEnvelope& env, PlayerId targetPid) {
    const std::string envJson = serializeSnapshotEnvelopeToJson(env);
    rapidjson::StringBuffer sb;
    rapidjson::Writer<rapidjson::StringBuffer> w(sb);
    w.StartObject();
    w.Key("type"); w.String("state_snapshot");
    if (targetPid.isValid()) {
        w.Key("targetId"); w.Uint(targetPid.value());
    }
    w.Key("stateVersion"); w.Uint64(env.stateVersion);
    w.Key("mapVersion"); w.Uint64(env.mapVersion);
    w.Key("snapshot"); w.String(envJson.c_str());
    w.EndObject();
    return sb.GetString();
}

void appendFrame(std::vector<std::uint8_t>& outBuf, const std::string& json) {
    const std::uint32_t len = static_cast<std::uint32_t>(json.size());
    outBuf.push_back(static_cast<std::uint8_t>((len >> 24) & 0xFF));
    outBuf.push_back(static_cast<std::uint8_t>((len >> 16) & 0xFF));
    outBuf.push_back(static_cast<std::uint8_t>((len >> 8) & 0xFF));
    outBuf.push_back(static_cast<std::uint8_t>(len & 0xFF));
    outBuf.insert(outBuf.end(), json.begin(), json.end());
}

bool tryPopFrame(std::vector<std::uint8_t>& inBuf, std::string& outJson, bool& outFatalError) {
    outFatalError = false;
    if (inBuf.size() < 4) return false;
    const std::uint32_t len =
        (static_cast<std::uint32_t>(inBuf[0]) << 24) |
        (static_cast<std::uint32_t>(inBuf[1]) << 16) |
        (static_cast<std::uint32_t>(inBuf[2]) << 8) |
        static_cast<std::uint32_t>(inBuf[3]);
    if (len == 0 || len > kMaxFrameBytes) {
        outFatalError = true;
        return false;
    }
    if (inBuf.size() < 4 + len) return false;
    outJson.assign(reinterpret_cast<const char*>(inBuf.data() + 4), len);
    inBuf.erase(inBuf.begin(), inBuf.begin() + static_cast<std::ptrdiff_t>(4 + len));
    return true;
}

bool flushSendBuffer(NativeSocket s, std::vector<std::uint8_t>& sendBuf) {
    while (!sendBuf.empty()) {
        const int sent = send(s,
                              reinterpret_cast<const char*>(sendBuf.data()),
                              static_cast<int>(std::min<std::size_t>(sendBuf.size(), 65536)),
                              kSendFlags);
        if (sent > 0) {
            sendBuf.erase(sendBuf.begin(), sendBuf.begin() + sent);
        } else if (sent < 0 && wouldBlockError()) {
            return true;
        } else {
            return false;
        }
    }
    return true;
}

bool drainRecvBuffer(NativeSocket s, std::vector<std::uint8_t>& recvBuf) {
    char tmp[8192];
    for (;;) {
        const int got = recv(s, tmp, static_cast<int>(sizeof(tmp)), 0);
        if (got > 0) {
            recvBuf.insert(recvBuf.end(), tmp, tmp + got);
            if (recvBuf.size() > kMaxFrameBytes * 2) return false;
        } else if (got == 0) {
            return false; // orderly close
        } else if (wouldBlockError()) {
            return true;
        } else {
            return false;
        }
    }
}

void writeMembersArray(rapidjson::Writer<rapidjson::StringBuffer>& w, const std::vector<CoopMemberSlot>& members) {
    w.StartArray();
    for (const auto& m : members) {
        w.StartObject();
        w.Key("id"); w.Uint(m.playerId.value());
        w.Key("name"); w.String(m.displayName.c_str());
        w.Key("hero"); w.Int(static_cast<int>(m.heroClass));
        w.Key("connected"); w.Bool(m.connected);
        w.Key("ready"); w.Bool(m.ready);
        w.EndObject();
    }
    w.EndArray();
}

void readMembersArray(const rapidjson::Value& arr, std::vector<CoopMemberSlot>& out) {
    out.clear();
    if (!arr.IsArray()) return;
    for (const auto& v : arr.GetArray()) {
        if (!v.IsObject()) continue;
        CoopMemberSlot m;
        if (v.HasMember("id") && v["id"].IsUint()) m.playerId = PlayerId(v["id"].GetUint());
        if (v.HasMember("name") && v["name"].IsString()) m.displayName = v["name"].GetString();
        if (v.HasMember("hero") && v["hero"].IsInt()) {
            const int h = std::clamp(v["hero"].GetInt(), 0, 3);
            m.heroClass = static_cast<CharacterClass>(h);
        }
        if (v.HasMember("connected") && v["connected"].IsBool()) m.connected = v["connected"].GetBool();
        if (v.HasMember("ready") && v["ready"].IsBool()) m.ready = v["ready"].GetBool();
        out.push_back(std::move(m));
    }
}

void writeLobbyObject(rapidjson::Writer<rapidjson::StringBuffer>& w, const LobbyState& st) {
    w.StartObject();
    if (!st.roomCode.empty()) {
        w.Key("roomCode"); w.String(st.roomCode.c_str());
    }
    w.Key("roomName"); w.String(st.roomName.c_str());
    w.Key("phase"); w.Int(static_cast<int>(st.phase));
    w.Key("seed"); w.Uint64(st.seed);
    w.Key("lobbyVersion"); w.Uint64(st.lobbyVersion);
    w.Key("port"); w.Uint(st.port);
    w.Key("members"); writeMembersArray(w, st.members);
    w.EndObject();
}

void readLobbyObject(const rapidjson::Value& obj, LobbyState& st) {
    if (!obj.IsObject()) return;
    if (obj.HasMember("lobbyVersion") && obj["lobbyVersion"].IsUint64()) {
        const std::uint64_t incomingVer = obj["lobbyVersion"].GetUint64();
        if (incomingVer != 0 && incomingVer < st.lobbyVersion) {
            return;
        }
        st.lobbyVersion = incomingVer;
    }
    if (obj.HasMember("roomCode") && obj["roomCode"].IsString()) st.roomCode = obj["roomCode"].GetString();
    if (obj.HasMember("roomName") && obj["roomName"].IsString()) st.roomName = obj["roomName"].GetString();
    if (obj.HasMember("phase") && obj["phase"].IsInt()) st.phase = static_cast<LobbyPhase>(obj["phase"].GetInt());
    if (obj.HasMember("seed") && obj["seed"].IsUint64()) st.seed = obj["seed"].GetUint64();
    if (obj.HasMember("port") && obj["port"].IsUint()) st.port = static_cast<std::uint16_t>(obj["port"].GetUint());
    if (obj.HasMember("members")) readMembersArray(obj["members"], st.members);
}

std::string buildLobbyStateJson(const LobbyState& st) {
    rapidjson::StringBuffer sb;
    rapidjson::Writer<rapidjson::StringBuffer> w(sb);
    w.StartObject();
    w.Key("type"); w.String("lobby_state");
    w.Key("lobby"); writeLobbyObject(w, st);
    w.EndObject();
    return sb.GetString();
}

std::string buildLanBeaconJson(const LobbyState& st) {
    int connected = 0;
    std::string hostName = "房主";
    for (const auto& m : st.members) {
        if (m.connected) ++connected;
        if (m.playerId == PlayerId(1)) hostName = m.displayName;
    }
    rapidjson::StringBuffer sb;
    rapidjson::Writer<rapidjson::StringBuffer> w(sb);
    w.StartObject();
    w.Key("magic"); w.String(kLanBeaconMagic);
    w.Key("roomName"); w.String(st.roomName.c_str());
    w.Key("hostName"); w.String(hostName.c_str());
    w.Key("port"); w.Uint(st.port);
    w.Key("playerCount"); w.Int(connected);
    w.Key("maxPlayers"); w.Int(kMaxCoopPlayers);
    w.Key("joinable"); w.Bool(st.phase == LobbyPhase::WaitingRoom && connected < kMaxCoopPlayers);
    w.EndObject();
    return sb.GetString();
}

std::string buildRoomInfoJson(const LobbyState& st) {
    int connected = 0;
    std::string hostName = "房主";
    for (const auto& m : st.members) {
        if (m.connected) ++connected;
        if (m.playerId == PlayerId(1)) hostName = m.displayName;
    }
    rapidjson::StringBuffer sb;
    rapidjson::Writer<rapidjson::StringBuffer> w(sb);
    w.StartObject();
    w.Key("type"); w.String("room_info");
    w.Key("roomName"); w.String(st.roomName.c_str());
    w.Key("hostName"); w.String(hostName.c_str());
    w.Key("port"); w.Uint(st.port);
    w.Key("playerCount"); w.Int(connected);
    w.Key("maxPlayers"); w.Int(kMaxCoopPlayers);
    w.Key("joinable"); w.Bool(st.phase == LobbyPhase::WaitingRoom && connected < kMaxCoopPlayers);
    w.EndObject();
    return sb.GetString();
}

std::string makeLanRoomKey(const std::string& ip, std::uint16_t port) {
    return ip + ":" + std::to_string(port);
}

std::string ipv4Subnet24Prefix(const std::string& ip) {
    const auto p1 = ip.find('.');
    if (p1 == std::string::npos) return "";
    const auto p2 = ip.find('.', p1 + 1);
    if (p2 == std::string::npos) return "";
    const auto p3 = ip.find('.', p2 + 1);
    if (p3 == std::string::npos) return "";
    return ip.substr(0, p3);
}

bool isPrivateLanIpv4(const std::string& ip) {
    return ip.rfind("192.168.", 0) == 0 || ip.rfind("10.", 0) == 0 || ip.rfind("172.", 0) == 0;
}

std::string trimCopy(const std::string& s) {
    std::size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    std::size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool sendAllBlocking(NativeSocket s, const std::string& json, int timeoutMs) {
    std::vector<std::uint8_t> buf;
    appendFrame(buf, json);
    const std::uint64_t deadline = NetUtils::nowMs() + static_cast<std::uint64_t>(timeoutMs);
    while (!buf.empty()) {
        const int sent = send(s,
                              reinterpret_cast<const char*>(buf.data()),
                              static_cast<int>(buf.size()),
                              kSendFlags);
        if (sent > 0) {
            buf.erase(buf.begin(), buf.begin() + sent);
        } else if (sent < 0 && wouldBlockError()) {
            if (NetUtils::nowMs() >= deadline) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        } else {
            return false;
        }
    }
    return true;
}

bool recvOneFrameBlocking(NativeSocket s, std::vector<std::uint8_t>& recvBuf, std::string& outJson, int timeoutMs) {
    const std::uint64_t deadline = NetUtils::nowMs() + static_cast<std::uint64_t>(timeoutMs);
    for (;;) {
        bool fatal = false;
        if (tryPopFrame(recvBuf, outJson, fatal)) return true;
        if (fatal) return false;
        const bool connOk = drainRecvBuffer(s, recvBuf);
        if (tryPopFrame(recvBuf, outJson, fatal)) return true;
        if (fatal || !connOk) return false;
        if (NetUtils::nowMs() >= deadline) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

std::string normalizeRoomCode(const std::string& code) {
    std::string out;
    out.reserve(code.size());
    for (unsigned char c : code) {
        if (std::isspace(c)) continue;
        out.push_back(static_cast<char>(std::toupper(c)));
    }
    return out;
}

NativeSocket openTcpConnectionBlocking(const std::string& host,
                                       std::uint16_t tcpPort,
                                       int timeoutMs,
                                       std::string* outError) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    const std::string portStr = std::to_string(tcpPort);
    if (getaddrinfo(host.c_str(), portStr.c_str(), &hints, &res) != 0 || !res) {
        if (outError) *outError = "无法解析地址: " + host;
        return kInvalidSocket;
    }

    NativeSocket sock = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (sock == kInvalidSocket) {
        freeaddrinfo(res);
        if (outError) *outError = "创建连接套接字失败";
        return kInvalidSocket;
    }
    setNonBlocking(sock);
    setTcpNoDelay(sock);

    const int connRc = connect(sock, res->ai_addr, static_cast<int>(res->ai_addrlen));
    freeaddrinfo(res);
    if (connRc != 0 && !wouldBlockError()) {
        closeNativeSocket(sock);
        if (outError) *outError = "无法连接到 " + host + ":" + portStr;
        return kInvalidSocket;
    }

    if (connRc != 0) {
        fd_set writeSet;
        FD_ZERO(&writeSet);
        FD_SET(sock, &writeSet);
        timeval tv{};
        tv.tv_sec = timeoutMs / 1000;
        tv.tv_usec = (timeoutMs % 1000) * 1000;
        const int sel = select(static_cast<int>(sock) + 1, nullptr, &writeSet, nullptr, &tv);
        if (sel <= 0) {
            closeNativeSocket(sock);
            if (outError) *outError = "连接超时，请确认服务器地址与端口 (" + host + ":" + portStr + ")";
            return kInvalidSocket;
        }
        int soErr = 0;
#ifdef _WIN32
        int soLen = sizeof(soErr);
#else
        socklen_t soLen = sizeof(soErr);
#endif
        getsockopt(sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soErr), &soLen);
        if (soErr != 0) {
            closeNativeSocket(sock);
            if (outError) *outError = "连接被拒绝，请确认服务端已启动并放行端口";
            return kInvalidSocket;
        }
    }
    return sock;
}

} // namespace

// ============================================================================
// NetUtils
// ============================================================================

bool NetUtils::ensureSocketsInitialized() {
#ifdef _WIN32
    static std::mutex sInitMu;
    static bool sInitialized = false;
    std::lock_guard<std::mutex> lk(sInitMu);
    if (!sInitialized) {
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            return false;
        }
        sInitialized = true;
    }
    return true;
#else
    return true;
#endif
}

std::uint64_t NetUtils::nowMs() {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

std::vector<std::string> NetUtils::getLocalLanIpv4Addresses() {
    std::vector<std::string> out;
#ifdef _WIN32
    if (!ensureSocketsInitialized()) return {"127.0.0.1"};
    ULONG bufSize = 15000;
    std::vector<unsigned char> buffer(bufSize);
    auto* addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
    DWORD rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr, addrs, &bufSize);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(bufSize);
        addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
        rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr, addrs, &bufSize);
    }
    if (rc == NO_ERROR) {
        for (auto* a = addrs; a != nullptr; a = a->Next) {
            if (a->OperStatus != IfOperStatusUp) continue;
            if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            for (auto* ua = a->FirstUnicastAddress; ua != nullptr; ua = ua->Next) {
                if (!ua->Address.lpSockaddr || ua->Address.lpSockaddr->sa_family != AF_INET) continue;
                auto* sin = reinterpret_cast<sockaddr_in*>(ua->Address.lpSockaddr);
                char ipStr[INET_ADDRSTRLEN] = {};
                if (inet_ntop(AF_INET, &sin->sin_addr, ipStr, sizeof(ipStr))) {
                    std::string ip(ipStr);
                    if (ip.rfind("127.", 0) == 0 || ip.rfind("169.254.", 0) == 0) continue;
                    if (std::find(out.begin(), out.end(), ip) == out.end()) {
                        out.push_back(std::move(ip));
                    }
                }
            }
        }
    }
#else
    auto addUniqueIp = [&](const std::string& ip) {
        if (ip.empty() || ip.rfind("127.", 0) == 0 || ip.rfind("169.254.", 0) == 0 || ip == "0.0.0.0") return;
        if (std::find(out.begin(), out.end(), ip) == out.end()) {
            out.push_back(ip);
        }
    };
    auto probeUdpRoute = [&](const char* remoteIp) {
        NativeSocket probe = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (probe == kInvalidSocket) return;
        sockaddr_in dst{};
        dst.sin_family = AF_INET;
        dst.sin_port = htons(80);
        if (inet_pton(AF_INET, remoteIp, &dst.sin_addr) == 1 &&
            connect(probe, reinterpret_cast<const sockaddr*>(&dst), sizeof(dst)) == 0) {
            sockaddr_in local{};
            socklen_t localLen = sizeof(local);
            if (getsockname(probe, reinterpret_cast<sockaddr*>(&local), &localLen) == 0) {
                char ipStr[INET_ADDRSTRLEN] = {};
                if (inet_ntop(AF_INET, &local.sin_addr, ipStr, sizeof(ipStr))) {
                    addUniqueIp(ipStr);
                }
            }
        }
        closeNativeSocket(probe);
    };
#ifdef SPIRE_HAS_GETIFADDRS
    ifaddrs* ifaddr = nullptr;
    if (getifaddrs(&ifaddr) == 0 && ifaddr) {
        for (ifaddrs* ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
            if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
            if ((ifa->ifa_flags & IFF_UP) == 0 || (ifa->ifa_flags & IFF_LOOPBACK) != 0) continue;
            auto* sin = reinterpret_cast<sockaddr_in*>(ifa->ifa_addr);
            char ipStr[INET_ADDRSTRLEN] = {};
            if (inet_ntop(AF_INET, &sin->sin_addr, ipStr, sizeof(ipStr))) {
                addUniqueIp(ipStr);
            }
        }
        freeifaddrs(ifaddr);
    }
#endif
    probeUdpRoute("8.8.8.8");
    probeUdpRoute("192.168.1.1");
#endif
    auto rankIp = [](const std::string& ip) {
        if (ip.rfind("192.168.", 0) == 0) return 0;
        if (ip.rfind("10.", 0) == 0) return 1;
        if (ip.rfind("172.", 0) == 0) return 2;
        return 3;
    };
    std::sort(out.begin(), out.end(), [&](const std::string& a, const std::string& b) {
        return rankIp(a) < rankIp(b);
    });
    if (out.empty()) out.push_back("127.0.0.1");
    return out;
}

std::vector<std::string> NetUtils::getLocalBroadcastAddresses() {
    std::vector<std::string> out;
    auto addUnique = [&](const std::string& ip) {
        if (ip.empty() || ip == "0.0.0.0") return;
        if (std::find(out.begin(), out.end(), ip) == out.end()) {
            out.push_back(ip);
        }
    };

#ifdef _WIN32
    if (ensureSocketsInitialized()) {
        ULONG bufSize = 15000;
        std::vector<unsigned char> buffer(bufSize);
        auto* addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
        DWORD rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr, addrs, &bufSize);
        if (rc == ERROR_BUFFER_OVERFLOW) {
            buffer.resize(bufSize);
            addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
            rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr, addrs, &bufSize);
        }
        if (rc == NO_ERROR) {
            for (auto* a = addrs; a != nullptr; a = a->Next) {
                if (a->OperStatus != IfOperStatusUp) continue;
                if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
                for (auto* ua = a->FirstUnicastAddress; ua != nullptr; ua = ua->Next) {
                    if (!ua->Address.lpSockaddr || ua->Address.lpSockaddr->sa_family != AF_INET) continue;
                    auto* sin = reinterpret_cast<sockaddr_in*>(ua->Address.lpSockaddr);
                    const std::uint32_t ipHost = ntohl(sin->sin_addr.s_addr);
                    if ((ipHost >> 24) == 127 || (ipHost >> 16) == 0xA9FE) continue;
                    const std::uint8_t prefixLen = ua->OnLinkPrefixLength;
                    if (prefixLen > 0 && prefixLen < 32) {
                        const std::uint32_t mask = (0xFFFFFFFFu << (32 - prefixLen));
                        const std::uint32_t bcastHost = (ipHost & mask) | (~mask);
                        in_addr baddr{};
                        baddr.s_addr = htonl(bcastHost);
                        char ipStr[INET_ADDRSTRLEN] = {};
                        if (inet_ntop(AF_INET, &baddr, ipStr, sizeof(ipStr))) {
                            addUnique(ipStr);
                        }
                    }
                }
            }
        }
    }
#elif defined(SPIRE_HAS_GETIFADDRS)
    ifaddrs* ifaddr = nullptr;
    if (getifaddrs(&ifaddr) == 0 && ifaddr) {
        for (ifaddrs* ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
            if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
            if ((ifa->ifa_flags & IFF_UP) == 0 || (ifa->ifa_flags & IFF_LOOPBACK) != 0) continue;
            if (ifa->ifa_broadaddr && ifa->ifa_broadaddr->sa_family == AF_INET) {
                auto* sin = reinterpret_cast<sockaddr_in*>(ifa->ifa_broadaddr);
                char ipStr[INET_ADDRSTRLEN] = {};
                if (inet_ntop(AF_INET, &sin->sin_addr, ipStr, sizeof(ipStr))) {
                    addUnique(ipStr);
                }
            } else if (ifa->ifa_netmask && ifa->ifa_netmask->sa_family == AF_INET) {
                auto* ipSin = reinterpret_cast<sockaddr_in*>(ifa->ifa_addr);
                auto* maskSin = reinterpret_cast<sockaddr_in*>(ifa->ifa_netmask);
                in_addr baddr{};
                baddr.s_addr = (ipSin->sin_addr.s_addr & maskSin->sin_addr.s_addr) | (~maskSin->sin_addr.s_addr);
                char ipStr[INET_ADDRSTRLEN] = {};
                if (inet_ntop(AF_INET, &baddr, ipStr, sizeof(ipStr))) {
                    addUnique(ipStr);
                }
            }
        }
        freeifaddrs(ifaddr);
    }
#endif

    // Ensure .255 directed broadcast fallback for every detected local LAN IPv4
    for (const auto& ip : getLocalLanIpv4Addresses()) {
        if (ip.rfind("127.", 0) == 0) continue;
        const std::string pfx = ipv4Subnet24Prefix(ip);
        if (!pfx.empty()) {
            addUnique(pfx + ".255");
        }
    }
    addUnique("255.255.255.255");
    addUnique("127.0.0.1");
    return out;
}

std::vector<DiscoveredLanRoom> NetUtils::scanLanRoomsActive(std::uint16_t tcpPort,
                                                            std::uint16_t discoveryPort,
                                                            int connectTimeoutMs) {
    std::vector<DiscoveredLanRoom> found;
    if (tcpPort == 0 || !ensureSocketsInitialized()) return found;

    // 1. Fire UDP discover probes to all broadcast addresses so passive listeners reply quickly
    if (discoveryPort != 0) {
        NativeSocket udp = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (udp != kInvalidSocket) {
            int bcast = 1;
            setsockopt(udp, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&bcast), sizeof(bcast));
            const std::string probeJson = std::string("{\"magic\":\"") + kLanDiscoverMagic + "\"}";
            for (const auto& bip : getLocalBroadcastAddresses()) {
                sockaddr_in dst{};
                dst.sin_family = AF_INET;
                dst.sin_port = htons(discoveryPort);
                if (inet_pton(AF_INET, bip.c_str(), &dst.sin_addr) == 1) {
                    sendto(udp, probeJson.data(), static_cast<int>(probeJson.size()), 0,
                           reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
                }
            }
            closeNativeSocket(udp);
        }
    }

    // 2. Build unicast TCP candidate list: loopback + up to 2 private /24 subnets
    std::vector<std::string> candidates;
    candidates.push_back("127.0.0.1");
    std::vector<std::string> scannedPrefixes;
    for (const auto& localIp : getLocalLanIpv4Addresses()) {
        if (!isPrivateLanIpv4(localIp)) continue;
        const std::string pfx = ipv4Subnet24Prefix(localIp);
        if (pfx.empty()) continue;
        if (std::find(scannedPrefixes.begin(), scannedPrefixes.end(), pfx) != scannedPrefixes.end()) continue;
        scannedPrefixes.push_back(pfx);
        for (int host = 1; host <= 254; ++host) {
            candidates.push_back(pfx + "." + std::to_string(host));
        }
        if (scannedPrefixes.size() >= 2) break;
    }

    auto addOrUpdateFound = [&](DiscoveredLanRoom room) {
        for (auto& ex : found) {
            if (ex.hostIp == room.hostIp && ex.port == room.port) {
                ex = std::move(room);
                return;
            }
        }
        found.push_back(std::move(room));
    };

    const int safeTimeoutMs = std::clamp(connectTimeoutMs, 60, 1000);
    constexpr std::size_t kBatchSize = 48; // Strictly < FD_SETSIZE (64) on Windows

    for (std::size_t offset = 0; offset < candidates.size(); offset += kBatchSize) {
        const std::size_t end = std::min(candidates.size(), offset + kBatchSize);
        struct PendingSock {
            std::string ip;
            NativeSocket sock = kInvalidSocket;
            bool ready = false;
        };
        std::vector<PendingSock> batch;
        batch.reserve(end - offset);

        for (std::size_t i = offset; i < end; ++i) {
            NativeSocket s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (s == kInvalidSocket) continue;
            setNonBlocking(s);
            setTcpNoDelay(s);

            sockaddr_in dst{};
            dst.sin_family = AF_INET;
            dst.sin_port = htons(tcpPort);
            if (inet_pton(AF_INET, candidates[i].c_str(), &dst.sin_addr) != 1) {
                closeNativeSocket(s);
                continue;
            }
            const int rc = connect(s, reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
            if (rc == 0) {
                batch.push_back(PendingSock{candidates[i], s, true});
            } else if (wouldBlockError()) {
                batch.push_back(PendingSock{candidates[i], s, false});
            } else {
                closeNativeSocket(s);
            }
        }

        if (batch.empty()) continue;

        const std::uint64_t deadline = nowMs() + static_cast<std::uint64_t>(safeTimeoutMs);
        for (;;) {
            fd_set writeSet;
            FD_ZERO(&writeSet);
            int maxFd = -1;
            int pendingCount = 0;
            for (const auto& ps : batch) {
                if (!ps.ready && ps.sock != kInvalidSocket) {
                    FD_SET(ps.sock, &writeSet);
#ifndef _WIN32
                    if (ps.sock > maxFd) maxFd = ps.sock;
#else
                    maxFd = 0;
#endif
                    ++pendingCount;
                }
            }
            if (pendingCount == 0) break;
            const std::uint64_t curMs = nowMs();
            if (curMs >= deadline) break;
            const std::uint64_t remMs = deadline - curMs;
            timeval tv{};
            tv.tv_sec = static_cast<long>(remMs / 1000);
            tv.tv_usec = static_cast<long>((remMs % 1000) * 1000);
            const int sel = select(maxFd + 1, nullptr, &writeSet, nullptr, &tv);
            if (sel <= 0) break;
            for (auto& ps : batch) {
                if (!ps.ready && ps.sock != kInvalidSocket && FD_ISSET(ps.sock, &writeSet)) {
                    int soErr = 0;
#ifdef _WIN32
                    int soLen = sizeof(soErr);
#else
                    socklen_t soLen = sizeof(soErr);
#endif
                    getsockopt(ps.sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soErr), &soLen);
                    if (soErr == 0) {
                        ps.ready = true;
                    } else {
                        closeNativeSocket(ps.sock);
                        ps.sock = kInvalidSocket;
                    }
                }
            }
        }

        for (auto& ps : batch) {
            if (ps.ready && ps.sock != kInvalidSocket) {
                const std::string req = "{\"type\":\"probe_room\"}";
                if (sendAllBlocking(ps.sock, req, 400)) {
                    std::vector<std::uint8_t> recvBuf;
                    std::string resp;
                    if (recvOneFrameBlocking(ps.sock, recvBuf, resp, 500)) {
                        rapidjson::Document doc;
                        doc.Parse(resp.c_str());
                        if (!doc.HasParseError() && doc.IsObject() &&
                            doc.HasMember("type") && doc["type"].IsString() &&
                            std::strcmp(doc["type"].GetString(), "room_info") == 0) {
                            DiscoveredLanRoom room;
                            room.hostIp = ps.ip;
                            room.port = tcpPort;
                            if (doc.HasMember("port") && doc["port"].IsUint()) room.port = static_cast<std::uint16_t>(doc["port"].GetUint());
                            if (doc.HasMember("roomName") && doc["roomName"].IsString()) room.roomName = doc["roomName"].GetString();
                            if (doc.HasMember("hostName") && doc["hostName"].IsString()) room.hostName = doc["hostName"].GetString();
                            if (doc.HasMember("playerCount") && doc["playerCount"].IsInt()) room.playerCount = doc["playerCount"].GetInt();
                            if (doc.HasMember("maxPlayers") && doc["maxPlayers"].IsInt()) room.maxPlayers = doc["maxPlayers"].GetInt();
                            if (doc.HasMember("joinable") && doc["joinable"].IsBool()) room.joinable = doc["joinable"].GetBool();
                            room.lastSeenMs = nowMs();
                            addOrUpdateFound(std::move(room));
                        }
                    }
                }
            }
            if (ps.sock != kInvalidSocket) {
                closeNativeSocket(ps.sock);
                ps.sock = kInvalidSocket;
            }
        }
    }

    return found;
}

bool NetUtils::parseHostPort(const std::string& input,
                             std::string& outHost,
                             std::uint16_t& outPort,
                             std::uint16_t defaultPort) {
    const std::string trimmed = trimCopy(input);
    if (trimmed.empty()) return false;

    const auto colonPos = trimmed.rfind(':');
    if (colonPos == std::string::npos) {
        outHost = trimmed;
        outPort = defaultPort;
        return !outHost.empty();
    }

    const std::string hostPart = trimCopy(trimmed.substr(0, colonPos));
    const std::string portPart = trimCopy(trimmed.substr(colonPos + 1));
    if (hostPart.empty() || portPart.empty()) return false;
    for (unsigned char c : portPart) {
        if (!std::isdigit(c)) return false;
    }
    const long portVal = std::strtol(portPart.c_str(), nullptr, 10);
    if (portVal <= 0 || portVal > 65535) return false;

    outHost = hostPart;
    outPort = static_cast<std::uint16_t>(portVal);
    return true;
}

bool NetUtils::fetchCloudRooms(const std::string& host,
                               std::uint16_t tcpPort,
                               std::vector<CloudRoomSummary>& outRooms,
                               std::string* outError,
                               int timeoutMs) {
    outRooms.clear();
    if (!ensureSocketsInitialized()) {
        if (outError) *outError = "网络组件初始化失败";
        return false;
    }
    NativeSocket sock = openTcpConnectionBlocking(host, tcpPort, timeoutMs, outError);
    if (sock == kInvalidSocket) {
        return false;
    }

    rapidjson::StringBuffer sb;
    rapidjson::Writer<rapidjson::StringBuffer> w(sb);
    w.StartObject();
    w.Key("type"); w.String("list_rooms");
    w.EndObject();
    if (!sendAllBlocking(sock, sb.GetString(), timeoutMs)) {
        closeNativeSocket(sock);
        if (outError) *outError = "发送房间列表请求失败";
        return false;
    }

    std::vector<std::uint8_t> recvBuf;
    std::string respJson;
    if (!recvOneFrameBlocking(sock, recvBuf, respJson, timeoutMs)) {
        closeNativeSocket(sock);
        if (outError) *outError = "等待云服务器响应超时";
        return false;
    }
    closeNativeSocket(sock);

    rapidjson::Document doc;
    doc.Parse(respJson.c_str());
    if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("type") ||
        !doc["type"].IsString() || std::strcmp(doc["type"].GetString(), "room_list") != 0) {
        if (outError) *outError = "云服务器房间列表格式无效";
        return false;
    }

    if (doc.HasMember("rooms") && doc["rooms"].IsArray()) {
        for (const auto& v : doc["rooms"].GetArray()) {
            if (!v.IsObject()) continue;
            CloudRoomSummary r;
            if (v.HasMember("roomCode") && v["roomCode"].IsString()) r.roomCode = v["roomCode"].GetString();
            if (v.HasMember("roomName") && v["roomName"].IsString()) r.roomName = v["roomName"].GetString();
            if (v.HasMember("hostName") && v["hostName"].IsString()) r.hostName = v["hostName"].GetString();
            if (v.HasMember("playerCount") && v["playerCount"].IsInt()) r.playerCount = v["playerCount"].GetInt();
            if (v.HasMember("maxPlayers") && v["maxPlayers"].IsInt()) r.maxPlayers = v["maxPlayers"].GetInt();
            if (v.HasMember("joinable") && v["joinable"].IsBool()) r.joinable = v["joinable"].GetBool();
            if (v.HasMember("phase") && v["phase"].IsInt()) r.phase = static_cast<LobbyPhase>(v["phase"].GetInt());
            if (!r.roomCode.empty()) {
                outRooms.push_back(std::move(r));
            }
        }
    }
    return true;
}

// ============================================================================
// LanDiscoveryScanner
// ============================================================================

LanDiscoveryScanner::LanDiscoveryScanner() = default;

LanDiscoveryScanner::~LanDiscoveryScanner() {
    stop();
}

bool LanDiscoveryScanner::start(std::uint16_t discoveryPort) {
    stop();
    if (discoveryPort == 0 || !NetUtils::ensureSocketsInitialized()) return false;
    running_.store(true);
    worker_ = std::thread(&LanDiscoveryScanner::threadLoop, this, discoveryPort);
    return true;
}

void LanDiscoveryScanner::stop() {
    running_.store(false);
    if (worker_.joinable()) {
        worker_.join();
    }
    std::lock_guard<std::mutex> lk(mutex_);
    rooms_.clear();
    expiresByKey_.clear();
}

void LanDiscoveryScanner::mergeScannedRooms(const std::vector<DiscoveredLanRoom>& scanned, std::uint64_t holdMs) {
    const std::uint64_t now = NetUtils::nowMs();
    const std::uint64_t exp = now + holdMs;
    std::lock_guard<std::mutex> lk(mutex_);
    for (const auto& r : scanned) {
        DiscoveredLanRoom copy = r;
        copy.lastSeenMs = now;
        const std::string key = makeLanRoomKey(copy.hostIp, copy.port);
        expiresByKey_[key] = std::max(expiresByKey_[key], exp);
        bool updated = false;
        for (auto& existing : rooms_) {
            if (existing.hostIp == copy.hostIp && existing.port == copy.port) {
                existing = std::move(copy);
                updated = true;
                break;
            }
        }
        if (!updated) {
            rooms_.push_back(std::move(copy));
        }
    }
}

std::vector<DiscoveredLanRoom> LanDiscoveryScanner::rooms() const {
    const std::uint64_t now = NetUtils::nowMs();
    std::lock_guard<std::mutex> lk(mutex_);
    std::vector<DiscoveredLanRoom> out;
    for (const auto& r : rooms_) {
        const std::string key = makeLanRoomKey(r.hostIp, r.port);
        auto it = expiresByKey_.find(key);
        const std::uint64_t expiry = (it != expiresByKey_.end()) ? it->second : (r.lastSeenMs + 8000);
        if (now <= expiry) {
            out.push_back(r);
        }
    }
    return out;
}

void LanDiscoveryScanner::threadLoop(std::uint16_t discoveryPort) {
    NativeSocket sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == kInvalidSocket) {
        running_.store(false);
        return;
    }
    int reuse = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
#ifdef SO_REUSEPORT
    setsockopt(sock, SOL_SOCKET, SO_REUSEPORT, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
#endif
    setNonBlocking(sock);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(discoveryPort);
    if (bind(sock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
        closeNativeSocket(sock);
        running_.store(false);
        return;
    }

    char buf[2048];
    while (running_.load()) {
        sockaddr_in sender{};
#ifdef _WIN32
        int senderLen = sizeof(sender);
#else
        socklen_t senderLen = sizeof(sender);
#endif
        const int n = recvfrom(sock, buf, static_cast<int>(sizeof(buf) - 1), 0,
                               reinterpret_cast<sockaddr*>(&sender), &senderLen);
        if (n > 0) {
            buf[n] = '\0';
            rapidjson::Document doc;
            doc.Parse(buf);
            if (!doc.HasParseError() && doc.IsObject() &&
                doc.HasMember("magic") && doc["magic"].IsString() &&
                std::strcmp(doc["magic"].GetString(), kLanBeaconMagic) == 0) {
                char ipStr[INET_ADDRSTRLEN] = {};
                inet_ntop(AF_INET, &sender.sin_addr, ipStr, sizeof(ipStr));
                DiscoveredLanRoom room;
                room.hostIp = ipStr;
                if (doc.HasMember("port") && doc["port"].IsUint()) room.port = static_cast<std::uint16_t>(doc["port"].GetUint());
                if (doc.HasMember("roomName") && doc["roomName"].IsString()) room.roomName = doc["roomName"].GetString();
                if (doc.HasMember("hostName") && doc["hostName"].IsString()) room.hostName = doc["hostName"].GetString();
                if (doc.HasMember("playerCount") && doc["playerCount"].IsInt()) room.playerCount = doc["playerCount"].GetInt();
                if (doc.HasMember("maxPlayers") && doc["maxPlayers"].IsInt()) room.maxPlayers = doc["maxPlayers"].GetInt();
                if (doc.HasMember("joinable") && doc["joinable"].IsBool()) room.joinable = doc["joinable"].GetBool();
                room.lastSeenMs = NetUtils::nowMs();

                std::lock_guard<std::mutex> lk(mutex_);
                const std::string key = makeLanRoomKey(room.hostIp, room.port);
                expiresByKey_[key] = std::max(expiresByKey_[key], room.lastSeenMs + 8000);
                bool updated = false;
                for (auto& existing : rooms_) {
                    if (existing.hostIp == room.hostIp && existing.port == room.port) {
                        existing = room;
                        updated = true;
                        break;
                    }
                }
                if (!updated) {
                    rooms_.push_back(std::move(room));
                }
            }
        } else {
            // Prune stale rooms occasionally
            const std::uint64_t now = NetUtils::nowMs();
            {
                std::lock_guard<std::mutex> lk(mutex_);
                rooms_.erase(std::remove_if(rooms_.begin(), rooms_.end(),
                                            [&](const DiscoveredLanRoom& r) {
                                                const std::string key = makeLanRoomKey(r.hostIp, r.port);
                                                auto it = expiresByKey_.find(key);
                                                const std::uint64_t expiry = (it != expiresByKey_.end()) ? it->second : (r.lastSeenMs + 8000);
                                                if (now > expiry) {
                                                    expiresByKey_.erase(key);
                                                    return true;
                                                }
                                                return false;
                                            }),
                             rooms_.end());
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
        }
    }
    closeNativeSocket(sock);
}

// ============================================================================
// NetMultiplayerTransport::Impl
// ============================================================================

struct NetMultiplayerTransport::Impl {
    struct PeerConn {
        NativeSocket sock = kInvalidSocket;
        PlayerId playerId = PlayerId::invalid();
        bool welcomed = false;
        std::vector<std::uint8_t> recvBuf;
        std::vector<std::uint8_t> sendBuf;
        std::uint64_t lastReceiveMs = 0;
    };

    mutable std::mutex mutex;
    LobbyState lobby;
    std::string statusMessage;
    std::string disconnectReason;

    std::atomic<bool> stopFlag{false};
    std::thread ioThread;

    NativeSocket listenSock = kInvalidSocket;
    NativeSocket beaconSock = kInvalidSocket;
    NativeSocket clientSock = kInvalidSocket;
    std::uint16_t discoveryPort = kDefaultLanDiscoveryPort;

    std::vector<PeerConn> peers;
    std::vector<std::uint8_t> clientRecvBuf;
    std::vector<std::uint8_t> clientSendBuf;

    std::vector<GameCommand> incomingCommands;
    std::vector<StateSnapshotEnvelope> incomingSnapshots;
    std::vector<CommandRejection> incomingRejections;
    std::vector<PlayerId> pendingSyncRequests;
    StateSnapshotEnvelope latestCachedSnapshot;
    std::string latestCachedMapJson;
    std::uint64_t latestCachedMapVersion = 0;
    std::string contentHash;
    StartRunPayload pendingStartRun;
    std::uint64_t nextSeq = 0;
    std::uint32_t nextClientId = 2;
    std::unordered_map<std::uint32_t,std::string> tickets;
    std::string issueTicket() {
        std::random_device source;
        std::string ticket;
        for (int i = 0; i < 6; ++i) {
            const auto value = source();
            for (int shift = 0; shift < 32; shift += 4)
                ticket += "0123456789abcdef"[(value >> shift) & 15];
        }
        return ticket;
    }
    std::unordered_map<std::uint64_t, std::uint64_t> checksumByTick;

    int connectedCountLocked() const {
        int c = 0;
        for (const auto& m : lobby.members) {
            if (m.connected) ++c;
        }
        return c;
    }

    bool allConnectedReadyLocked() const {
        int c = 0;
        for (const auto& m : lobby.members) {
            if (!m.connected) continue;
            ++c;
            if (!m.ready) return false;
        }
        return c >= 2;
    }

    CoopMemberSlot* findMemberLocked(PlayerId pid) {
        for (auto& m : lobby.members) {
            if (m.playerId == pid) return &m;
        }
        return nullptr;
    }

    void broadcastToPeersLocked(const std::string& json) {
        for (auto& peer : peers) {
            if (peer.welcomed && peer.sock != kInvalidSocket) {
                appendFrame(peer.sendBuf, json);
                flushSendBuffer(peer.sock, peer.sendBuf);
            }
        }
    }

    bool sendToPeerLocked(PlayerId targetPid, const std::string& json) {
        for (auto& peer : peers) {
            if (peer.welcomed && peer.sock != kInvalidSocket && peer.playerId == targetPid) {
                appendFrame(peer.sendBuf, json);
                flushSendBuffer(peer.sock, peer.sendBuf);
                return true;
            }
        }
        return false;
    }

    void broadcastLobbyLocked() {
        lobby.lobbyVersion += 1;
        const std::string msg = buildLobbyStateJson(lobby);
        broadcastToPeersLocked(msg);
    }

    void sendLanBeaconLocked() {
        if (beaconSock == kInvalidSocket || discoveryPort == 0 || lobby.phase != LobbyPhase::WaitingRoom) return;
        const std::string payload = buildLanBeaconJson(lobby);

        // Broadcast on all interface directed broadcasts, global broadcast, and loopback.
        for (const auto& bip : NetUtils::getLocalBroadcastAddresses()) {
            sockaddr_in dst{};
            dst.sin_family = AF_INET;
            dst.sin_port = htons(discoveryPort);
            if (inet_pton(AF_INET, bip.c_str(), &dst.sin_addr) == 1) {
                sendto(beaconSock, payload.data(), static_cast<int>(payload.size()), 0,
                       reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
            }
        }
    }

    void closeAllSocketsLocked() {
        if (listenSock != kInvalidSocket) {
            closeNativeSocket(listenSock);
            listenSock = kInvalidSocket;
        }
        if (beaconSock != kInvalidSocket) {
            closeNativeSocket(beaconSock);
            beaconSock = kInvalidSocket;
        }
        if (clientSock != kInvalidSocket) {
            closeNativeSocket(clientSock);
            clientSock = kInvalidSocket;
        }
        for (auto& p : peers) {
            if (p.sock != kInvalidSocket) {
                closeNativeSocket(p.sock);
                p.sock = kInvalidSocket;
            }
        }
        peers.clear();
        clientRecvBuf.clear();
        clientSendBuf.clear();
    }
};

NetMultiplayerTransport::NetMultiplayerTransport() : impl_(std::make_unique<Impl>()) {}

NetMultiplayerTransport::~NetMultiplayerTransport() {
    shutdown();
}

void NetMultiplayerTransport::shutdown() {
    resume_ = {};
    impl_->stopFlag.store(true);
    if (impl_->ioThread.joinable()) {
        impl_->ioThread.join();
    }
    {
        std::lock_guard<std::mutex> lk(impl_->mutex);
        impl_->closeAllSocketsLocked();
        impl_->tickets.clear();
        impl_->lobby = LobbyState{};
        impl_->incomingCommands.clear();
        impl_->incomingSnapshots.clear();
        impl_->incomingRejections.clear();
        impl_->pendingSyncRequests.clear();
        impl_->latestCachedSnapshot = StateSnapshotEnvelope{};
        impl_->latestCachedMapJson.clear();
        impl_->latestCachedMapVersion = 0;
        impl_->contentHash.clear();
        impl_->pendingStartRun = StartRunPayload{};
        impl_->checksumByTick.clear();
    }
    connected_.store(false);
    cloudRelay_.store(false);
    mode_.store(SessionMode::SinglePlayer);
    boundPort_.store(0);
    checksumMismatch_.store(false);
}

bool NetMultiplayerTransport::startHost(const std::string& hostName,
                                        const std::string& roomName,
                                        std::uint16_t tcpPort,
                                        std::uint64_t seed,
                                        std::uint16_t lanDiscoveryPort,
                                        std::string* outError) {
    shutdown();
    if (!NetUtils::ensureSocketsInitialized()) {
        if (outError) *outError = "网络组件初始化失败";
        return false;
    }

    NativeSocket listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listenSock == kInvalidSocket) {
        if (outError) *outError = "创建监听套接字失败";
        return false;
    }
    int reuse = 1;
    setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(tcpPort);
    if (bind(listenSock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0 ||
        listen(listenSock, 8) != 0) {
        closeNativeSocket(listenSock);
        if (outError) *outError = "端口 " + std::to_string(tcpPort) + " 被占用或无法绑定";
        return false;
    }
    setNonBlocking(listenSock);

    // Retrieve actual bound port (supports tcpPort == 0 in automated tests)
    sockaddr_in boundAddr{};
#ifdef _WIN32
    int boundLen = sizeof(boundAddr);
#else
    socklen_t boundLen = sizeof(boundAddr);
#endif
    std::uint16_t actualPort = tcpPort;
    if (getsockname(listenSock, reinterpret_cast<sockaddr*>(&boundAddr), &boundLen) == 0) {
        actualPort = ntohs(boundAddr.sin_port);
    }

    NativeSocket beaconSock = kInvalidSocket;
    if (lanDiscoveryPort != 0) {
        beaconSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (beaconSock != kInvalidSocket) {
            int bcast = 1;
            setsockopt(beaconSock, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&bcast), sizeof(bcast));
        }
    }

    {
        std::lock_guard<std::mutex> lk(impl_->mutex);
        impl_->listenSock = listenSock;
        impl_->beaconSock = beaconSock;
        impl_->discoveryPort = lanDiscoveryPort;
        impl_->nextSeq = 0;
        impl_->nextClientId = 2;
        impl_->incomingCommands.clear();
        impl_->incomingSnapshots.clear();
        impl_->incomingRejections.clear();
        impl_->pendingSyncRequests.clear();
        impl_->latestCachedSnapshot = StateSnapshotEnvelope{};
        impl_->latestCachedMapJson.clear();
        impl_->latestCachedMapVersion = 0;
        impl_->contentHash = localContentFingerprint();
        impl_->disconnectReason.clear();
        impl_->statusMessage = "已创建房间，等待队友连接...";
        impl_->lobby = LobbyState{};
        impl_->lobby.roomName = roomName.empty() ? (hostName + " 的房间") : roomName;
        impl_->lobby.phase = LobbyPhase::WaitingRoom;
        impl_->lobby.seed = seed;
        impl_->lobby.lobbyVersion = 1;
        impl_->lobby.port = actualPort;

        CoopMemberSlot host;
        host.playerId = PlayerId(1);
        host.displayName = hostName.empty() ? "房主" : hostName;
        host.heroClass = CharacterClass::Ironclad;
        host.connected = true;
        host.ready = false;
        impl_->lobby.members.push_back(std::move(host));
        impl_->sendLanBeaconLocked();
    }

    localPlayerIdVal_.store(1);
    mode_.store(SessionMode::CoopHost);
    boundPort_.store(actualPort);
    connected_.store(true);
    impl_->stopFlag.store(false);

    impl_->ioThread = std::thread([this]() {
        std::uint64_t lastBeaconMs = NetUtils::nowMs();
        while (!impl_->stopFlag.load()) {
            const std::uint64_t now = NetUtils::nowMs();
            {
                std::lock_guard<std::mutex> lk(impl_->mutex);
                if (now >= lastBeaconMs + 800) {
                    impl_->sendLanBeaconLocked();
                    lastBeaconMs = now;
                }

                // Accept pending TCP connections
                for (;;) {
                    sockaddr_in cliAddr{};
#ifdef _WIN32
                    int cliLen = sizeof(cliAddr);
#else
                    socklen_t cliLen = sizeof(cliAddr);
#endif
                    NativeSocket cs = accept(impl_->listenSock, reinterpret_cast<sockaddr*>(&cliAddr), &cliLen);
                    if (cs == kInvalidSocket) break;
                    setNonBlocking(cs);
                    setTcpNoDelay(cs);
                    Impl::PeerConn pc;
                    pc.sock = cs;
                    pc.lastReceiveMs = now;
                    impl_->peers.push_back(std::move(pc));
                }

                bool lobbyDirty = false;
                for (auto it = impl_->peers.begin(); it != impl_->peers.end();) {
                    bool alive = true;
                    // Clients ping every five seconds. A cable pull does not
                    // necessarily produce EOF, so expire a silent session too.
                    if (now > it->lastReceiveMs + (it->welcomed ? 25000 : 5000)) {
                        alive = false;
                    }
                    if (alive && !drainRecvBuffer(it->sock, it->recvBuf)) {
                        alive = false;
                    }
                    while (alive) {
                        std::string frame;
                        bool fatal = false;
                        if (!tryPopFrame(it->recvBuf, frame, fatal)) {
                            if (fatal) alive = false;
                            break;
                        }
                        rapidjson::Document doc;
                        doc.Parse(frame.c_str());
                        if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("type") || !doc["type"].IsString()) {
                            continue;
                        }
                        const std::string mtype = doc["type"].GetString();
                        if (it->welcomed || mtype == "hello") it->lastReceiveMs = now;
                        if (mtype == "probe_room" && !it->welcomed) {
                            const std::string info = buildRoomInfoJson(impl_->lobby);
                            appendFrame(it->sendBuf, info);
                            flushSendBuffer(it->sock, it->sendBuf);
                            alive = false;
                            break;
                        } else if (mtype == "hello" && !it->welcomed) {
                            const std::string reqName = (doc.HasMember("name") && doc["name"].IsString())
                                                            ? doc["name"].GetString()
                                                            : "玩家";
                            std::string rejectReason;
                            const int cliProto = (doc.HasMember("protocolVersion") && doc["protocolVersion"].IsInt())
                                                     ? doc["protocolVersion"].GetInt()
                                                     : 0;
                            const std::string cliHash = (doc.HasMember("contentHash") && doc["contentHash"].IsString())
                                                            ? doc["contentHash"].GetString()
                                                            : "";
                            CoopMemberSlot* returning = nullptr;
                            const bool resume = doc.HasMember("resumeTicket");
                            if (resume && doc["resumeTicket"].IsString() && doc.HasMember("resumeId") &&
                                doc["resumeId"].IsUint() && impl_->lobby.phase == LobbyPhase::InGame) {
                                const auto id = doc["resumeId"].GetUint();
                                const auto ticket = impl_->tickets.find(id);
                                auto* member = impl_->findMemberLocked(PlayerId(id));
                                if (member && !member->connected && ticket != impl_->tickets.end() &&
                                    ticket->second == doc["resumeTicket"].GetString()) returning = member;
                            }
                            if (resume && (!returning || cliHash != impl_->contentHash)) {
                                rejectReason = "原席位无法恢复，请确认房主仍在线并稍后重试";
                            } else if (cliProto != kMultiplayerProtocolVersion) {
                                rejectReason = "联机协议版本不匹配，请双方更新至最新版本";
                            } else if (!impl_->contentHash.empty() && !cliHash.empty() && cliHash != impl_->contentHash) {
                                rejectReason = "游戏内容数据版本不一致，请确认卡牌/怪物/遗物配置相同";
                            } else if (!returning && impl_->lobby.phase != LobbyPhase::WaitingRoom) {
                                rejectReason = "游戏已开始，无法加入";
                            } else if (impl_->connectedCountLocked() >= kMaxCoopPlayers) {
                                rejectReason = "房间已满 (4/4)";
                            }
                            rapidjson::StringBuffer sb;
                            rapidjson::Writer<rapidjson::StringBuffer> w(sb);
                            w.StartObject();
                            w.Key("type"); w.String("welcome");
                            if (!rejectReason.empty()) {
                                w.Key("ok"); w.Bool(false);
                                w.Key("reason"); w.String(rejectReason.c_str());
                                w.EndObject();
                                appendFrame(it->sendBuf, sb.GetString());
                                flushSendBuffer(it->sock, it->sendBuf);
                                alive = false;
                                break;
                            }
                            const PlayerId assignedId = returning ? returning->playerId : PlayerId(impl_->nextClientId++);
                            if (returning) {
                                returning->connected = true;
                            } else {
                                CoopMemberSlot slot;
                                slot.playerId = assignedId;
                                slot.displayName = reqName.empty() ? ("玩家" + std::to_string(assignedId.value())) : reqName;
                                slot.heroClass = static_cast<CharacterClass>((assignedId.value() - 1) % 4);
                                slot.connected = true;
                                slot.ready = false;
                                impl_->lobby.members.push_back(slot);
                                impl_->tickets.emplace(assignedId.value(), impl_->issueTicket());
                            }
                            w.Key("resumeTicket"); w.String(impl_->tickets.at(assignedId.value()).c_str());
                            it->playerId = assignedId;
                            it->welcomed = true;

                            w.Key("ok"); w.Bool(true);
                            w.Key("playerId"); w.Uint(assignedId.value());
                            w.Key("lobby"); writeLobbyObject(w, impl_->lobby);
                            w.EndObject();
                            appendFrame(it->sendBuf, sb.GetString());
                            lobbyDirty = true;
                        } else if (it->welcomed && mtype == "select_hero") {
                            if (impl_->lobby.phase == LobbyPhase::CharacterSelect && doc.HasMember("hero") && doc["hero"].IsInt()) {
                                if (CoopMemberSlot* m = impl_->findMemberLocked(it->playerId)) {
                                    if (!m->ready) {
                                        m->heroClass = static_cast<CharacterClass>(std::clamp(doc["hero"].GetInt(), 0, 3));
                                        lobbyDirty = true;
                                    }
                                }
                            }
                        } else if (it->welcomed && mtype == "set_ready") {
                            if (impl_->lobby.phase == LobbyPhase::CharacterSelect && doc.HasMember("ready") && doc["ready"].IsBool()) {
                                if (CoopMemberSlot* m = impl_->findMemberLocked(it->playerId)) {
                                    m->ready = doc["ready"].GetBool();
                                    lobbyDirty = true;
                                }
                            }
                        } else if (it->welcomed && (mtype == "cmd_request" || mtype == "game_cmd")) {
                            if (impl_->lobby.phase == LobbyPhase::InGame && doc.HasMember("cmd") && doc["cmd"].IsString()) {
                                GameCommand cmd;
                                if (deserializeCommandFromJson(doc["cmd"].GetString(), cmd)) {
                                    cmd.actorId = it->playerId; // authenticated sender identity
                                    cmd.sequence = ++impl_->nextSeq;
                                    impl_->incomingCommands.push_back(std::move(cmd));
                                }
                            }
                        } else if (it->welcomed && mtype == "sync_request") {
                            if (impl_->lobby.phase == LobbyPhase::InGame) {
                                if (impl_->latestCachedSnapshot.stateVersion > 0) {
                                    StateSnapshotEnvelope reply = impl_->latestCachedSnapshot;
                                    reply.visualEvents.clear();
                                    if (reply.mapJson.empty() && !impl_->latestCachedMapJson.empty()) {
                                        reply.mapJson = impl_->latestCachedMapJson;
                                    }
                                    const std::string msg = buildStateSnapshotFrameJson(reply, it->playerId);
                                    appendFrame(it->sendBuf, msg);
                                } else {
                                    impl_->pendingSyncRequests.push_back(it->playerId);
                                }
                            }
                        } else if (mtype == "ping") {
                            rapidjson::StringBuffer sb;
                            rapidjson::Writer<rapidjson::StringBuffer> w(sb);
                            w.StartObject();
                            w.Key("type"); w.String("pong");
                            if (doc.HasMember("ts") && doc["ts"].IsUint64()) {
                                w.Key("ts"); w.Uint64(doc["ts"].GetUint64());
                            }
                            w.EndObject();
                            appendFrame(it->sendBuf, sb.GetString());
                        } else if (it->welcomed && mtype == "checksum") {
                            if (doc.HasMember("tick") && doc["tick"].IsUint64() &&
                                doc.HasMember("value") && doc["value"].IsUint64()) {
                                const std::uint64_t tick = doc["tick"].GetUint64();
                                const std::uint64_t val = doc["value"].GetUint64();
                                auto found = impl_->checksumByTick.find(tick);
                                if (found == impl_->checksumByTick.end()) {
                                    impl_->checksumByTick[tick] = val;
                                } else if (found->second != val) {
                                    checksumMismatch_.store(true);
                                }
                            }
                        }
                    }

                    if (alive && !flushSendBuffer(it->sock, it->sendBuf)) {
                        alive = false;
                    }

                    if (!alive) {
                        if (it->welcomed) {
                            if (impl_->lobby.phase == LobbyPhase::InGame) {
                                if (CoopMemberSlot* m = impl_->findMemberLocked(it->playerId)) {
                                    m->connected = false;
                                }
                            } else {
                                impl_->tickets.erase(it->playerId.value());
                                impl_->lobby.members.erase(
                                    std::remove_if(impl_->lobby.members.begin(), impl_->lobby.members.end(),
                                                   [pid = it->playerId](const CoopMemberSlot& m) {
                                                       return m.playerId == pid;
                                                   }),
                                    impl_->lobby.members.end());
                            }
                            lobbyDirty = true;
                        }
                        closeNativeSocket(it->sock);
                        it = impl_->peers.erase(it);
                    } else {
                        ++it;
                    }
                }

                if (lobbyDirty) {
                    impl_->broadcastLobbyLocked();
                }
            }

            // Event-driven 10ms wait on listenSock + peer sockets
            fd_set readSet;
            FD_ZERO(&readSet);
            int maxFd = -1;
            int fdCount = 0;
            {
                std::lock_guard<std::mutex> lk(impl_->mutex);
                if (impl_->listenSock != kInvalidSocket) {
                    FD_SET(impl_->listenSock, &readSet);
#ifndef _WIN32
                    if (impl_->listenSock > maxFd) maxFd = impl_->listenSock;
#else
                    maxFd = 0;
#endif
                    ++fdCount;
                }
                for (const auto& p : impl_->peers) {
                    if (p.sock != kInvalidSocket && fdCount < 60) {
                        FD_SET(p.sock, &readSet);
#ifndef _WIN32
                        if (p.sock > maxFd) maxFd = p.sock;
#else
                        maxFd = 0;
#endif
                        ++fdCount;
                    }
                }
            }
            if (fdCount > 0) {
                timeval tv{};
                tv.tv_sec = 0;
                tv.tv_usec = 10000;
                select(maxFd + 1, &readSet, nullptr, nullptr, &tv);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
    });
    return true;
}

void NetMultiplayerTransport::startClientIoLoop() {
    impl_->ioThread = std::thread([this]() {
        std::uint64_t lastPingMs = NetUtils::nowMs();
        std::uint64_t lastRecvMs = NetUtils::nowMs();
        while (!impl_->stopFlag.load()) {
            bool alive = true;
            NativeSocket waitSock = kInvalidSocket;
            const std::uint64_t now = NetUtils::nowMs();
            {
                std::lock_guard<std::mutex> lk(impl_->mutex);
                if (impl_->clientSock == kInvalidSocket) {
                    alive = false;
                } else {
                    waitSock = impl_->clientSock;
                    if (now >= lastPingMs + 5000) {
                        rapidjson::StringBuffer sb;
                        rapidjson::Writer<rapidjson::StringBuffer> w(sb);
                        w.StartObject();
                        w.Key("type"); w.String("ping");
                        w.Key("ts"); w.Uint64(now);
                        w.EndObject();
                        appendFrame(impl_->clientSendBuf, sb.GetString());
                        lastPingMs = now;
                    }
                    if (!flushSendBuffer(impl_->clientSock, impl_->clientSendBuf)) {
                        alive = false;
                    }
                    bool connOk = true;
                    const std::size_t beforeRecv = impl_->clientRecvBuf.size();
                    if (alive) {
                        connOk = drainRecvBuffer(impl_->clientSock, impl_->clientRecvBuf);
                        if (impl_->clientRecvBuf.size() > beforeRecv) {
                            lastRecvMs = now;
                        }
                    }
                    while (alive) {
                        std::string frame;
                        bool fatal = false;
                        if (!tryPopFrame(impl_->clientRecvBuf, frame, fatal)) {
                            if (fatal) alive = false;
                            break;
                        }
                        lastRecvMs = now;
                        rapidjson::Document doc;
                        doc.Parse(frame.c_str());
                        if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("type") || !doc["type"].IsString()) {
                            continue;
                        }
                        const std::string mtype = doc["type"].GetString();
                        if (mtype == "lobby_state" && doc.HasMember("lobby")) {
                            readLobbyObject(doc["lobby"], impl_->lobby);
                        } else if (mtype == "start_run") {
                            StartRunPayload sp;
                            sp.valid = true;
                            if (doc.HasMember("seed") && doc["seed"].IsUint64()) sp.seed = doc["seed"].GetUint64();
                            if (doc.HasMember("members")) readMembersArray(doc["members"], sp.members);
                            impl_->lobby.seed = sp.seed;
                            impl_->lobby.members = sp.members;
                            impl_->lobby.phase = LobbyPhase::InGame;
                            impl_->pendingStartRun = std::move(sp);
                        } else if ((mtype == "cmd_request" || mtype == "game_cmd") &&
                                   doc.HasMember("cmd") && doc["cmd"].IsString()) {
                            GameCommand cmd;
                            if (deserializeCommandFromJson(doc["cmd"].GetString(), cmd)) {
                                if (doc.HasMember("actorId") && doc["actorId"].IsUint()) {
                                    cmd.actorId = PlayerId(doc["actorId"].GetUint());
                                }
                                if (mode_.load() == SessionMode::CoopHost) {
                                    cmd.sequence = ++impl_->nextSeq;
                                }
                                impl_->incomingCommands.push_back(std::move(cmd));
                            }
                        } else if (mtype == "state_snapshot" && doc.HasMember("snapshot") && doc["snapshot"].IsString()) {
                            StateSnapshotEnvelope env;
                            if (deserializeSnapshotEnvelopeFromJson(doc["snapshot"].GetString(), env)) {
                                impl_->incomingSnapshots.push_back(std::move(env));
                            }
                        } else if (mtype == "cmd_rejected") {
                            CommandRejection rej;
                            if (doc.HasMember("clientReqId") && doc["clientReqId"].IsUint64()) {
                                rej.clientReqId = doc["clientReqId"].GetUint64();
                            }
                            if (doc.HasMember("actorId") && doc["actorId"].IsUint()) {
                                rej.actorId = PlayerId(doc["actorId"].GetUint());
                            }
                            if (doc.HasMember("reason") && doc["reason"].IsString()) {
                                rej.reason = doc["reason"].GetString();
                            }
                            if (doc.HasMember("currentStateVersion") && doc["currentStateVersion"].IsUint64()) {
                                rej.currentStateVersion = doc["currentStateVersion"].GetUint64();
                            }
                            impl_->incomingRejections.push_back(std::move(rej));
                        } else if (mtype == "sync_request") {
                            if (mode_.load() == SessionMode::CoopHost &&
                                doc.HasMember("actorId") && doc["actorId"].IsUint()) {
                                impl_->pendingSyncRequests.push_back(PlayerId(doc["actorId"].GetUint()));
                            }
                        } else if (mtype == "room_closed") {
                            if (doc.HasMember("reason") && doc["reason"].IsString()) {
                                impl_->disconnectReason = doc["reason"].GetString();
                            } else {
                                impl_->disconnectReason = "房间已关闭";
                            }
                            alive = false;
                            break;
                        } else if (mtype == "checksum_mismatch") {
                            checksumMismatch_.store(true);
                        } else if (mtype == "pong") {
                            // keepalive acknowledged
                        }
                    }
                    if (!connOk) {
                        alive = false;
                    } else if (now > lastRecvMs + 25000) {
                        impl_->disconnectReason = "连接超时，未收到心跳响应";
                        alive = false;
                    }
                }
                if (!alive) {
                    closeNativeSocket(impl_->clientSock);
                    impl_->clientSock = kInvalidSocket;
                    if (!impl_->stopFlag.load() && impl_->disconnectReason.empty()) {
                        impl_->disconnectReason = cloudRelay_.load()
                                                      ? "与云服务器的连接已断开"
                                                      : "与房主的连接已断开";
                    }
                    connected_.store(false);
                    break;
                }
            }
            if (waitSock != kInvalidSocket) {
                fd_set readSet;
                FD_ZERO(&readSet);
                FD_SET(waitSock, &readSet);
#ifndef _WIN32
                const int nfds = static_cast<int>(waitSock) + 1;
#else
                const int nfds = 1;
#endif
                timeval tv{};
                tv.tv_sec = 0;
                tv.tv_usec = 10000;
                select(nfds, &readSet, nullptr, nullptr, &tv);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
    });
}

bool NetMultiplayerTransport::connectToHost(const std::string& hostIp,
                                            std::uint16_t tcpPort,
                                            const std::string& playerName,
                                            std::string* outError) {
    resume_ = {};
    return connectGuest(hostIp, tcpPort, {}, playerName, nullptr, outError);
}

bool NetMultiplayerTransport::createCloudRoom(const std::string& serverHost,
                                              std::uint16_t serverPort,
                                              const std::string& hostName,
                                              const std::string& roomName,
                                              std::uint64_t seed,
                                              bool isPublic,
                                              std::string* outError) {
    shutdown();
    if (!NetUtils::ensureSocketsInitialized()) {
        if (outError) *outError = "网络组件初始化失败";
        return false;
    }

    NativeSocket sock = openTcpConnectionBlocking(serverHost, serverPort, 4000, outError);
    if (sock == kInvalidSocket) {
        return false;
    }

    {
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> w(sb);
        w.StartObject();
        w.Key("type"); w.String("create_room");
        const std::string nm = hostName.empty() ? "房主" : hostName;
        const std::string rn = roomName.empty() ? (nm + " 的尖塔房间") : roomName;
        w.Key("name"); w.String(nm.c_str());
        w.Key("roomName"); w.String(rn.c_str());
        w.Key("seed"); w.Uint64(seed);
        w.Key("isPublic"); w.Bool(isPublic);
        w.Key("protocolVersion"); w.Int(kMultiplayerProtocolVersion);
        const std::string hash = localContentFingerprint();
        w.Key("contentHash"); w.String(hash.c_str());
        w.EndObject();
        if (!sendAllBlocking(sock, sb.GetString(), 2500)) {
            closeNativeSocket(sock);
            if (outError) *outError = "发送创建云端房间请求失败";
            return false;
        }
    }

    std::vector<std::uint8_t> recvBuf;
    std::string welcomeJson;
    if (!recvOneFrameBlocking(sock, recvBuf, welcomeJson, 4000)) {
        closeNativeSocket(sock);
        if (outError) *outError = "等待云服务器响应超时";
        return false;
    }

    rapidjson::Document wdoc;
    wdoc.Parse(welcomeJson.c_str());
    if (wdoc.HasParseError() || !wdoc.IsObject() || !wdoc.HasMember("type") ||
        !wdoc["type"].IsString() || std::strcmp(wdoc["type"].GetString(), "welcome") != 0) {
        closeNativeSocket(sock);
        if (outError) *outError = "云服务器握手格式无效";
        return false;
    }
    if (!wdoc.HasMember("ok") || !wdoc["ok"].IsBool() || !wdoc["ok"].GetBool()) {
        const std::string reason = (wdoc.HasMember("reason") && wdoc["reason"].IsString())
                                       ? wdoc["reason"].GetString()
                                       : "创建云端房间失败";
        closeNativeSocket(sock);
        if (outError) *outError = reason;
        return false;
    }

    const std::uint32_t myId = wdoc.HasMember("playerId") && wdoc["playerId"].IsUint()
                                   ? wdoc["playerId"].GetUint()
                                   : 1u;
    {
        std::lock_guard<std::mutex> lk(impl_->mutex);
        impl_->clientSock = sock;
        impl_->clientRecvBuf = std::move(recvBuf);
        impl_->clientSendBuf.clear();
        impl_->disconnectReason.clear();
        impl_->lobby = LobbyState{};
        if (wdoc.HasMember("lobby")) {
            readLobbyObject(wdoc["lobby"], impl_->lobby);
        }
        if (wdoc.HasMember("roomCode") && wdoc["roomCode"].IsString()) {
            impl_->lobby.roomCode = wdoc["roomCode"].GetString();
        }
        impl_->statusMessage = "已创建云端房间 " + impl_->lobby.roomCode + "，等待队友加入...";
    }

    localPlayerIdVal_.store(myId);
    cloudRelay_.store(true);
    mode_.store(SessionMode::CoopHost);
    boundPort_.store(serverPort);
    connected_.store(true);
    impl_->stopFlag.store(false);

    startClientIoLoop();
    return true;
}

bool NetMultiplayerTransport::joinCloudRoom(const std::string& serverHost,
                                            std::uint16_t serverPort,
                                            const std::string& roomCode,
                                            const std::string& playerName,
                                            std::string* outError) {
    resume_ = {};
    if (roomCode.empty()) {
        if (outError) *outError = "请输入房间号";
        return false;
    }
    return connectGuest(serverHost, serverPort, roomCode, playerName, nullptr, outError);
}

void NetMultiplayerTransport::suspendGuest() {
    if (mode() != SessionMode::CoopClient) return;
    const auto saved = resume_;
    shutdown();
    resume_ = saved;
}

bool NetMultiplayerTransport::reconnect(std::string* outError) {
    if (!canReconnect()) return false;
    const auto saved = resume_;
    if (!connectGuest(saved.host, saved.port, saved.room, {}, &saved, outError)) {
        resume_ = saved;
        return false;
    }
    requestStateSync(0);
    return true;
}

bool NetMultiplayerTransport::connectGuest(const std::string& serverHost, std::uint16_t serverPort,
                                          const std::string& roomCode, const std::string& playerName,
                                          const ResumeInfo* resume, std::string* outError) {
    shutdown();
    const bool cloud = !roomCode.empty();
    const std::string normCode = normalizeRoomCode(roomCode);
    if (cloud && normCode.empty()) {
        if (outError) *outError = "请输入 6 位房间号";
        return false;
    }
    if (!NetUtils::ensureSocketsInitialized()) {
        if (outError) *outError = "网络组件初始化失败";
        return false;
    }

    NativeSocket sock = openTcpConnectionBlocking(serverHost, serverPort, 4000, outError);
    if (sock == kInvalidSocket) {
        return false;
    }

    {
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> w(sb);
        w.StartObject();
        w.Key("type"); w.String(cloud ? "join_room" : "hello");
        if (cloud) { w.Key("roomCode"); w.String(normCode.c_str()); }
        if (resume) {
            w.Key("resumeId"); w.Uint(resume->player);
            w.Key("resumeTicket"); w.String(resume->ticket.c_str());
        }
        const std::string nm = playerName.empty() ? "联机玩家" : playerName;
        w.Key("name"); w.String(nm.c_str());
        w.Key("protocolVersion"); w.Int(kMultiplayerProtocolVersion);
        const std::string hash = localContentFingerprint();
        w.Key("contentHash"); w.String(hash.c_str());
        w.EndObject();
        if (!sendAllBlocking(sock, sb.GetString(), 2500)) {
            closeNativeSocket(sock);
            if (outError) *outError = "发送加入房间请求失败";
            return false;
        }
    }

    std::vector<std::uint8_t> recvBuf;
    std::string welcomeJson;
    if (!recvOneFrameBlocking(sock, recvBuf, welcomeJson, 4000)) {
        closeNativeSocket(sock);
        if (outError) *outError = "等待服务器响应超时";
        return false;
    }

    rapidjson::Document wdoc;
    wdoc.Parse(welcomeJson.c_str());
    if (wdoc.HasParseError() || !wdoc.IsObject() || !wdoc.HasMember("type") ||
        !wdoc["type"].IsString() || std::strcmp(wdoc["type"].GetString(), "welcome") != 0) {
        closeNativeSocket(sock);
        if (outError) *outError = "服务器握手格式无效";
        return false;
    }
    if (!wdoc.HasMember("ok") || !wdoc["ok"].IsBool() || !wdoc["ok"].GetBool()) {
        const std::string reason = (wdoc.HasMember("reason") && wdoc["reason"].IsString())
                                       ? wdoc["reason"].GetString()
                                       : "加入房间失败";
        closeNativeSocket(sock);
        if (outError) *outError = reason;
        return false;
    }

    const std::uint32_t myId = wdoc.HasMember("playerId") && wdoc["playerId"].IsUint()
                                   ? wdoc["playerId"].GetUint()
                                   : 2u;
    if (resume && (resume->player != myId || !wdoc.HasMember("lobby") ||
                   !wdoc["lobby"].IsObject() || !wdoc["lobby"].HasMember("phase") ||
                   !wdoc["lobby"]["phase"].IsInt() ||
                   wdoc["lobby"]["phase"].GetInt() != static_cast<int>(LobbyPhase::InGame))) {
        closeNativeSocket(sock);
        if (outError) *outError = "重连席位无效";
        return false;
    }
    resume_ = {serverHost, normCode,
               wdoc.HasMember("resumeTicket") && wdoc["resumeTicket"].IsString()
                   ? wdoc["resumeTicket"].GetString() : "", serverPort, myId};
    {
        std::lock_guard<std::mutex> lk(impl_->mutex);
        impl_->clientSock = sock;
        impl_->clientRecvBuf = std::move(recvBuf);
        impl_->clientSendBuf.clear();
        impl_->disconnectReason.clear();
        impl_->lobby = LobbyState{};
        if (wdoc.HasMember("lobby")) {
            readLobbyObject(wdoc["lobby"], impl_->lobby);
        }
        if (wdoc.HasMember("roomCode") && wdoc["roomCode"].IsString()) {
            impl_->lobby.roomCode = wdoc["roomCode"].GetString();
        }
        impl_->statusMessage = resume ? "已恢复连接" : "已加入房间 " + impl_->lobby.roomCode + "，等待房主进入游戏...";
    }

    localPlayerIdVal_.store(myId);
    cloudRelay_.store(cloud);
    mode_.store(SessionMode::CoopClient);
    boundPort_.store(serverPort);
    connected_.store(true);
    impl_->stopFlag.store(false);

    startClientIoLoop();
    return true;
}

bool NetMultiplayerTransport::sendCommand(const GameCommand& cmd) {
    if (!connected_.load()) return false;
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (mode_.load() == SessionMode::CoopHost) {
        // Host executes commands authoritatively on its next poll tick (both LAN and Cloud Relay)
        GameCommand seqCmd = cmd;
        seqCmd.actorId = PlayerId(localPlayerIdVal_.load());
        seqCmd.sequence = ++impl_->nextSeq;
        impl_->incomingCommands.push_back(std::move(seqCmd));
        return true;
    }
    if (mode_.load() == SessionMode::CoopClient && impl_->clientSock != kInvalidSocket) {
        GameCommand outCmd = cmd;
        outCmd.actorId = PlayerId(localPlayerIdVal_.load());
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> w(sb);
        w.StartObject();
        w.Key("type"); w.String("cmd_request");
        const std::string cjson = serializeCommandToJson(outCmd);
        w.Key("cmd"); w.String(cjson.c_str());
        w.EndObject();
        appendFrame(impl_->clientSendBuf, sb.GetString());
        flushSendBuffer(impl_->clientSock, impl_->clientSendBuf);
        return true;
    }
    return false;
}

std::vector<GameCommand> NetMultiplayerTransport::pollIncomingCommands() {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    std::vector<GameCommand> out;
    out.swap(impl_->incomingCommands);
    return out;
}

bool NetMultiplayerTransport::broadcastStateSnapshot(const StateSnapshotEnvelope& env) {
    if (!connected_.load() || mode_.load() != SessionMode::CoopHost) return false;
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (!env.mapJson.empty()) {
        impl_->latestCachedMapJson = env.mapJson;
        impl_->latestCachedMapVersion = env.mapVersion;
    }
    impl_->latestCachedSnapshot = env;
    impl_->latestCachedSnapshot.visualEvents.clear();

    const std::string frame = buildStateSnapshotFrameJson(env, PlayerId::invalid());
    if (cloudRelay_.load() && impl_->clientSock != kInvalidSocket) {
        appendFrame(impl_->clientSendBuf, frame);
        return flushSendBuffer(impl_->clientSock, impl_->clientSendBuf);
    }
    impl_->broadcastToPeersLocked(frame);
    return true;
}

bool NetMultiplayerTransport::sendStateSnapshotTo(PlayerId targetPid, const StateSnapshotEnvelope& env) {
    if (!connected_.load() || mode_.load() != SessionMode::CoopHost || !targetPid.isValid()) return false;
    std::lock_guard<std::mutex> lk(impl_->mutex);
    const std::string frame = buildStateSnapshotFrameJson(env, targetPid);
    if (cloudRelay_.load() && impl_->clientSock != kInvalidSocket) {
        appendFrame(impl_->clientSendBuf, frame);
        return flushSendBuffer(impl_->clientSock, impl_->clientSendBuf);
    }
    return impl_->sendToPeerLocked(targetPid, frame);
}

std::vector<StateSnapshotEnvelope> NetMultiplayerTransport::pollIncomingSnapshots() {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    std::vector<StateSnapshotEnvelope> out;
    out.swap(impl_->incomingSnapshots);
    return out;
}

bool NetMultiplayerTransport::sendCommandRejection(const CommandRejection& rej) {
    if (!connected_.load() || mode_.load() != SessionMode::CoopHost) return false;
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (rej.actorId == PlayerId(localPlayerIdVal_.load())) {
        impl_->incomingRejections.push_back(rej);
        return true;
    }
    const std::string frame = buildCmdRejectionJson(rej);
    if (cloudRelay_.load() && impl_->clientSock != kInvalidSocket) {
        appendFrame(impl_->clientSendBuf, frame);
        return flushSendBuffer(impl_->clientSock, impl_->clientSendBuf);
    }
    return impl_->sendToPeerLocked(rej.actorId, frame);
}

std::vector<CommandRejection> NetMultiplayerTransport::pollCommandRejections() {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    std::vector<CommandRejection> out;
    out.swap(impl_->incomingRejections);
    return out;
}

bool NetMultiplayerTransport::requestStateSync(std::uint64_t knownVersion) {
    if (!connected_.load() || mode_.load() != SessionMode::CoopClient) return false;
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (impl_->clientSock == kInvalidSocket) return false;
    rapidjson::StringBuffer sb;
    rapidjson::Writer<rapidjson::StringBuffer> w(sb);
    w.StartObject();
    w.Key("type"); w.String("sync_request");
    w.Key("knownVersion"); w.Uint64(knownVersion);
    w.EndObject();
    appendFrame(impl_->clientSendBuf, sb.GetString());
    return flushSendBuffer(impl_->clientSock, impl_->clientSendBuf);
}

std::vector<PlayerId> NetMultiplayerTransport::pollSyncRequests() {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    std::vector<PlayerId> out;
    out.swap(impl_->pendingSyncRequests);
    return out;
}

void NetMultiplayerTransport::sendStateChecksum(std::uint64_t tick, std::uint64_t checksum) {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (cloudRelay_.load() && impl_->clientSock != kInvalidSocket) {
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> w(sb);
        w.StartObject();
        w.Key("type"); w.String("checksum");
        w.Key("tick"); w.Uint64(tick);
        w.Key("value"); w.Uint64(checksum);
        w.EndObject();
        appendFrame(impl_->clientSendBuf, sb.GetString());
        return;
    }
    if (mode_.load() == SessionMode::CoopHost) {
        auto it = impl_->checksumByTick.find(tick);
        if (it == impl_->checksumByTick.end()) {
            impl_->checksumByTick[tick] = checksum;
        } else if (it->second != checksum) {
            checksumMismatch_.store(true);
        }
    } else if (mode_.load() == SessionMode::CoopClient && impl_->clientSock != kInvalidSocket) {
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> w(sb);
        w.StartObject();
        w.Key("type"); w.String("checksum");
        w.Key("tick"); w.Uint64(tick);
        w.Key("value"); w.Uint64(checksum);
        w.EndObject();
        appendFrame(impl_->clientSendBuf, sb.GetString());
    }
}

std::vector<CoopMemberSlot> NetMultiplayerTransport::connectedMembers() const {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return impl_->lobby.members;
}

bool NetMultiplayerTransport::canHostEnterCharacterSelect() const {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return mode_.load() == SessionMode::CoopHost &&
           impl_->lobby.phase == LobbyPhase::WaitingRoom &&
           impl_->connectedCountLocked() > 1;
}

bool NetMultiplayerTransport::hostEnterCharacterSelect() {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (mode_.load() != SessionMode::CoopHost ||
        impl_->lobby.phase != LobbyPhase::WaitingRoom ||
        impl_->connectedCountLocked() <= 1) {
        return false;
    }
    if (cloudRelay_.load() && impl_->clientSock != kInvalidSocket) {
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> w(sb);
        w.StartObject();
        w.Key("type"); w.String("host_enter_char_select");
        w.EndObject();
        appendFrame(impl_->clientSendBuf, sb.GetString());
        return true;
    }
    impl_->lobby.phase = LobbyPhase::CharacterSelect;
    for (auto& m : impl_->lobby.members) {
        m.ready = false;
    }
    impl_->statusMessage = "请所有玩家选择角色并点击确认。";
    impl_->broadcastLobbyLocked();
    return true;
}

bool NetMultiplayerTransport::hostReturnToWaitingRoom() {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (mode_.load() != SessionMode::CoopHost ||
        impl_->lobby.phase != LobbyPhase::CharacterSelect) {
        return false;
    }
    if (cloudRelay_.load() && impl_->clientSock != kInvalidSocket) {
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> w(sb);
        w.StartObject();
        w.Key("type"); w.String("host_return_waiting");
        w.EndObject();
        appendFrame(impl_->clientSendBuf, sb.GetString());
        return true;
    }
    impl_->lobby.phase = LobbyPhase::WaitingRoom;
    for (auto& m : impl_->lobby.members) {
        m.ready = false;
    }
    impl_->statusMessage = "已返回等待房间，可继续邀请队友。";
    impl_->broadcastLobbyLocked();
    return true;
}

void NetMultiplayerTransport::setSeed(std::uint64_t seed) {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (mode_.load() != SessionMode::CoopHost) return;
    if (cloudRelay_.load() && impl_->clientSock != kInvalidSocket) {
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> w(sb);
        w.StartObject();
        w.Key("type"); w.String("host_set_seed");
        w.Key("seed"); w.Uint64(seed);
        w.EndObject();
        appendFrame(impl_->clientSendBuf, sb.GetString());
        return;
    }
    impl_->lobby.seed = seed;
    impl_->broadcastLobbyLocked();
}

bool NetMultiplayerTransport::setLocalHero(CharacterClass cls) {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (impl_->lobby.phase != LobbyPhase::CharacterSelect) return false;
    const PlayerId me(localPlayerIdVal_.load());
    if (!cloudRelay_.load() && mode_.load() == SessionMode::CoopHost) {
        if (CoopMemberSlot* m = impl_->findMemberLocked(me)) {
            if (m->ready) return false;
            m->heroClass = cls;
            impl_->broadcastLobbyLocked();
            return true;
        }
        return false;
    }
    if (impl_->clientSock != kInvalidSocket) {
        if (CoopMemberSlot* m = impl_->findMemberLocked(me)) {
            if (m->ready) return false;
            m->heroClass = cls;
        }
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> w(sb);
        w.StartObject();
        w.Key("type"); w.String("select_hero");
        w.Key("hero"); w.Int(static_cast<int>(cls));
        w.EndObject();
        appendFrame(impl_->clientSendBuf, sb.GetString());
        return true;
    }
    return false;
}

bool NetMultiplayerTransport::setLocalReady(bool ready) {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (impl_->lobby.phase != LobbyPhase::CharacterSelect) return false;
    const PlayerId me(localPlayerIdVal_.load());
    if (!cloudRelay_.load() && mode_.load() == SessionMode::CoopHost) {
        if (CoopMemberSlot* m = impl_->findMemberLocked(me)) {
            m->ready = ready;
            impl_->broadcastLobbyLocked();
            return true;
        }
        return false;
    }
    if (impl_->clientSock != kInvalidSocket) {
        if (CoopMemberSlot* m = impl_->findMemberLocked(me)) {
            m->ready = ready;
        }
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> w(sb);
        w.StartObject();
        w.Key("type"); w.String("set_ready");
        w.Key("ready"); w.Bool(ready);
        w.EndObject();
        appendFrame(impl_->clientSendBuf, sb.GetString());
        return true;
    }
    return false;
}

bool NetMultiplayerTransport::allConnectedReady() const {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return impl_->allConnectedReadyLocked();
}

bool NetMultiplayerTransport::canHostStartGame() const {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return mode_.load() == SessionMode::CoopHost &&
           impl_->lobby.phase == LobbyPhase::CharacterSelect &&
           impl_->allConnectedReadyLocked();
}

bool NetMultiplayerTransport::hostStartGame(std::uint64_t overrideSeed) {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (mode_.load() != SessionMode::CoopHost ||
        impl_->lobby.phase != LobbyPhase::CharacterSelect ||
        !impl_->allConnectedReadyLocked()) {
        return false;
    }
    if (cloudRelay_.load() && impl_->clientSock != kInvalidSocket) {
        rapidjson::StringBuffer sb;
        rapidjson::Writer<rapidjson::StringBuffer> w(sb);
        w.StartObject();
        w.Key("type"); w.String("host_start_game");
        w.Key("seed"); w.Uint64(overrideSeed);
        w.EndObject();
        appendFrame(impl_->clientSendBuf, sb.GetString());
        return true;
    }
    if (overrideSeed != 0) impl_->lobby.seed = overrideSeed;
    if (impl_->lobby.seed == 0) {
        impl_->lobby.seed = NetUtils::nowMs() & 0xFFFFFFFFULL;
    }
    impl_->lobby.phase = LobbyPhase::InGame;
    impl_->statusMessage = "游戏开始！";

    StartRunPayload sp;
    sp.valid = true;
    sp.seed = impl_->lobby.seed;
    sp.members = impl_->lobby.members;
    impl_->pendingStartRun = sp;

    rapidjson::StringBuffer sb;
    rapidjson::Writer<rapidjson::StringBuffer> w(sb);
    w.StartObject();
    w.Key("type"); w.String("start_run");
    w.Key("seed"); w.Uint64(sp.seed);
    w.Key("members"); writeMembersArray(w, sp.members);
    w.EndObject();
    impl_->broadcastToPeersLocked(sb.GetString());
    impl_->broadcastLobbyLocked();
    return true;
}

LobbyState NetMultiplayerTransport::lobbyState() const {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return impl_->lobby;
}

int NetMultiplayerTransport::connectedCount() const {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return impl_->connectedCountLocked();
}

bool NetMultiplayerTransport::consumeStartRun(StartRunPayload& out) {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    if (!impl_->pendingStartRun.valid) return false;
    out = std::move(impl_->pendingStartRun);
    impl_->pendingStartRun = StartRunPayload{};
    return true;
}

std::string NetMultiplayerTransport::roomCode() const {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return impl_->lobby.roomCode;
}

std::string NetMultiplayerTransport::statusMessage() const {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return impl_->statusMessage;
}

std::string NetMultiplayerTransport::disconnectReason() const {
    std::lock_guard<std::mutex> lk(impl_->mutex);
    return impl_->disconnectReason;
}

} // namespace spire
