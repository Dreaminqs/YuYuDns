#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <wininet.h>
#include <shlobj.h>
#include <commdlg.h>
#endif

#include "DnsEngine.h"
#include "AdapterDns.h"
#include "HttpProxyBridge.h"
#include "OvpnSanitizer.h"
#include "WinProxy.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <memory>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkDatagram>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTcpSocket>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>
#include <QVariantMap>

namespace {

constexpr int kProbeIntervalMs = 25000;
constexpr int kProbeIntervalSuspiciousMs = 5000;

} // namespace

#ifdef _WIN32
namespace {

struct PhysicalRouteInfo {
    bool valid = false;
    NET_LUID luid{};
    GUID guid{};
    IN_ADDR gatewayIpv4{};
    QString friendlyName;
    QString currentDnsList;
};

static QString ipv4ToString(const IN_ADDR &addr) {
    char buf[INET_ADDRSTRLEN] = {};
    if (inet_ntop(AF_INET, const_cast<IN_ADDR *>(&addr), buf, sizeof(buf))) {
        return QString::fromLatin1(buf);
    }
    return QString();
}

static bool findBestPhysicalDefaultRoute(PhysicalRouteInfo &outInfo) {
    outInfo = PhysicalRouteInfo{};

    PMIB_IPFORWARD_TABLE2 pTable = nullptr;
    if (GetIpForwardTable2(AF_INET, &pTable) != NO_ERROR || !pTable) {
        return false;
    }

    ULONG bestMetric = 0xFFFFFFFF;
    bool found = false;
    NET_LUID bestLuid{};
    IN_ADDR bestGw{};

    for (ULONG i = 0; i < pTable->NumEntries; ++i) {
        const MIB_IPFORWARD_ROW2 &row = pTable->Table[i];
        if (row.DestinationPrefix.Prefix.si_family != AF_INET) continue;
        if (row.DestinationPrefix.PrefixLength != 0) continue;
        if (row.NextHop.Ipv4.sin_addr.S_un.S_addr == 0) continue;

        wchar_t aliasBuf[NDIS_IF_MAX_STRING_SIZE + 1] = {};
        if (ConvertInterfaceLuidToAlias(&row.InterfaceLuid, aliasBuf, NDIS_IF_MAX_STRING_SIZE + 1) == NO_ERROR) {
            const QString alias = QString::fromWCharArray(aliasBuf);
            if (alias.compare("YuYuDNS", Qt::CaseInsensitive) == 0) continue;
        }

        MIB_IPINTERFACE_ROW ifRow{};
        InitializeIpInterfaceEntry(&ifRow);
        ifRow.Family = AF_INET;
        ifRow.InterfaceLuid = row.InterfaceLuid;
        ULONG combined = row.Metric;
        if (GetIpInterfaceEntry(&ifRow) == NO_ERROR) {
            combined += ifRow.Metric;
        }

        if (!found || combined < bestMetric) {
            found = true;
            bestMetric = combined;
            bestLuid = row.InterfaceLuid;
            bestGw = row.NextHop.Ipv4.sin_addr;
        }
    }
    FreeMibTable(pTable);

    if (!found) return false;

    GUID guid{};
    if (ConvertInterfaceLuidToGuid(&bestLuid, &guid) != NO_ERROR) {
        return false;
    }

    outInfo.valid = true;
    outInfo.luid = bestLuid;
    outInfo.guid = guid;
    outInfo.gatewayIpv4 = bestGw;

    ULONG bufLen = 32768;
    QByteArray addrBuf(static_cast<int>(bufLen), 0);
    auto *pAddresses = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(addrBuf.data());
    DWORD rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr, pAddresses, &bufLen);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        addrBuf.resize(static_cast<int>(bufLen));
        pAddresses = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(addrBuf.data());
        rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr, pAddresses, &bufLen);
    }

    if (rc == NO_ERROR) {
        for (auto *curr = pAddresses; curr != nullptr; curr = curr->Next) {
            if (curr->Luid.Value == bestLuid.Value) {
                outInfo.friendlyName = QString::fromWCharArray(curr->FriendlyName);
                QStringList dnsServers;
                for (auto *d = curr->FirstDnsServerAddress; d != nullptr; d = d->Next) {
                    if (d->Address.lpSockaddr && d->Address.lpSockaddr->sa_family == AF_INET) {
                        auto *sa = reinterpret_cast<sockaddr_in *>(d->Address.lpSockaddr);
                        const QString ip = ipv4ToString(sa->sin_addr);
                        if (!ip.isEmpty() && !dnsServers.contains(ip)) {
                            dnsServers.append(ip);
                        }
                    }
                }
                outInfo.currentDnsList = dnsServers.isEmpty() ? QStringLiteral("DHCP (Auto)") : dnsServers.join(", ");
                break;
            }
        }
    }

    if (outInfo.friendlyName.isEmpty()) {
        wchar_t aliasBuf[NDIS_IF_MAX_STRING_SIZE + 1] = {};
        if (ConvertInterfaceLuidToAlias(&bestLuid, aliasBuf, NDIS_IF_MAX_STRING_SIZE + 1) == NO_ERROR) {
            outInfo.friendlyName = QString::fromWCharArray(aliasBuf);
        }
    }
    return true;
}

// Keeps the tunnel's own traffic to its server on the physical network instead of inside the tunnel
static MIB_IPFORWARD_ROW2 endpointRoute(const QString &endpointIp, quint64 physLuid, quint32 gatewayIpv4) {
    MIB_IPFORWARD_ROW2 r{};
    InitializeIpForwardEntry(&r);
    r.InterfaceLuid.Value = physLuid;
    r.DestinationPrefix.Prefix.si_family = AF_INET;
    inet_pton(AF_INET, endpointIp.toLatin1().constData(), &r.DestinationPrefix.Prefix.Ipv4.sin_addr);
    r.DestinationPrefix.PrefixLength = 32;
    r.NextHop.si_family = AF_INET;
    r.NextHop.Ipv4.sin_addr.S_un.S_addr = gatewayIpv4;
    r.Metric = 1;
    r.Protocol = MIB_IPPROTO_NETMGMT;
    return r;
}

static bool setDnsForGuid(const GUID &guid, const QString &commaSeparatedDns) {
    DNS_INTERFACE_SETTINGS settings{};
    settings.Version = DNS_INTERFACE_SETTINGS_VERSION1;
    settings.Flags = DNS_SETTING_NAMESERVER;

    // An empty string returns the adapter to the servers from DHCP
    std::wstring wNs = commaSeparatedDns.trimmed().toStdWString();
    settings.NameServer = wNs.data();

    return SetInterfaceDnsSettings(guid, &settings) == NO_ERROR;
}

static bool restoreAdapterDns(const AdapterDnsBackup &backup) {
    const QUuid quuid(backup.guid);
    if (quuid.isNull()) return true;
    return AdapterDns::restore(backup, [&](const QString &servers) { return setDnsForGuid(quuid, servers); });
}

static void flushWindowsDnsCacheFast() {
    using DnsFlushFn = BOOL(WINAPI *)();
    HMODULE hDns = GetModuleHandleW(L"dnsapi.dll");
    if (!hDns) hDns = LoadLibraryW(L"dnsapi.dll");
    if (hDns) {
        auto fn = reinterpret_cast<DnsFlushFn>(GetProcAddress(hDns, "DnsFlushResolverCache"));
        if (fn) fn();
    }
}

static bool hasPhysicalIpv6DefaultRoute() {
    PMIB_IPFORWARD_TABLE2 pTable = nullptr;
    if (GetIpForwardTable2(AF_INET6, &pTable) != NO_ERROR || !pTable) {
        return false;
    }
    bool found = false;
    for (ULONG i = 0; i < pTable->NumEntries; ++i) {
        const MIB_IPFORWARD_ROW2 &row = pTable->Table[i];
        if (row.DestinationPrefix.Prefix.si_family != AF_INET6) continue;
        if (row.DestinationPrefix.PrefixLength != 0) continue;

        wchar_t aliasBuf[NDIS_IF_MAX_STRING_SIZE + 1] = {};
        if (ConvertInterfaceLuidToAlias(&row.InterfaceLuid, aliasBuf, NDIS_IF_MAX_STRING_SIZE + 1) == NO_ERROR) {
            if (QString::fromWCharArray(aliasBuf).compare("YuYuDNS", Qt::CaseInsensitive) == 0) continue;
        }
        found = true;
        break;
    }
    FreeMibTable(pTable);
    return found;
}

static void restoreSystemProxyFromBackup(QSettings &appCfg) {
    WinProxy::apply(WinProxy::loadBackup(appCfg));
    appCfg.setValue("ProxyBackup/dirty", false);
    appCfg.sync();
}

} // namespace
#endif

DnsEngine::DnsEngine(QObject *parent)
    : QObject(parent)
    , m_dohNam(new QNetworkAccessManager(this))
    , m_pingNam(new QNetworkAccessManager(this))
{
    initProfiles();
    recoverDirtyNetworkIfNeeded();
    loadSettings();
    {
        QFile cacheFile(vpnGateCachePath());
        if (cacheFile.open(QIODevice::ReadOnly)) {
            updateVpnGateServers(VpnGateList::rank(VpnGateList::parseRows(cacheFile.readAll())));
        }
    }

    m_statusText = trMsg("Hazır • Kalkan Devre Dışı", "Ready • Shield Inactive");
    m_activeProtocolLabel = trMsg("Beklemede", "Standby");

    m_uptimeTimer = new QTimer(this);
    m_uptimeTimer->setInterval(1000);
    connect(m_uptimeTimer, &QTimer::timeout, this, [this]() {
        if (!m_connected || m_connectedSinceEpochSec <= 0) return;
        qint64 secs = QDateTime::currentSecsSinceEpoch() - m_connectedSinceEpochSec;
        if (secs < 0) secs = 0;
        qint64 h = secs / 3600;
        qint64 m = (secs % 3600) / 60;
        qint64 s = secs % 60;
        m_uptimeString = QString("%1:%2:%3")
                             .arg(h, 2, 10, QChar('0'))
                             .arg(m, 2, 10, QChar('0'))
                             .arg(s, 2, 10, QChar('0'));
        emit uptimeChanged();
    });

    m_keepaliveTimer = new QTimer(this);
    m_keepaliveTimer->setInterval(kProbeIntervalMs);
    connect(m_keepaliveTimer, &QTimer::timeout, this, [this]() {
        if (m_connected || isLinkDown()) {
            refreshPing();
        }
    });

    m_restartTimer = new QTimer(this);
    m_restartTimer->setSingleShot(true);
    m_restartTimer->setInterval(300);
    connect(m_restartTimer, &QTimer::timeout, this, &DnsEngine::connectTunnel);

    watchNetworkChanges();

    startLocalDohServer();
    QTimer::singleShot(150, this, &DnsEngine::refreshSystemAdapterInfo);
}

DnsEngine::~DnsEngine() {
    prepareForQuit();
}

void DnsEngine::prepareForQuit() {
    m_restartTimer->stop();
    stopWatchingNetworkChanges();
    stopLocalDohServer();
    stopUsqueProcess();
    stopOpenVpnProcess();
    stopByeDpiProcess();
    teardownNativeTunRoutesAndDns();
    if (m_systemProxyAppliedByUs) {
        applyWindowsSystemProxy(false);
    }
}

#ifdef _WIN32
// Undoes what a full-system tunnel left behind. False if the DNS servers could not be put back; the backup then stays.
static bool restoreTunBackup(QSettings &appCfg) {
    if (!appCfg.value("TunBackup/dirty", false).toBool()) return true;

    const AdapterDnsBackup dnsBackup = AdapterDns::loadBackup(appCfg);
    const QString epIp = appCfg.value("TunBackup/endpointIp", "").toString();
    const quint64 luidVal = appCfg.value("TunBackup/physLuid", 0).toULongLong();
    const quint32 gwIpv4 = appCfg.value("TunBackup/physGw", 0).toUInt();

    bool dnsRestored = true;
    if (!dnsBackup.applied.isEmpty()) {
        dnsRestored = restoreAdapterDns(dnsBackup);
    } else if (const QUuid quuid(dnsBackup.guid); !quuid.isNull()) {
        // Left behind by a version up to 1.1.6, which did not record the network
        setDnsForGuid(quuid, appCfg.value("TunBackup/prevStaticDns").toString());
    }
    if (!epIp.isEmpty() && luidVal != 0) {
        const MIB_IPFORWARD_ROW2 r = endpointRoute(epIp, luidVal, gwIpv4);
        DeleteIpForwardEntry2(&r);
    }
    appCfg.setValue("TunBackup/dirty", !dnsRestored); // try again on the next start
    appCfg.sync();
    return dnsRestored;
}

#endif

void DnsEngine::emergencyRestoreSystemProxyStatic() {
#ifdef _WIN32
    QSettings appCfg("YuYuDev", "YuYuDNS");

    if (appCfg.value("ProxyBackup/dirty", false).toBool()) {
        restoreSystemProxyFromBackup(appCfg);

        InternetSetOptionW(nullptr, INTERNET_OPTION_SETTINGS_CHANGED, nullptr, 0);
        InternetSetOptionW(nullptr, INTERNET_OPTION_REFRESH, nullptr, 0);
        SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0,
                            reinterpret_cast<LPARAM>(L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings"),
                            SMTO_ABORTIFHUNG, 1000, nullptr);
    }

    restoreTunBackup(appCfg);
#endif
}

void DnsEngine::recoverDirtyNetworkIfNeeded() {
    emergencyRestoreSystemProxyStatic();
}

void DnsEngine::initProfiles() {
    m_profiles.clear();

    m_profiles.push_back({
        "cloudflare",
        "Cloudflare 1.1.1.1",
        "Ultra Hızlı • Önerilen",
        "Ultra Fast • Recommended",
        "Düşük gecikmeli küresel Anycast şifreli DNS ve oyun/yayın dostu yönlendirme.",
        "Low-latency global Anycast encrypted DNS optimized for streaming and gaming.",
        "1.1.1.1",
        "1.0.0.1",
        "https://cloudflare-dns.com/dns-query",
        -1,
        false
    });

    m_profiles.push_back({
        "google",
        "Google Public DNS",
        "Yüksek Kararlılık",
        "High Reliability",
        "Yüksek erişilebilirliğe sahip küresel CDN uyumlu şifreli DNS altyapısı.",
        "Globally distributed high-uptime encrypted DNS infrastructure.",
        "8.8.8.8",
        "8.8.4.4",
        "https://dns.google/dns-query",
        -1,
        false
    });

    m_profiles.push_back({
        "adguard",
        "AdGuard DNS",
        "Reklam & İzleyici Engelleyici",
        "Ad & Tracker Blocker",
        "Web sitelerindeki reklam, açılır pencere ve izleyici alan adlarını DNS katmanında engeller.",
        "Blocks intrusive ad, pop-up, and tracker domains directly at the encrypted DNS layer.",
        "94.140.14.14",
        "94.140.15.15",
        "https://dns.adguard-dns.com/dns-query",
        -1,
        true
    });

    m_profiles.push_back({
        "opendns",
        "Cisco OpenDNS",
        "Güvenlik & Hızlı Yanıt",
        "Security & Fast Response",
        "Cisco altyapısıyla oltalama korumalı, tüm bağlantı modlarıyla uyumlu şifreli DNS.",
        "Cisco-backed phishing protection and reliable encrypted DNS across all modes.",
        "208.67.222.222",
        "208.67.220.220",
        "https://doh.opendns.com/dns-query",
        -1,
        false
    });

    m_profiles.push_back({
        "controld",
        "Control D DNS",
        "Sıfır Kayıt • Gizlilik",
        "Zero-Log Privacy",
        "Kayıt tutmayan, tüm ağ ve tünel modlarıyla tam uyumlu modern şifreli DNS.",
        "Zero-logging modern encrypted DNS fully compatible with all network and tunnel modes.",
        "76.76.2.0",
        "76.76.10.0",
        "https://freedns.controld.com/p0",
        -1,
        false
    });

    m_profiles.push_back({
        "custom",
        "Özel DNS / Custom DoH",
        "Kullanıcı Tanımlı",
        "User Defined",
        "Kendi tercih ettiğiniz IPv4 DNS ve şifreli DoH sunucu adresini kullanın.",
        "Configure your own custom IPv4 DNS servers and RFC 8484 DoH endpoint.",
        m_customPrimaryIp,
        m_customSecondaryIp,
        m_customDohUrl,
        -1,
        false
    });
}

