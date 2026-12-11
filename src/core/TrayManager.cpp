#include "TrayManager.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QMovie>
#include <QPixmap>
#include <QTimer>
#include <QUrl>
#include <cstring>

#ifdef _WIN32
#include <dwmapi.h>

#define WM_TRAY_NOTIFY   (WM_USER + 210)
#define ID_TRAY_RESTORE  2001
#define ID_TRAY_TOGGLE   2002
#define ID_TRAY_QUIT     2003

static const wchar_t *TRAY_WINDOW_CLASS = L"YuYuDNSTrayMsgClass";

static LRESULT CALLBACK TrayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_TRAY_NOTIFY) {
        auto *mgr = reinterpret_cast<TrayManager*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (mgr) {
            mgr->handleTrayMessage(lParam);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void updateDwmCorners(QWindow *win, bool maximized) {
    if (!win) return;
    HWND hwnd = reinterpret_cast<HWND>(win->winId());
    if (!hwnd) return;
    int cornerPref = maximized ? 1 /*DWMWCP_DONOTROUND*/ : 2 /*DWMWCP_ROUND*/;
    DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &cornerPref, sizeof(cornerPref));
}
#endif

TrayManager::TrayManager(QObject *parent)
    : QObject(parent)
{
}

TrayManager::~TrayManager() {
    hideTrayIcon();
#ifdef _WIN32
    destroyMessageWindow();
#endif
}

#ifdef _WIN32
void TrayManager::createMessageWindow() {
    if (m_hwndMsg) return;

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc = {sizeof(WNDCLASSEXW)};
    wc.lpfnWndProc = TrayWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = TRAY_WINDOW_CLASS;
    RegisterClassExW(&wc);

    m_hwndMsg = CreateWindowExW(0, TRAY_WINDOW_CLASS, L"YuYuDNSTrayMsg",
                                0, 0, 0, 0, 0,
                                HWND_MESSAGE, nullptr, hInst, nullptr);
    if (m_hwndMsg) {
        SetWindowLongPtrW(m_hwndMsg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    }
}

void TrayManager::destroyMessageWindow() {
    if (m_hwndMsg) {
        DestroyWindow(m_hwndMsg);
        m_hwndMsg = nullptr;
    }
}
#endif

void TrayManager::showTrayIcon() {
    if (m_isAdded) return;

#ifdef _WIN32
    createMessageWindow();
    if (!m_hwndMsg) return;

    int cx = GetSystemMetrics(SM_CXSMICON);
    int cy = GetSystemMetrics(SM_CYSMICON);
    if (cx <= 0) cx = 16;
    if (cy <= 0) cy = 16;

    m_hIcon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, cx, cy, LR_DEFAULTCOLOR);
    if (!m_hIcon) {
        QString icoPath = QCoreApplication::applicationDirPath() + "/assets/app.ico";
        std::wstring wIco = QDir::toNativeSeparators(icoPath).toStdWString();
        m_hIcon = (HICON)LoadImageW(nullptr, wIco.c_str(), IMAGE_ICON, cx, cy, LR_LOADFROMFILE);
    }
    if (!m_hIcon) {
        m_hIcon = (HICON)LoadIconW(nullptr, IDI_SHIELD);
    }

    NOTIFYICONDATAW nid = {sizeof(NOTIFYICONDATAW)};
    nid.hWnd = m_hwndMsg;
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_TRAY_NOTIFY;
    nid.hIcon = m_hIcon;
    wcsncpy_s(nid.szTip, m_lastToolTip.toStdWString().c_str(), _TRUNCATE);

    if (Shell_NotifyIconW(NIM_ADD, &nid)) {
        m_isAdded = true;
        emit visibilityChanged();
    }
#else
    m_isAdded = true;
    emit visibilityChanged();
#endif
}

void TrayManager::hideTrayIcon() {
    if (!m_isAdded) return;

#ifdef _WIN32
    if (m_hwndMsg) {
        NOTIFYICONDATAW nid = {sizeof(NOTIFYICONDATAW)};
        nid.hWnd = m_hwndMsg;
        nid.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &nid);
    }
    if (m_hIcon) {
        DestroyIcon(m_hIcon);
        m_hIcon = nullptr;
    }
    if (m_hDynamicIcon) {
        DestroyIcon(m_hDynamicIcon);
        m_hDynamicIcon = nullptr;
    }
#endif

    m_isAdded = false;
    emit visibilityChanged();
}

