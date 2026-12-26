// The part of the co-op menu that has no screen (src/coop_launch.cc): the saved name and
// address, what a started program gets to see, the server's `info` answer and its console.
//
// Windows: g++ -std=c++17 -Isrc tests/coop_launch_test.cc src/coop_launch.cc -lws2_32 -liphlpapi
// Others:  g++ -std=c++17 -Isrc tests/coop_launch_test.cc src/coop_launch.cc
#include "coop_launch.h"
#include "platform_net.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

using namespace fallout;

static int failures = 0;

static void check(const char* what, bool ok)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += ok ? 0 : 1;
}

static void write(const char* path, const char* content)
{
    FILE* stream = fopen(path, "wb");
    fputs(content, stream);
    fclose(stream);
}

static std::string read(const char* path)
{
    std::string content;
    FILE* stream = fopen(path, "rb");
    for (int ch = stream != nullptr ? fgetc(stream) : EOF; ch != EOF; ch = fgetc(stream)) {
        content.push_back(static_cast<char>(ch));
    }
    if (stream != nullptr) {
        fclose(stream);
    }
    return content;
}

static bool has(const std::vector<std::string>& list, const char* entry)
{
    for (const std::string& item : list) {
        if (item == entry) {
            return true;
        }
    }
    return false;
}

