#pragma once

#include "AdapterDns.h"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVector>
#include <QProcess>
#include <QTimer>
#include <QElapsedTimer>
#include <QHash>
#include <QNetworkAccessManager>
#include <functional>
#include <QPointer>
#include <QUdpSocket>
#include <QHostAddress>
#include <QSet>

#include "VpnGateList.h"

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

class HttpProxyBridge;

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
    Q_PROPERTY(QVariantList vpnGateServers READ vpnGateServers NOTIFY vpnGateChanged)
    Q_PROPERTY(int selectedVpnGateIndex READ selectedVpnGateIndex NOTIFY vpnGateChanged)
    Q_PROPERTY(bool vpnGateLoading READ isVpnGateLoading NOTIFY vpnGateChanged)
    Q_PROPERTY(QString vpnGateError READ vpnGateError NOTIFY vpnGateChanged)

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

    Q_PROPERTY(QString customLogoUrl READ customLogoUrl NOTIFY customLogoChanged)
    Q_PROPERTY(bool showLogoInOrb READ showLogoInOrb WRITE setShowLogoInOrb NOTIFY customLogoChanged)
    Q_PROPERTY(double glassOpacity READ glassOpacity WRITE setGlassOpacity NOTIFY glassOpacityChanged)
    Q_PROPERTY(bool darkTheme READ isDarkTheme WRITE setDarkTheme NOTIFY darkThemeChanged)

