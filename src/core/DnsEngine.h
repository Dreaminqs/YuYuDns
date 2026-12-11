#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVector>
#include <QProcess>
#include <QTimer>
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QUdpSocket>
#include <QHostAddress>

struct DnsProfile {
    QString id;
    QString name;
    QString badgeTr;
    QString badgeEn;
    QString descTr;
    QString descEn;
    QString primaryIp;
    QString secondaryIp;
    QString dohUrl;
    int latencyMs{-1};
    bool blocksAds{false};
};

class DnsEngine : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectionStateChanged)
    Q_PROPERTY(bool connecting READ isConnecting NOTIFY connectionStateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString uptimeString READ uptimeString NOTIFY uptimeChanged)

    Q_PROPERTY(int connectionMode READ connectionMode WRITE setConnectionMode NOTIFY connectionModeChanged)
    Q_PROPERTY(bool bypassCampusDomains READ bypassCampusDomains WRITE setBypassCampusDomains NOTIFY bypassCampusDomainsChanged)
    Q_PROPERTY(bool minimizeToTray READ minimizeToTray WRITE setMinimizeToTray NOTIFY minimizeToTrayChanged)

    Q_PROPERTY(QString exitIp READ exitIp NOTIFY tunnelDetailsChanged)
    Q_PROPERTY(QString coloCode READ coloCode NOTIFY tunnelDetailsChanged)
    Q_PROPERTY(QString coloCity READ coloCity NOTIFY tunnelDetailsChanged)
    Q_PROPERTY(int currentLatencyMs READ currentLatencyMs NOTIFY tunnelDetailsChanged)
    Q_PROPERTY(QString activeProtocolLabel READ activeProtocolLabel NOTIFY tunnelDetailsChanged)
    Q_PROPERTY(QString localProxyEndpoint READ localProxyEndpoint CONSTANT)
    Q_PROPERTY(QString localDohEndpoint READ localDohEndpoint CONSTANT)
    Q_PROPERTY(bool localDohActive READ isLocalDohActive NOTIFY localDohActiveChanged)
    Q_PROPERTY(bool warpBinaryAvailable READ isWarpBinaryAvailable CONSTANT)

    Q_PROPERTY(int selectedProfileIndex READ selectedProfileIndex NOTIFY dnsProfilesChanged)
    Q_PROPERTY(QString selectedProfileName READ selectedProfileName NOTIFY dnsProfilesChanged)
    Q_PROPERTY(QString selectedProfilePrimary READ selectedProfilePrimary NOTIFY dnsProfilesChanged)
    Q_PROPERTY(QVariantList dnsProfiles READ dnsProfiles NOTIFY dnsProfilesChanged)
    Q_PROPERTY(bool benchmarking READ isBenchmarking NOTIFY benchmarkingChanged)
    Q_PROPERTY(int fastestProfileIndex READ fastestProfileIndex NOTIFY dnsProfilesChanged)

    Q_PROPERTY(QString customPrimaryIp READ customPrimaryIp NOTIFY customDnsChanged)
    Q_PROPERTY(QString customSecondaryIp READ customSecondaryIp NOTIFY customDnsChanged)
    Q_PROPERTY(QString customDohUrl READ customDohUrl NOTIFY customDnsChanged)

    Q_PROPERTY(QString activeAdapterName READ activeAdapterName NOTIFY systemAdapterChanged)
    Q_PROPERTY(QString activeAdapterDns READ activeAdapterDns NOTIFY systemAdapterChanged)
    Q_PROPERTY(QString systemActionMessage READ systemActionMessage NOTIFY systemActionChanged)
    Q_PROPERTY(bool systemActionSuccess READ systemActionSuccess NOTIFY systemActionChanged)

    Q_PROPERTY(bool dohTestRunning READ isDohTestRunning NOTIFY dohTestChanged)
    Q_PROPERTY(QString dohTestResult READ dohTestResult NOTIFY dohTestChanged)
    Q_PROPERTY(int dohTestLatencyMs READ dohTestLatencyMs NOTIFY dohTestChanged)