void DnsEngine::loadSettings() {
    QSettings s("YuYuDev", "YuYuDNS");
    m_language = s.value("General/language", "tr").toString();
    m_connectionMode = s.value("Tunnel/mode", ModeFullSystemTun).toInt();
    if (s.value("Tunnel/schemaRev", 1).toInt() < 2) {
        m_connectionMode = ModeFullSystemTun;
        s.setValue("Tunnel/mode", ModeFullSystemTun);
        s.setValue("Tunnel/schemaRev", 2);
    }
    if (m_connectionMode < 0 || m_connectionMode > 5) m_connectionMode = ModeFullSystemTun;
    m_bypassCampusDomains = s.value("Tunnel/bypassCampus", true).toBool();
    m_minimizeToTray = s.value("General/minimizeToTray", true).toBool();

    m_selectedProfileIndex = s.value("Dns/selectedProfile", 0).toInt();
    if (m_selectedProfileIndex < 0 || m_selectedProfileIndex >= m_profiles.size()) {
        m_selectedProfileIndex = 0;
    }

    m_customPrimaryIp = s.value("Dns/customPrimary", "1.1.1.1").toString();
    m_customSecondaryIp = s.value("Dns/customSecondary", "1.0.0.1").toString();
    m_customDohUrl = s.value("Dns/customDoh", "https://cloudflare-dns.com/dns-query").toString();

    m_showLogoInOrb = s.value("General/showLogoInOrb", false).toBool();
    m_darkTheme = s.value("General/darkTheme", true).toBool();
    if (s.value("General/glassRev", 1).toInt() < 5) {
        s.setValue("General/glassOpacity", 0.62);
        s.setValue("General/glassRev", 5);
    }
    m_glassOpacity = 0.62;
    const QString savedLogoPath = s.value("General/customLogoPath", "").toString();
    if (!savedLogoPath.isEmpty() && QFileInfo::exists(savedLogoPath)) {
        m_customLogoUrl = QUrl::fromLocalFile(savedLogoPath).toString();
    } else {
        const QString bundledGif = QCoreApplication::applicationDirPath() + "/assets/logo.gif";
        if (QFileInfo::exists(bundledGif)) {
            m_customLogoUrl = QUrl::fromLocalFile(bundledGif).toString();
        }
    }

    if (!m_profiles.isEmpty()) {
        DnsProfile &cust = m_profiles.last();
        cust.primaryIp = m_customPrimaryIp;
        cust.secondaryIp = m_customSecondaryIp;
        cust.dohUrl = m_customDohUrl;
    }
}

void DnsEngine::saveSettings() {
    QSettings s("YuYuDev", "YuYuDNS");
    s.setValue("General/language", m_language);
    s.setValue("Tunnel/mode", m_connectionMode);
    s.setValue("Tunnel/schemaRev", 2);
    s.setValue("Tunnel/bypassCampus", m_bypassCampusDomains);
    s.setValue("General/minimizeToTray", m_minimizeToTray);
    s.setValue("Dns/selectedProfile", m_selectedProfileIndex);
    s.setValue("Dns/customPrimary", m_customPrimaryIp);
    s.setValue("Dns/customSecondary", m_customSecondaryIp);
    s.setValue("Dns/customDoh", m_customDohUrl);
    s.setValue("General/showLogoInOrb", m_showLogoInOrb);
    s.setValue("General/glassOpacity", m_glassOpacity);
    s.setValue("General/darkTheme", m_darkTheme);
    s.sync();
}

QString DnsEngine::trMsg(const QString &tr, const QString &en) const {
    return (m_language == "en") ? en : tr;
}

void DnsEngine::setStatus(const QString &msg) {
    if (m_statusText != msg) {
        m_statusText = msg;
        emit statusTextChanged();
    }
}

void DnsEngine::setSystemFeedback(const QString &msg, bool ok) {
    m_systemActionMessage = msg;
    m_systemActionSuccess = ok;
    emit systemActionChanged();
}

void DnsEngine::setLanguage(const QString &lang) {
    QString clean = (lang == "en") ? "en" : "tr";
    if (m_language != clean) {
        m_language = clean;
        saveSettings();
        if (!m_coloCode.isEmpty()) {
            m_coloCity = mapColoToCity(m_coloCode, m_language);
            emit tunnelDetailsChanged();
        }
        if (!m_connected && !m_connecting) {
            setStatus(trMsg("Hazır • Kalkan Devre Dışı", "Ready • Shield Inactive"));
        }
        emit languageChanged();
        emit dnsProfilesChanged();
        emit vpnGateChanged();
    }
}

void DnsEngine::setConnectionMode(int mode) {
    if (mode < 0 || mode > 5 || m_connectionMode == mode) return;
    m_connectionMode = mode;
    saveSettings();
    emit connectionModeChanged();

    if (m_connectionMode == ModeVpnGate && m_vpnGateServers.isEmpty() && !m_vpnGateLoading) {
        refreshVpnGateServers();
    }

    restartTunnelIfActive();
}

void DnsEngine::setBypassCampusDomains(bool bypass) {
    if (m_bypassCampusDomains == bypass) return;
    m_bypassCampusDomains = bypass;
    saveSettings();
    emit bypassCampusDomainsChanged();

    if (m_connected && (m_connectionMode == ModeEduroamTcpWarp || m_connectionMode == ModeQuickUdpWarp || m_connectionMode == ModeByeDpi)) {
        applyWindowsSystemProxy(true, false);
    }
}

void DnsEngine::setMinimizeToTray(bool minimize) {
    if (m_minimizeToTray == minimize) return;
    m_minimizeToTray = minimize;
    saveSettings();
    emit minimizeToTrayChanged();
}

void DnsEngine::setDarkTheme(bool dark) {
    if (m_darkTheme == dark) return;
    m_darkTheme = dark;
    saveSettings();
    emit darkThemeChanged();
}

QString DnsEngine::selectedProfileName() const {
    if (m_selectedProfileIndex >= 0 && m_selectedProfileIndex < m_profiles.size()) {
        return m_profiles[m_selectedProfileIndex].name;
    }
    return "Cloudflare 1.1.1.1";
}

QString DnsEngine::selectedProfilePrimary() const {
    if (m_selectedProfileIndex >= 0 && m_selectedProfileIndex < m_profiles.size()) {
        return m_profiles[m_selectedProfileIndex].primaryIp;
    }
    return "1.1.1.1";
}

QVariantList DnsEngine::dnsProfiles() const {
    QVariantList list;
    for (int i = 0; i < m_profiles.size(); ++i) {
        const auto &p = m_profiles[i];
        QVariantMap m;
        m["index"] = i;
        m["id"] = p.id;
        m["name"] = p.name;
        m["badge"] = (m_language == "en") ? p.badgeEn : p.badgeTr;
        m["description"] = (m_language == "en") ? p.descEn : p.descTr;
        m["primaryIp"] = p.primaryIp;
        m["secondaryIp"] = p.secondaryIp;
        m["dohUrl"] = p.dohUrl;
        m["latencyMs"] = p.latencyMs;
        m["blocksAds"] = p.blocksAds;
        m["isSelected"] = (i == m_selectedProfileIndex);
        m["isFastest"] = (i == m_fastestProfileIndex && p.latencyMs > 0);
        list.append(m);
    }
    return list;
}

QString DnsEngine::findUsqueExecutable() const {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + "/usque.exe",
        appDir + "/bin/usque.exe",
        appDir + "/../bin/usque.exe"
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c)) {
            return QFileInfo(c).absoluteFilePath();
        }
    }
    return QString();
}

bool DnsEngine::isWarpBinaryAvailable() const {
    return !findUsqueExecutable().isEmpty();
}

QString DnsEngine::usqueConfigPath() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty()) {
        dir = QDir::homePath() + "/AppData/Roaming/YuYuDev/YuYuDNS";
    }
    dir += "/usque";
    QDir().mkpath(dir);
    return QDir::toNativeSeparators(dir + "/config.json");
}

void DnsEngine::toggleConnection() {
    if (m_connected || m_connecting) {
        disconnectTunnel();
    } else {
        connectTunnel();
    }
}

void DnsEngine::connectTunnel() {
    if (m_connected || m_connecting) return;

    startLocalDohServer();
    if (m_connectionMode == ModeVpnGate) {
        startVpnGateTunnel();
    } else if (m_connectionMode == ModeByeDpi) {
        startByeDpiFlow();
    } else {
        startUsqueFlow(false);
    }
}

void DnsEngine::restartTunnelIfActive() {
    // Also covers an attempt in progress: it was started with the previous settings.
    // A restart that is still pending will pick up the new settings by itself.
    if (!m_connected && !m_connecting) return;
    disconnectTunnel();
    m_restartTimer->start();
}

void DnsEngine::disconnectTunnel() {
    m_restartTimer->stop();
    stopUsqueProcess();
    stopOpenVpnProcess();
    stopByeDpiProcess();
    teardownNativeTunRoutesAndDns();

    if (m_systemProxyAppliedByUs) {
        applyWindowsSystemProxy(false);
    }

    m_uptimeTimer->stop();
    m_keepaliveTimer->stop();
    m_connected = false;
    m_connecting = false;
    m_uptimeString = "00:00:00";
    m_exitIp.clear();
    m_coloCode.clear();
    m_coloCity.clear();
    m_currentLatencyMs = -1;
    m_activeProtocolLabel = trMsg("Beklemede", "Standby");

    m_dohNam->setProxy(QNetworkProxy::NoProxy);
    m_dohNam->clearConnectionCache();
    m_pingNam->setProxy(QNetworkProxy::NoProxy);
    m_pingNam->clearConnectionCache();
    m_dnsCache.clear();

    setStatus(trMsg("Kalkan Kapatıldı • Ağ Ayarları Normale Döndü",
                    "Shield Disconnected • Network Settings Restored"));
    emit connectionStateChanged();
    emit uptimeChanged();
    emit tunnelDetailsChanged();
    QTimer::singleShot(200, this, &DnsEngine::refreshSystemAdapterInfo);
}

void DnsEngine::startUsqueFlow(bool forceHttp2Fallback) {
    const QString exePath = findUsqueExecutable();
    if (exePath.isEmpty()) {
        setStatus(trMsg("Hata: usque.exe tünel motoru bulunamadı!",
                        "Error: usque.exe tunnel engine not found!"));
        return;
    }

    const int session = ++m_sessionCounter;
    m_connecting = true;
    m_connected = false;
    emit connectionStateChanged();

    const bool useHttp2 = forceHttp2Fallback || (m_connectionMode != ModeQuickUdpWarp);
    if (m_connectionMode == ModeFullSystemTun) {
        setStatus(trMsg("Tam Sistem Tüneli Kuruluyor (WinTun + TCP 443 HTTP/2)...",
                        "Connecting Full-System Tunnel (WinTun + TCP 443 HTTP/2)..."));
    } else {
        setStatus(useHttp2
                      ? trMsg("Cloudflare WARP Tüneli Kuruluyor (TCP 443 HTTP/2)...",
                              "Connecting Cloudflare WARP (TCP 443 HTTP/2)...")
                      : trMsg("Cloudflare WARP Tüneli Kuruluyor (UDP 443 QUIC)...",
                              "Connecting Cloudflare WARP (UDP 443 QUIC)..."));
    }

    const QString cfgPath = usqueConfigPath();
    if (QFileInfo::exists(cfgPath)) {
        launchForMode(exePath, cfgPath, session, useHttp2);
        return;
    }

    setStatus(trMsg("İlk Kurulum: Ücretsiz Cloudflare WARP Cihaz Anahtarı Oluşturuluyor...",
                    "First Run: Registering Free Cloudflare WARP Device Key..."));

    if (m_regProc) {
        m_regProc->kill();
        m_regProc->deleteLater();
        m_regProc = nullptr;
    }

    QProcess *reg = new QProcess(this);
    m_regProc = reg;
    reg->setWorkingDirectory(QFileInfo(exePath).absolutePath());
    reg->setProcessChannelMode(QProcess::MergedChannels);

    connect(reg, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, reg, exePath, cfgPath, session, useHttp2](int exitCode, QProcess::ExitStatus status) {
        if (m_regProc == reg) m_regProc = nullptr;
        reg->deleteLater();
        if (session != m_sessionCounter) return;

        if (status == QProcess::NormalExit && exitCode == 0 && QFileInfo::exists(cfgPath)) {
            launchForMode(exePath, cfgPath, session, useHttp2);
        } else {
            QFile::remove(cfgPath);
            m_connecting = false;
            emit connectionStateChanged();
            setStatus(trMsg("WARP kaydı başarısız oldu (Cloudflare sunucusuna erişilemedi).",
                            "WARP device registration failed (Could not reach Cloudflare)."));
        }
    });

    reg->start(exePath, {"-c", cfgPath, "register", "-a"});
}

void DnsEngine::launchForMode(const QString &exePath, const QString &configPath, int session, bool useHttp2) {
    if (m_connectionMode == ModeFullSystemTun) {
        launchNativeTunProcess(exePath, configPath, session);
    } else {
        launchUsqueProcess(exePath, configPath, session, useHttp2);
    }
}

