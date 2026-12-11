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

static void enableWindows11AcrylicGlass(HWND hwnd) {
    if (!hwnd) return;

    BOOL useDark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &useDark, sizeof(useDark));

    // Rounded Windows 11 corners + native DWM shadow
    int cornerPref = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &cornerPref, sizeof(cornerPref));

    // Extend glass frame into client area for translucent QQuickWindow
    MARGINS margins = {-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(hwnd, &margins);

    // Windows 11 native Acrylic translucent backdrop (DWMSBT_TRANSIENTWINDOW = 3)
    int backdropType = 3;
    DwmSetWindowAttribute(hwnd, 38 /*DWMWA_SYSTEMBACKDROP_TYPE*/, &backdropType, sizeof(backdropType));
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
    if (!engine.rootObjects().isEmpty()) {
        if (auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first())) {
            enableWindows11AcrylicGlass(reinterpret_cast<HWND>(win->winId()));
            trayManager.setTargetWindow(win);
            trayManager.setCustomIconSource(dnsEngine.customLogoUrl());
        }
    }
#endif
    QObject::connect(&dnsEngine, &DnsEngine::customLogoChanged, &trayManager, [&]() {
        trayManager.setCustomIconSource(dnsEngine.customLogoUrl());
    });

    return app.exec();
}