public:
    enum ConnectionMode {
        ModeEduroamTcpWarp = 0, // WARP HTTP/2 over TCP 443 + Windows System Proxy (Eduroam & EAC-Safe)
        ModeQuickUdpWarp   = 1, // WARP HTTP/3 over UDP 443 QUIC + Windows System Proxy (Auto-fallbacks to TCP 443)
        ModeLocalDohOnly   = 2, // Local DoH (127.0.0.1:5353) + Local WARP Proxy (127.0.0.1:40808) without System Proxy
        ModeFullSystemTun  = 3  // WinTun adapter + MASQUE HTTP/2 (TCP 443): all apps, games (TCP+UDP) and DNS
    };
    Q_ENUM(ConnectionMode)

    explicit DnsEngine(QObject *parent = nullptr);
    ~DnsEngine() override;

    static void emergencyRestoreSystemProxyStatic();

    QString language() const { return m_language; }
    void setLanguage(const QString &lang);

    bool isConnected() const { return m_connected; }
    bool isConnecting() const { return m_connecting; }
    QString statusText() const { return m_statusText; }
    QString uptimeString() const { return m_uptimeString; }

    int connectionMode() const { return m_connectionMode; }
    void setConnectionMode(int mode);

    bool bypassCampusDomains() const { return m_bypassCampusDomains; }
    void setBypassCampusDomains(bool bypass);

    bool minimizeToTray() const { return m_minimizeToTray; }
    void setMinimizeToTray(bool minimize);

    QString exitIp() const { return m_exitIp; }
    QString coloCode() const { return m_coloCode; }
    QString coloCity() const { return m_coloCity; }
    int currentLatencyMs() const { return m_currentLatencyMs; }
    QString activeProtocolLabel() const { return m_activeProtocolLabel; }
    QString localProxyEndpoint() const { return QString("127.0.0.1:%1").arg(m_proxyPort); }
    QString localDohEndpoint() const { return QString("127.0.0.1:%1").arg(m_dohPort); }
    bool isLocalDohActive() const { return m_localDohActive; }
    bool isWarpBinaryAvailable() const;

    int selectedProfileIndex() const { return m_selectedProfileIndex; }
    QString selectedProfileName() const;
    QString selectedProfilePrimary() const;
    QVariantList dnsProfiles() const;
    bool isBenchmarking() const { return m_benchmarking; }
    int fastestProfileIndex() const { return m_fastestProfileIndex; }

    QString customPrimaryIp() const { return m_customPrimaryIp; }
    QString customSecondaryIp() const { return m_customSecondaryIp; }
    QString customDohUrl() const { return m_customDohUrl; }

    QString activeAdapterName() const { return m_activeAdapterName; }
    QString activeAdapterDns() const { return m_activeAdapterDns; }
    QString systemActionMessage() const { return m_systemActionMessage; }
    bool systemActionSuccess() const { return m_systemActionSuccess; }

    bool isDohTestRunning() const { return m_dohTestRunning; }
    QString dohTestResult() const { return m_dohTestResult; }
    int dohTestLatencyMs() const { return m_dohTestLatencyMs; }

    Q_INVOKABLE void toggleConnection();
    Q_INVOKABLE void connectTunnel();
    Q_INVOKABLE void disconnectTunnel();
    Q_INVOKABLE void refreshPing();

    Q_INVOKABLE void selectDnsProfile(int index);
    Q_INVOKABLE void saveCustomDns(const QString &primaryIp, const QString &secondaryIp, const QString &dohUrl);
    Q_INVOKABLE void runDnsBenchmark();
    Q_INVOKABLE void selectFastestProfile();

    Q_INVOKABLE void testDohDomain(const QString &domain);
    Q_INVOKABLE void refreshSystemAdapterInfo();
    Q_INVOKABLE void applySystemAdapterDns();
    Q_INVOKABLE void resetSystemAdapterDns();
    Q_INVOKABLE void flushDnsCache();
    Q_INVOKABLE void emergencyResetProxy();
    Q_INVOKABLE void regenerateWarpIdentity();
    Q_INVOKABLE void prepareForQuit();