void DnsEngine::launchNativeTunProcess(const QString &exePath, const QString &configPath, int session) {
#ifdef _WIN32
    if (!IsUserAnAdmin()) {
        m_connecting = false;
        emit connectionStateChanged();
        setStatus(trMsg("Tam Sistem TUN modu için YuYuDNS yönetici olarak çalıştırılmalıdır.",
                        "Full-System TUN mode requires running YuYuDNS as Administrator."));
        return;
    }

    const QString exeDir = QFileInfo(exePath).absolutePath();
    if (!QFileInfo::exists(exeDir + "/wintun.dll")) {
        m_connecting = false;
        emit connectionStateChanged();
        setStatus(trMsg("Hata: wintun.dll bulunamadı (usque.exe ile aynı klasörde olmalı).",
                        "Error: wintun.dll not found next to usque.exe."));
        return;
    }

    QString endpointIp;
    {
        QFile cf(configPath);
        if (cf.open(QIODevice::ReadOnly)) {
            const QJsonObject o = QJsonDocument::fromJson(cf.readAll()).object();
            endpointIp = o.value("endpoint_h2_v4").toString().trimmed();
            if (endpointIp.isEmpty()) endpointIp = o.value("endpoint_v4").toString().trimmed();
        }
    }
    if (endpointIp.isEmpty()) endpointIp = "162.159.198.2";

    PhysicalRouteInfo phys{};
    if (!findBestPhysicalDefaultRoute(phys)) {
        m_connecting = false;
        emit connectionStateChanged();
        setStatus(trMsg("Aktif internet ağ geçidi bulunamadı.", "No active internet default gateway found."));
        return;
    }

    // A new backup would take leftover servers for the user's own and lose the original ones
    QSettings appCfg("YuYuDev", "YuYuDNS");
    if (!restoreTunBackup(appCfg)) {
        m_connecting = false;
        emit connectionStateChanged();
        setStatus(trMsg("Önceki DNS ayarları geri yüklenemedi. Windows DNS'ini sıfırlayıp tekrar deneyin.",
                        "The previous DNS settings could not be restored. Reset the Windows DNS and try again."));
        return;
    }

    m_savedPhysLuidValue = phys.luid.Value;
    m_savedPhysNextHopIpv4 = phys.gatewayIpv4.S_un.S_addr;
    m_savedPhysGuidStr = QUuid(phys.guid).toString(QUuid::WithBraces);
    m_savedEndpointIp = endpointIp;

    const DnsProfile &prof = m_profiles[qBound(0, m_selectedProfileIndex, m_profiles.size() - 1)];
    static const QRegularExpression ipv4Re(R"(^\d{1,3}(\.\d{1,3}){3}$)");
    const QString dns1 = ipv4Re.match(prof.primaryIp.trimmed()).hasMatch() ? prof.primaryIp.trimmed() : "1.1.1.1";
    const QString dns2 = ipv4Re.match(prof.secondaryIp.trimmed()).hasMatch() ? prof.secondaryIp.trimmed() : "1.0.0.1";

    // Pin /32 host route for Cloudflare MASQUE endpoint via physical gateway BEFORE TUN routes come up
    const MIB_IPFORWARD_ROW2 epRoute = endpointRoute(endpointIp, m_savedPhysLuidValue, m_savedPhysNextHopIpv4);
    DeleteIpForwardEntry2(&epRoute);
    CreateIpForwardEntry2(&epRoute);

    m_adapterDnsBackup = AdapterDns::snapshot(m_savedPhysGuidStr, dns1 + "," + dns2);

    saveTunBackup();
    m_tunRoutesApplied = true;

    if (m_usqueProc) {
        QProcess *old = m_usqueProc;
        m_usqueProc = nullptr;
        old->kill();
        old->waitForFinished(300);
        old->deleteLater();
    }

    QProcess *proc = new QProcess(this);
    m_usqueProc = proc;
    m_verifying = false;
    proc->setWorkingDirectory(exeDir);
    proc->setProcessChannelMode(QProcess::MergedChannels);

    connect(proc, &QProcess::readyReadStandardOutput, this,
            [this, proc, session, endpointIp, dns1, dns2]() {
        const QByteArray raw = proc->readAllStandardOutput();
        if (proc != m_usqueProc || session != m_sessionCounter) return;
        const QString text = QString::fromUtf8(raw);

        if (text.contains("Connected to MASQUE server", Qt::CaseInsensitive)) {
            configureNativeTunRoutesAndDns(endpointIp, dns1, dns2);
            engineReconnected();
            if (!m_verifying && !m_connected && !isLinkDown()) {
                m_verifying = true;
                setStatus(trMsg("WinTun Adaptörü Hazır • Tüm Trafik Doğrulanıyor...",
                                "WinTun Adapter Ready • Verifying Full-System Traffic..."));
                QTimer::singleShot(350, this, [this, session]() {
                    verifyTunDirect(session, 1);
                });
            }
        }
    });

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc, session](int, QProcess::ExitStatus) {
        if (proc != m_usqueProc) {
            proc->deleteLater();
            return;
        }
        m_usqueProc = nullptr;
        proc->deleteLater();

        if (session != m_sessionCounter) return;

        teardownNativeTunRoutesAndDns();
        m_connected = false;
        m_connecting = false;
        m_uptimeTimer->stop();
        m_keepaliveTimer->stop();
        emit connectionStateChanged();
        setStatus(trMsg("Tam Sistem tüneli kapandı • Ağ ayarları geri yüklendi",
                        "Full-System tunnel closed • Network settings restored"));
        QTimer::singleShot(200, this, &DnsEngine::refreshSystemAdapterInfo);
    });

    QStringList args;
    args << "-c" << configPath << "nativetun";
    args << "--http2";
    args << "--always-reconnect";
    args << "-S";
    args << "-n" << "YuYuDNS";
    proc->start(exePath, args);

    // Poll for WinTun interface ready even if stdout is buffered
    QTimer::singleShot(2200, this, [this, session, endpointIp, dns1, dns2]() {
        if (session == m_sessionCounter && m_connecting && !m_connected && !m_verifying) {
            if (configureNativeTunRoutesAndDns(endpointIp, dns1, dns2)) {
                m_verifying = true;
                verifyTunDirect(session, 1);
            }
        }
    });

    QTimer::singleShot(4500, this, [this, session, endpointIp, dns1, dns2]() {
        if (session == m_sessionCounter && m_connecting && !m_connected && !m_verifying) {
            if (configureNativeTunRoutesAndDns(endpointIp, dns1, dns2)) {
                m_verifying = true;
                verifyTunDirect(session, 1);
            }
        }
    });

    QTimer::singleShot(35000, this, [this, session]() {
        if (session != m_sessionCounter || m_connected || !m_connecting || isLinkDown()) return;
        disconnectTunnel();
        setStatus(trMsg("Zaman aşımı: Tam Sistem WinTun tüneli kurulamadı.",
                        "Connection timed out: Full-System WinTun tunnel could not connect."));
    });
#else
    Q_UNUSED(exePath); Q_UNUSED(configPath); Q_UNUSED(session);
#endif
}

bool DnsEngine::configureNativeTunRoutesAndDns(const QString &endpointIp, const QString &dns1, const QString &dns2) {
#ifdef _WIN32
    Q_UNUSED(endpointIp);
    NET_LUID tunLuid{};
    if (ConvertInterfaceAliasToLuid(L"YuYuDNS", &tunLuid) != NO_ERROR) {
        return false;
    }

    // Give WinTun interface priority metric = 1 and match usque's 1280 MTU
    MIB_IPINTERFACE_ROW ifRow{};
    InitializeIpInterfaceEntry(&ifRow);
    ifRow.Family = AF_INET;
    ifRow.InterfaceLuid = tunLuid;
    if (GetIpInterfaceEntry(&ifRow) == NO_ERROR) {
        ifRow.SitePrefixLength = 0;
        ifRow.UseAutomaticMetric = FALSE;
        ifRow.Metric = 1;
        ifRow.NlMtu = 1280;
        SetIpInterfaceEntry(&ifRow);
    }

    // Add split-default routes 0.0.0.0/1 and 128.0.0.0/1 on YuYuDNS WinTun adapter
    auto addSplitRoute = [&](const char *prefixIp) {
        MIB_IPFORWARD_ROW2 r{};
        InitializeIpForwardEntry(&r);
        r.InterfaceLuid = tunLuid;
        r.DestinationPrefix.Prefix.si_family = AF_INET;
        inet_pton(AF_INET, prefixIp, &r.DestinationPrefix.Prefix.Ipv4.sin_addr);
        r.DestinationPrefix.PrefixLength = 1;
        r.NextHop.si_family = AF_INET;
        r.NextHop.Ipv4.sin_addr.S_un.S_addr = 0;
        r.Metric = 1;
        r.Protocol = MIB_IPPROTO_NETMGMT;
        DeleteIpForwardEntry2(&r);
        CreateIpForwardEntry2(&r);
    };
    addSplitRoute("0.0.0.0");
    addSplitRoute("128.0.0.0");

    // Pin DNS resolver IPs (/32) directly onto WinTun so ISP UDP 53 hijacking cannot intercept them
    auto pinDnsHostRoute = [&](const QString &ipStr) {
        IN_ADDR addr{};
        if (ipStr.isEmpty() || inet_pton(AF_INET, ipStr.toLatin1().constData(), &addr) != 1) return;
        MIB_IPFORWARD_ROW2 r{};
        InitializeIpForwardEntry(&r);
        r.InterfaceLuid = tunLuid;
        r.DestinationPrefix.Prefix.si_family = AF_INET;
        r.DestinationPrefix.Prefix.Ipv4.sin_addr = addr;
        r.DestinationPrefix.PrefixLength = 32;
        r.NextHop.si_family = AF_INET;
        r.NextHop.Ipv4.sin_addr.S_un.S_addr = 0;
        r.Metric = 1;
        r.Protocol = MIB_IPPROTO_NETMGMT;
        DeleteIpForwardEntry2(&r);
        CreateIpForwardEntry2(&r);
    };
    pinDnsHostRoute(dns1);
    if (!dns2.isEmpty() && dns2 != dns1) pinDnsHostRoute(dns2);

    // Block IPv6 leaks whenever the host ISP provides an IPv6 default route
    if (hasPhysicalIpv6DefaultRoute()) {
        MIB_IPINTERFACE_ROW ifRow6{};
        InitializeIpInterfaceEntry(&ifRow6);
        ifRow6.Family = AF_INET6;
        ifRow6.InterfaceLuid = tunLuid;
        if (GetIpInterfaceEntry(&ifRow6) == NO_ERROR) {
            ifRow6.UseAutomaticMetric = FALSE;
            ifRow6.Metric = 1;
            ifRow6.NlMtu = 1280;
            SetIpInterfaceEntry(&ifRow6);
        }
        auto addSplitRoute6 = [&](const char *prefixIp6) {
            MIB_IPFORWARD_ROW2 r{};
            InitializeIpForwardEntry(&r);
            r.InterfaceLuid = tunLuid;
            r.DestinationPrefix.Prefix.si_family = AF_INET6;
            inet_pton(AF_INET6, prefixIp6, &r.DestinationPrefix.Prefix.Ipv6.sin6_addr);
            r.DestinationPrefix.PrefixLength = 1;
            r.NextHop.si_family = AF_INET6;
            r.Metric = 1;
            r.Protocol = MIB_IPPROTO_NETMGMT;
            DeleteIpForwardEntry2(&r);
            CreateIpForwardEntry2(&r);
        };
        addSplitRoute6("::");
        addSplitRoute6("8000::");
    }

    const QString dnsPair = dns2.isEmpty() ? dns1 : (dns1 + "," + dns2);

    GUID tunGuid{};
    if (ConvertInterfaceLuidToGuid(&tunLuid, &tunGuid) == NO_ERROR) {
        setDnsForGuid(tunGuid, dnsPair);
    }

    if (!m_savedPhysGuidStr.isEmpty()) {
        const QUuid quuid(m_savedPhysGuidStr);
        if (!quuid.isNull()) {
            const GUID physGuid = quuid;
            setDnsForGuid(physGuid, dnsPair);
        }
    }

    flushWindowsDnsCacheFast();
    return true;
#else
    Q_UNUSED(endpointIp); Q_UNUSED(dns1); Q_UNUSED(dns2);
    return false;
#endif
}

void DnsEngine::teardownNativeTunRoutesAndDns() {
#ifdef _WIN32
    if (!m_tunRoutesApplied) return;
    m_tunRoutesApplied = false;

    const bool dnsRestored = restoreAdapterDns(m_adapterDnsBackup);

    if (!m_savedEndpointIp.isEmpty() && m_savedPhysLuidValue != 0) {
        const MIB_IPFORWARD_ROW2 r = endpointRoute(m_savedEndpointIp, m_savedPhysLuidValue, m_savedPhysNextHopIpv4);
        DeleteIpForwardEntry2(&r);
    }

    QSettings appCfg("YuYuDev", "YuYuDNS");
    appCfg.setValue("TunBackup/dirty", !dnsRestored); // try again on exit or on the next start
    appCfg.sync();
    flushWindowsDnsCacheFast();
#endif
}

// Must be on disk before anything is changed, so that the next start can clean up after a crash
void DnsEngine::saveTunBackup() {
    QSettings appCfg("YuYuDev", "YuYuDNS");
    appCfg.setValue("TunBackup/dirty", true);
    AdapterDns::saveBackup(appCfg, m_adapterDnsBackup);
    appCfg.setValue("TunBackup/endpointIp", m_savedEndpointIp);
    appCfg.setValue("TunBackup/physLuid", m_savedPhysLuidValue);
    appCfg.setValue("TunBackup/physGw", m_savedPhysNextHopIpv4);
    appCfg.sync();
}

// The user may join another network while the full-system tunnel is up. The tunnel's own traffic then has to go out
// there, and that network needs our DNS servers too. Changes nothing when everything is in place already.
void DnsEngine::followPhysicalNetwork() {
#ifdef _WIN32
    PhysicalRouteInfo phys{};
    if (!m_tunRoutesApplied || !findBestPhysicalDefaultRoute(phys)) return;

    const QString guid = QUuid(phys.guid).toString(QUuid::WithBraces);
    if (guid != m_savedPhysGuidStr) {
        if (!restoreAdapterDns(m_adapterDnsBackup)) {
            disconnectTunnel();
            setStatus(trMsg("Ağ değişti ve önceki ağın DNS ayarları geri yüklenemedi.",
                            "The network changed and the DNS settings of the previous one could not be restored."));
            return;
        }
        m_adapterDnsBackup = AdapterDns::snapshot(guid, m_adapterDnsBackup.applied);
        m_savedPhysGuidStr = guid;
    }

    const MIB_IPFORWARD_ROW2 previous = endpointRoute(m_savedEndpointIp, m_savedPhysLuidValue, m_savedPhysNextHopIpv4);
    m_savedPhysLuidValue = phys.luid.Value;
    m_savedPhysNextHopIpv4 = phys.gatewayIpv4.S_un.S_addr;
    saveTunBackup();

    // Windows drops the route together with the network, even if the next one has the same gateway address
    MIB_IPFORWARD_ROW2 route = endpointRoute(m_savedEndpointIp, m_savedPhysLuidValue, m_savedPhysNextHopIpv4);
    if (GetIpForwardEntry2(&route) != NO_ERROR) {
        DeleteIpForwardEntry2(&previous);
        route = endpointRoute(m_savedEndpointIp, m_savedPhysLuidValue, m_savedPhysNextHopIpv4);
        CreateIpForwardEntry2(&route);
    }

    const bool tunnelIsUp = m_verifying || m_connected || isLinkDown(); // before that our servers would be unprotected
    if (tunnelIsUp && !AdapterDns::isApplied(m_adapterDnsBackup)) {
        setDnsForGuid(phys.guid, m_adapterDnsBackup.applied);
        flushWindowsDnsCacheFast();
    }
#endif
}

