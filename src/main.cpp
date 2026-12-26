#include <QAbstractNativeEventFilter>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QFont>
#include <QFontDatabase>
#include <QIcon>
#include <QTimer>
#include <cstdlib>
#include <cstring>

#include "core/DnsEngine.h"
#include "core/TrayManager.h"
#include "core/UpdateManager.h"
#include "core/UpdateSecurity.h"

#ifdef _WIN32
#include <windows.h>
#include <windowsx.h>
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

static void applyWindowsKurumiFrame(HWND hwnd, bool darkMode, bool isMaximized = false) {
    if (!hwnd) return;

    BOOL useDark = darkMode ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &useDark, sizeof(useDark));

    int cornerPref = isMaximized ? 1 /*DWMWCP_DONOTROUND*/ : 2 /*DWMWCP_ROUND*/;
    DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &cornerPref, sizeof(cornerPref));

    const MARGINS zeroMargins = {0, 0, 0, 0};
    DwmExtendFrameIntoClientArea(hwnd, &zeroMargins);
    int noSystemBackdrop = 1; // DWMSBT_NONE
    DwmSetWindowAttribute(hwnd, 38 /*DWMWA_SYSTEMBACKDROP_TYPE*/, &noSystemBackdrop, sizeof(noSystemBackdrop));
}

class FramelessSnapEventFilter : public QAbstractNativeEventFilter {
public:
    HWND targetHwnd = nullptr;
    QQuickWindow *win = nullptr;
    DnsEngine *dns = nullptr;
    TrayManager *tray = nullptr;

    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override {
        if (!targetHwnd || eventType != "windows_generic_MSG") return false;
        auto *msg = static_cast<MSG *>(message);
        if (!msg || msg->hwnd != targetHwnd) return false;

        switch (msg->message) {
        case WM_NCCALCSIZE: {
            if (msg->wParam == TRUE) {
                auto *ncp = reinterpret_cast<NCCALCSIZE_PARAMS *>(msg->lParam);
                if (IsZoomed(targetHwnd)) {
                    HMONITOR hMon = MonitorFromWindow(targetHwnd, MONITOR_DEFAULTTONEAREST);
                    MONITORINFO mi{};
                    mi.cbSize = sizeof(MONITORINFO);
                    if (hMon && GetMonitorInfoW(hMon, &mi)) {
                        ncp->rgrc[0] = mi.rcWork;
                    }
                }
            }
            if (result) *result = 0;
            return true;
        }

        case WM_NCACTIVATE: {
            if (result) *result = DefWindowProcW(msg->hwnd, msg->message, msg->wParam, -1);
            return true;
        }

        case WM_GETMINMAXINFO: {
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
            const double dpr = win ? win->devicePixelRatio() : 1.0;
            mmi->ptMinTrackSize.x = static_cast<LONG>(900 * dpr);
            mmi->ptMinTrackSize.y = static_cast<LONG>(650 * dpr);
            if (result) *result = 0;
            return true;
        }

        case WM_NCHITTEST: {
            POINT pt = { GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam) };
            ScreenToClient(targetHwnd, &pt);

            RECT rc{};
            GetClientRect(targetHwnd, &rc);
            const int w = rc.right - rc.left;
            const int h = rc.bottom - rc.top;
            const double dpr = win ? win->devicePixelRatio() : 1.0;

            const bool zoomed = (IsZoomed(targetHwnd) != FALSE);
            const int border = zoomed ? 0 : static_cast<int>(6 * dpr);
            const int titleBarH = static_cast<int>(48 * dpr);
            const int rightButtonsW = static_cast<int>(148 * dpr);

            if (!zoomed) {
                const bool onLeft   = (pt.x >= 0 && pt.x < border);
                const bool onRight  = (pt.x <= w && pt.x > w - border);
                const bool onTop    = (pt.y >= 0 && pt.y < border);
                const bool onBottom = (pt.y <= h && pt.y > h - border);

                if (onTop && onLeft)     { if (result) *result = HTTOPLEFT;     return true; }
                if (onTop && onRight)    { if (result) *result = HTTOPRIGHT;    return true; }
                if (onBottom && onLeft)  { if (result) *result = HTBOTTOMLEFT;  return true; }
                if (onBottom && onRight) { if (result) *result = HTBOTTOMRIGHT; return true; }
                if (onLeft)              { if (result) *result = HTLEFT;        return true; }
                if (onRight)             { if (result) *result = HTRIGHT;       return true; }
                if (onTop)               { if (result) *result = HTTOP;         return true; }
                if (onBottom)            { if (result) *result = HTBOTTOM;      return true; }
            }

            if (pt.y >= border && pt.y < titleBarH && pt.x >= border && pt.x < (w - rightButtonsW)) {
                if (result) *result = HTCAPTION;
                return true;
            }

            if (result) *result = HTCLIENT;
            return true;
        }

        case WM_SIZE: {
            if (msg->wParam == SIZE_MAXIMIZED || msg->wParam == SIZE_RESTORED) {
                const bool maxNow = (msg->wParam == SIZE_MAXIMIZED) || (IsZoomed(targetHwnd) != FALSE);
                if (tray) {
                    tray->syncNativeZoomState(maxNow);
                }
                if (dns) {
                    applyWindowsKurumiFrame(targetHwnd, dns->isDarkTheme(), maxNow);
                }
            }
            break;
        }
        default:
            break;
        }
        return false;
    }
};
#endif

