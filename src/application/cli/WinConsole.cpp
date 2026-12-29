#include "Console.h"
#include <windows.h>
#include <filesystem>
#include <future>
#include <sstream>
#include <iterator>

namespace spire::cli {
namespace {
bool valid(HANDLE h) {
    return h && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN;
}
struct Streams {
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE error = GetStdHandle(STD_ERROR_HANDLE);
    UINT oldIn = 0, oldOut = 0;
    Streams() {
        if (!valid(input) || !valid(output) || !valid(error)) {
            if (!AttachConsole(ATTACH_PARENT_PROCESS) && !GetConsoleCP()) AllocConsole();
            if (!valid(input)) input = GetStdHandle(STD_INPUT_HANDLE);
            if (!valid(output)) output = GetStdHandle(STD_OUTPUT_HANDLE);
            if (!valid(error)) error = GetStdHandle(STD_ERROR_HANDLE);
        }
        oldIn = GetConsoleCP();
        oldOut = GetConsoleOutputCP();
        if (oldIn) SetConsoleCP(CP_UTF8);
        if (oldOut) SetConsoleOutputCP(CP_UTF8);
    }
    ~Streams() {
        if (oldIn) SetConsoleCP(oldIn);
        if (oldOut) SetConsoleOutputCP(oldOut);
    }
};
// Windows GUI executables may inherit valid handles without CRT file descriptors.
class Output : public std::streambuf {
    HANDLE handle;
    std::ostream& stream;
    std::streambuf* previous;
    std::string bytes;
public:
    Output(HANDLE h, std::ostream& s) : handle(h), stream(s), previous(s.rdbuf(this)) {}
    ~Output() { sync(); stream.rdbuf(previous); }
    int sync() override {
        size_t offset = 0;
        while (offset < bytes.size()) {
            DWORD n = 0;
            if (!WriteFile(handle, bytes.data()+offset, DWORD(bytes.size()-offset), &n, nullptr) || !n) break;
            offset += n;
        }
        bytes.clear();
        return 0;
    }
    int_type overflow(int_type ch) override {
        if (ch != traits_type::eof()) bytes.push_back(char(ch));
        if (ch == '\n') sync();
        return traits_type::not_eof(ch);
    }
};
HANDLE input;
bool readLine(std::string& line) {
    static std::string buffer;
    for (;;) {
        auto end = buffer.find('\n');
        if (end != std::string::npos) {
            line = buffer.substr(0,end);
            buffer.erase(0,end+1);
            return true;
        }
        char data[4096];
        DWORD n = 0, mode;
        if (GetConsoleMode(input,&mode)) {
            wchar_t wide[1024];
            if (ReadConsoleW(input,wide,1024,&n,nullptr) && n && wide[0]!=26)
                n = WideCharToMultiByte(CP_UTF8,0,wide,n,data,sizeof(data),nullptr,nullptr);
            else n=0;
        } else if (!ReadFile(input,data,sizeof(data),&n,nullptr)) n=0;
        if (!n) {
            line.swap(buffer);
            return !line.empty();
        }
        buffer.append(data,n);
    }
}
std::filesystem::path storage() {
    auto base = _wgetenv(L"LOCALAPPDATA");
    auto path = std::filesystem::path(base ? base : L".") / "SpireCampaign";
    std::error_code error;
    std::filesystem::create_directories(path,error);
    return path;
}
}
std::string Console::saveFilePath() const { return (storage()/"save_run.json").u8string(); }
std::string Console::settingsFilePath() const { return (storage()/"settings.json").u8string(); }

int Console::loop() {
    std::string error;
    if (!run_.loadTeamCatalog("Resources/data",error)) {
        std::cerr << "内容加载失败：" << error << '\n';
        return 1;
    }
    settings_.loadFromFile(settingsFilePath());
    status();
    while (!closing) {
        std::string line;
        auto next = std::async(std::launch::async, readLine, std::ref(line));
        while (next.wait_for(std::chrono::milliseconds(35)) != std::future_status::ready) poll();
        if (!next.get()) break;
        poll();
        if (line.compare(0,3,"\xef\xbb\xbf")==0) line.erase(0,3);
        std::istringstream words(line);
        Args args{std::istream_iterator<std::string>(words),{}};
        if (args.empty()) args.push_back("status");
        try {
            execute(args);
            if (closing) break;
            if (!apply) std::cout << "完成。\n";
        } catch (const std::exception& ex) {
            std::cout << "错误：" << ex.what() << '\n';
            journal::write(std::string("【操作失败】")+ex.what());
        }
        status();
    }
    if (!run_.isMultiplayer()) saveRun();
    journal::leave("退出程序");
    if (netTransport_) endNetworkSession();
    return 0;
}
int runConsole() {
    Streams io;
    input = io.input;
    Output out(io.output,std::cout), err(io.error,std::cerr);
    journal::open(true);
    try { return Console().loop(); }
    catch (const std::exception& ex) {
        std::cerr << "错误：" << ex.what() << '\n';
        return 1;
    }
}
}