// Over HTTP/2 usque never checks whether its connection still works. After a change of network it would wait on the old
// one for as long as Windows keeps retrying, so close that one: usque then connects again and keeps its adapter.
bool DnsEngine::dropEngineConnections(bool onlyFromLostAddresses) {
    bool dropped = false;
#ifdef _WIN32
    const DWORD pid = m_usqueProc ? static_cast<DWORD>(m_usqueProc->processId()) : 0;
    if (pid == 0) return false;

    QSet<quint32> ownAddresses;
    PMIB_UNICASTIPADDRESS_TABLE addresses = nullptr;
    if (GetUnicastIpAddressTable(AF_INET, &addresses) != NO_ERROR) return false;
    for (ULONG i = 0; i < addresses->NumEntries; ++i) {
        ownAddresses.insert(addresses->Table[i].Address.Ipv4.sin_addr.S_un.S_addr);
    }
    FreeMibTable(addresses);

    QByteArray buffer;
    ULONG size = 0;
    DWORD result = ERROR_INSUFFICIENT_BUFFER;
    for (int i = 0; i < 5 && result == ERROR_INSUFFICIENT_BUFFER; ++i) { // the table may grow between two calls
        buffer.resize(size);
        result = GetExtendedTcpTable(buffer.data(), &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_CONNECTIONS, 0);
    }
    if (result != NO_ERROR || buffer.isEmpty()) return false;

    const auto *table = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID *>(buffer.constData());
    for (DWORD i = 0; i < table->dwNumEntries; ++i) {
        const MIB_TCPROW_OWNER_PID &c = table->table[i];
        const bool isLoopback = (c.dwRemoteAddr & 0xff) == 127; // programs that use usque as their proxy
        if (c.dwOwningPid != pid || isLoopback) continue;
        if (onlyFromLostAddresses ? ownAddresses.contains(c.dwLocalAddr) : c.dwState != MIB_TCP_STATE_ESTAB) continue;

        MIB_TCPROW row{};
        row.dwState = MIB_TCP_STATE_DELETE_TCB;
        row.dwLocalAddr = c.dwLocalAddr;
        row.dwLocalPort = c.dwLocalPort;
        row.dwRemoteAddr = c.dwRemoteAddr;
        row.dwRemotePort = c.dwRemotePort;
        if (SetTcpEntry(&row) == NO_ERROR) dropped = true;
    }
#else
    Q_UNUSED(onlyFromLostAddresses);
#endif
    return dropped;
}

// Check right away, so that the user does not have to wait for the next regular check
void DnsEngine::engineReconnected() {
    if (!m_connected && !isLinkDown()) return;
    m_pingNam->clearConnectionCache();
    refreshPing();
}

void DnsEngine::watchNetworkChanges() {
    m_networkChangeTimer = new QTimer(this); // one change of network changes many routes
    m_networkChangeTimer->setSingleShot(true);
    m_networkChangeTimer->setInterval(500);
    connect(m_networkChangeTimer, &QTimer::timeout, this, [this]() {
        followPhysicalNetwork();
        if (dropEngineConnections(true)) {
            m_keepaliveTimer->setInterval(kProbeIntervalSuspiciousMs); // engineReconnected() normally comes first
        } else if (m_connected || isLinkDown()) {
            refreshPing();
        }
    });
#ifdef _WIN32
    const auto onRouteChange = [](void *self, MIB_IPFORWARD_ROW2 *row, MIB_NOTIFICATION_TYPE) {
        if (!row || row->DestinationPrefix.PrefixLength != 0) return; // only a default route tells of another network
        auto *engine = static_cast<DnsEngine *>(self);
        QMetaObject::invokeMethod(engine, [engine]() { engine->m_networkChangeTimer->start(); }, Qt::QueuedConnection);
    };
    NotifyRouteChange2(AF_INET, onRouteChange, this, FALSE, &m_networkChangeHandle);
#endif
}

void DnsEngine::stopWatchingNetworkChanges() {
#ifdef _WIN32
    if (m_networkChangeHandle) CancelMibChangeNotify2(m_networkChangeHandle); // waits for a running callback
    m_networkChangeHandle = nullptr;
#endif
    m_networkChangeTimer->stop();
}

void DnsEngine::verifyTunDirect(int session, int attempt) {
    if (session != m_sessionCounter || m_connected || !m_usqueProc) return;

    auto *nam = new QNetworkAccessManager(this);
    nam->setProxy(QNetworkProxy::NoProxy);

    QNetworkRequest req(QUrl("https://www.cloudflare.com/cdn-cgi/trace"));
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.9");

    QElapsedTimer timer;
    timer.start();
    QNetworkReply *reply = nam->get(req);

    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, [reply]() {
        if (reply->isRunning()) reply->abort();
    });
    timeout->start(7000);

    connect(reply, &QNetworkReply::finished, this, [this, reply, nam, timer, session, attempt]() {
        const qint64 elapsed = timer.elapsed();
        const QString body = QString::fromUtf8(reply->readAll());
        const bool ok = reply->error() == QNetworkReply::NoError
                        && (body.contains("warp=on") || body.contains("warp=plus"));
        reply->deleteLater();
        nam->deleteLater();

        if (session != m_sessionCounter || m_connected || !m_usqueProc) return;

        if (ok) {
            static const QRegularExpression ipRe("(?m)^ip=(.+)$");
            static const QRegularExpression coloRe("(?m)^colo=(.+)$");
            const auto ipMatch = ipRe.match(body);
            if (ipMatch.hasMatch()) m_exitIp = ipMatch.captured(1).trimmed();
            const auto coloMatch = coloRe.match(body);
            if (coloMatch.hasMatch()) {
                m_coloCode = coloMatch.captured(1).trimmed().toUpper();
                m_coloCity = mapColoToCity(m_coloCode, m_language);
            }
            m_currentLatencyMs = static_cast<int>(elapsed);
            m_activeProtocolLabel = "WinTun • MASQUE HTTP/2 (TCP 443) • Tam Sistem";
            m_dohNam->setProxy(QNetworkProxy::NoProxy);
            m_pingNam->setProxy(QNetworkProxy::NoProxy);
            m_pingNam->clearConnectionCache();
            m_dnsCache.clear();
#ifdef _WIN32
            flushWindowsDnsCacheFast();
#endif

            m_connecting = false;
            m_connected = true;
            m_connectedSinceEpochSec = QDateTime::currentSecsSinceEpoch();
            m_uptimeString = "00:00:00";
            m_uptimeTimer->start();
            m_keepaliveTimer->start();

            setStatus(trMsg("Sistem Tüneli Aktif • Tüm Ağ Trafiği ve DNS Şifreli",
                            "System Tunnel Active • All Network Traffic & DNS Encrypted"));
            emit connectionStateChanged();
            emit uptimeChanged();
            emit tunnelDetailsChanged();
            QTimer::singleShot(300, this, &DnsEngine::refreshSystemAdapterInfo);
            QTimer::singleShot(1200, this, &DnsEngine::refreshPing);
            return;
        }

        if (attempt < 6) {
            QTimer::singleShot(1200, this, [this, session, attempt]() {
                verifyTunDirect(session, attempt + 1);
            });
        } else {
            disconnectTunnel();
            setStatus(trMsg("Tünel açıldı ancak trafik doğrulanamadı.",
                            "Tunnel started but traffic verification timed out."));
        }
    });
}

void DnsEngine::launchUsqueProcess(const QString &exePath, const QString &configPath, int session, bool useHttp2) {
    if (m_usqueProc) {
        QProcess *old = m_usqueProc;
        m_usqueProc = nullptr;
        old->kill();
        old->waitForFinished(300);
        old->deleteLater();
    }

    const DnsProfile &prof = m_profiles[qBound(0, m_selectedProfileIndex, m_profiles.size() - 1)];
    const QString dns1 = prof.primaryIp.trimmed().isEmpty() ? "1.1.1.1" : prof.primaryIp.trimmed();
    const QString dns2 = prof.secondaryIp.trimmed().isEmpty() ? "1.0.0.1" : prof.secondaryIp.trimmed();

    QProcess *proc = new QProcess(this);
    m_usqueProc = proc;
    m_verifying = false;
    proc->setWorkingDirectory(QFileInfo(exePath).absolutePath());
    proc->setProcessChannelMode(QProcess::MergedChannels);

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc, session, useHttp2]() {
        const QByteArray raw = proc->readAllStandardOutput();
        if (proc != m_usqueProc || session != m_sessionCounter) return;
        const QString text = QString::fromUtf8(raw);
        if (text.contains("Connected to MASQUE server", Qt::CaseInsensitive)) engineReconnected();
        if (!m_verifying && !m_connected && !isLinkDown()
                         && (text.contains("Connected to MASQUE server", Qt::CaseInsensitive)
                             || text.contains("HTTP proxy listening", Qt::CaseInsensitive)
                             || text.contains("listening", Qt::CaseInsensitive))) {
            m_verifying = true;
            setStatus(trMsg("Tünel Şifrelemesi Doğrulanıyor...", "Verifying Encrypted Tunnel..."));
            const int delayMs = text.contains("Connected to MASQUE server", Qt::CaseInsensitive) ? 80 : 650;
            QTimer::singleShot(delayMs, this, [this, session, useHttp2]() {
                verifyTunnel(session, 1, useHttp2);
            });
        }
    });

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc, session](int, QProcess::ExitStatus) {
        if (proc != m_usqueProc) {
            proc->deleteLater();
            return;
        }
        m_usqueProc = nullptr;
        proc->deleteLater();

        if (session != m_sessionCounter) return;

        if (m_systemProxyAppliedByUs) {
            applyWindowsSystemProxy(false);
        }
        m_connected = false;
        m_connecting = false;
        m_uptimeTimer->stop();
        m_keepaliveTimer->stop();
        emit connectionStateChanged();
        setStatus(trMsg("Tünel bağlantısı kesildi • Sistem Proxy otomatik sıfırlandı",
                        "Tunnel process exited • System Proxy automatically restored"));
    });

    QStringList args;
    args << "-c" << configPath << "http-proxy";
    args << "-b" << "127.0.0.1" << "-p" << QString::number(m_proxyPort);
    if (useHttp2) {
        args << "--http2";
    }
    args << "--always-reconnect";
    args << "-S";
    args << "-d" << dns1;
    if (!dns2.isEmpty() && dns2 != dns1) {
        args << "-d" << dns2;
    }
    if (dns1 != "1.1.1.1" && dns2 != "1.1.1.1") {
        args << "-d" << "1.1.1.1";
    }

    proc->start(exePath, args);

    QTimer::singleShot(1800, this, [this, session, useHttp2]() {
        if (session == m_sessionCounter && m_connecting && !m_connected && !m_verifying) {
            m_verifying = true;
            verifyTunnel(session, 1, useHttp2);
        }
    });

    QTimer::singleShot(35000, this, [this, session]() {
        if (session != m_sessionCounter || m_connected || !m_connecting || isLinkDown()) return;
        disconnectTunnel();
        setStatus(trMsg("Zaman aşımı: Cloudflare MASQUE sunucusuna ulaşılamadı.",
                        "Connection timed out: Could not reach Cloudflare MASQUE server."));
    });
}

void DnsEngine::verifyTunnel(int session, int attempt, bool usedHttp2) {
    if (session != m_sessionCounter || m_connected || !m_usqueProc) return;

    auto *nam = new QNetworkAccessManager(this);
    nam->setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", static_cast<quint16>(m_proxyPort)));

    QNetworkRequest req(QUrl("https://www.cloudflare.com/cdn-cgi/trace"));
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.9");

    QElapsedTimer timer;
    timer.start();

    QNetworkReply *reply = nam->get(req);

    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, [reply]() {
        if (reply->isRunning()) reply->abort();
    });
    timeout->start(8000);

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, nam, timer, session, attempt, usedHttp2]() {
        const qint64 elapsed = timer.elapsed();

        const QString body = QString::fromUtf8(reply->readAll());
        const bool ok = (reply->error() == QNetworkReply::NoError)
                        && (body.contains("warp=on") || body.contains("warp=plus"));
        reply->deleteLater();
        nam->deleteLater();

        if (session != m_sessionCounter || m_connected) return;

        if (ok) {
            static const QRegularExpression ipRe("(?m)^ip=(.+)$");
            static const QRegularExpression coloRe("(?m)^colo=(.+)$");
            const auto ipMatch = ipRe.match(body);
            if (ipMatch.hasMatch()) m_exitIp = ipMatch.captured(1).trimmed();

            const auto coloMatch = coloRe.match(body);
            if (coloMatch.hasMatch()) {
                m_coloCode = coloMatch.captured(1).trimmed().toUpper();
                m_coloCity = mapColoToCity(m_coloCode, m_language);
            }

            m_currentLatencyMs = static_cast<int>(elapsed);
            m_activeProtocolLabel = usedHttp2
                                        ? QString("MASQUE • HTTP/2 TLS (TCP 443)")
                                        : QString("MASQUE • HTTP/3 QUIC (UDP 443)");

            const QNetworkProxy tunProxy(QNetworkProxy::HttpProxy, "127.0.0.1", static_cast<quint16>(m_proxyPort));
            m_dohNam->setProxy(tunProxy);
            m_dohNam->clearConnectionCache();
            m_pingNam->setProxy(tunProxy);
            m_pingNam->clearConnectionCache();
            m_dnsCache.clear();

            if (m_connectionMode != ModeLocalDohOnly) {
                applyWindowsSystemProxy(true);
            }

            m_connecting = false;
            m_connected = true;
            m_connectedSinceEpochSec = QDateTime::currentSecsSinceEpoch();
            m_uptimeString = "00:00:00";
            m_uptimeTimer->start();
            m_keepaliveTimer->start();

            if (m_connectionMode == ModeLocalDohOnly) {
                setStatus(trMsg("Aktif • Yerel DoH (127.0.0.1:5353) & Yerel Proxy Hazır",
                                "Active • Local DoH (127.0.0.1:5353) & Local Proxy Ready"));
            } else {
                setStatus(trMsg("Kalkan Aktif • Sistem Proxy ve DNS Şifreli",
                                "Shield Active • System Proxy & DNS Encrypted"));
            }

            emit connectionStateChanged();
            emit uptimeChanged();
            emit tunnelDetailsChanged();
            QTimer::singleShot(1200, this, &DnsEngine::refreshPing);
            return;
        }

        if (!usedHttp2 && attempt >= 2) {
            setStatus(trMsg("UDP 443 kısıtlaması algılandı → Otomatik TCP 443 (HTTP/2) moduna geçiliyor...",
                            "UDP 443 restricted → Switching automatically to TCP 443 (HTTP/2)..."));
            stopUsqueProcess();
            startUsqueFlow(true);
            return;
        }

        if (attempt < 5) {
            QTimer::singleShot(1300, this, [this, session, attempt, usedHttp2]() {
                verifyTunnel(session, attempt + 1, usedHttp2);
            });
        } else {
            disconnectTunnel();
            setStatus(trMsg("Bağlantı doğrulanamadı (Ağ üzerinden Cloudflare'a erişilemedi).",
                            "Tunnel verification failed (Could not route traffic to Cloudflare)."));
        }
    });
}

