#include <QAbstractNativeEventFilter>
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

static void applyWindowsAcrylicBlur(HWND hwnd, double opacity01, bool isMaximized = false) {
    if (!hwnd) return;

    BOOL useDark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &useDark, sizeof(useDark));

    int cornerPref = isMaximized ? 1 /*DWMWCP_DONOTROUND*/ : 2 /*DWMWCP_ROUND*/;
    DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &cornerPref, sizeof(cornerPref));

    HMODULE hUser32 = GetModuleHandleW(L"user32.dll");
    if (!hUser32) return;
    auto setWca = reinterpret_cast<SetWindowCompositionAttributeFn>(
        GetProcAddress(hUser32, "SetWindowCompositionAttribute"));
    if (!setWca) return;

    int alphaByte = static_cast<int>(opacity01 * 210.0);
    if (alphaByte < 45) alphaByte = 45;
    if (alphaByte > 238) alphaByte = 238;

    ACCENT_POLICY accent{};
    accent.AccentState = 4; // ACCENT_ENABLE_ACRYLICBLURBEHIND
    accent.AccentFlags = 2;
    accent.GradientColor = (static_cast<DWORD>(alphaByte) << 24) | 0x00241D1B;

    WINDOWCOMPOSITIONATTRIBDATA data{};
    data.Attrib = 19; // WCA_ACCENT_POLICY
    data.pvData = &accent;
    data.cbData = sizeof(accent);
    setWca(hwnd, &data);
}

class FramelessWorkAreaFilter : public QAbstractNativeEventFilter {
public:
    HWND targetHwnd = nullptr;
    DnsEngine *dns = nullptr;
    TrayManager *tray = nullptr;

    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override {
        if (!targetHwnd || eventType != "windows_generic_MSG") return false;
        auto *msg = static_cast<MSG *>(message);
        if (!msg || msg->hwnd != targetHwnd) return false;

        // Constrain maximized frameless window to monitor work area so the Windows Taskbar stays visible
        if (msg->message == WM_GETMINMAXINFO) {
            auto *mmi = reinterpret_cast<MINMAXINFO *>(msg->lParam);
            HMONITOR hMon = MonitorFromWindow(targetHwnd, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi{};
            mi.cbSize = sizeof(MONITORINFO);
            if (hMon && GetMonitorInfoW(hMon, &mi)) {
                mmi->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
                mmi->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top;
                mmi->ptMaxSize.x = mi.rcWork.right - mi.rcWork.left;
                mmi->ptMaxSize.y = mi.rcWork.bottom - mi.rcWork.top;
            }
            if (result) *result = 0;
            return true;
        }

        // Refresh DWM Acrylic surface cleanly when restoring or maximizing from taskbar
        if (msg->message == WM_SIZE && (msg->wParam == SIZE_RESTORED || msg->wParam == SIZE_MAXIMIZED)) {
            if (dns) {
                const bool maxNow = (msg->wParam == SIZE_MAXIMIZED) || (tray && tray->isWindowMaximized());
                applyWindowsAcrylicBlur(targetHwnd, dns->glassOpacity(), maxNow);
            }
        }
        return false;
    }
};
#endif

int main(int argc, char *argv[]) {
#ifdef _WIN32
    HANDLE hMutex = CreateMutexW(nullptr, FALSE, L"Local\\YuYuDNS_SingleInstance_Mutex");
    if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(nullptr, L"YuYuDNS");
        if (existing) {
            if (IsIconic(existing)) {
                ShowWindow(existing, SW_RESTORE);
            } else {
                ShowWindow(existing, SW_SHOW);
            }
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

    QIcon appIcon(":/qt/qml/YuYuDNS/assets/header_logo.png");
    if (appIcon.isNull()) appIcon = QIcon(":/qt/qml/YuYuDNS/assets/logo.png");
    if (!appIcon.isNull()) {
        app.setWindowIcon(appIcon);
    }

    DnsEngine dnsEngine;
    TrayManager trayManager;
    trayManager.showTrayIcon();

    QObject::connect(&dnsEngine, &DnsEngine::connectionStateChanged, &trayManager, [&]() {
        trayManager.setTunnelConnected(dnsEngine.isConnected());
        trayManager.updateToolTip(dnsEngine.isConnected()
                                      ? "YuYuDNS • Kalkan Aktif"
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
    static FramelessWorkAreaFilter workAreaFilter;
    HWND mainHwnd = nullptr;
    if (!engine.rootObjects().isEmpty()) {
        if (auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first())) {
            mainHwnd = reinterpret_cast<HWND>(win->winId());
            // Ensure WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU are NOT forcing a native white caption,
            // while WM_GETMINMAXINFO + TrayManager handle work-area maximize and taskbar restore cleanly.
            workAreaFilter.targetHwnd = mainHwnd;
            workAreaFilter.dns = &dnsEngine;
            workAreaFilter.tray = &trayManager;
            app.installNativeEventFilter(&workAreaFilter);

            applyWindowsAcrylicBlur(mainHwnd, dnsEngine.glassOpacity(), false);
            trayManager.setTargetWindow(win);
            trayManager.setCustomIconSource(dnsEngine.customLogoUrl());
        }
    }
    QObject::connect(&dnsEngine, &DnsEngine::glassOpacityChanged, &app, [&dnsEngine, &trayManager, mainHwnd]() {
        if (mainHwnd) {
            applyWindowsAcrylicBlur(mainHwnd, dnsEngine.glassOpacity(), trayManager.isWindowMaximized());
        }
    });
#endif
    QObject::connect(&dnsEngine, &DnsEngine::customLogoChanged, &trayManager, [&]() {
        trayManager.setCustomIconSource(dnsEngine.customLogoUrl());
    });

    return app.exec();
}