void TrayManager::setTunnelConnected(bool connected) {
    m_tunnelConnected = connected;
}

void TrayManager::setTargetWindow(QWindow *window) {
    m_targetWindow = window;
    if (!m_targetWindow) return;

    m_prevVisibility = m_targetWindow->visibility();
    m_isMaximized = (m_prevVisibility == QWindow::Maximized);
    m_wasMaximized = m_isMaximized;

    connect(m_targetWindow, &QWindow::visibilityChanged, this, [this](QWindow::Visibility v) {
        if (!m_targetWindow) return;

        if (v == QWindow::Maximized) {
            m_wasMaximized = true;
            if (!m_isMaximized) {
                m_isMaximized = true;
                emit windowMaximizedChanged();
            }
#ifdef _WIN32
            updateDwmCorners(m_targetWindow, true);
#endif
            m_prevVisibility = v;
            return;
        }

        if (v == QWindow::Windowed) {
            // If Windows un-minimized our frameless window via Taskbar / Alt+Tab, restore full Maximized state
            if ((m_prevVisibility == QWindow::Minimized || m_prevVisibility == QWindow::Hidden)
                && m_wasMaximized && !m_restoringMax) {
                m_restoringMax = true;
                m_prevVisibility = QWindow::Maximized;
                QTimer::singleShot(0, this, [this]() {
                    if (m_targetWindow && m_wasMaximized) {
#ifdef _WIN32
                        updateDwmCorners(m_targetWindow, true);
#endif
                        m_targetWindow->showMaximized();
                        m_targetWindow->raise();
                        m_targetWindow->requestActivate();
                    }
                    m_restoringMax = false;
                });
                return;
            }

            m_wasMaximized = false;
            if (m_isMaximized) {
                m_isMaximized = false;
                emit windowMaximizedChanged();
            }
#ifdef _WIN32
            updateDwmCorners(m_targetWindow, false);
#endif
            m_prevVisibility = v;
            return;
        }

        if (v == QWindow::Minimized || v == QWindow::Hidden) {
            m_prevVisibility = v;
        }
    });
}

void TrayManager::syncNativeZoomState(bool zoomed) {
    m_wasMaximized = zoomed;
    if (m_isMaximized != zoomed) {
        m_isMaximized = zoomed;
        emit windowMaximizedChanged();
    }
#ifdef _WIN32
    if (m_targetWindow) {
        updateDwmCorners(m_targetWindow, zoomed);
    }
#endif
}

void TrayManager::minimizeWindow() {
    if (!m_targetWindow) return;
#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(m_targetWindow->winId());
    if (hwnd) {
        m_wasMaximized = (IsZoomed(hwnd) != FALSE) || m_isMaximized;
        ShowWindow(hwnd, SW_MINIMIZE);
        return;
    }
#endif
    if (m_targetWindow->visibility() == QWindow::Maximized || m_isMaximized) {
        m_wasMaximized = true;
    }
    m_targetWindow->showMinimized();
}

void TrayManager::toggleMaximizeWindow() {
    if (!m_targetWindow) return;
#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(m_targetWindow->winId());
    if (hwnd) {
        const bool zoomed = (IsZoomed(hwnd) != FALSE);
        updateDwmCorners(m_targetWindow, !zoomed);
        ShowWindow(hwnd, zoomed ? SW_RESTORE : SW_MAXIMIZE);
        syncNativeZoomState(!zoomed);
        return;
    }
#endif
    if (m_targetWindow->visibility() == QWindow::Maximized || m_isMaximized) {
        syncNativeZoomState(false);
        m_targetWindow->showNormal();
    } else {
        syncNativeZoomState(true);
        m_targetWindow->showMaximized();
    }
}