void DnsEngine::stopUsqueProcess() {
    ++m_sessionCounter;
    m_verifying = false;

    if (m_regProc) {
        QProcess *reg = m_regProc;
        m_regProc = nullptr;
        reg->kill();
        reg->deleteLater();
    }

    if (m_usqueProc) {
        QProcess *proc = m_usqueProc;
        m_usqueProc = nullptr;
        if (proc->state() != QProcess::NotRunning) {
            proc->terminate();
            if (!proc->waitForFinished(450)) {
                proc->kill();
                proc->waitForFinished(450);
            }
        }
        proc->deleteLater();
    }
}

void DnsEngine::refreshPing() {
    if (!m_pingNam) return;

    QNetworkRequest req(QUrl("https://cp.cloudflare.com/generate_204"));
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.9");
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);

    QElapsedTimer timer;
    timer.start();

    QNetworkReply *reply = m_pingNam->get(req);

    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, [reply]() {
        if (reply->isRunning()) reply->abort();
    });
    timeout->start(6000);

    connect(reply, &QNetworkReply::finished, this, [this, reply, timer, session = m_sessionCounter]() {
        const int ms = qMax(1, static_cast<int>(timer.elapsed()));
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        handleProbeResult(session, reply->error() == QNetworkReply::NoError && (code == 204 || code == 200), ms);
    });
}

void DnsEngine::handleProbeResult(int session, bool answered, int latencyMs) {
    if (session != m_sessionCounter || (!m_connected && !isLinkDown())) return; // stopped or restarted meanwhile

    if (answered) {
        m_probedSession = session;
        m_failedProbes = 0;
        m_keepaliveTimer->setInterval(kProbeIntervalMs);
        m_currentLatencyMs = latencyMs;
        if (isLinkDown()) {
            m_connecting = false;
            m_connected = true;
            setStatus(m_statusBeforeLinkDown);
            emit connectionStateChanged();
        }
        emit tunnelDetailsChanged();
        return;
    }

    m_pingNam->clearConnectionCache(); // or the next check would reuse the dead connection
    if (m_probedSession != session) return; // this network may simply block the check
    m_keepaliveTimer->setInterval(kProbeIntervalSuspiciousMs);
    if (++m_failedProbes % 2 == 0) dropEngineConnections(false);
    if (m_failedProbes < 2 || isLinkDown()) return;

    m_linkDownSession = session;
    m_connected = false;
    m_connecting = true;
    m_statusBeforeLinkDown = m_statusText;
    setStatus(trMsg("Trafik geçmiyor • Yeniden bağlanıyor...", "No traffic gets through • Reconnecting..."));
    emit connectionStateChanged();
}

void DnsEngine::applyWindowsSystemProxy(bool enable, bool socksMode) {
#ifdef _WIN32
    QSettings appCfg("YuYuDev", "YuYuDNS");

    if (enable) {
        const QString endpoint = localProxyEndpoint();
        if (!appCfg.value("ProxyBackup/dirty", false).toBool()) {
            ProxySnapshot current;
            WinProxy::query(current);
            WinProxy::saveBackup(appCfg, WinProxy::withoutLocalProxy(current, endpoint));
            appCfg.setValue("ProxyBackup/dirty", true);
            appCfg.sync();
        }

        QString overrideList = "localhost;127.*;10.*;172.16.*;172.17.*;172.18.*;172.19.*;172.20.*;172.21.*;172.22.*;172.23.*;172.24.*;172.25.*;172.26.*;172.27.*;172.28.*;172.29.*;172.30.*;172.31.*;192.168.*;*.local";
        if (m_bypassCampusDomains) {
            overrideList += ";*.edu.tr;*.gov.tr";
        }
        overrideList += ";<local>";

        ProxySnapshot ours;
        ours.flags = ProxySnapshot::Direct | ProxySnapshot::Proxy;
        ours.server = socksMode ? "socks=" + endpoint : endpoint;
        ours.bypass = overrideList;
        WinProxy::apply(ours);

        m_systemProxyAppliedByUs = true;
    } else {
        restoreSystemProxyFromBackup(appCfg);
        m_systemProxyAppliedByUs = false;
    }
    notifyWinInetRefresh();
#else
    Q_UNUSED(enable);
    Q_UNUSED(socksMode);
#endif
}

void DnsEngine::notifyWinInetRefresh() {
#ifdef _WIN32
#ifndef INTERNET_OPTION_PROXY_SETTINGS_CHANGED
#define INTERNET_OPTION_PROXY_SETTINGS_CHANGED 95
#endif
    InternetSetOptionW(nullptr, INTERNET_OPTION_PROXY_SETTINGS_CHANGED, nullptr, 0);
    InternetSetOptionW(nullptr, INTERNET_OPTION_SETTINGS_CHANGED, nullptr, 0);
    InternetSetOptionW(nullptr, INTERNET_OPTION_REFRESH, nullptr, 0);
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0,
                        reinterpret_cast<LPARAM>(L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings"),
                        SMTO_ABORTIFHUNG, 1000, nullptr);
#endif
}

void DnsEngine::selectDnsProfile(int index) {
    if (index < 0 || index >= m_profiles.size()) return;
    if (m_selectedProfileIndex == index) return;

    m_selectedProfileIndex = index;
    m_dnsCache.clear();
    saveSettings();
    emit dnsProfilesChanged();

    restartTunnelIfActive();
}

void DnsEngine::saveCustomDns(const QString &primaryIp, const QString &secondaryIp, const QString &dohUrl) {
    m_customPrimaryIp = primaryIp.trimmed().isEmpty() ? "1.1.1.1" : primaryIp.trimmed();
    m_customSecondaryIp = secondaryIp.trimmed().isEmpty() ? "1.0.0.1" : secondaryIp.trimmed();
    m_customDohUrl = dohUrl.trimmed().isEmpty() ? "https://cloudflare-dns.com/dns-query" : dohUrl.trimmed();

    if (!m_profiles.isEmpty()) {
        DnsProfile &cust = m_profiles.last();
        cust.primaryIp = m_customPrimaryIp;
        cust.secondaryIp = m_customSecondaryIp;
        cust.dohUrl = m_customDohUrl;
    }

    m_selectedProfileIndex = m_profiles.size() - 1;
    m_dnsCache.clear();
    saveSettings();
    emit customDnsChanged();
    emit dnsProfilesChanged();

    setSystemFeedback(trMsg("Özel DNS & DoH profili kaydedildi.", "Custom DNS & DoH profile saved."), true);

    restartTunnelIfActive();
}

void DnsEngine::runDnsBenchmark() {
    if (m_benchmarking) return;

    m_benchmarking = true;
    m_pendingBenchmarks = m_profiles.size();
    m_fastestProfileIndex = -1;
    emit benchmarkingChanged();

    const QByteArray wireQuery = buildDnsWireQuery("cloudflare.com", 0x2468);

    for (int i = 0; i < m_profiles.size(); ++i) {
        m_profiles[i].latencyMs = -1;
        const QUrl url(m_profiles[i].dohUrl);

        QNetworkRequest req(url);
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/dns-message");
        req.setRawHeader("Accept", "application/dns-message");
        req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.9");
        req.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);

        QElapsedTimer timer;
        timer.start();

        QNetworkReply *reply = m_dohNam->post(req, wireQuery);

        QTimer *timeout = new QTimer(reply);
        timeout->setSingleShot(true);
        connect(timeout, &QTimer::timeout, reply, [reply]() {
            if (reply->isRunning()) reply->abort();
        });
        timeout->start(4500);

        connect(reply, &QNetworkReply::finished, this, [this, reply, timer, i]() {
            const qint64 elapsed = timer.elapsed();

            const QByteArray body = reply->readAll();
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (reply->error() == QNetworkReply::NoError && status == 200 && body.size() >= 12) {
                m_profiles[i].latencyMs = qMax(1, static_cast<int>(elapsed));
            } else {
                m_profiles[i].latencyMs = -2;
            }
            reply->deleteLater();

            int bestIdx = -1;
            int bestMs = 999999;
            for (int k = 0; k < m_profiles.size(); ++k) {
                if (m_profiles[k].latencyMs > 0 && m_profiles[k].latencyMs < bestMs) {
                    bestMs = m_profiles[k].latencyMs;
                    bestIdx = k;
                }
            }
            m_fastestProfileIndex = bestIdx;
            emit dnsProfilesChanged();

            if (--m_pendingBenchmarks <= 0) {
                m_benchmarking = false;
                emit benchmarkingChanged();
            }
        });
    }
}

void DnsEngine::selectFastestProfile() {
    if (m_fastestProfileIndex >= 0 && m_fastestProfileIndex < m_profiles.size()) {
        selectDnsProfile(m_fastestProfileIndex);
    }
}

void DnsEngine::startLocalDohServer() {
    if (m_localDohActive && m_dohUdpSocket) return;

    if (!m_dohUdpSocket) {
        m_dohUdpSocket = new QUdpSocket(this);
        connect(m_dohUdpSocket, &QUdpSocket::readyRead, this, &DnsEngine::handleLocalDnsPacket);
    }

    if (m_dohUdpSocket->bind(QHostAddress::LocalHost, static_cast<quint16>(m_dohPort),
                             QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        m_localDohActive = true;
        emit localDohActiveChanged();
    }
}

void DnsEngine::stopLocalDohServer() {
    if (m_dohUdpSocket) {
        m_dohUdpSocket->close();
        m_dohUdpSocket->deleteLater();
        m_dohUdpSocket = nullptr;
    }
    if (m_localDohActive) {
        m_localDohActive = false;
        emit localDohActiveChanged();
    }
}

static int skipDnsWireName(const QByteArray &pkt, int offset) {
    int pos = offset;
    int jumps = 0;
    while (pos < pkt.size() && jumps < 32) {
        const quint8 len = static_cast<quint8>(pkt.at(pos));
        if (len == 0) return pos + 1;
        if ((len & 0xC0) == 0xC0) return (pos + 2 <= pkt.size()) ? (pos + 2) : -1;
        pos += 1 + len;
        ++jumps;
    }
    return -1;
}

static qint64 extractClampedDnsTtlSec(const QByteArray &pkt) {
    if (pkt.size() < 12) return 90;
    const quint16 qdCount = (static_cast<quint8>(pkt[4]) << 8) | static_cast<quint8>(pkt[5]);
    const quint16 anCount = (static_cast<quint8>(pkt[6]) << 8) | static_cast<quint8>(pkt[7]);
    if (anCount == 0) return 30;

    int pos = 12;
    for (quint16 q = 0; q < qdCount; ++q) {
        pos = skipDnsWireName(pkt, pos);
        if (pos < 0 || pos + 4 > pkt.size()) return 90;
        pos += 4;
    }

    quint32 minTtl = 300;
    bool foundAny = false;
    for (quint16 a = 0; a < anCount; ++a) {
        pos = skipDnsWireName(pkt, pos);
        if (pos < 0 || pos + 10 > pkt.size()) break;
        const quint32 ttl = (static_cast<quint32>(static_cast<quint8>(pkt[pos + 4])) << 24)
                          | (static_cast<quint32>(static_cast<quint8>(pkt[pos + 5])) << 16)
                          | (static_cast<quint32>(static_cast<quint8>(pkt[pos + 6])) << 8)
                          |  static_cast<quint32>(static_cast<quint8>(pkt[pos + 7]));
        const quint16 rdLen = (static_cast<quint8>(pkt[pos + 8]) << 8) | static_cast<quint8>(pkt[pos + 9]);
        pos += 10 + rdLen;
        if (pos > pkt.size()) break;
        if (!foundAny || ttl < minTtl) {
            minTtl = ttl;
            foundAny = true;
        }
    }
    if (!foundAny) return 90;
    return qBound(qint64(30), static_cast<qint64>(minTtl), qint64(300));
}

void DnsEngine::handleLocalDnsPacket() {
    if (!m_dohUdpSocket) return;

    while (m_dohUdpSocket->hasPendingDatagrams()) {
        QNetworkDatagram dgram = m_dohUdpSocket->receiveDatagram();
        const QByteArray payload = dgram.data();
        if (payload.size() < 12 || payload.size() > 1500) continue;

        const QHostAddress senderAddr = dgram.senderAddress();
        const quint16 senderPort = static_cast<quint16>(dgram.senderPort());
        const bool isStandardQuery = ((static_cast<quint8>(payload[2]) & 0xF8) == 0);
        const QByteArray cacheKey = isStandardQuery ? payload.mid(2) : QByteArray();

        if (!cacheKey.isEmpty()) {
            const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
            auto it = m_dnsCache.find(cacheKey);
            if (it != m_dnsCache.end()) {
                if (nowMs < it->expiresAtMs && it->response.size() >= 12) {
                    QByteArray cachedResp = it->response;
                    cachedResp[0] = payload[0];
                    cachedResp[1] = payload[1];
                    m_dohUdpSocket->writeDatagram(cachedResp, senderAddr, senderPort);
                    continue;
                }
                m_dnsCache.erase(it);
            }
        }

        const DnsProfile &prof = m_profiles[qBound(0, m_selectedProfileIndex, m_profiles.size() - 1)];

        QNetworkRequest req((QUrl(prof.dohUrl)));
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/dns-message");
        req.setRawHeader("Accept", "application/dns-message");
        req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.9");
        req.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);

        QNetworkReply *reply = m_dohNam->post(req, payload);

        QTimer *timeout = new QTimer(reply);
        timeout->setSingleShot(true);
        connect(timeout, &QTimer::timeout, reply, [reply]() {
            if (reply->isRunning()) reply->abort();
        });
        timeout->start(4000);

        connect(reply, &QNetworkReply::finished, this, [this, reply, senderAddr, senderPort, cacheKey]() {
            const QByteArray resp = reply->readAll();
            const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (reply->error() == QNetworkReply::NoError && httpStatus == 200 && resp.size() >= 12 && m_dohUdpSocket) {
                m_dohUdpSocket->writeDatagram(resp, senderAddr, senderPort);

                const quint8 rcode = static_cast<quint8>(resp[3]) & 0x0F;
                const bool hasAnswers = (resp[6] != 0 || resp[7] != 0);
                if (!cacheKey.isEmpty() && rcode == 0 && hasAnswers) {
                    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
                    if (m_dnsCache.size() >= 512) {
                        for (auto it = m_dnsCache.begin(); it != m_dnsCache.end(); ) {
                            if (nowMs >= it->expiresAtMs) it = m_dnsCache.erase(it);
                            else ++it;
                        }
                        if (m_dnsCache.size() >= 512) {
                            m_dnsCache.clear();
                        }
                    }
                    const qint64 ttlSec = extractClampedDnsTtlSec(resp);
                    m_dnsCache.insert(cacheKey, DnsCacheEntry{resp, nowMs + ttlSec * 1000});
                }
            }
            reply->deleteLater();
        });
    }
}