int main()
{
    // Started by the test itself, below.
    if (getenv("F2_SERVER_TESTCHILD") != nullptr) {
        printf("child name=%s old=%s\n", getenv("F2_PLAYER_NAME"), getenv("F2_INPUT_REPLAY") != nullptr ? "kept" : "gone");
        return 7;
    }

    check("a plain name is fine", coopNameOk("Chosen_One-2"));
    check("no empty name", !coopNameOk(""));
    check("31 letters fit, 32 do not", coopNameOk(std::string(31, 'a')) && !coopNameOk(std::string(32, 'a')));
    check("no spaces, quotes or percent signs in a name", !coopNameOk("a b") && !coopNameOk("a\"b") && !coopNameOk("%PATH%") && !coopNameOk("a&b"));
    check("addresses", coopAddressOk("10.147.17.23") && coopAddressOk("my-pc.lan") && coopAddressOk("10.1.2.3:9400"));
    check("bad addresses", !coopAddressOk("") && !coopAddressOk(":9300") && !coopAddressOk("10.1.2.3:") && !coopAddressOk("10.1.2.3:99999")
            && !coopAddressOk("10.1.2.3:0") && !coopAddressOk("a b") && !coopAddressOk("a&calc") && !coopAddressOk("1:2:3"));
    check("the port is added once", coopAddressWithPort("10.1.2.3", 9300) == "10.1.2.3:9300" && coopAddressWithPort("10.1.2.3:9400", 9300) == "10.1.2.3:9400");

    const char* join = "coop_launch_test.join.cmd";
    remove(join);
    check("no file, no settings", coopJoinSettingsRead(join).name.empty() && coopJoinSettingsRead(join).address.empty());
    write(join, "@rem Saved by join.cmd.\r\nset \"PLAYER_NAME=Vault13\"\r\nset \"SERVER_ADDRESS=10.147.17.23\"\r\n");
    check("reads what join.cmd wrote", coopJoinSettingsRead(join).name == "Vault13" && coopJoinSettingsRead(join).address == "10.147.17.23");
    write(join, "SET PLAYER_NAME=Vault13\nset \"SERVER_ADDRESS=x&calc\"\n");
    check("a value join.cmd would refuse is not read", coopJoinSettingsRead(join).name == "Vault13" && coopJoinSettingsRead(join).address.empty());
    check("writes", coopJoinSettingsWrite(join, { "Bob", "host:9400" }));
    check("in join.cmd's own form", read(join).find("\r\nset \"PLAYER_NAME=Bob\"\r\nset \"SERVER_ADDRESS=host:9400\"\r\n") != std::string::npos);
    check("a name alone leaves the address to be asked", coopJoinSettingsWrite(join, { "Bob", "" }) && read(join).find("SERVER_ADDRESS") == std::string::npos);
    const std::string before = read(join);
    check("a bad name is not written", !coopJoinSettingsWrite(join, { "a\"&calc", "" }) && read(join) == before);
    remove(join);

    const char* host = "coop_launch_test.cfg";
    remove(host);
    check("host settings start at 9300, not asking", coopHostSettingsRead(host).port == 9300 && !coopHostSettingsRead(host).askExit);
    CoopHostSettings settings;
    settings.port = 9444;
    settings.askExit = true;
    check("and are remembered", coopHostSettingsWrite(host, settings) && coopHostSettingsRead(host).port == 9444 && coopHostSettingsRead(host).askExit);
    write(host, "port=80\nask_exit=0\n");
    check("a port nobody may use is ignored", coopHostSettingsRead(host).port == 9300);
    remove(host);

    const std::vector<std::string> environment = coopChildEnvironment(
        { "=C:=C:\\x", "PATH=/bin", "F2_SERVER_MAP=old", "F2_PLAYER_NAME=old", "F2_INPUT_REPLAY=x", "F2_COOP_PORT=9300", "LANG=a" },
        { { "F2_PLAYER_NAME", "new" }, { "LANG", "b" } });
    check("a started program keeps the computer's settings", has(environment, "=C:=C:\\x") && has(environment, "PATH=/bin") && has(environment, "F2_COOP_PORT=9300"));
    check("but none of another game's", !has(environment, "F2_SERVER_MAP=old") && !has(environment, "F2_PLAYER_NAME=old") && !has(environment, "F2_INPUT_REPLAY=x"));
    check("and gets the new ones once", has(environment, "F2_PLAYER_NAME=new") && has(environment, "LANG=b") && !has(environment, "LANG=a") && environment.size() == 5);

    CoopServerInfo info;
    check("an answer ends at its end",
        !coopServerInfoLine(info, "info-begin") && !coopServerInfoLine(info, "release 2.0.5") && !coopServerInfoLine(info, "folder d:\\my games\\fo2") && !coopServerInfoLine(info, "world 1")
            && !coopServerInfoLine(info, "place The Den") && !coopServerInfoLine(info, "player 0 1 9 Vault13") && !coopServerInfoLine(info, "player 1 0 3 Old Name")
            && !coopServerInfoLine(info, "something newer 5") && coopServerInfoLine(info, "info-end"));
    check("and is understood", info.release == "2.0.5" && info.folder == "d:\\my games\\fo2" && info.worldLoaded && info.place == "The Den" && info.players.size() == 2
            && info.players[0].online && info.players[0].level == 9 && !info.players[1].online && info.players[1].name == "Old Name");
    check("this folder has a name", coopFolder().size() > 1 && coopFolder().find('\n') == std::string::npos);
    coopServerInfoLine(info, "info-begin");
    check("the next one starts empty", info.players.empty() && !info.worldLoaded);

    // A program of its own, with its text in a file.
#ifdef _WIN32
    _putenv("F2_INPUT_REPLAY=x");
#else
    setenv("F2_INPUT_REPLAY", "x", 1);
#endif
    const char* log = "coop_launch_test.log";
    CoopProcess child;
    check("nothing runs yet", !child.started() && !child.running());
    check("starts", child.start("", { { "F2_SERVER_TESTCHILD", "1" }, { "F2_PLAYER_NAME", "Bob" } }, log) && child.started());
    for (int wait = 0; wait < 500 && child.running(); wait++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check("ends with its own number", !child.running() && child.exitCode() == 7);
    check("its text is in the file and it saw its own settings only", read(log).find("child name=Bob old=gone") == 0);
#ifdef _WIN32
    const HANDLE busy = CreateFileA(log, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    check("a second one does not start while the first writes its text", !child.start("", { { "F2_SERVER_TESTCHILD", "1" } }, log) && child.logBusy());
    CloseHandle(busy);
#endif
    remove(log);

    // The console, against a small server.
    netPlatformInit();
    const NetSocket listener = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ::bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address));
    ::listen(listener, 1);
#ifdef _WIN32
    int length = sizeof(address);
#else
    socklen_t length = sizeof(address);
#endif
    ::getsockname(listener, reinterpret_cast<sockaddr*>(&address), &length);
    std::thread server([&]() {
        const NetSocket client = ::accept(listener, nullptr, nullptr);
        char buffer[64] = {};
        netRecv(client, buffer, sizeof(buffer) - 1);
        const std::string answer = std::string("you said ") + buffer + "info-e";
        netSend(client, answer.data(), answer.size());
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        netSend(client, "nd\r\nlast", 8);
        netCloseSocket(client);
    });
    CoopConsole console;
    check("closed at first", console.closed());
    console.open(ntohs(address.sin_port));
    console.send("info");
    std::string text;
    std::string line;
    for (int wait = 0; wait < 300 && !(console.closed() && text.size() > 0); wait++) {
        while (console.poll(line)) {
            text += line + "|";
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    server.join();
    check("lines come whole, also when they arrive in pieces", text == "you said info|info-end|");
    check("and it notices the server is gone", console.closed());
    netCloseSocket(listener);

    console.open(ntohs(address.sin_port));
    for (int wait = 0; wait < 500 && !console.closed(); wait++) {
        console.poll(line);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check("nobody there: closed, without waiting for it", console.closed());
    console.openAt("no address");
    check("an address without a port is refused", console.closed());
    console.openAt("no-such-host.invalid:9300");
    check("a name that does not exist too", console.closed());

    const NetSocket second = ::socket(AF_INET, SOCK_STREAM, 0);
    address.sin_port = 0;
    ::bind(second, reinterpret_cast<sockaddr*>(&address), sizeof(address));
    ::listen(second, 8);
    ::getsockname(second, reinterpret_cast<sockaddr*>(&address), &length);
    console.openAt("localhost:" + std::to_string(ntohs(address.sin_port)));
    for (int wait = 0; wait < 300 && !console.connected() && !console.closed(); wait++) {
        console.poll(line);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check("a server at another address is found", console.connected());

    // A name can stand for several addresses: nobody at the first, no answer at all from
    // the second (a network for examples), the server at the third.
    console.openAny({ htonl(0x7F000002), htonl(0xC0000201), htonl(INADDR_LOOPBACK) }, ntohs(address.sin_port));
    for (int wait = 0; wait < 1200 && !console.connected() && !console.closed(); wait++) {
        console.poll(line);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check("also when only its last address answers", console.connected());
    netCloseSocket(second);

    printf("%s: %d failed\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