void TrayManager::restoreTargetWindow() {
    if (!m_targetWindow) return;
#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(m_targetWindow->winId());
    if (hwnd) {
        if (!m_targetWindow->isVisible()) {
            m_targetWindow->show();
        }
        if (IsIconic(hwnd)) {
            ShowWindow(hwnd, SW_RESTORE);
        } else if (m_wasMaximized && !IsZoomed(hwnd)) {
            ShowWindow(hwnd, SW_MAXIMIZE);
        } else {
            ShowWindow(hwnd, SW_SHOW);
        }
        SetForegroundWindow(hwnd);
        syncNativeZoomState(IsZoomed(hwnd) != FALSE);
        m_targetWindow->raise();
        m_targetWindow->requestActivate();
        return;
    }
#endif
    if (m_wasMaximized) {
        m_targetWindow->showMaximized();
    } else {
        m_targetWindow->showNormal();
    }
    m_targetWindow->raise();
    m_targetWindow->requestActivate();
}

#ifdef _WIN32
static HICON createAlphaHIconFromImage(const QImage &img, int targetSize) {
    if (img.isNull() || targetSize <= 0) return nullptr;
    QImage scaled = img.scaled(targetSize, targetSize, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                        .convertToFormat(QImage::Format_ARGB32);

    QImage canvas(targetSize, targetSize, QImage::Format_ARGB32);
    canvas.fill(Qt::transparent);
    {
        const int ox = (targetSize - scaled.width()) / 2;
        const int oy = (targetSize - scaled.height()) / 2;
        for (int y = 0; y < scaled.height(); ++y) {
            std::memcpy(canvas.scanLine(oy + y) + ox * 4, scaled.constScanLine(y), static_cast<size_t>(scaled.width()) * 4);
        }
    }

    BITMAPV5HEADER bi{};
    bi.bV5Size = sizeof(BITMAPV5HEADER);
    bi.bV5Width = targetSize;
    bi.bV5Height = -targetSize; // top-down
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask   = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask  = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    void *lpBits = nullptr;
    HDC hdc = GetDC(nullptr);
    HBITMAP hColor = CreateDIBSection(hdc, reinterpret_cast<BITMAPINFO *>(&bi), DIB_RGB_COLORS, &lpBits, nullptr, 0);
    ReleaseDC(nullptr, hdc);
    if (!hColor || !lpBits) {
        if (hColor) DeleteObject(hColor);
        return nullptr;
    }

    std::memcpy(lpBits, canvas.constBits(), static_cast<size_t>(targetSize) * static_cast<size_t>(targetSize) * 4);
    HBITMAP hMask = CreateBitmap(targetSize, targetSize, 1, 1, nullptr);

    ICONINFO ii{};
    ii.fIcon = TRUE;
    ii.hbmMask = hMask;
    ii.hbmColor = hColor;
    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(hColor);
    if (hMask) DeleteObject(hMask);
    return hIcon;
}
#endif

void TrayManager::setCustomIconSource(const QString &localUrlOrPath) {
    if (m_iconMovie) {
        m_iconMovie->stop();
        m_iconMovie->deleteLater();
        m_iconMovie = nullptr;
    }

    QString localPath = localUrlOrPath.trimmed();
    if (localPath.startsWith("file:", Qt::CaseInsensitive)) {
        localPath = QUrl(localPath).toLocalFile();
    }

    auto applyImageFrame = [this](const QImage &frame) {
        if (frame.isNull()) return;
        if (m_targetWindow && m_targetWindow->isVisible() && m_targetWindow->visibility() != QWindow::Minimized) {
            m_targetWindow->setIcon(QIcon(QPixmap::fromImage(frame)));
        }
#ifdef _WIN32
        if (m_isAdded && m_hwndMsg) {
            int cx = GetSystemMetrics(SM_CXSMICON);
            if (cx <= 0) cx = 16;
            HICON hNew = createAlphaHIconFromImage(frame, cx);
            if (hNew) {
                NOTIFYICONDATAW nid = {sizeof(NOTIFYICONDATAW)};
                nid.hWnd = m_hwndMsg;
                nid.uID = 1;
                nid.uFlags = NIF_ICON;
                nid.hIcon = hNew;
                Shell_NotifyIconW(NIM_MODIFY, &nid);
                if (m_hDynamicIcon) {
                    DestroyIcon(m_hDynamicIcon);
                }
                m_hDynamicIcon = hNew;
            }
        }
#endif
    };

    if (localPath.isEmpty() || !QFileInfo::exists(localPath)) {
        QImage defImg(":/qt/qml/YuYuDNS/assets/header_logo.png");
        if (defImg.isNull()) defImg = QImage(":/qt/qml/YuYuDNS/assets/logo.png");
        applyImageFrame(defImg);
        return;
    }

    if (localPath.endsWith(".gif", Qt::CaseInsensitive)) {
        m_iconMovie = new QMovie(localPath, QByteArray(), this);
        if (m_iconMovie->isValid() && m_iconMovie->frameCount() != 1) {
            connect(m_iconMovie, &QMovie::frameChanged, this, [this, applyImageFrame](int) {
                if (m_iconMovie) {
                    applyImageFrame(m_iconMovie->currentImage());
                }
            });
            m_iconMovie->start();
            applyImageFrame(m_iconMovie->currentImage());
            return;
        }
        m_iconMovie->deleteLater();
        m_iconMovie = nullptr;
    }

    applyImageFrame(QImage(localPath));
}

void TrayManager::updateToolTip(const QString &tip) {
    m_lastToolTip = tip.trimmed().isEmpty() ? "YuYuDNS" : tip.trimmed();

#ifdef _WIN32
    if (!m_isAdded || !m_hwndMsg) return;

    NOTIFYICONDATAW nid = {sizeof(NOTIFYICONDATAW)};
    nid.hWnd = m_hwndMsg;
    nid.uID = 1;
    nid.uFlags = NIF_TIP;
    wcsncpy_s(nid.szTip, m_lastToolTip.toStdWString().c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
#endif
}

void TrayManager::showNotification(const QString &title, const QString &message) {
    if (!m_isAdded) {
        showTrayIcon();
    }

#ifdef _WIN32
    if (!m_hwndMsg) return;

    NOTIFYICONDATAW nid = {sizeof(NOTIFYICONDATAW)};
    nid.hWnd = m_hwndMsg;
    nid.uID = 1;
    nid.uFlags = NIF_INFO;
    wcsncpy_s(nid.szInfoTitle, title.toStdWString().c_str(), _TRUNCATE);
    wcsncpy_s(nid.szInfo, message.toStdWString().c_str(), _TRUNCATE);
    nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &nid);
#endif
}

#ifdef _WIN32
void TrayManager::handleTrayMessage(LPARAM lParam) {
    switch (lParam) {
    case WM_LBUTTONUP:
    case WM_LBUTTONDBLCLK:
        emit requestRestoreWindow();
        break;
    case WM_RBUTTONUP:
    case WM_CONTEXTMENU:
        showContextMenu();
        break;
    default:
        break;
    }
}

void TrayManager::showContextMenu() {
    if (!m_hwndMsg) return;

    POINT pt;
    GetCursorPos(&pt);

    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_RESTORE, L"YuYuDNS Penceresini Aç");
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_TOGGLE,
                m_tunnelConnected ? L"Bağlantıyı Durdur" : L"Tüneli Başlat");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_QUIT, L"Ağ Ayarlarını Sıfırla ve Çık");

    SetForegroundWindow(m_hwndMsg);

    int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                             pt.x, pt.y, 0, m_hwndMsg, nullptr);
    DestroyMenu(hMenu);

    if (cmd == ID_TRAY_RESTORE) {
        emit requestRestoreWindow();
    } else if (cmd == ID_TRAY_TOGGLE) {
        emit requestToggleTunnel();
    } else if (cmd == ID_TRAY_QUIT) {
        emit requestQuit();
    }
}
#endif