QByteArray DnsEngine::buildDnsWireQuery(const QString &domain, quint16 txId) {
    static const QRegularExpression schemeRe("^https?://");
    QString clean = domain.trimmed().toLower();
    clean.remove(schemeRe);
    clean = clean.section('/', 0, 0).section('?', 0, 0).section('#', 0, 0).section(':', 0, 0);
    while (clean.endsWith('.')) clean.chop(1);
    if (clean.isEmpty()) clean = "cloudflare.com";

    QByteArray pkt;
    pkt.reserve(64);

    pkt.append(static_cast<char>((txId >> 8) & 0xFF));
    pkt.append(static_cast<char>(txId & 0xFF));
    pkt.append(static_cast<char>(0x01));
    pkt.append(static_cast<char>(0x00));
    pkt.append(static_cast<char>(0x00));
    pkt.append(static_cast<char>(0x01));
    pkt.append(6, '\0');

    const QStringList labels = clean.split('.', Qt::SkipEmptyParts);
    for (const QString &lbl : labels) {
        QByteArray utf = lbl.toUtf8().left(63);
        pkt.append(static_cast<char>(utf.size()));
        pkt.append(utf);
    }
    pkt.append('\0');

    pkt.append('\0');
    pkt.append(static_cast<char>(0x01));
    pkt.append('\0');
    pkt.append(static_cast<char>(0x01));
    return pkt;
}

QStringList DnsEngine::parseDnsWireARecords(const QByteArray &pkt) {
    QStringList ips;
    if (pkt.size() < 12) return ips;

    const quint16 qdCount = (static_cast<quint8>(pkt[4]) << 8) | static_cast<quint8>(pkt[5]);
    const quint16 anCount = (static_cast<quint8>(pkt[6]) << 8) | static_cast<quint8>(pkt[7]);

    int pos = 12;
    for (quint16 q = 0; q < qdCount; ++q) {
        pos = skipDnsWireName(pkt, pos);
        if (pos < 0 || pos + 4 > pkt.size()) return ips;
        pos += 4;
    }

    for (quint16 a = 0; a < anCount; ++a) {
        pos = skipDnsWireName(pkt, pos);
        if (pos < 0 || pos + 10 > pkt.size()) return ips;

        const quint16 rrType = (static_cast<quint8>(pkt[pos]) << 8) | static_cast<quint8>(pkt[pos + 1]);
        const quint16 rdLen = (static_cast<quint8>(pkt[pos + 8]) << 8) | static_cast<quint8>(pkt[pos + 9]);
        pos += 10;

        if (pos + rdLen > pkt.size()) return ips;

        if (rrType == 1 && rdLen == 4) {
            const QString ip = QString("%1.%2.%3.%4")
                                   .arg(static_cast<quint8>(pkt[pos]))
                                   .arg(static_cast<quint8>(pkt[pos + 1]))
                                   .arg(static_cast<quint8>(pkt[pos + 2]))
                                   .arg(static_cast<quint8>(pkt[pos + 3]));
            if (!ips.contains(ip)) ips.append(ip);
        }
        pos += rdLen;
    }
    return ips;
}

void DnsEngine::testDohDomain(const QString &domain) {
    if (m_dohTestRunning) return;

    m_dohTestRunning = true;
    m_dohTestLatencyMs = -1;
    m_dohTestResult = trMsg("Şifreli DoH sorgusu gönderiliyor...", "Sending encrypted DoH query...");
    emit dohTestChanged();

    const DnsProfile &prof = m_profiles[qBound(0, m_selectedProfileIndex, m_profiles.size() - 1)];
    const quint16 txId = static_cast<quint16>(QRandomGenerator::global()->bounded(1, 65535));
    const QByteArray query = buildDnsWireQuery(domain, txId);

    QNetworkRequest req((QUrl(prof.dohUrl)));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/dns-message");
    req.setRawHeader("Accept", "application/dns-message");
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.9");
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);

    QElapsedTimer timer;
    timer.start();

    QNetworkReply *reply = m_dohNam->post(req, query);

    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, [reply]() {
        if (reply->isRunning()) reply->abort();
    });
    timeout->start(5000);

    connect(reply, &QNetworkReply::finished, this, [this, reply, timer, profName = prof.name]() {
        const qint64 ms = timer.elapsed();
        m_dohTestRunning = false;

        const QByteArray resp = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() == QNetworkReply::NoError && code == 200 && resp.size() >= 12) {
            const QStringList ips = parseDnsWireARecords(resp);
            m_dohTestLatencyMs = qMax(1, static_cast<int>(ms));
            if (!ips.isEmpty()) {
                m_dohTestResult = QString("%1  •  %2 ms (%3)")
                                      .arg(ips.join(", "), QString::number(m_dohTestLatencyMs), profName);
            } else {
                m_dohTestResult = trMsg("Yanıt alındı (%1 ms) ancak IPv4 A kaydı bulunamadı.",
                                        "Response received (%1 ms) with no IPv4 A record.")
                                      .arg(m_dohTestLatencyMs);
            }
        } else {
            m_dohTestLatencyMs = -1;
            m_dohTestResult = trMsg("DoH sorgusu başarısız: ", "DoH query failed: ") + reply->errorString();
        }

        reply->deleteLater();
        emit dohTestChanged();
    });
}

void DnsEngine::refreshSystemAdapterInfo() {
#ifdef _WIN32
    PhysicalRouteInfo info{};
    if (findBestPhysicalDefaultRoute(info)) {
        m_activeAdapterName = info.friendlyName;
        m_activeAdapterDns = info.currentDnsList;
        emit systemAdapterChanged();
    }
#endif
}

void DnsEngine::applySystemAdapterDns() {
#ifdef _WIN32
    if (!IsUserAnAdmin()) {
        setSystemFeedback(trMsg("Ağ kartı DNS ayarını değiştirmek için uygulama yönetici olarak çalıştırılmalıdır.",
                                "Run YuYuDNS as Administrator to modify network adapter DNS."), false);
        return;
    }

    const DnsProfile &prof = m_profiles[qBound(0, m_selectedProfileIndex, m_profiles.size() - 1)];
    const QString ip1 = prof.primaryIp.trimmed();
    const QString ip2 = prof.secondaryIp.trimmed();

    static const QRegularExpression ipv4Re(R"(^\d{1,3}(\.\d{1,3}){3}$)");
    if (!ipv4Re.match(ip1).hasMatch()) {
        setSystemFeedback(trMsg("Geçersiz birincil IPv4 adresi!", "Invalid primary IPv4 address!"), false);
        return;
    }

    PhysicalRouteInfo phys{};
    if (!findBestPhysicalDefaultRoute(phys)) {
        setSystemFeedback(trMsg("Aktif ağ bağdaştırıcısı bulunamadı.", "Active network adapter not found."), false);
        return;
    }

    const QString dnsPair = ipv4Re.match(ip2).hasMatch() ? (ip1 + "," + ip2) : ip1;
    if (setDnsForGuid(phys.guid, dnsPair)) {
        setSystemFeedback(trMsg("%1 Windows ağ kartına başarıyla uygulandı!",
                                "%1 applied to Windows network adapter!").arg(prof.name), true);
        refreshSystemAdapterInfo();
    } else {
        setSystemFeedback(trMsg("Ağ kartı DNS ayarı uygulanamadı.", "Failed to apply adapter DNS settings."), false);
    }
#endif
}

void DnsEngine::resetSystemAdapterDns() {
#ifdef _WIN32
    if (!IsUserAnAdmin()) {
        setSystemFeedback(trMsg("Ağ kartı DNS ayarını sıfırlamak için uygulama yönetici olarak çalıştırılmalıdır.",
                                "Run YuYuDNS as Administrator to reset network adapter DNS."), false);
        return;
    }

    PhysicalRouteInfo phys{};
    if (!findBestPhysicalDefaultRoute(phys)) {
        setSystemFeedback(trMsg("Aktif ağ bağdaştırıcısı bulunamadı.", "Active network adapter not found."), false);
        return;
    }

    if (setDnsForGuid(phys.guid, QString())) {
        setSystemFeedback(trMsg("Windows DNS ayarları otomatik (DHCP) varsayılana sıfırlandı.",
                                "Windows DNS reset to automatic (DHCP) defaults."), true);
        refreshSystemAdapterInfo();
    } else {
        setSystemFeedback(trMsg("DNS sıfırlama başarısız oldu.", "Failed to reset adapter DNS."), false);
    }
#endif
}

void DnsEngine::flushDnsCache() {
    m_dnsCache.clear();
    auto *proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int exitCode, QProcess::ExitStatus) {
        proc->deleteLater();
        if (exitCode == 0) {
            setSystemFeedback(trMsg("Windows DNS önbelleği başarıyla temizlendi.",
                                    "Windows DNS resolver cache flushed successfully."), true);
        } else {
            setSystemFeedback(trMsg("DNS önbelleği temizlenemedi.", "Failed to flush DNS cache."), false);
        }
    });
    proc->start("ipconfig.exe", {"/flushdns"});
}

void DnsEngine::emergencyResetProxy() {
    disconnectTunnel();
#ifdef _WIN32
    WinProxy::apply(ProxySnapshot{});

    QSettings appCfg("YuYuDev", "YuYuDNS");
    appCfg.setValue("ProxyBackup/dirty", false);
    appCfg.sync();

    notifyWinInetRefresh();
#endif
    setSystemFeedback(trMsg("Windows Sistem Proxy tamamen kapatıldı ve varsayılana döndürüldü.",
                            "Windows System Proxy cleared and restored to direct mode."), true);
}

void DnsEngine::regenerateWarpIdentity() {
    restartTunnelIfActive(); // stops the tunnel now, reconnects shortly after the key is gone
    QFile::remove(usqueConfigPath());
    setSystemFeedback(trMsg("Eski WARP anahtarı silindi. Tekrar bağlandığınızda yeni cihaz kimliği oluşturulacak.",
                            "WARP key cleared. A fresh Cloudflare identity will be enrolled on next connect."), true);
}

void DnsEngine::setShowLogoInOrb(bool show) {
    if (m_showLogoInOrb == show) return;
    m_showLogoInOrb = show;
    saveSettings();
    emit customLogoChanged();
}

void DnsEngine::setGlassOpacity(double val) {
    const double clamped = qBound(0.18, val, 0.94);
    if (qFuzzyCompare(m_glassOpacity, clamped)) return;
    m_glassOpacity = clamped;
    saveSettings();
    emit glassOpacityChanged();
}

void DnsEngine::chooseCustomLogo() {
#ifdef _WIN32
    wchar_t fileBuf[MAX_PATH] = {};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(OPENFILENAMEW);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter = L"Görsel & Hareketli GIF (*.gif;*.png;*.jpg;*.jpeg;*.svg)\0*.gif;*.png;*.jpg;*.jpeg;*.svg\0Tüm Dosyalar (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetOpenFileNameW(&ofn)) {
        const QString picked = QString::fromWCharArray(fileBuf);
        if (QFileInfo::exists(picked)) {
            QString storeDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
            if (storeDir.isEmpty()) storeDir = QDir::homePath() + "/AppData/Roaming/YuYuDev/YuYuDNS";
            QDir().mkpath(storeDir);

            const QString ext = QFileInfo(picked).suffix().toLower();
            const QString target = storeDir + "/custom_logo." + (ext.isEmpty() ? QStringLiteral("gif") : ext);
            if (QFileInfo(picked).absoluteFilePath() != QFileInfo(target).absoluteFilePath()) {
                QFile::remove(target);
                QFile::copy(picked, target);
            }

            QSettings s("YuYuDev", "YuYuDNS");
            s.setValue("General/customLogoPath", target);
            s.sync();

            // Append cache-buster query or re-emit via empty -> file URL so AnimatedImage reloads cleanly
            m_customLogoUrl.clear();
            emit customLogoChanged();
            m_customLogoUrl = QUrl::fromLocalFile(target).toString();
            emit customLogoChanged();
            setSystemFeedback(trMsg("Logo başarıyla güncellendi!", "Custom logo updated!"), true);
        }
    }
#endif
}

void DnsEngine::resetCustomLogo() {
    QSettings s("YuYuDev", "YuYuDNS");
    s.remove("General/customLogoPath");
    s.sync();

    const QString bundledGif = QCoreApplication::applicationDirPath() + "/assets/logo.gif";
    m_customLogoUrl = QFileInfo::exists(bundledGif) ? QUrl::fromLocalFile(bundledGif).toString() : QString();
    emit customLogoChanged();
    setSystemFeedback(trMsg("Varsayılan kalkan logosuna dönüldü.", "Restored default shield logo."), true);
}

QString DnsEngine::mapColoToCity(const QString &colo, const QString &lang) {
    const bool en = (lang == "en");
    static const QMap<QString, QPair<QString, QString>> map = {
        {"IST", {"İstanbul, TR", "Istanbul, TR"}},
        {"ADB", {"İzmir, TR", "Izmir, TR"}},
        {"ESB", {"Ankara, TR", "Ankara, TR"}},
        {"SOF", {"Sofya, BG", "Sofia, BG"}},
        {"OTP", {"Bükreş, RO", "Bucharest, RO"}},
        {"BUD", {"Budapeşte, HU", "Budapest, HU"}},
        {"VIE", {"Viyana, AT", "Vienna, AT"}},
        {"FRA", {"Frankfurt, DE", "Frankfurt, DE"}},
        {"MUC", {"Münih, DE", "Munich, DE"}},
        {"AMS", {"Amsterdam, NL", "Amsterdam, NL"}},
        {"WAW", {"Varşova, PL", "Warsaw, PL"}},
        {"PRG", {"Prag, CZ", "Prague, CZ"}},
        {"ATH", {"Atina, GR", "Athens, GR"}},
        {"MXP", {"Milano, IT", "Milan, IT"}},
        {"CDG", {"Paris, FR", "Paris, FR"}},
        {"LHR", {"Londra, UK", "London, UK"}},
        {"ZRH", {"Zürih, CH", "Zurich, CH"}}
    };
    if (map.contains(colo)) {
        const auto &pair = map[colo];
        return QString("%1 (%2)").arg(en ? pair.second : pair.first, colo);
    }
    return colo.isEmpty() ? (en ? "Cloudflare Edge" : "Cloudflare Uç Sunucu") : QString("Cloudflare (%1)").arg(colo);
}

QString DnsEngine::findOpenVpnExecutable() const {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + "/openvpn.exe",
        appDir + "/bin/openvpn.exe",
        appDir + "/../bin/openvpn.exe"
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c)) {
            return QFileInfo(c).absoluteFilePath();
        }
    }
    return QString();
}

QString DnsEngine::vpnGateCachePath() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty()) {
        dir = QDir::homePath() + "/AppData/Roaming/YuYuDev/YuYuDNS";
    }
    dir += "/vpngate";
    QDir().mkpath(dir);
    return QDir::toNativeSeparators(dir + "/servers.csv");
}

