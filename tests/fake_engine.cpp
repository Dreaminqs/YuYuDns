#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstdio>
#include <cwchar>

static void reportConnected() {
    const char message[] = "Connected to MASQUE server\n";
    DWORD written = 0;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), message, sizeof(message) - 1, &written, nullptr);
}

// Like usque over HTTP/2: waits on its connection forever and only connects again once that one fails.
// YUYU_FAKE_SERVER is "server port address"; only the first connection comes from the given address.
static DWORD WINAPI keepConnected(void *) {
    char target[128] = {}, server[64] = {}, address[64] = {};
    unsigned port = 0;
    if (!GetEnvironmentVariableA("YUYU_FAKE_SERVER", target, sizeof(target))
        || sscanf_s(target, "%63s %u %63s", server, 64u, &port, address, 64u) != 3) return 0;
    WSADATA data;
    WSAStartup(MAKEWORD(2, 2), &data);
    for (bool first = true;; first = false) {
        SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in from{}, to{};
        from.sin_family = to.sin_family = AF_INET;
        inet_pton(AF_INET, address, &from.sin_addr);
        inet_pton(AF_INET, server, &to.sin_addr);
        to.sin_port = htons(static_cast<u_short>(port));
        if (first) bind(s, reinterpret_cast<sockaddr *>(&from), sizeof(from));
        if (connect(s, reinterpret_cast<sockaddr *>(&to), sizeof(to)) == 0) {
            if (!first) reportConnected();
            char byte;
            while (recv(s, &byte, 1, 0) > 0) {}
        }
        closesocket(s);
        Sleep(200);
    }
}

// With "nativetun" it creates a real but dead WinTun adapter, as usque does, and reports that it is connected.
static void openTunAdapter() {
    using CreateAdapterFn = void *(WINAPI *)(const wchar_t *name, const wchar_t *type, const GUID *guid);
    using StartSessionFn = void *(WINAPI *)(void *adapter, DWORD capacity);
    HMODULE wintun = LoadLibraryW(L"wintun.dll");
    if (!wintun) return;
    const auto createAdapter = reinterpret_cast<CreateAdapterFn>(GetProcAddress(wintun, "WintunCreateAdapter"));
    const auto startSession = reinterpret_cast<StartSessionFn>(GetProcAddress(wintun, "WintunStartSession"));
    void *adapter = createAdapter(L"YuYuDNS", L"YuYuDNS", nullptr);
    if (!adapter || !startSession(adapter, 0x400000)) return;
    reportConnected();
    CreateThread(nullptr, 0, keepConnected, nullptr, 0, nullptr);
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    if (wcsstr(GetCommandLineW(), L"nativetun")) openTunAdapter();
    Sleep(20000);
    return 1;
}
