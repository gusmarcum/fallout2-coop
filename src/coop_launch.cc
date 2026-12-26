#include "coop_launch.h"

#include "platform_net.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>

#ifdef _WIN32
#include <iphlpapi.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
extern char** environ;
#endif

namespace fallout {

int coopDefaultPort()
{
    const char* value = getenv("F2_COOP_PORT");
    int port = value != nullptr ? atoi(value) : 0;
    return port > 0 && port < 65535 ? port : kCoopDefaultPort;
}

bool coopNameOk(const std::string& name)
{
    if (name.empty() || name.size() > 31) {
        return false;
    }
    return std::all_of(name.begin(), name.end(), [](char ch) {
        return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
    });
}

bool coopAddressOk(const std::string& address)
{
    const size_t colon = address.find(':');
    const std::string host = address.substr(0, colon);
    if (host.empty() || host.size() > 253) {
        return false;
    }
    if (!std::all_of(host.begin(), host.end(), [](char ch) {
            return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '.';
        })) {
        return false;
    }
    if (colon == std::string::npos) {
        return true;
    }
    const std::string port = address.substr(colon + 1);
    if (port.empty() || port.size() > 5 || !std::all_of(port.begin(), port.end(), [](char ch) { return ch >= '0' && ch <= '9'; })) {
        return false;
    }
    const int number = atoi(port.c_str());
    return number > 0 && number <= 65535;
}

std::string coopAddressWithPort(const std::string& address, int port)
{
    return address.find(':') != std::string::npos ? address : address + ":" + std::to_string(port);
}

static std::vector<std::string> readLines(const char* path)
{
    std::vector<std::string> lines;
    FILE* stream = fopen(path, "rb");
    if (stream == nullptr) {
        return lines;
    }
    char buffer[512];
    while (fgets(buffer, sizeof(buffer), stream) != nullptr) {
        std::string line = buffer;
        while (!line.empty() && isspace(static_cast<unsigned char>(line.back()))) {
            line.pop_back();
        }
        lines.push_back(line);
    }
    fclose(stream);
    return lines;
}

// The VALUE of a `set "NAME=VALUE"` line.
static bool setLineValue(const std::string& line, const char* name, std::string& value)
{
    size_t at = 0;
    const auto skipBlanks = [&]() {
        while (at < line.size() && (line[at] == ' ' || line[at] == '\t' || line[at] == '@')) {
            at++;
        }
    };
    const auto take = [&](const char* word) {
        const size_t length = strlen(word);
        if (line.size() - at < length) {
            return false;
        }
        for (size_t index = 0; index < length; index++) {
            if (toupper(static_cast<unsigned char>(line[at + index])) != toupper(static_cast<unsigned char>(word[index]))) {
                return false;
            }
        }
        at += length;
        return true;
    };

    skipBlanks();
    if (!take("set")) {
        return false;
    }
    skipBlanks();
    const bool quoted = at < line.size() && line[at] == '"';
    if (quoted) {
        at++;
    }
    if (!take(name) || !take("=")) {
        return false;
    }
    value = line.substr(at);
    const size_t end = value.find('"');
    if (quoted && end != std::string::npos) {
        value.resize(end);
    }
    return true;
}

CoopJoinSettings coopJoinSettingsRead(const char* path)
{
    CoopJoinSettings settings;
    for (const std::string& line : readLines(path)) {
        std::string value;
        if (setLineValue(line, "PLAYER_NAME", value) && coopNameOk(value)) {
            settings.name = value;
        } else if (setLineValue(line, "SERVER_ADDRESS", value) && coopAddressOk(value)) {
            settings.address = value;
        }
    }
    return settings;
}

bool coopJoinSettingsWrite(const char* path, const CoopJoinSettings& settings)
{
    // join.cmd runs this file, so nothing but a plain name and address goes in.
    if ((!settings.name.empty() && !coopNameOk(settings.name))
        || (!settings.address.empty() && !coopAddressOk(settings.address))) {
        return false;
    }
    FILE* stream = fopen(path, "wb");
    if (stream == nullptr) {
        return false;
    }
    fprintf(stream, "@rem Saved by join.cmd. Delete this file to pick a new name or address.\r\n");
    if (!settings.name.empty()) {
        fprintf(stream, "set \"PLAYER_NAME=%s\"\r\n", settings.name.c_str());
    }
    if (!settings.address.empty()) {
        fprintf(stream, "set \"SERVER_ADDRESS=%s\"\r\n", settings.address.c_str());
    }
    return fclose(stream) == 0;
}

CoopHostSettings coopHostSettingsRead(const char* path)
{
    CoopHostSettings settings;
    settings.port = coopDefaultPort();
    for (const std::string& line : readLines(path)) {
        int value;
        if (sscanf(line.c_str(), "port=%d", &value) == 1 && value >= 1024 && value < 65535) {
            settings.port = value;
        } else if (sscanf(line.c_str(), "ask_exit=%d", &value) == 1) {
            settings.askExit = value != 0;
        }
    }
    return settings;
}

bool coopHostSettingsWrite(const char* path, const CoopHostSettings& settings)
{
    FILE* stream = fopen(path, "wb");
    if (stream == nullptr) {
        return false;
    }
    fprintf(stream, "; Saved by the co-op menu.\r\nport=%d\r\nask_exit=%d\r\n", settings.port, settings.askExit ? 1 : 0);
    return fclose(stream) == 0;
}

// The networks people use to play with friends elsewhere, best first.
static const char* const kNetworks[][2] = {
    { "zerotier", "ZeroTier" },
    { "tailscale", "Tailscale" },
    { "radmin", "Radmin VPN" },
    { "hamachi", "Hamachi" },
#ifndef _WIN32
    { "zt", "ZeroTier" },
#ifdef __APPLE__
    { "feth", "ZeroTier" },
#endif
    { "ham", "Hamachi" },
#endif
};

static std::string networkByName(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) { return static_cast<char>(tolower(ch)); });
    for (const auto& network : kNetworks) {
#ifdef _WIN32
        if (text.find(network[0]) != std::string::npos) {
            return network[1];
        }
#else
        if (text.compare(0, strlen(network[0]), network[0]) == 0) {
            return network[1];
        }
#endif
    }
    return std::string();
}

