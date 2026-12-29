#include <windows.h>
#include <cwchar>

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

    const char message[] = "Connected to MASQUE server\n";
    DWORD written = 0;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), message, sizeof(message) - 1, &written, nullptr);
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    if (wcsstr(GetCommandLineW(), L"nativetun")) openTunAdapter();
    Sleep(20000);
    return 1;
}