QString DnsEngine::mapCountryCodeToLabel(const QString &cc, const QString &fallback, const QString &lang) {
    const bool en = (lang == "en");
    static const QMap<QString, QPair<QString, QString>> map = {
        {"JP", {"Japonya", "Japan"}},
        {"KR", {"Güney Kore", "South Korea"}},
        {"US", {"ABD", "United States"}},
        {"TH", {"Tayland", "Thailand"}},
        {"VN", {"Vietnam", "Vietnam"}},
        {"RO", {"Romanya", "Romania"}},
        {"DE", {"Almanya", "Germany"}},
        {"NL", {"Hollanda", "Netherlands"}},
        {"GB", {"İngiltere", "United Kingdom"}},
        {"FR", {"Fransa", "France"}},
        {"PL", {"Polonya", "Poland"}},
        {"RU", {"Rusya", "Russia"}},
        {"CA", {"Kanada", "Canada"}},
        {"SG", {"Singapur", "Singapore"}},
        {"TW", {"Tayvan", "Taiwan"}},
        {"ID", {"Endonezya", "Indonesia"}},
        {"IN", {"Hindistan", "India"}},
        {"UA", {"Ukrayna", "Ukraine"}},
        {"BR", {"Brezilya", "Brazil"}},
        {"CH", {"İsviçre", "Switzerland"}},
        {"SE", {"İsveç", "Sweden"}},
        {"IT", {"İtalya", "Italy"}},
        {"ES", {"İspanya", "Spain"}},
        {"AT", {"Avusturya", "Austria"}},
        {"TR", {"Türkiye", "Turkey"}}
    };
    const QString key = cc.trimmed().toUpper();
    if (map.contains(key)) {
        return en ? map[key].second : map[key].first;
    }
    return !fallback.isEmpty() ? fallback : key;
}

QVariantList DnsEngine::vpnGateServers() const {
    QVariantList list;
    for (int i = 0; i < m_vpnGateServers.size(); ++i) {
        const auto &s = m_vpnGateServers[i];
        QVariantMap m;
        m["index"] = i;
        m["hostName"] = s.hostName;
        m["ip"] = s.ip;
        m["countryCode"] = s.countryCode;
        m["countryName"] = mapCountryCodeToLabel(s.countryCode, s.countryName, m_language);
        m["pingMs"] = s.pingMs;
        m["speedMbps"] = QString::number(s.speedMbps, 'f', 1);
        m["proto"] = s.proto;
        m["isSelected"] = (i == m_selectedVpnGateIndex);
        list.append(m);
    }
    return list;
}

void DnsEngine::updateVpnGateServers(QVector<VpnGateServer> servers) {
    VpnGateList::carryOverPings(servers, m_vpnGateServers);

    // Follow the selected server itself; its position in the list changes with every refresh
    int selected = -1;
    if (m_selectedVpnGateIndex >= 0 && m_selectedVpnGateIndex < m_vpnGateServers.size()) {
        const VpnGateServer current = m_vpnGateServers[m_selectedVpnGateIndex];
        selected = VpnGateList::indexOf(servers, current.key());
        const bool inUse = m_connectionMode == ModeVpnGate && (m_connected || m_connecting);
        if (selected < 0 && inUse) {
            servers.push_back(current);
            selected = servers.size() - 1;
        }
    }
    if (selected < 0 && !servers.isEmpty()) selected = 0;

    m_vpnGateServers = servers;
    m_selectedVpnGateIndex = selected;
    emit vpnGateChanged();
    probeVpnGatePings();
}

void DnsEngine::setVpnGatePing(const QString &key, int ms) {
    const int i = VpnGateList::indexOf(m_vpnGateServers, key);
    if (i < 0 || m_vpnGateServers[i].pingMs == ms) return;
    m_vpnGateServers[i].pingMs = ms;
    emit vpnGateChanged();
}

void DnsEngine::probeVpnGatePings() {
    for (const VpnGateServer &server : std::as_const(m_vpnGateServers)) {
        const QString key = server.key();
        if (server.proto != "TCP" || m_vpnGateProbed.contains(key)) continue;
        m_vpnGateProbed.insert(key);

        auto *sock = new QTcpSocket(this);
        sock->setProxy(QNetworkProxy::NoProxy); // measure the real distance; a slow PAC lookup would also freeze the UI
        QElapsedTimer timer;
        timer.start();

        QTimer *to = new QTimer(sock);
        to->setSingleShot(true);
        connect(to, &QTimer::timeout, this, [this, sock, key]() {
            sock->disconnect(this);
            sock->abort();
            sock->deleteLater();
            setVpnGatePing(key, -1);
        });
        to->start(1800);

        connect(sock, &QTcpSocket::connected, this, [this, sock, to, timer, key]() {
            to->stop();
            const int ms = qMax(1, static_cast<int>(timer.elapsed()));
            sock->disconnect(this);
            sock->abort();
            sock->deleteLater();
            setVpnGatePing(key, ms);
        });
        connect(sock, &QTcpSocket::errorOccurred, this, [this, sock, to, key]() {
            to->stop();
            sock->deleteLater();
            setVpnGatePing(key, -1);
        });
        sock->connectToHost(server.ip, static_cast<quint16>(server.port));
    }
}

void DnsEngine::refreshVpnGateServers() {
    if (m_vpnGateLoading) return;

    m_vpnGateLoading = true;
    m_vpnGateProbed.clear(); // measure every server once per refresh
    m_vpnGateError.clear();
    emit vpnGateChanged();

    auto *nam = new QNetworkAccessManager(this);
    QNetworkRequest req(QUrl("http://www.vpngate.net/api/iphone/"));
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.9");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkReply *reply = nam->get(req);
    struct Download {
        QByteArray buf;
        qsizetype parsedBytes = 0;
        QVector<VpnGateServer> rows;

        // Parses only complete lines that were not parsed before
        bool parseNew() {
            const qsizetype end = buf.lastIndexOf('\n') + 1;
            if (end <= parsedBytes) return false;
            const auto fresh = VpnGateList::parseRows(buf.mid(parsedBytes, end - parsedBytes));
            parsedBytes = end;
            rows += fresh;
            return !fresh.isEmpty();
        }
    };
    auto dl = std::make_shared<Download>();
    const bool showProgressively = m_vpnGateServers.isEmpty();

    // Stream incrementally so countries appear in 3-5 seconds and partial data is NEVER discarded on timeout
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, dl, showProgressively]() {
        dl->buf.append(reply->readAll());
        if (!dl->parseNew()) return;
        const auto ranked = VpnGateList::rank(dl->rows);
        if (showProgressively) updateVpnGateServers(ranked);
        if (ranked.size() >= 28) reply->abort();
    });

    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, [reply]() {
        if (reply->isRunning()) reply->abort();
    });
    timeout->start(35000);

    connect(reply, &QNetworkReply::finished, this, [this, reply, nam, dl]() {
        const QString errStr = reply->errorString();
        const bool netOk = (reply->error() == QNetworkReply::NoError);
        if (netOk) dl->buf.append(reply->readAll() + '\n'); // the last line may lack its newline
        dl->parseNew();
        reply->deleteLater();
        nam->deleteLater();

        m_vpnGateLoading = false;
        if (!dl->rows.isEmpty()) {
            updateVpnGateServers(VpnGateList::rank(dl->rows));
            QFile cf(vpnGateCachePath());
            if (cf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                cf.write(dl->buf.left(dl->parsedBytes));
            }
            return;
        }

        if (!netOk) {
            m_vpnGateError = trMsg("VPN Gate listesi alınamadı: ", "Could not fetch VPN Gate list: ") + errStr;
        } else {
            m_vpnGateError = trMsg("Sunucu listesi çözümlenemedi.", "Failed to parse server list.");
        }
        emit vpnGateChanged();
    });
}

void DnsEngine::selectVpnGateServer(int index) {
    if (index < 0 || index >= m_vpnGateServers.size()) return;
    const bool modeChanged = (m_connectionMode != ModeVpnGate);
    const bool idxChanged = (m_selectedVpnGateIndex != index);
    m_selectedVpnGateIndex = index;
    m_connectionMode = ModeVpnGate;
    saveSettings();
    if (idxChanged) emit vpnGateChanged();
    if (modeChanged) emit connectionModeChanged();

    if (idxChanged || modeChanged) restartTunnelIfActive();
}

void DnsEngine::startVpnGateTunnel(int retryDepth) {
#ifdef _WIN32
    if (!IsUserAnAdmin()) {
        setStatus(trMsg("Ülke VPN (VPN Gate) modu için YuYuDNS yönetici olarak çalıştırılmalıdır.",
                        "Country VPN (VPN Gate) mode requires running YuYuDNS as Administrator."));
        return;
    }
    const QString ovpnExe = findOpenVpnExecutable();
    if (ovpnExe.isEmpty()) {
        setStatus(trMsg("Hata: openvpn.exe bulunamadı!", "Error: openvpn.exe not found!"));
        return;
    }

    // Ensure a persistent WinTun adapter named "YuYuVPN" exists for OpenVPN 2.6
    NET_LUID vpnLuid{};
    if (ConvertInterfaceAliasToLuid(L"YuYuVPN", &vpnLuid) != NO_ERROR) {
        const QString exeDir = QFileInfo(ovpnExe).absolutePath();
        const QString tapctlExe = exeDir + "/tapctl.exe";
        if (QFileInfo::exists(tapctlExe)) {
            int rc = QProcess::execute(tapctlExe, {"create", "--hwid", "wintun", "--name", "YuYuVPN"});
            if (rc != 0) {
                // Stage signed wintun.sys driver via wintun.dll once on fresh Windows machines, then retry tapctl
                const QString wintunPath = exeDir + "/wintun.dll";
                HMODULE hWintun = LoadLibraryW(wintunPath.toStdWString().c_str());
                if (hWintun) {
                    using CreateFn = void *(WINAPI *)(LPCWSTR, LPCWSTR, const GUID *);
                    using CloseFn = void (WINAPI *)(void *);
                    auto createFn = reinterpret_cast<CreateFn>(GetProcAddress(hWintun, "WintunCreateAdapter"));
                    auto closeFn = reinterpret_cast<CloseFn>(GetProcAddress(hWintun, "WintunCloseAdapter"));
                    if (createFn && closeFn) {
                        if (void *a = createFn(L"YuYuStage", L"YuYuDNS", nullptr)) {
                            closeFn(a);
                        }
                    }
                    FreeLibrary(hWintun);
                }
                QProcess::execute(tapctlExe, {"create", "--hwid", "wintun", "--name", "YuYuVPN"});
            }
        }
    }
    if (m_vpnGateServers.isEmpty() || m_selectedVpnGateIndex < 0 || m_selectedVpnGateIndex >= m_vpnGateServers.size()) {
        setStatus(trMsg("Önce canlı ülke listesini yenileyip bir ülke seçin.",
                        "Refresh the live country list and select a server first."));
        refreshVpnGateServers();
        return;
    }

    const VpnGateServer srv = m_vpnGateServers[m_selectedVpnGateIndex];
    const DnsProfile &dnsProf = m_profiles[qBound(0, m_selectedProfileIndex, m_profiles.size() - 1)];
    const QString dns1 = OvpnSanitizer::ipv4OrDefault(dnsProf.primaryIp, "1.1.1.1");
    const QString dns2 = OvpnSanitizer::ipv4OrDefault(dnsProf.secondaryIp, "1.0.0.1");

    QString cfgText = srv.ovpnConfig;
    cfgText += "\n";
    cfgText += "windows-driver wintun\n";
    cfgText += "dev-node YuYuVPN\n";
    cfgText += "data-ciphers AES-256-GCM:AES-128-GCM:CHACHA20-POLY1305:AES-128-CBC\n";
    cfgText += "data-ciphers-fallback AES-128-CBC\n";
    cfgText += "auth-nocache\n";
    cfgText += QString("dhcp-option DNS %1\n").arg(dns1);
    cfgText += QString("dhcp-option DNS %1\n").arg(dns2);
    cfgText += "block-outside-dns\n";
    cfgText += "connect-retry-max 2\n";

    stopOpenVpnProcess();
    const int session = ++m_sessionCounter;
    m_connecting = true;
    m_connected = false;
    m_verifying = false;
    emit connectionStateChanged();

    const QString countryLabel = mapCountryCodeToLabel(srv.countryCode, srv.countryName, m_language);
    setStatus(trMsg("Ülke Tüneli Kuruluyor (%1 · %2)...", "Connecting Country Tunnel (%1 · %2)...")
                  .arg(countryLabel, srv.proto));

    auto *proc = new QProcess(this);
    m_ovpnProc = proc;
    proc->setWorkingDirectory(QFileInfo(ovpnExe).absolutePath());
    proc->setProcessChannelMode(QProcess::MergedChannels);

    auto authFailed = std::make_shared<bool>(false);
    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc, session, countryLabel, authFailed]() {
        const QString text = QString::fromUtf8(proc->readAllStandardOutput());
        if (proc != m_ovpnProc || session != m_sessionCounter) return;
        if (text.contains("AUTH_FAILED", Qt::CaseInsensitive)) {
            *authFailed = true;
        }
        if (!m_verifying && !m_connected && text.contains("Initialization Sequence Completed", Qt::CaseInsensitive)) {
            m_verifying = true;
            flushWindowsDnsCacheFast();
            setStatus(trMsg("%1 Tüneli Hazır • Çıkış Doğrulanıyor...", "%1 Tunnel Ready • Verifying Exit...").arg(countryLabel));
            QTimer::singleShot(500, this, [this, session]() {
                verifyVpnGateDirect(session, 1);
            });
        }
    });

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc, session, authFailed, retryDepth, srvCc = srv.countryCode, countryLabel](int, QProcess::ExitStatus) {
        if (proc != m_ovpnProc) {
            proc->deleteLater();
            return;
        }
        m_ovpnProc = nullptr;
        proc->deleteLater();
        if (session != m_sessionCounter) return;

        // Auto-failover to the next TCP server in the same country if this volunteer relay rejected auth (full)
        if (!m_connected && *authFailed && retryDepth < 3) {
            int nextIdx = -1;
            for (int offset = 1; offset < m_vpnGateServers.size(); ++offset) {
                const int cand = (m_selectedVpnGateIndex + offset) % m_vpnGateServers.size();
                if (m_vpnGateServers[cand].countryCode == srvCc && m_vpnGateServers[cand].proto == "TCP") {
                    nextIdx = cand;
                    break;
                }
            }
            if (nextIdx >= 0 && nextIdx != m_selectedVpnGateIndex) {
                m_selectedVpnGateIndex = nextIdx;
                emit vpnGateChanged();
                setStatus(trMsg("%1 sunucusu dolu → sıradaki sunucu deneniyor (%2/3)...",
                                "%1 relay full → trying next server (%2/3)...")
                              .arg(countryLabel, QString::number(retryDepth + 2)));
                QTimer::singleShot(250, this, [this, session, retryDepth]() {
                    if (session != m_sessionCounter) return; // cancelled or restarted meanwhile
                    startVpnGateTunnel(retryDepth + 1);
                });
                return;
            }
        }

        m_connected = false;
        m_connecting = false;
        m_uptimeTimer->stop();
        m_keepaliveTimer->stop();
        flushWindowsDnsCacheFast();
        emit connectionStateChanged();
        setStatus(*authFailed
                      ? trMsg("Bu sunucu şu an dolu (AUTH_FAILED) — listeden başka ülke/TCP sunucusu seçin.",
                              "This relay is currently full (AUTH_FAILED) — pick another country/TCP server.")
                      : trMsg("Ülke sunucusu yanıt vermedi — listeden başka bir TCP sunucusu deneyin.",
                              "Country server disconnected — try another TCP server from the list."));
        QTimer::singleShot(200, this, &DnsEngine::refreshSystemAdapterInfo);
    });

    // Passed over stdin so no unprivileged process can edit it on disk; script-security 1 forbids user scripts
    proc->start(ovpnExe, {"--config", "stdin", "--script-security", "1"});
    proc->write(cfgText.toUtf8());
    proc->closeWriteChannel();

    QTimer::singleShot(28000, this, [this, session]() {
        if (session != m_sessionCounter || m_connected || !m_connecting || isLinkDown()) return;
        disconnectTunnel();
        setStatus(trMsg("Zaman aşımı: Bu VPN Gate sunucusuna ulaşılamadı, başka bir sunucu seçin.",
                        "Timed out: Could not reach this VPN Gate server, try another one."));
    });