int main(int argc, char *argv[]) {
    // Run by the uninstaller after it has killed the app: undo any DNS, route and proxy changes, then exit
    if (argc == 2 && std::strcmp(argv[1], "--restore-network") == 0) {
        DnsEngine::emergencyRestoreSystemProxyStatic();
        return 0;
    }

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
    app.setApplicationVersion("1.1.6");

    QQuickStyle::setStyle("Basic");

    const char *bundledFonts[] = {
        ":/qt/qml/YuYuDNS/assets/fonts/mplus_medium.ttf",
        ":/qt/qml/YuYuDNS/assets/fonts/mplus_bold.ttf",
        ":/qt/qml/YuYuDNS/assets/fonts/mplus_extrabold.ttf",
        ":/qt/qml/YuYuDNS/assets/fonts/yomogi_regular.ttf",
        ":/qt/qml/YuYuDNS/assets/fonts/dmmono_regular.ttf",
        ":/qt/qml/YuYuDNS/assets/fonts/dmmono_medium.ttf"
    };
    for (const char *f : bundledFonts) {
        QFontDatabase::addApplicationFont(QString::fromLatin1(f));
    }

    QFont defaultFont("M PLUS Rounded 1c", 10);
    defaultFont.setStyleHint(QFont::SansSerif);
    defaultFont.setFamilies({"M PLUS Rounded 1c", "Segoe UI Variable Text", "Segoe UI"});
    app.setFont(defaultFont);

    QIcon appIcon(":/qt/qml/YuYuDNS/assets/header_logo.png");
    if (appIcon.isNull()) appIcon = QIcon(":/qt/qml/YuYuDNS/assets/logo.png");
    if (!appIcon.isNull()) {
        app.setWindowIcon(appIcon);
    }

    DnsEngine dnsEngine;
    TrayManager trayManager;
    UpdateManager updateManager;
    trayManager.showTrayIcon();

    QObject::connect(&updateManager, &UpdateManager::requestPrepareForUpdateQuit,
                     &dnsEngine, &DnsEngine::prepareForQuit);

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

    // Silent background update check 3 seconds after launch (same as YuYuInstaller)
    QTimer::singleShot(3000, &updateManager, [&updateManager]() {
        UpdateSecurity::removeStaleDownloadDirs(UpdateSecurity::programDataPath());
        updateManager.checkForUpdates(true);
    });

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("dnsEngine", &dnsEngine);
    engine.rootContext()->setContextProperty("trayManager", &trayManager);
    engine.rootContext()->setContextProperty("updateManager", &updateManager);

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection
    );

    engine.loadFromModule("YuYuDNS", "Main");

#ifdef _WIN32
    static FramelessSnapEventFilter snapFilter;
    HWND mainHwnd = nullptr;
    if (!engine.rootObjects().isEmpty()) {
        if (auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first())) {
            mainHwnd = reinterpret_cast<HWND>(win->winId());

            // 1. Install WM_NCCALCSIZE + WM_NCHITTEST filter first
            snapFilter.targetHwnd = mainHwnd;
            snapFilter.win = win;
            snapFilter.dns = &dnsEngine;
            snapFilter.tray = &trayManager;
            app.installNativeEventFilter(&snapFilter);

            // 2. Enable Aero Snap styles WITHOUT WS_SYSMENU (so DWM caption button bounds width == 0, zero duplicate glyphs!)
            RECT initRc{};
            GetWindowRect(mainHwnd, &initRc);
            const int initW = initRc.right - initRc.left;
            const int initH = initRc.bottom - initRc.top;

            LONG_PTR style = GetWindowLongPtrW(mainHwnd, GWL_STYLE);
            style &= ~(WS_POPUP | WS_SYSMENU);
            style |= (WS_OVERLAPPED | WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
            SetWindowLongPtrW(mainHwnd, GWL_STYLE, style);
            SetWindowPos(mainHwnd, nullptr, initRc.left, initRc.top, initW, initH,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

            applyWindowsKurumiFrame(mainHwnd, dnsEngine.isDarkTheme(), false);

            QObject::connect(&dnsEngine, &DnsEngine::darkThemeChanged, win, [mainHwnd, &dnsEngine]() {
                applyWindowsKurumiFrame(mainHwnd, dnsEngine.isDarkTheme(), IsZoomed(mainHwnd));
            });

            trayManager.setTargetWindow(win);
            trayManager.setCustomIconSource(dnsEngine.customLogoUrl());

            // Release unused QML & GPU staging resources whenever minimized or hidden to system tray
            QObject::connect(win, &QWindow::visibilityChanged, &engine, [win, &engine](QWindow::Visibility v) {
                if (v == QWindow::Minimized || v == QWindow::Hidden) {
                    win->releaseResources();
                    engine.trimComponentCache();
                }
            });
        }
    }
#endif
    QObject::connect(&dnsEngine, &DnsEngine::customLogoChanged, &trayManager, [&]() {
        trayManager.setCustomIconSource(dnsEngine.customLogoUrl());
    });

    const int exitCode = app.exec();
#ifdef _WIN32
    app.removeNativeEventFilter(&snapFilter);
    if (hMutex) {
        CloseHandle(hMutex);
        hMutex = nullptr;
    }
#endif
    return exitCode;
}