signals:
    void languageChanged();
    void connectionStateChanged();
    void statusTextChanged();
    void uptimeChanged();
    void connectionModeChanged();
    void bypassCampusDomainsChanged();
    void minimizeToTrayChanged();
    void tunnelDetailsChanged();
    void localDohActiveChanged();
    void dnsProfilesChanged();
    void benchmarkingChanged();
    void customDnsChanged();
    void systemAdapterChanged();
    void systemActionChanged();
    void dohTestChanged();

private:
    void initProfiles();
    void loadSettings();
    void saveSettings();
    void recoverDirtyProxyIfNeeded();

    QString findUsqueExecutable() const;
    QString usqueConfigPath() const;
    void startUsqueFlow(bool forceHttp2Fallback = false);
    void launchForMode(const QString &exePath, const QString &configPath, int session, bool useHttp2);
    void launchTunRunner(const QString &exePath, const QString &configPath, int session);
    void pollTunState();
    void verifyTunDirect(int session, int attempt);
    void requestTunStop();
    QString tunDir() const;
    QString tunFile(const QString &prefix, const QString &ext) const;
    QString readTunLogTail() const;
    void launchUsqueProcess(const QString &exePath, const QString &configPath, int session, bool useHttp2);
    void verifyTunnel(int session, int attempt, bool usedHttp2);
    void stopUsqueProcess();

    void applyWindowsSystemProxy(bool enable);
    void notifyWinInetRefresh();

    void startLocalDohServer();
    void stopLocalDohServer();
    void handleLocalDnsPacket();

    static QByteArray buildDnsWireQuery(const QString &domain, quint16 txId = 0x1337);
    static QStringList parseDnsWireARecords(const QByteArray &packet);
    static QString mapColoToCity(const QString &colo, const QString &lang);

    QString trMsg(const QString &tr, const QString &en) const;
    void setStatus(const QString &msg);
    void setSystemFeedback(const QString &msg, bool ok);

    QString m_language = "tr";
    bool m_connected = false;
    bool m_connecting = false;
    QString m_statusText;
    QString m_uptimeString = "00:00:00";

    int m_connectionMode = ModeEduroamTcpWarp;
    bool m_bypassCampusDomains = true;
    bool m_minimizeToTray = true;
    bool m_systemProxyAppliedByUs = false;

    int m_proxyPort = 40808;
    int m_dohPort = 5353;

    QString m_exitIp;
    QString m_coloCode;
    QString m_coloCity;
    int m_currentLatencyMs = -1;
    QString m_activeProtocolLabel;

    QVector<DnsProfile> m_profiles;
    int m_selectedProfileIndex = 0;
    int m_fastestProfileIndex = -1;
    bool m_benchmarking = false;
    int m_pendingBenchmarks = 0;

    QString m_customPrimaryIp = "1.1.1.1";
    QString m_customSecondaryIp = "1.0.0.1";
    QString m_customDohUrl = "https://cloudflare-dns.com/dns-query";

    QString m_activeAdapterName;
    QString m_activeAdapterDns;
    QString m_systemActionMessage;
    bool m_systemActionSuccess = true;

    bool m_dohTestRunning = false;
    QString m_dohTestResult;
    int m_dohTestLatencyMs = -1;

    int m_sessionCounter = 0;
    bool m_verifying = false;
    QProcess *m_usqueProc = nullptr;
    QProcess *m_regProc = nullptr;

    QTimer *m_tunPollTimer = nullptr;
    bool m_tunRunnerActive = false;
    int m_tunSession = -1;
    int m_tunPollTicks = 0;
    QString m_tunToken;

    QTimer *m_uptimeTimer = nullptr;
    QTimer *m_keepaliveTimer = nullptr;
    qint64 m_connectedSinceEpochSec = 0;

    QUdpSocket *m_dohUdpSocket = nullptr;
    bool m_localDohActive = false;
    QNetworkAccessManager *m_dohNam = nullptr;
};