public:
    enum ConnectionMode {
        ModeEduroamTcpWarp = 0, // WARP HTTP/2 over TCP 443 + Windows System Proxy
        ModeQuickUdpWarp   = 1, // WARP HTTP/3 over UDP 443 QUIC + Windows System Proxy
        ModeLocalDohOnly   = 2, // Local DoH (127.0.0.1:5353) + Local WARP Proxy (127.0.0.1:40808)
        ModeFullSystemTun  = 3, // Native WinTun Layer-3 Adapter + MASQUE HTTP/2 (TCP 443): Games + All Browsers + DNS
        ModeVpnGate        = 4, // VPN Gate Free Community OpenVPN Relays (Live Country Picker)
        ModeByeDpi         = 5  // Driverless User-Mode DPI Bypass (ciadpi SOCKS5 + Clean DNS, 0ms, EAC/Vanguard safe)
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

    QVariantList vpnGateServers() const;
    int selectedVpnGateIndex() const { return m_selectedVpnGateIndex; }
    bool isVpnGateLoading() const { return m_vpnGateLoading; }
    QString vpnGateError() const { return m_vpnGateError; }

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

    QString customLogoUrl() const { return m_customLogoUrl; }
    bool showLogoInOrb() const { return m_showLogoInOrb; }
    void setShowLogoInOrb(bool show);
    double glassOpacity() const { return m_glassOpacity; }
    void setGlassOpacity(double val);

    bool isDarkTheme() const { return m_darkTheme; }
    void setDarkTheme(bool dark);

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
    Q_INVOKABLE void chooseCustomLogo();
    Q_INVOKABLE void resetCustomLogo();
    Q_INVOKABLE void refreshVpnGateServers();
    Q_INVOKABLE void selectVpnGateServer(int index);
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
    void customLogoChanged();
    void glassOpacityChanged();
    void darkThemeChanged();
    void vpnGateChanged();

private:
    void initProfiles();
    void loadSettings();
    void saveSettings();
    void recoverDirtyNetworkIfNeeded();

    QString findUsqueExecutable() const;
    QString findOpenVpnExecutable() const;
    QString findByeDpiExecutable() const;
    void startByeDpiFlow();
    void stopByeDpiProcess();
    void startHttpToSocksBridge();
    void stopHttpToSocksBridge();
    void postDohQuery(const QString &url, const QByteArray &wire,
                      std::function<void(bool answered, const QByteArray &response)> done);
    void resolveHostViaDoh(const QString &host, std::function<void(const QString &ip)> cb);
    void verifyByeDpi(int session, int attempt);
    void applyWindowsSystemProxy(bool enable, bool socksMode = false);
    QString usqueConfigPath() const;
    QString vpnGateCachePath() const;
    void restartTunnelIfActive();
    void updateVpnGateServers(QVector<VpnGateServer> servers);
    void setVpnGatePing(const QString &key, int ms);
    void probeVpnGatePings();
    void startVpnGateTunnel(int retryDepth = 0);
    void stopOpenVpnProcess();
    void verifyVpnGateDirect(int session, int attempt);
    static QString mapCountryCodeToLabel(const QString &cc, const QString &fallback, const QString &lang);
    void startUsqueFlow(bool forceHttp2Fallback = false);
    void launchForMode(const QString &exePath, const QString &configPath, int session, bool useHttp2);
    void launchUsqueProcess(const QString &exePath, const QString &configPath, int session, bool useHttp2);
    void launchNativeTunProcess(const QString &exePath, const QString &configPath, int session);
    bool configureNativeTunRoutesAndDns(const QString &endpointIp, const QString &dns1, const QString &dns2);
    void teardownNativeTunRoutesAndDns();
    void saveTunBackup();
    void followPhysicalNetwork();
    bool dropEngineConnections(bool onlyFromLostAddresses);
    void engineReconnected();
    void watchNetworkChanges();
    void stopWatchingNetworkChanges();
    void verifyTunnel(int session, int attempt, bool usedHttp2);
    void verifyTunDirect(int session, int attempt);
    void stopUsqueProcess();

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
    void handleProbeResult(int session, bool answered, int latencyMs);
    // The tunnel was up but nothing gets through now. It is left running, so the engine can recover and nothing leaks.
    bool isLinkDown() const { return m_connecting && m_linkDownSession == m_sessionCounter; }

    friend class TestDnsEngine;
    friend class TestLiveNetwork;

    QString m_language = "tr";
    bool m_connected = false;
    bool m_connecting = false;
    QString m_statusText;
    QString m_uptimeString = "00:00:00";

    int m_connectionMode = ModeFullSystemTun;
    bool m_bypassCampusDomains = true;
    bool m_minimizeToTray = true;
    bool m_systemProxyAppliedByUs = false;
    bool m_tunRoutesApplied = false;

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

    QVector<VpnGateServer> m_vpnGateServers;
    int m_selectedVpnGateIndex = -1;
    QSet<QString> m_vpnGateProbed;
    bool m_vpnGateLoading = false;
    QString m_vpnGateError;
    QProcess *m_ovpnProc = nullptr;
    QProcess *m_byeDpiProc = nullptr;
    HttpProxyBridge *m_httpBridge = nullptr;
    bool m_dohFallbackReported = false;
    struct HostCacheEntry {
        QString ip;
        qint64 expiresAtMs = 0;
    };
    QHash<QString, HostCacheEntry> m_dohHostCache;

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

    QString m_customLogoUrl;
    bool m_showLogoInOrb = false;
    double m_glassOpacity = 0.62;
    bool m_darkTheme = true;

    int m_sessionCounter = 0;
    bool m_verifying = false;
    QProcess *m_usqueProc = nullptr;
    QProcess *m_regProc = nullptr;

    quint64 m_savedPhysLuidValue = 0;
    quint32 m_savedPhysNextHopIpv4 = 0;
    QString m_savedPhysGuidStr;
    AdapterDnsBackup m_adapterDnsBackup;
    QString m_savedEndpointIp;

    QTimer *m_uptimeTimer = nullptr;
    QTimer *m_keepaliveTimer = nullptr;
    QTimer *m_restartTimer = nullptr;
    QTimer *m_networkChangeTimer = nullptr;
    void *m_networkChangeHandle = nullptr;
    qint64 m_connectedSinceEpochSec = 0;

    int m_probedSession = -1; // the session that has answered a check, and the checks it has failed since
    int m_failedProbes = 0;
    int m_linkDownSession = -1;
    QString m_statusBeforeLinkDown;

    QUdpSocket *m_dohUdpSocket = nullptr;
    bool m_localDohActive = false;
    QNetworkAccessManager *m_dohNam = nullptr;
    QNetworkAccessManager *m_pingNam = nullptr;

    struct DnsCacheEntry {
        QByteArray response;
        qint64 expiresAtMs = 0;
    };
    QHash<QByteArray, DnsCacheEntry> m_dnsCache;
};
