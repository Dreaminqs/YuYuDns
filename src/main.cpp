#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QFont>
#include <QIcon>
#include <cstdlib>

#include "core/DnsEngine.h"
#include "core/TrayManager.h"

#ifdef _WIN32
#include <windows.h>
#include <dwmapi.h>
#endif

#ifdef _WIN32
static BOOL WINAPI consoleCtrlHandler(DWORD) {
    DnsEngine::emergencyRestoreSystemProxyStatic();
    return FALSE;
}

struct ACCENT_POLICY {
    int AccentState;
    int AccentFlags;
    DWORD GradientColor; // AABBGGRR
    int AnimationId;
};

struct WINDOWCOMPOSITIONATTRIBDATA {
    int Attrib;
    PVOID pvData;
    SIZE_T cbData;
};

using SetWindowCompositionAttributeFn = BOOL(WINAPI *)(HWND, WINDOWCOMPOSITIONATTRIBDATA *);

static void applyWindowsAcrylicBlur(HWND hwnd, double opacity01) {
    if (!hwnd) return;

    BOOL useDark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &useDark, sizeof(useDark));

    int cornerPref = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &cornerPref, sizeof(cornerPref));

    HMODULE hUser32 = GetModuleHandleW(L"user32.dll");
    if (!hUser32) return;
    auto setWca = reinterpret_cast<SetWindowCompositionAttributeFn>(
        GetProcAddress(hUser32, "SetWindowCompositionAttribute"));
    if (!setWca) return;

    // Frosted Gaussian Acrylic blur (ACCENT_ENABLE_ACRYLICBLURBEHIND = 4) blurs sharp background text smoothly
    int alphaByte = static_cast<int>(opacity01 * 210.0);
    if (alphaByte < 45) alphaByte = 45;
    if (alphaByte > 238) alphaByte = 238;

    ACCENT_POLICY accent{};
    accent.AccentState = 4; // ACCENT_ENABLE_ACRYLICBLURBEHIND
    accent.AccentFlags = 2;
    accent.GradientColor = (static_cast<DWORD>(alphaByte) << 24) | 0x00241D1B; // ABGR dark charcoal

    WINDOWCOMPOSITIONATTRIBDATA data{};
    data.Attrib = 19; // WCA_ACCENT_POLICY
    data.pvData = &accent;
    data.cbData = sizeof(accent);
    setWca(hwnd, &data);
}
#endif

int main(int argc, char *argv[]) {
#ifdef _WIN32
    HANDLE hMutex = CreateMutexW(nullptr, FALSE, L"Local\\YuYuDNS_SingleInstance_Mutex");
    if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(nullptr, L"YuYuDNS");
        if (existing) {
            ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }
        CloseHandle(hMutex);
        return 0;
    }
    SetConsoleCtrlHandler(consoleCtrlHandler, TRUE);
#endif

    std::atexit(&DnsEngine::emergencyRestoreSystemProxyStatic);

    QQuickWindow::setDefaultAlphaBuffer(true);
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough
    );

    QGuiApplication app(argc, argv);
    app.setApplicationName("YuYuDNS");
    app.setOrganizationName("YuYuDev");
    app.setApplicationVersion("1.1.0");

    QQuickStyle::setStyle("Basic");

    QFont defaultFont("Segoe UI Variable Text", 10);
    defaultFont.setStyleHint(QFont::SansSerif);
    defaultFont.setFamilies({"Segoe UI Variable Text", "Segoe UI", "Inter", "Arial"});
    app.setFont(defaultFont);

    QIcon appIcon(":/qt/qml/YuYuDNS/assets/logo.png");
    if (!appIcon.isNull()) {
        app.setWindowIcon(appIcon);
    }

    DnsEngine dnsEngine;
    TrayManager trayManager;
    trayManager.showTrayIcon();

    QObject::connect(&dnsEngine, &DnsEngine::connectionStateChanged, &trayManager, [&]() {
        trayManager.setTunnelConnected(dnsEngine.isConnected());
        trayManager.updateToolTip(dnsEngine.isConnected()
                                      ? "YuYuDNS • Kalkan Aktif (WARP + DoH)"
                                      : "YuYuDNS • Kalkan Kapalı");
    });

    QObject::connect(&trayManager, &TrayManager::requestToggleTunnel,
                     &dnsEngine, &DnsEngine::toggleConnection);

    QObject::connect(&app, &QCoreApplication::aboutToQuit,
                     &dnsEngine, &DnsEngine::prepareForQuit);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("dnsEngine", &dnsEngine);
    engine.rootContext()->setContextProperty("trayManager", &trayManager);

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection
    );

    engine.loadFromModule("YuYuDNS", "Main");

#ifdef _WIN32
    HWND mainHwnd = nullptr;
    if (!engine.rootObjects().isEmpty()) {
        if (auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first())) {
            mainHwnd = reinterpret_cast<HWND>(win->winId());
            applyWindowsAcrylicBlur(mainHwnd, dnsEngine.glassOpacity());
            trayManager.setTargetWindow(win);
            trayManager.setCustomIconSource(dnsEngine.customLogoUrl());
        }
    }
    QObject::connect(&dnsEngine, &DnsEngine::glassOpacityChanged, &app, [&dnsEngine, mainHwnd]() {
        if (mainHwnd) {
            applyWindowsAcrylicBlur(mainHwnd, dnsEngine.glassOpacity());
        }
    });
#endif
    QObject::connect(&dnsEngine, &DnsEngine::customLogoChanged, &trayManager, [&]() {
        trayManager.setCustomIconSource(dnsEngine.customLogoUrl());
    });

    return app.exec();
}