static int networkRank(const CoopAddress& address)
{
    for (size_t index = 0; index < sizeof(kNetworks) / sizeof(kNetworks[0]); index++) {
        if (address.network == kNetworks[index][1]) {
            return static_cast<int>(index);
        }
    }
    return 100;
}

std::vector<CoopAddress> coopLocalAddresses()
{
    std::vector<CoopAddress> addresses;

    // Test hook, also for pictures: an address to show in place of the real ones.
    if (const char* shown = getenv("F2_MENU_ADDRESS")) {
        addresses.push_back({ shown, "ZeroTier" });
        return addresses;
    }

    netPlatformInit();
#ifdef _WIN32
    ULONG size = 32 * 1024;
    std::vector<unsigned char> buffer;
    ULONG rc = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt < 3 && rc == ERROR_BUFFER_OVERFLOW; attempt++) {
        buffer.resize(size);
        rc = GetAdaptersAddresses(AF_INET,
            GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
            nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()), &size);
    }
    if (rc != NO_ERROR) {
        return addresses;
    }
    const auto narrow = [](const wchar_t* text) {
        std::string result;
        for (; text != nullptr && *text != 0; text++) {
            result.push_back(*text < 128 ? static_cast<char>(*text) : '?');
        }
        return result;
    };
    for (IP_ADAPTER_ADDRESSES* adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()); adapter != nullptr; adapter = adapter->Next) {
        if (adapter->OperStatus != IfOperStatusUp || adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK) {
            continue;
        }
        const std::string network = networkByName(narrow(adapter->Description) + " " + narrow(adapter->FriendlyName));
        // The inside networks of virtual machines lead nowhere and have no gateway.
        if (network.empty() && adapter->FirstGatewayAddress == nullptr) {
            continue;
        }
        for (IP_ADAPTER_UNICAST_ADDRESS* unicast = adapter->FirstUnicastAddress; unicast != nullptr; unicast = unicast->Next) {
            if (unicast->Address.lpSockaddr == nullptr || unicast->Address.lpSockaddr->sa_family != AF_INET) {
                continue;
            }
            const sockaddr_in* in = reinterpret_cast<const sockaddr_in*>(unicast->Address.lpSockaddr);
            addresses.push_back({ inet_ntoa(in->sin_addr), network });
        }
    }
