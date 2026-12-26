#ifndef COOP_LAUNCH_H
#define COOP_LAUNCH_H

#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif

#include <stdint.h>

#include <string>
#include <utility>
#include <chrono>
#include <vector>

namespace fallout {

// What the co-op menu needs from the computer: starting the server and the game,
// talking to the running server, the saved name and address, and this computer's
// own address. No engine code in here, so it is tested on its own
// (tests/coop_launch_test.cc). The settings are the ones start-server.cmd and
// join.cmd use.

constexpr int kCoopDefaultPort = 9300;

// F2_COOP_PORT, as in the two .cmd files, or 9300.
int coopDefaultPort();

// The character's name: 1 to 31 letters, digits, - and _.
bool coopNameOk(const std::string& name);
// A host name or an IPv4 address, with or without :port.
bool coopAddressOk(const std::string& address);
std::string coopAddressWithPort(const std::string& address, int port);

struct CoopJoinSettings {
    std::string name;
    std::string address;
};

// join.cmd's own file, so either way of joining remembers the other's answers.
// A name or an address that join.cmd would refuse is never read or written.
CoopJoinSettings coopJoinSettingsRead(const char* path);
bool coopJoinSettingsWrite(const char* path, const CoopJoinSettings& settings);

struct CoopHostSettings {
    int port = kCoopDefaultPort;
    bool askExit = false;
};

CoopHostSettings coopHostSettingsRead(const char* path);
bool coopHostSettingsWrite(const char* path, const CoopHostSettings& settings);

struct CoopAddress {
    std::string ip;
    std::string network; // "ZeroTier", "Tailscale", ... or empty for the home network
};

// This computer's addresses that others can reach, the best one to send first.
std::vector<CoopAddress> coopLocalAddresses();

using CoopEnvironment = std::vector<std::pair<std::string, std::string>>;

// The environment a program started from the menu gets: this one's without any
// variable whose name starts with F2_SERVER_, F2_CLIENT_, F2_PLAYER_ or
// F2_INPUT_, plus `set`.
std::vector<std::string> coopChildEnvironment(const std::vector<std::string>& current, const CoopEnvironment& set);

class CoopProcess {
public:
    CoopProcess() = default;
    ~CoopProcess();
    CoopProcess(const CoopProcess&) = delete;
    CoopProcess& operator=(const CoopProcess&) = delete;

    // Starts `program` from the folder this program is in ("" = this program
    // itself). With a log path it gets no window and its text goes to that file.
    bool start(const std::string& program, const CoopEnvironment& set, const char* logPath);
    bool started() const;
    bool running();
    // Once it has ended.
    int exitCode() const { return _exitCode; }
    // Has it come far enough to have a window of its own?
    bool windowReady();
    void kill();
    // start() failed because another program is writing the log: the same thing,
    // started from this folder before.
    bool logBusy() const { return _logBusy; }
    // Lets go of it: it goes on without this program.
    void forget();

private:
#ifdef _WIN32
    void* _handle = nullptr;
#else
    int _pid = -1;
    long long _startedMs = 0;
#endif
    int _exitCode = 0;
    bool _logBusy = false;
};

// Whether f2_server is in the folder this program is in.
bool coopServerProgramPresent();

struct CoopServerPlayer {
    int slot = 0;
    bool online = false;
    int level = 0;
    std::string name;
};

// The folder a program runs in, written so that two programs in the same one get the
// same text. A server says it in `info`: with several game folders on one computer the
// menu must not save, load or stop the world of another one.
inline std::string coopFolder()
{
    char path[4096];
#ifdef _WIN32
    if (_getcwd(path, sizeof(path)) == nullptr) {
        return "";
    }
    for (char* ch = path; *ch != '\0'; ch++) {
        *ch = *ch == '/' ? '\\' : *ch >= 'A' && *ch <= 'Z' ? static_cast<char>(*ch - 'A' + 'a') : *ch;
    }
#else
    if (getcwd(path, sizeof(path)) == nullptr) {
        return "";
    }
#endif
    return path;
}

// The answer to the server's `info`.
struct CoopServerInfo {
    std::string release;
    std::string folder; // coopFolder() of the server
    bool worldLoaded = false;
    std::string place;
    std::vector<CoopServerPlayer> players;
};

// One line of it. Returns true at the end of the answer.
bool coopServerInfoLine(CoopServerInfo& info, const std::string& line);

// The running server's console on this computer. Never waits: connecting and
// reading go on in poll().
class CoopConsole {
public:
    CoopConsole() = default;
    ~CoopConsole();
    CoopConsole(const CoopConsole&) = delete;
    CoopConsole& operator=(const CoopConsole&) = delete;

    void open(int port);
    // The same towards another computer, "address:port": only to see whether a server
    // answers there. A name is looked up first, which may take a moment, and may stand
    // for several addresses: they are tried one after the other, as the game does.
    void openAt(const std::string& address);
    void openAny(const std::vector<uint32_t>& ips, int port); // in network order
    void close();
    bool connected() const { return _state == State::Open; }
    bool closed() const { return _state == State::Closed; }
    void send(const std::string& line);
    // Fetches the next whole line, if there is one.
    bool poll(std::string& line);

private:
    enum class State {
        Closed,
        Connecting,
        Open,
    };

    void begin(uint32_t ip, int port);
    void tryNext();
    void pump();

    State _state = State::Closed;
    intptr_t _socket = -1;
    std::string _in;
    std::string _out;
    std::vector<uint32_t> _untried;
    int _port = 0;
    std::chrono::steady_clock::time_point _since;
};

} // namespace fallout

#endif // COOP_LAUNCH_H