#endif
}

void DnsEngine::stopOpenVpnProcess() {
    if (m_ovpnProc) {
        QProcess *proc = m_ovpnProc;
        m_ovpnProc = nullptr;
        if (proc->state() != QProcess::NotRunning) {
            proc->terminate();
            if (!proc->waitForFinished(500)) {
                proc->kill();
                proc->waitForFinished(500);
            }
        }
        proc->deleteLater();
#ifdef _WIN32
        flushWindowsDnsCacheFast();
#endif
    }
}

void DnsEngine::verifyVpnGateDirect(int session, int attempt) {
    if (session != m_sessionCounter || m_connected || !m_ovpnProc) return;

    auto *nam = new QNetworkAccessManager(this);
    nam->setProxy(QNetworkProxy::NoProxy);

    QNetworkRequest req(QUrl("https://www.cloudflare.com/cdn-cgi/trace"));
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.9");

    QElapsedTimer timer;
    timer.start();
    QNetworkReply *reply = nam->get(req);

    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, [reply]() {
        if (reply->isRunning()) reply->abort();
    });
    timeout->start(7000);

    connect(reply, &QNetworkReply::finished, this, [this, reply, nam, timer, session, attempt]() {
        const qint64 elapsed = timer.elapsed();
        const QString body = QString::fromUtf8(reply->readAll());
        const bool ok = (reply->error() == QNetworkReply::NoError && body.contains("ip="));
        reply->deleteLater();
        nam->deleteLater();

        if (session != m_sessionCounter || m_connected || !m_ovpnProc) return;

        if (ok) {
            static const QRegularExpression ipRe("(?m)^ip=(.+)$");
            static const QRegularExpression coloRe("(?m)^colo=(.+)$");
            static const QRegularExpression locRe("(?m)^loc=(.+)$");
            const auto ipMatch = ipRe.match(body);
            if (ipMatch.hasMatch()) m_exitIp = ipMatch.captured(1).trimmed();

            const auto coloMatch = coloRe.match(body);
            const auto locMatch = locRe.match(body);
            const QString colo = coloMatch.hasMatch() ? coloMatch.captured(1).trimmed().toUpper() : QString();
            const QString loc = locMatch.hasMatch() ? locMatch.captured(1).trimmed().toUpper() : QString();
            m_coloCode = !loc.isEmpty() ? loc : colo;

            if (!loc.isEmpty()) {
                const QString country = mapCountryCodeToLabel(loc, loc, m_language);
                m_coloCity = colo.isEmpty() ? QString("%1 (%2)").arg(country, loc)
                                            : QString("%1 (%2)").arg(country, colo);
            } else {
                m_coloCity = mapColoToCity(colo, m_language);
            }

            m_currentLatencyMs = static_cast<int>(elapsed);
            m_activeProtocolLabel = QString("VPN Gate • OpenVPN WinTun");
            m_dohNam->setProxy(QNetworkProxy::NoProxy);
            m_pingNam->setProxy(QNetworkProxy::NoProxy);
            m_pingNam->clearConnectionCache();
            m_dnsCache.clear();
#ifdef _WIN32
            flushWindowsDnsCacheFast();
#endif

            m_connecting = false;
            m_connected = true;
            m_connectedSinceEpochSec = QDateTime::currentSecsSinceEpoch();
            m_uptimeString = "00:00:00";
            m_uptimeTimer->start();
            m_keepaliveTimer->start();

            setStatus(trMsg("Ülke Tüneli Aktif • Yurt Dışı Çıkışı ve DNS Şifreli",
                            "Country Tunnel Active • Foreign Exit & DNS Encrypted"));
            emit connectionStateChanged();
            emit uptimeChanged();
            emit tunnelDetailsChanged();
            QTimer::singleShot(300, this, &DnsEngine::refreshSystemAdapterInfo);
            QTimer::singleShot(1200, this, &DnsEngine::refreshPing);
            return;
        }

        if (attempt < 5) {
            QTimer::singleShot(1200, this, [this, session, attempt]() {
                verifyVpnGateDirect(session, attempt + 1);
            });
        } else {
            disconnectTunnel();
            setStatus(trMsg("Tünel açıldı ama internet doğrulanamadı — listeden başka sunucu seçin.",
                            "Tunnel opened but verification failed — try another server."));
        }
    });
}

QString DnsEngine::findByeDpiExecutable() const {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + "/ciadpi.exe",
        appDir + "/bin/ciadpi.exe",
        appDir + "/../bin/ciadpi.exe"
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c)) {
            return QFileInfo(c).absoluteFilePath();
        }
    }
    return QString();
}

void DnsEngine::startByeDpiFlow() {
    const QString exePath = findByeDpiExecutable();
    if (exePath.isEmpty()) {
        setStatus(trMsg("Hata: ciadpi.exe DPI aşma motoru bulunamadı!",
                        "Error: ciadpi.exe DPI bypass engine not found!"));
        return;
    }

    stopByeDpiProcess();
    const int session = ++m_sessionCounter;
    m_connecting = true;
    m_connected = false;
    emit connectionStateChanged();

    // Ensure DoH resolver uses direct HTTPS (TCP 443) without stale proxy
    m_dohNam->setProxy(QNetworkProxy::NoProxy);
    m_dohNam->clearConnectionCache();

    setStatus(trMsg("Yerel DPI Aşma Başlatılıyor...",
                    "Starting Local DPI Bypass..."));

    auto *proc = new QProcess(this);
    m_byeDpiProc = proc;
    proc->setWorkingDirectory(QFileInfo(exePath).absolutePath());
    proc->setProcessChannelMode(QProcess::MergedChannels);

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc, session](int, QProcess::ExitStatus) {
        if (proc != m_byeDpiProc) {
            proc->deleteLater();
            return;
        }
        m_byeDpiProc = nullptr;
        proc->deleteLater();
        if (session != m_sessionCounter) return;
        disconnectTunnel();
    });

    // Verified Turkish ISP DPI bypass preset: TLS ClientHello split at 1 byte + TLS record split at SNI, auto-fallback to OOB
    const int socksPort = m_proxyPort + 1;
    const QStringList args = {
        "-i", "127.0.0.1",
        "-p", QString::number(socksPort),
        "-s", "1",
        "-r", "1+s",
        "-Ar",
        "-o", "1",
        "-r", "1+s"
    };
    proc->start(exePath, args);
    startHttpToSocksBridge();

    QTimer::singleShot(450, this, [this, session]() {
        verifyByeDpi(session, 1);
    });
}

void DnsEngine::stopByeDpiProcess() {
    stopHttpToSocksBridge();
    if (m_byeDpiProc) {
        QProcess *proc = m_byeDpiProc;
        m_byeDpiProc = nullptr;
        if (proc->state() != QProcess::NotRunning) {
            proc->terminate();
            if (!proc->waitForFinished(400)) {
                proc->kill();
                proc->waitForFinished(400);
            }
        }
        proc->deleteLater();
    }
}

void DnsEngine::startHttpToSocksBridge() {
    stopHttpToSocksBridge();
    m_httpBridge = new HttpProxyBridge(
        [this](const QString &host, HttpProxyBridge::ResolveCallback done) { resolveHostViaDoh(host, done); },
        QNetworkProxy(QNetworkProxy::Socks5Proxy, "127.0.0.1", static_cast<quint16>(m_proxyPort + 1)), this);
    m_httpBridge->listen(static_cast<quint16>(m_proxyPort));
}

void DnsEngine::stopHttpToSocksBridge() {
    if (m_httpBridge) {
        m_httpBridge->close();
        m_httpBridge->deleteLater();
        m_httpBridge = nullptr;
    }
    m_dohHostCache.clear();
    m_dohFallbackReported = false;
}

void DnsEngine::postDohQuery(const QString &url, const QByteArray &wire,
                             std::function<void(bool answered, const QByteArray &response)> done) {
    QNetworkRequest req((QUrl(url)));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/dns-message");
    req.setRawHeader("Accept", "application/dns-message");
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.9");
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);

    QNetworkReply *reply = m_dohNam->post(req, wire);
    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, [reply]() {
        if (reply->isRunning()) reply->abort();
    });
    timeout->start(3500);

    connect(reply, &QNetworkReply::finished, this, [reply, done]() {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool httpOk = reply->error() == QNetworkReply::NoError && code == 200;
        const QByteArray resp = httpOk ? reply->readAll() : QByteArray();
        reply->deleteLater();
        const bool isDnsResponse = resp.size() >= 12 && (static_cast<quint8>(resp[2]) & 0x80);
        done(isDnsResponse, resp);
    });
}

// Calls cb with an empty string when the name does not resolve; it must never fall back to the system resolver,
// which would leak the name in plain text.
void DnsEngine::resolveHostViaDoh(const QString &host, std::function<void(const QString &ip)> cb) {
    QHostAddress literalAddr;
    if (literalAddr.setAddress(host)) {
        cb(host);
        return;
    }
    const QString key = host.trimmed().toLower();
    const auto it = m_dohHostCache.constFind(key);
    if (it != m_dohHostCache.constEnd() && QDateTime::currentMSecsSinceEpoch() < it->expiresAtMs) {
        cb(it->ip);
        return;
    }

    const auto deliver = [this, key, cb](const QByteArray &resp) {
        QStringList ips = parseDnsWireARecords(resp);
        ips.removeAll("0.0.0.0"); // how filtering resolvers answer for a blocked name
        if (ips.isEmpty()) {
            cb(QString());
            return;
        }
        if (m_dohHostCache.size() > 512) m_dohHostCache.clear();
        m_dohHostCache.insert(key, HostCacheEntry{ips.first(), QDateTime::currentMSecsSinceEpoch() + 300000});
        cb(ips.first());
    };

    // Use literal IP HTTPS DoH (https://1.1.1.1/dns-query) for Cloudflare or fallback so Eduroam UDP 53 blocks never break DNS
    static const QString cloudflareUrl = QStringLiteral("https://1.1.1.1/dns-query");
    const DnsProfile &prof = m_profiles[qBound(0, m_selectedProfileIndex, m_profiles.size() - 1)];
    const QString primaryUrl = (prof.id == "cloudflare") ? cloudflareUrl : prof.dohUrl;
    const QByteArray wire = buildDnsWireQuery(key, static_cast<quint16>(QRandomGenerator::global()->bounded(1, 65535)));

    postDohQuery(primaryUrl, wire, [this, wire, cb, deliver, primaryUrl, profName = prof.name](bool answered, const QByteArray &resp) {
        // Any DNS answer from the selected resolver is final, including "blocked" and "does not exist"
        if (answered) {
            deliver(resp);
            return;
        }
        if (primaryUrl == cloudflareUrl) {
            cb(QString());
            return;
        }
        if (!m_dohFallbackReported) {
            m_dohFallbackReported = true;
            setSystemFeedback(trMsg("%1 yanıt vermiyor • Sorgular Cloudflare ile çözülüyor.",
                                    "%1 is unreachable • Queries are being resolved by Cloudflare.").arg(profName), false);
        }
        postDohQuery(cloudflareUrl, wire, [cb, deliver](bool fbAnswered, const QByteArray &fbResp) {
            if (fbAnswered) deliver(fbResp);
            else cb(QString());
        });
    });
}

void DnsEngine::verifyByeDpi(int session, int attempt) {
    if (session != m_sessionCounter || m_connected || !m_byeDpiProc) return;

    auto *nam = new QNetworkAccessManager(this);
    const QNetworkProxy httpProxy(QNetworkProxy::HttpProxy, "127.0.0.1", static_cast<quint16>(m_proxyPort));
    nam->setProxy(httpProxy);

    QNetworkRequest req(QUrl("https://www.cloudflare.com/cdn-cgi/trace"));
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.9");

    QElapsedTimer timer;
    timer.start();
    QNetworkReply *reply = nam->get(req);

    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, [reply]() {
        if (reply->isRunning()) reply->abort();
    });
    timeout->start(5000);

    connect(reply, &QNetworkReply::finished, this, [this, reply, nam, timer, session, attempt, httpProxy]() {
        const qint64 elapsed = timer.elapsed();
        const QString body = QString::fromUtf8(reply->readAll());
        const bool ok = (reply->error() == QNetworkReply::NoError && body.contains("ip="));
        reply->deleteLater();
        nam->deleteLater();

        if (session != m_sessionCounter || m_connected || !m_byeDpiProc) return;

        if (ok) {
            static const QRegularExpression ipRe("(?m)^ip=(.+)$");
            const auto ipMatch = ipRe.match(body);
            m_exitIp = ipMatch.hasMatch() ? ipMatch.captured(1).trimmed() : trMsg("Doğrudan IP", "Direct IP");
            m_coloCode = "DPI";
            m_coloCity = trMsg("Doğrudan · DPI", "Direct · DPI");
            m_currentLatencyMs = qMax(1, static_cast<int>(elapsed));
            m_activeProtocolLabel = QString("ByeDPI • HTTP + DoH");

            // Keep m_dohNam DIRECT (no proxy) so resolveHostViaDoh never loops through our own bridge!
            m_dohNam->setProxy(QNetworkProxy::NoProxy);
            m_dohNam->clearConnectionCache();
            m_pingNam->setProxy(httpProxy);
            m_pingNam->clearConnectionCache();
            m_dnsCache.clear();

            applyWindowsSystemProxy(true, false);

            m_connecting = false;
            m_connected = true;
            m_connectedSinceEpochSec = QDateTime::currentSecsSinceEpoch();
            m_uptimeString = "00:00:00";
            m_uptimeTimer->start();
            m_keepaliveTimer->start();

            setStatus(trMsg("DPI Aşma Aktif • Doğrudan Bağlantı",
                            "DPI Bypass Active • Direct Connection"));
            emit connectionStateChanged();
            emit uptimeChanged();
            emit tunnelDetailsChanged();
            QTimer::singleShot(250, this, &DnsEngine::refreshSystemAdapterInfo);
            QTimer::singleShot(1000, this, &DnsEngine::refreshPing);
            return;
        }

        if (attempt < 4) {
            QTimer::singleShot(600, this, [this, session, attempt]() {
                verifyByeDpi(session, attempt + 1);
            });
        } else {
            disconnectTunnel();
            setStatus(trMsg("ByeDPI başlatılamadı.", "Failed to start ByeDPI."));
        }
    });
}