#else
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) {
        return addresses;
    }
    for (ifaddrs* entry = list; entry != nullptr; entry = entry->ifa_next) {
        if (entry->ifa_addr == nullptr || entry->ifa_addr->sa_family != AF_INET
            || (entry->ifa_flags & IFF_UP) == 0 || (entry->ifa_flags & IFF_LOOPBACK) != 0) {
            continue;
        }
        char text[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, &(reinterpret_cast<sockaddr_in*>(entry->ifa_addr)->sin_addr), text, sizeof(text)) != nullptr) {
            addresses.push_back({ text, networkByName(entry->ifa_name) });
        }
    }
    freeifaddrs(list);
#endif

    addresses.erase(std::remove_if(addresses.begin(), addresses.end(), [](const CoopAddress& address) {
        return address.ip.compare(0, 8, "169.254.") == 0;
    }),
        addresses.end());
    std::stable_sort(addresses.begin(), addresses.end(), [](const CoopAddress& a, const CoopAddress& b) {
        return networkRank(a) < networkRank(b);
    });
    return addresses;
}

std::vector<std::string> coopChildEnvironment(const std::vector<std::string>& current, const CoopEnvironment& set)
{
    static const char* const dropped[] = { "F2_SERVER_", "F2_CLIENT_", "F2_PLAYER_", "F2_INPUT_" };

    std::vector<std::string> result;
    for (const std::string& entry : current) {
        // Windows keeps entries like "=C:=C:\folder", so the name may start with '='.
        const size_t equals = entry.find('=', 1);
        const std::string name = entry.substr(0, equals);
        bool keep = std::none_of(std::begin(dropped), std::end(dropped), [&](const char* prefix) {
            return name.compare(0, strlen(prefix), prefix) == 0;
        });
        for (const auto& variable : set) {
            keep = keep && variable.first != name;
        }
        if (keep) {
            result.push_back(entry);
        }
    }
    for (const auto& variable : set) {
        result.push_back(variable.first + "=" + variable.second);
    }
    return result;
}

#ifdef _WIN32

static std::wstring ownProgram()
{
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, &path[0], static_cast<DWORD>(path.size()));
        if (length == 0) {
            return std::wstring();
        }
        if (length < path.size()) {
            path.resize(length);
            return path;
        }
        path.resize(path.size() * 2);
    }
}

static std::wstring programPath(const std::string& program)
{
    std::wstring path = ownProgram();
    if (program.empty()) {
        return path;
    }
    path.resize(path.find_last_of(L"\\/") + 1);
    return path + std::wstring(program.begin(), program.end()) + L".exe";
}

