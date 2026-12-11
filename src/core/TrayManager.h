#pragma once

#include <QObject>
#include <QString>

class QMovie;
class QWindow;

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

class TrayManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool isVisible READ isVisible NOTIFY visibilityChanged)

public:
    explicit TrayManager(QObject *parent = nullptr);
    ~TrayManager() override;

    bool isVisible() const { return m_isAdded; }

    Q_INVOKABLE void showTrayIcon();
    Q_INVOKABLE void hideTrayIcon();
    Q_INVOKABLE void updateToolTip(const QString &tip);
    Q_INVOKABLE void setTunnelConnected(bool connected);
    Q_INVOKABLE void showNotification(const QString &title, const QString &message);
    void setTargetWindow(QWindow *window);
    void setCustomIconSource(const QString &localUrlOrPath);

#ifdef _WIN32
    void handleTrayMessage(LPARAM lParam);
    void showContextMenu();
#endif

signals:
    void visibilityChanged();
    void requestRestoreWindow();
    void requestToggleTunnel();
    void requestQuit();

private:
#ifdef _WIN32
    void createMessageWindow();
    void destroyMessageWindow();

    HWND m_hwndMsg = nullptr;
    HICON m_hIcon = nullptr;
    HICON m_hDynamicIcon = nullptr;
#endif
    QMovie *m_iconMovie = nullptr;
    QWindow *m_targetWindow = nullptr;
    bool m_isAdded = false;
    bool m_tunnelConnected = false;
    QString m_lastToolTip = "YuYuDNS - EAC-Safe DNS & WARP";
};