bool coopServerProgramPresent()
{
    const DWORD attributes = GetFileAttributesW(programPath("f2_server").c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

CoopProcess::~CoopProcess()
{
    forget();
}

bool CoopProcess::start(const std::string& program, const CoopEnvironment& set, const char* logPath)
{
    forget();
    _exitCode = 0;
    _logBusy = false;

    // The user's folder names in the environment may have any letters in them, so
    // it goes through as UTF-8 and comes back as it was.
    std::vector<std::string> current;
    if (wchar_t* block = GetEnvironmentStringsW()) {
        for (const wchar_t* entry = block; *entry != 0; entry += wcslen(entry) + 1) {
            const int length = WideCharToMultiByte(CP_UTF8, 0, entry, -1, nullptr, 0, nullptr, nullptr);
            std::string text(length > 0 ? length : 1, '\0');
            WideCharToMultiByte(CP_UTF8, 0, entry, -1, &text[0], length, nullptr, nullptr);
            text.resize(strlen(text.c_str()));
            current.push_back(text);
        }
        FreeEnvironmentStringsW(block);
    }
    std::wstring environment;
    for (const std::string& entry : coopChildEnvironment(current, set)) {
        const int length = MultiByteToWideChar(CP_UTF8, 0, entry.c_str(), -1, nullptr, 0);
        std::wstring text(length > 0 ? length : 1, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, entry.c_str(), -1, &text[0], length);
        environment.append(text.c_str());
        environment.push_back(L'\0');
    }
    environment.push_back(L'\0');

    STARTUPINFOW startup;
    memset(&startup, 0, sizeof(startup));
    startup.cb = sizeof(startup);
    DWORD flags = CREATE_UNICODE_ENVIRONMENT;
    HANDLE log = INVALID_HANDLE_VALUE;
    HANDLE nothing = INVALID_HANDLE_VALUE;
    if (logPath != nullptr) {
        SECURITY_ATTRIBUTES inherit = { sizeof(inherit), nullptr, TRUE };
        log = CreateFileA(logPath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (log == INVALID_HANDLE_VALUE && GetLastError() == ERROR_SHARING_VIOLATION) {
            _logBusy = true;
            return false;
        }
        nothing = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = nothing;
        startup.hStdOutput = log;
        startup.hStdError = log;
        flags |= CREATE_NO_WINDOW;
    }

    const std::wstring path = programPath(program);
    std::wstring command = L"\"" + path + L"\"";
    PROCESS_INFORMATION process;
    memset(&process, 0, sizeof(process));
    const BOOL ok = CreateProcessW(path.c_str(), &command[0], nullptr, nullptr, logPath != nullptr ? TRUE : FALSE,
        flags, &environment[0], nullptr, &startup, &process);
    if (log != INVALID_HANDLE_VALUE) {
        CloseHandle(log);
    }
    if (nothing != INVALID_HANDLE_VALUE) {
        CloseHandle(nothing);
    }
    if (!ok) {
        return false;
    }
    CloseHandle(process.hThread);
    _handle = process.hProcess;
    return true;
}

bool CoopProcess::started() const
{
    return _handle != nullptr;
}

bool CoopProcess::running()
{
    if (_handle == nullptr) {
        return false;
    }
    if (WaitForSingleObject(_handle, 0) == WAIT_TIMEOUT) {
        return true;
    }
    DWORD code = 0;
    GetExitCodeProcess(_handle, &code);
    _exitCode = static_cast<int>(code);
    forget();
    return false;
}

bool CoopProcess::windowReady()
{
    return _handle != nullptr && WaitForInputIdle(_handle, 0) == 0;
}

void CoopProcess::kill()
{
    if (_handle != nullptr) {
        TerminateProcess(_handle, 1);
        WaitForSingleObject(_handle, 3000);
        running();
    }
}

void CoopProcess::forget()
{
    if (_handle != nullptr) {
        CloseHandle(_handle);
        _handle = nullptr;
    }
}

#else

static long long nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static std::string ownProgram()
{
    char path[4096];
#if defined(__APPLE__)
    uint32_t size = sizeof(path);
    return _NSGetExecutablePath(path, &size) == 0 ? path : "";
#else
    const ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
    return length > 0 ? std::string(path, length) : std::string();
#endif
}

static std::string programPath(const std::string& program)
{
    std::string path = ownProgram();
    if (program.empty()) {
        return path;
    }
    path.resize(path.find_last_of('/') + 1);
    return path + program;
}

bool coopServerProgramPresent()
{
    return access(programPath("f2_server").c_str(), X_OK) == 0;
}

CoopProcess::~CoopProcess()
{
    forget();
}

bool CoopProcess::start(const std::string& program, const CoopEnvironment& set, const char* logPath)
{
    forget();
    _exitCode = 0;

    std::vector<std::string> current;
    for (char** entry = environ; entry != nullptr && *entry != nullptr; entry++) {
        current.push_back(*entry);
    }
    std::vector<std::string> environment = coopChildEnvironment(current, set);
    std::vector<char*> variables;
    for (std::string& entry : environment) {
        variables.push_back(&entry[0]);
    }
    variables.push_back(nullptr);
    std::string path = programPath(program);
    char* arguments[] = { &path[0], nullptr };
    const int log = logPath != nullptr ? ::open(logPath, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644) : -1;
    const int nothing = logPath != nullptr ? ::open("/dev/null", O_RDONLY | O_CLOEXEC) : -1;

    const pid_t pid = fork();
    if (pid == 0) {
        if (logPath != nullptr) {
            // A server goes on when the terminal the menu was started from closes.
            setsid();
            if (nothing >= 0) {
                dup2(nothing, 0);
            }
            if (log >= 0) {
                dup2(log, 1);
                dup2(log, 2);
            }
        }
        execve(path.c_str(), arguments, variables.data());
        _exit(127);
    }
    if (log >= 0) {
        ::close(log);
    }
    if (nothing >= 0) {
        ::close(nothing);
    }
    if (pid < 0) {
        return false;
    }
    _pid = pid;
    _startedMs = nowMs();
    return true;
}

bool CoopProcess::started() const
{
    return _pid > 0;
}

bool CoopProcess::running()
{
    if (_pid <= 0) {
        return false;
    }
    int status = 0;
    const pid_t rc = waitpid(_pid, &status, WNOHANG);
    if (rc == 0) {
        return true;
    }
    _exitCode = rc == _pid && WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    forget();
    return false;
}

bool CoopProcess::windowReady()
{
    return _pid > 0 && nowMs() - _startedMs > 2000;
}

void CoopProcess::kill()
{
    if (_pid > 0) {
        ::kill(_pid, SIGKILL);
        int status = 0;
        waitpid(_pid, &status, 0);
        _exitCode = 1;
        forget();
    }
}

void CoopProcess::forget()
{
    _pid = -1;
}

#endif

bool coopServerInfoLine(CoopServerInfo& info, const std::string& line)
{
    if (line == "info-begin") {
        info = CoopServerInfo();
    } else if (line == "info-end") {
        return true;
    } else if (line.compare(0, 8, "release ") == 0) {
        info.release = line.substr(8);
    } else if (line.compare(0, 7, "folder ") == 0) {
        info.folder = line.substr(7);
    } else if (line.compare(0, 6, "world ") == 0) {
        info.worldLoaded = line.substr(6) == "1";
    } else if (line.compare(0, 6, "place ") == 0) {
        info.place = line.substr(6);
    } else {
        CoopServerPlayer player;
        int online = 0;
        int nameAt = 0;
        if (sscanf(line.c_str(), "player %d %d %d %n", &player.slot, &online, &player.level, &nameAt) == 3 && nameAt > 0) {
            player.online = online != 0;
            player.name = line.substr(nameAt);
            info.players.push_back(player);
        }
    }
    return false;
}

CoopConsole::~CoopConsole()
{
    close();
}

void CoopConsole::open(int port)
{
    close();
    _untried.clear();
    if (netPlatformInit()) {
        begin(htonl(INADDR_LOOPBACK), port);
    }
}

void CoopConsole::openAt(const std::string& address)
{
    close();
    _untried.clear();
    const size_t colon = address.rfind(':');
    if (colon == std::string::npos || !netPlatformInit()) {
        return;
    }
    addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    if (::getaddrinfo(address.substr(0, colon).c_str(), nullptr, &hints, &found) == 0 && found != nullptr) {
        std::vector<uint32_t> ips;
        for (const addrinfo* one = found; one != nullptr; one = one->ai_next) {
            sockaddr_in ip;
            memcpy(&ip, one->ai_addr, sizeof(ip));
            if (std::find(ips.begin(), ips.end(), ip.sin_addr.s_addr) == ips.end()) {
                ips.push_back(ip.sin_addr.s_addr);
            }
        }
        ::freeaddrinfo(found);
        openAny(ips, atoi(address.c_str() + colon + 1));
    }
}

void CoopConsole::openAny(const std::vector<uint32_t>& ips, int port)
{
    close();
    _untried = ips;
    _port = port;
    if (netPlatformInit()) {
        tryNext();
    }
}

void CoopConsole::tryNext()
{
    while (_state == State::Closed && !_untried.empty()) {
        const uint32_t ip = _untried.front();
        _untried.erase(_untried.begin());
        begin(ip, _port);
    }
}

// `ip` in network order.
void CoopConsole::begin(uint32_t ip, int port)
{
    const NetSocket fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (!netSocketValid(fd)) {
        return;
    }
    netSetNonBlocking(fd, true);
    sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = ip;
    address.sin_port = htons(static_cast<uint16_t>(port));
    _socket = static_cast<intptr_t>(fd);
    _state = State::Connecting;
    _since = std::chrono::steady_clock::now();
    if (::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0) {
        _state = State::Open;
        return;
    }
    const int err = netLastError();
#ifdef _WIN32
    const bool inProgress = err == WSAEWOULDBLOCK || err == WSAEINPROGRESS;
#else
    const bool inProgress = err == EINPROGRESS || netErrorInterrupted(err);
#endif
    if (!inProgress) {
        close();
    }
}

void CoopConsole::close()
{
    if (_state != State::Closed) {
        netCloseSocket(static_cast<NetSocket>(_socket));
    }
    _state = State::Closed;
    _socket = -1;
    _in.clear();
    _out.clear();
}

void CoopConsole::send(const std::string& line)
{
    if (_state != State::Closed) {
        _out += line;
        _out += '\n';
    }
}

void CoopConsole::pump()
{
    const NetSocket fd = static_cast<NetSocket>(_socket);
    if (_state == State::Connecting) {
        fd_set writable;
        fd_set failed;
        FD_ZERO(&writable);
        FD_ZERO(&failed);
        FD_SET(fd, &writable);
        FD_SET(fd, &failed);
        timeval now = { 0, 0 };
        if (::select(static_cast<int>(fd) + 1, nullptr, &writable, &failed, &now) <= 0) {
            // An address nobody has just stays silent, so do not wait long for it
            // while there is another one.
            if (!_untried.empty() && std::chrono::steady_clock::now() - _since > std::chrono::milliseconds(2500)) {
                close();
                tryNext();
            }
            return;
        }
        int error = 0;
#ifdef _WIN32
        int length = sizeof(error);
        getsockopt(fd, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &length);
#else
        socklen_t length = sizeof(error);
        getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length);
#endif
        if (error != 0 || !FD_ISSET(fd, &writable)) {
            close();
            tryNext();
            return;
        }
        _state = State::Open;
    }
    if (_state != State::Open) {
        return;
    }

    while (!_out.empty()) {
        const long sent = netSend(fd, _out.data(), _out.size());
        if (sent > 0) {
            _out.erase(0, static_cast<size_t>(sent));
            continue;
        }
        const int err = netLastError();
        if (netErrorInterrupted(err)) {
            continue;
        }
        if (!netErrorWouldBlock(err)) {
            close();
            return;
        }
        break;
    }

    char buffer[4096];
    for (;;) {
        const long got = netRecv(fd, buffer, sizeof(buffer));
        if (got > 0) {
            _in.append(buffer, static_cast<size_t>(got));
            continue;
        }
        const int err = netLastError();
        if (got < 0 && netErrorInterrupted(err)) {
            continue;
        }
        if (got < 0 && netErrorWouldBlock(err)) {
            break;
        }
        // Gone. What it said last is still handed out below.
        netCloseSocket(fd);
        _socket = -1;
        _state = State::Closed;
        _out.clear();
        break;
    }
}

bool CoopConsole::poll(std::string& line)
{
    if (_state != State::Closed) {
        pump();
    }
    const size_t end = _in.find('\n');
    if (end == std::string::npos) {
        return false;
    }
    line = _in.substr(0, end);
    _in.erase(0, end + 1);
    while (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    return true;
}

} // namespace fallout
