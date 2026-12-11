#include "DnsEngine.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkDatagram>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>

#ifdef _WIN32
#include <windows.h>
#include <wininet.h>
#include <shellapi.h>
#endif

DnsEngine::DnsEngine(QObject *parent)
    : QObject(parent)
    , m_dohNam(new QNetworkAccessManager(this))
{
    initProfiles();
    recoverDirtyProxyIfNeeded();
    loadSettings();

    m_statusText = trMsg("Hazır • Kalkan Devre Dışı", "Ready • Shield Inactive");
    m_activeProtocolLabel = trMsg("Beklemede (User-Mode)", "Standby (User-Mode)");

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
    m_keepaliveTimer->setInterval(25000);
    connect(m_keepaliveTimer, &QTimer::timeout, this, [this]() {
        if (m_connected) {
            refreshPing();
        }
    });

    startLocalDohServer();
    QTimer::singleShot(300, this, &DnsEngine::refreshSystemAdapterInfo);

    m_tunPollTimer = new QTimer(this);
    m_tunPollTimer->setInterval(500);
    connect(m_tunPollTimer, &QTimer::timeout, this, &DnsEngine::pollTunState);

    // If a previous full-system session was interrupted (crash / power loss), the adapter DNS may still be overridden
    if (QFileInfo::exists(tunDir() + "/dns_backup.txt")) {
        QTimer::singleShot(600, this, [this]() {
            setSystemFeedback(trMsg("Önceki Tam Sistem oturumu düzgün kapanmamış. İnternet sorunu yaşarsanız DNS & Hız Testi sekmesinden 'Otomatik (DHCP) Sıfırla' butonuna basın.",
                                    "Previous full-system session did not close cleanly. If you have connectivity issues, press 'Reset to Automatic (DHCP)' in the DNS tab."), false);
        });
    }
}

DnsEngine::~DnsEngine() {
    prepareForQuit();
}

void DnsEngine::prepareForQuit() {
    stopLocalDohServer();
    stopUsqueProcess();
    if (m_systemProxyAppliedByUs) {
        applyWindowsSystemProxy(false);
    }
}

void DnsEngine::emergencyRestoreSystemProxyStatic() {
#ifdef _WIN32
    QSettings appCfg("YuYuDev", "YuYuDNS");
    const bool dirty = appCfg.value("ProxyBackup/dirty", false).toBool();
    if (!dirty) return;

    QSettings winInet("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings",
                      QSettings::NativeFormat);
    const int prevEnable = appCfg.value("ProxyBackup/prevEnable", 0).toInt();
    const QString prevServer = appCfg.value("ProxyBackup/prevServer", "").toString();
    const QString prevOverride = appCfg.value("ProxyBackup/prevOverride", "").toString();

    if (prevEnable == 1 && !prevServer.isEmpty() && !prevServer.contains("127.0.0.1:40808")) {
        winInet.setValue("ProxyEnable", 1);
        winInet.setValue("ProxyServer", prevServer);
        if (!prevOverride.isEmpty()) winInet.setValue("ProxyOverride", prevOverride);
    } else {
        winInet.setValue("ProxyEnable", 0);
    }
    winInet.sync();

    appCfg.setValue("ProxyBackup/dirty", false);
    appCfg.sync();

    InternetSetOptionW(nullptr, INTERNET_OPTION_SETTINGS_CHANGED, nullptr, 0);
    InternetSetOptionW(nullptr, INTERNET_OPTION_REFRESH, nullptr, 0);
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0,
                        reinterpret_cast<LPARAM>(L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings"),
                        SMTO_ABORTIFHUNG, 1000, nullptr);
#endif
}

void DnsEngine::recoverDirtyProxyIfNeeded() {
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
        "adguard",
        "AdGuard DNS",
        "Reklam & İzleyici Engelleyici",
        "Ad & Tracker Blocker",
        "Anime ve video sitelerindeki açılır reklam/izleyici alan adlarını DNS katmanında engeller.",
        "Blocks intrusive ad, pop-up, and tracker domains directly at the encrypted DNS layer.",
        "94.140.14.14",
        "94.140.15.15",
        "https://dns.adguard-dns.com/dns-query",
        -1,
        true
    });

    m_profiles.push_back({
        "quad9",
        "Quad9 Security",
        "Zararlı & Oltalama Koruması",
        "Malware & Phishing Shield",
        "İsviçre merkezli gizlilik ve zararlı alan adı filtreleme korumalı şifreli DNS.",
        "Swiss-based privacy-first encrypted DNS blocking malicious and phishing hosts.",
        "9.9.9.9",
        "149.112.112.112",
        "https://dns.quad9.net/dns-query",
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
        "mullvad",
        "Mullvad Privacy DNS",
        "Sıfır Kayıt • Gizlilik",
        "Zero-Log Privacy",
        "İsveç merkezli, hiçbir DNS sorgu kaydı tutmayan saf gizlilik odaklı DoH.",
        "Swedish audited zero-logging encrypted DNS-over-HTTPS service.",
        "194.242.2.2",
        "194.242.2.3",
        "https://dns.mullvad.net/dns-query",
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
    if (m_connectionMode < 0 || m_connectionMode > 3) m_connectionMode = ModeFullSystemTun;
    m_bypassCampusDomains = s.value("Tunnel/bypassCampus", true).toBool();
    m_minimizeToTray = s.value("General/minimizeToTray", true).toBool();

    m_selectedProfileIndex = s.value("Dns/selectedProfile", 0).toInt();
    if (m_selectedProfileIndex < 0 || m_selectedProfileIndex >= m_profiles.size()) {
        m_selectedProfileIndex = 0;
    }

    m_customPrimaryIp = s.value("Dns/customPrimary", "1.1.1.1").toString();
    m_customSecondaryIp = s.value("Dns/customSecondary", "1.0.0.1").toString();
    m_customDohUrl = s.value("Dns/customDoh", "https://cloudflare-dns.com/dns-query").toString();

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
    s.setValue("Tunnel/bypassCampus", m_bypassCampusDomains);
    s.setValue("General/minimizeToTray", m_minimizeToTray);
    s.setValue("Dns/selectedProfile", m_selectedProfileIndex);
    s.setValue("Dns/customPrimary", m_customPrimaryIp);
    s.setValue("Dns/customSecondary", m_customSecondaryIp);
    s.setValue("Dns/customDoh", m_customDohUrl);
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
    }
}

void DnsEngine::setConnectionMode(int mode) {
    if (mode < 0 || mode > 3 || m_connectionMode == mode) return;
    m_connectionMode = mode;
    saveSettings();
    emit connectionModeChanged();

    if (m_connected) {
        disconnectTunnel();
        QTimer::singleShot(250, this, &DnsEngine::connectTunnel);
    }
}

void DnsEngine::setBypassCampusDomains(bool bypass) {
    if (m_bypassCampusDomains == bypass) return;
    m_bypassCampusDomains = bypass;
    saveSettings();
    emit bypassCampusDomainsChanged();

    if (m_connected && (m_connectionMode == ModeEduroamTcpWarp || m_connectionMode == ModeQuickUdpWarp)) {
        applyWindowsSystemProxy(true);
    }
}

void DnsEngine::setMinimizeToTray(bool minimize) {
    if (m_minimizeToTray == minimize) return;
    m_minimizeToTray = minimize;
    saveSettings();
    emit minimizeToTrayChanged();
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
        appDir + "/../bin/usque.exe",
        "C:/Users/serbu/Desktop/YuYuDNS/bin/usque.exe",
        "C:/Users/serbu/Desktop/indirme/build/usque.exe"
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
    startUsqueFlow(false);
}

void DnsEngine::disconnectTunnel() {
    stopUsqueProcess();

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
    m_activeProtocolLabel = trMsg("Beklemede (User-Mode)", "Standby (User-Mode)");

    m_dohNam->setProxy(QNetworkProxy::NoProxy);

    setStatus(trMsg("Kalkan Kapatıldı • Sistem Proxy Normale Döndü",
                    "Shield Disconnected • System Proxy Restored"));
    emit connectionStateChanged();
    emit uptimeChanged();
    emit tunnelDetailsChanged();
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
        setStatus(trMsg("Tam Sistem Tüneli Hazırlanıyor (WinTun + TCP 443) • Yönetici izni istenecek...",
                        "Preparing Full-System Tunnel (WinTun + TCP 443) • Administrator prompt incoming..."));
    } else
    setStatus(useHttp2
                  ? trMsg("Cloudflare WARP Tüneli Kuruluyor (TCP 443 HTTP/2 • Eduroam Uyumlu)...",
                          "Connecting Cloudflare WARP (TCP 443 HTTP/2 • Campus Safe)...")
                  : trMsg("Cloudflare WARP Tüneli Kuruluyor (UDP 443 QUIC)...",
                          "Connecting Cloudflare WARP (UDP 443 QUIC)..."));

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
    proc->setProcessChannelMode(QProcess::MergedChannels);

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc, session, useHttp2]() {
        const QByteArray raw = proc->readAllStandardOutput();
        if (proc != m_usqueProc || session != m_sessionCounter) return;
        const QString text = QString::fromUtf8(raw);
        if (!m_verifying && (text.contains("Connected to MASQUE server", Qt::CaseInsensitive)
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
    args << "-d" << dns1 << "-d" << dns2;

    proc->start(exePath, args);

    // Fallback probe even if stdout is buffered
    QTimer::singleShot(1800, this, [this, session, useHttp2]() {
        if (session == m_sessionCounter && m_connecting && !m_connected && !m_verifying) {
            m_verifying = true;
            verifyTunnel(session, 1, useHttp2);
        }
    });

    // Hard timeout
    QTimer::singleShot(35000, this, [this, session]() {
        if (session != m_sessionCounter || m_connected || !m_connecting) return;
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
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.0.0");

    auto *timer = new QElapsedTimer();
    timer->start();

    QNetworkReply *reply = nam->get(req);
    reply->ignoreSslErrors();

    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, [reply]() {
        if (reply->isRunning()) reply->abort();
    });
    timeout->start(8000);

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, nam, timer, session, attempt, usedHttp2]() {
        const qint64 elapsed = timer->elapsed();
        delete timer;

        const QString body = QString::fromUtf8(reply->readAll());
        const bool ok = (reply->error() == QNetworkReply::NoError)
                        && (body.contains("warp=on") || body.contains("warp=plus"));
        reply->deleteLater();
        nam->deleteLater();

        if (session != m_sessionCounter || m_connected) return;

        if (ok) {
            const auto ipMatch = QRegularExpression("(?m)^ip=(.+)$").match(body);
            if (ipMatch.hasMatch()) m_exitIp = ipMatch.captured(1).trimmed();

            const auto coloMatch = QRegularExpression("(?m)^colo=(.+)$").match(body);
            if (coloMatch.hasMatch()) {
                m_coloCode = coloMatch.captured(1).trimmed().toUpper();
                m_coloCity = mapColoToCity(m_coloCode, m_language);
            }

            m_currentLatencyMs = static_cast<int>(elapsed);
            m_activeProtocolLabel = usedHttp2
                                        ? QString("MASQUE • HTTP/2 TLS (TCP 443)")
                                        : QString("MASQUE • HTTP/3 QUIC (UDP 443)");

            // Route internal DoH resolver through the verified WARP tunnel as well
            m_dohNam->setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", static_cast<quint16>(m_proxyPort)));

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
                setStatus(trMsg("Aktif • Yerel DoH (127.0.0.1:5353) & Yerel WARP Proxy Hazır",
                                "Active • Local DoH (127.0.0.1:5353) & Local WARP Proxy Ready"));
            } else {
                setStatus(trMsg("Kalkan Aktif • Tarayıcılar & DNS Şifreli (EAC Uyumlu)",
                                "Shield Active • Browsers & DNS Encrypted (EAC-Safe)"));
            }

            emit connectionStateChanged();
            emit uptimeChanged();
            emit tunnelDetailsChanged();
            return;
        }

        // Smart Eduroam UDP -> TCP 443 automatic fallback!
        if (!usedHttp2 && attempt >= 2) {
            setStatus(trMsg("UDP 443 engelli algılandı (Eduroam) → Otomatik TCP 443 HTTP/2 moduna geçiliyor...",
                            "UDP 443 blocked (Campus network) → Auto-switching to TCP 443 HTTP/2..."));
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
    requestTunStop();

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
            if (!proc->waitForFinished(350)) {
                proc->kill();
                proc->waitForFinished(350);
            }
        }
        proc->deleteLater();
    }
}

void DnsEngine::refreshPing() {
    auto *nam = new QNetworkAccessManager(this);
    if (m_connected && m_connectionMode != ModeFullSystemTun) {
        nam->setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", static_cast<quint16>(m_proxyPort)));
    }

    QNetworkRequest req(QUrl("https://cp.cloudflare.com/generate_204"));
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.0.0");

    auto *timer = new QElapsedTimer();
    timer->start();

    QNetworkReply *reply = nam->get(req);
    reply->ignoreSslErrors();

    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, [reply]() {
        if (reply->isRunning()) reply->abort();
    });
    timeout->start(6000);

    connect(reply, &QNetworkReply::finished, this, [this, reply, nam, timer]() {
        const qint64 ms = timer->elapsed();
        delete timer;
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() == QNetworkReply::NoError && (code == 204 || code == 200)) {
            m_currentLatencyMs = static_cast<int>(ms);
            emit tunnelDetailsChanged();
        }
        reply->deleteLater();
        nam->deleteLater();
    });
}

#ifdef _WIN32
static void applyWinInetPerConnectionProxy(bool enable, const QString &proxyServer, const QString &proxyBypass, DWORD restoreFlags = PROXY_TYPE_DIRECT) {
    std::wstring wServer = proxyServer.toStdWString();
    std::wstring wBypass = proxyBypass.toStdWString();

    INTERNET_PER_CONN_OPTIONW opts[3]{};
    opts[0].dwOption = INTERNET_PER_CONN_FLAGS;
    // Explicitly set ONLY Direct + Proxy (0x03), clearing WPAD AutoDetect (0x08) so Firefox uses manual proxy immediately
    opts[0].Value.dwValue = enable ? (PROXY_TYPE_DIRECT | PROXY_TYPE_PROXY) : restoreFlags;

    opts[1].dwOption = INTERNET_PER_CONN_PROXY_SERVER;
    opts[1].Value.pszValue = const_cast<wchar_t *>(wServer.c_str());

    opts[2].dwOption = INTERNET_PER_CONN_PROXY_BYPASS;
    opts[2].Value.pszValue = const_cast<wchar_t *>(wBypass.c_str());

    INTERNET_PER_CONN_OPTION_LISTW list{};
    list.dwSize = sizeof(INTERNET_PER_CONN_OPTION_LISTW);
    list.pszConnection = nullptr;
    list.dwOptionCount = 3;
    list.dwOptionError = 0;
    list.pOptions = opts;

    InternetSetOptionW(nullptr, INTERNET_OPTION_PER_CONNECTION_OPTION, &list, sizeof(list));
}
#endif

void DnsEngine::applyWindowsSystemProxy(bool enable) {
#ifdef _WIN32
    QSettings winInet("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings",
                      QSettings::NativeFormat);
    QSettings appCfg("YuYuDev", "YuYuDNS");

    const QString ourProxy = QString("127.0.0.1:%1").arg(m_proxyPort);

    if (enable) {
        if (!appCfg.value("ProxyBackup/dirty", false).toBool()) {
            const int curEnable = winInet.value("ProxyEnable", 0).toInt();
            const QString curServer = winInet.value("ProxyServer", "").toString();
            const QString curOverride = winInet.value("ProxyOverride", "").toString();

            if (!curServer.contains(ourProxy)) {
                appCfg.setValue("ProxyBackup/prevEnable", curEnable);
                appCfg.setValue("ProxyBackup/prevServer", curServer);
                appCfg.setValue("ProxyBackup/prevOverride", curOverride);
            } else {
                appCfg.setValue("ProxyBackup/prevEnable", 0);
                appCfg.setValue("ProxyBackup/prevServer", "");
                appCfg.setValue("ProxyBackup/prevOverride", "");
            }
            appCfg.setValue("ProxyBackup/dirty", true);
            appCfg.sync();
        }

        QString overrideList = "localhost;127.*;10.*;172.16.*;172.17.*;172.18.*;172.19.*;172.20.*;172.21.*;172.22.*;172.23.*;172.24.*;172.25.*;172.26.*;172.27.*;172.28.*;172.29.*;172.30.*;172.31.*;192.168.*;*.local";
        if (m_bypassCampusDomains) {
            overrideList += ";*.edu.tr;*.gov.tr";
        }
        overrideList += ";<local>";

        winInet.setValue("ProxyEnable", 1);
        winInet.setValue("ProxyServer", ourProxy);
        winInet.setValue("ProxyOverride", overrideList);
        winInet.sync();

        applyWinInetPerConnectionProxy(true, ourProxy, overrideList);

        m_systemProxyAppliedByUs = true;
        notifyWinInetRefresh();
    } else {
        const int prevEnable = appCfg.value("ProxyBackup/prevEnable", 0).toInt();
        const QString prevServer = appCfg.value("ProxyBackup/prevServer", "").toString();
        const QString prevOverride = appCfg.value("ProxyBackup/prevOverride", "").toString();

        if (prevEnable == 1 && !prevServer.isEmpty() && !prevServer.contains(ourProxy)) {
            winInet.setValue("ProxyEnable", 1);
            winInet.setValue("ProxyServer", prevServer);
            if (!prevOverride.isEmpty()) winInet.setValue("ProxyOverride", prevOverride);
            winInet.sync();
            applyWinInetPerConnectionProxy(true, prevServer, prevOverride);
        } else {
            winInet.setValue("ProxyEnable", 0);
            winInet.sync();
            applyWinInetPerConnectionProxy(false, "", "", PROXY_TYPE_DIRECT);
        }

        appCfg.setValue("ProxyBackup/dirty", false);
        appCfg.sync();

        m_systemProxyAppliedByUs = false;
        notifyWinInetRefresh();
    }
#else
    Q_UNUSED(enable);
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
    saveSettings();
    emit dnsProfilesChanged();

    if (m_connected) {
        setStatus(trMsg("DNS profili değiştiriliyor...", "Applying new DNS profile to tunnel..."));
        disconnectTunnel();
        QTimer::singleShot(250, this, &DnsEngine::connectTunnel);
    }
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
    saveSettings();
    emit customDnsChanged();
    emit dnsProfilesChanged();

    setSystemFeedback(trMsg("Özel DNS & DoH profili kaydedildi.", "Custom DNS & DoH profile saved."), true);

    if (m_connected) {
        disconnectTunnel();
        QTimer::singleShot(250, this, &DnsEngine::connectTunnel);
    }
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
        req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.0.0");

        auto *timer = new QElapsedTimer();
        timer->start();

        QNetworkReply *reply = m_dohNam->post(req, wireQuery);
        reply->ignoreSslErrors();

        QTimer *timeout = new QTimer(reply);
        timeout->setSingleShot(true);
        connect(timeout, &QTimer::timeout, reply, [reply]() {
            if (reply->isRunning()) reply->abort();
        });
        timeout->start(4500);

        connect(reply, &QNetworkReply::finished, this, [this, reply, timer, i]() {
            const qint64 elapsed = timer->elapsed();
            delete timer;

            const QByteArray body = reply->readAll();
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (reply->error() == QNetworkReply::NoError && status == 200 && body.size() >= 12) {
                m_profiles[i].latencyMs = qMax(1, static_cast<int>(elapsed));
            } else {
                m_profiles[i].latencyMs = -2; // timeout / unreachable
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

void DnsEngine::handleLocalDnsPacket() {
    if (!m_dohUdpSocket) return;

    while (m_dohUdpSocket->hasPendingDatagrams()) {
        QNetworkDatagram dgram = m_dohUdpSocket->receiveDatagram();
        const QByteArray payload = dgram.data();
        if (payload.size() < 12 || payload.size() > 1500) continue;

        const QHostAddress senderAddr = dgram.senderAddress();
        const quint16 senderPort = static_cast<quint16>(dgram.senderPort());
        const DnsProfile &prof = m_profiles[qBound(0, m_selectedProfileIndex, m_profiles.size() - 1)];

        QNetworkRequest req((QUrl(prof.dohUrl)));
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/dns-message");
        req.setRawHeader("Accept", "application/dns-message");
        req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.0.0");

        QNetworkReply *reply = m_dohNam->post(req, payload);
        reply->ignoreSslErrors();

        QTimer *timeout = new QTimer(reply);
        timeout->setSingleShot(true);
        connect(timeout, &QTimer::timeout, reply, [reply]() {
            if (reply->isRunning()) reply->abort();
        });
        timeout->start(4000);

        connect(reply, &QNetworkReply::finished, this, [this, reply, senderAddr, senderPort]() {
            const QByteArray resp = reply->readAll();
            if (reply->error() == QNetworkReply::NoError && resp.size() >= 12 && m_dohUdpSocket) {
                m_dohUdpSocket->writeDatagram(resp, senderAddr, senderPort);
            }
            reply->deleteLater();
        });
    }
}

QByteArray DnsEngine::buildDnsWireQuery(const QString &domain, quint16 txId) {
    QString clean = domain.trimmed().toLower();
    clean.remove(QRegularExpression("^https?://"));
    clean = clean.section('/', 0, 0).section(':', 0, 0);
    while (clean.endsWith('.')) clean.chop(1);
    if (clean.isEmpty()) clean = "cloudflare.com";

    QByteArray pkt;
    pkt.reserve(64);

    // 12-byte RFC 1035 Header
    pkt.append(static_cast<char>((txId >> 8) & 0xFF));
    pkt.append(static_cast<char>(txId & 0xFF));
    pkt.append(static_cast<char>(0x01)); // RD = 1
    pkt.append(static_cast<char>(0x00));
    pkt.append(static_cast<char>(0x00));
    pkt.append(static_cast<char>(0x01)); // QDCOUNT = 1
    pkt.append(6, '\0');                 // ANCOUNT, NSCOUNT, ARCOUNT = 0

    const QStringList labels = clean.split('.', Qt::SkipEmptyParts);
    for (const QString &lbl : labels) {
        QByteArray utf = lbl.toUtf8().left(63);
        pkt.append(static_cast<char>(utf.size()));
        pkt.append(utf);
    }
    pkt.append('\0');

    // QTYPE = A (1), QCLASS = IN (1)
    pkt.append('\0');
    pkt.append(static_cast<char>(0x01));
    pkt.append('\0');
    pkt.append(static_cast<char>(0x01));
    return pkt;
}

static int skipDnsWireName(const QByteArray &pkt, int offset) {
    int pos = offset;
    int jumps = 0;
    while (pos < pkt.size() && jumps < 32) {
        const quint8 len = static_cast<quint8>(pkt.at(pos));
        if (len == 0) {
            return pos + 1;
        }
        if ((len & 0xC0) == 0xC0) {
            return (pos + 2 <= pkt.size()) ? (pos + 2) : -1;
        }
        pos += 1 + len;
        ++jumps;
    }
    return -1;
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
        pos += 4; // QTYPE + QCLASS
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
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.0.0");

    auto *timer = new QElapsedTimer();
    timer->start();

    QNetworkReply *reply = m_dohNam->post(req, query);
    reply->ignoreSslErrors();

    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, [reply]() {
        if (reply->isRunning()) reply->abort();
    });
    timeout->start(5000);

    connect(reply, &QNetworkReply::finished, this, [this, reply, timer, profName = prof.name]() {
        const qint64 ms = timer->elapsed();
        delete timer;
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
    auto *proc = new QProcess(this);
    QString psCmd =
        "$r = Get-NetRoute -DestinationPrefix '0.0.0.0/0' -ErrorAction SilentlyContinue | "
        "Sort-Object RouteMetric | Select-Object -First 1; "
        "if ($r) { "
        "  $idx = $r.InterfaceIndex; "
        "  $alias = $r.InterfaceAlias; "
        "  $dns = (Get-DnsClientServerAddress -InterfaceIndex $idx -AddressFamily IPv4 -ErrorAction SilentlyContinue).ServerAddresses -join ', '; "
        "  if (-not $dns) { $dns = 'DHCP (Auto)' }; "
        "  Write-Output \"$alias|||$dns\" "
        "}";

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc](int, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        proc->deleteLater();
        if (out.contains("|||")) {
            const QStringList parts = out.split("|||");
            m_activeAdapterName = parts.value(0).trimmed();
            m_activeAdapterDns = parts.value(1).trimmed();
            emit systemAdapterChanged();
        }
    });

    proc->start("powershell.exe", {"-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", psCmd});
}

#ifdef _WIN32
static bool runElevatedPowerShellScript(const QString &scriptContent) {
    const QString tempPath = QDir::toNativeSeparators(
        QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/yuyudns_elevated.ps1");

    QFile f(tempPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    // UTF-8 BOM for Windows PowerShell 5.1 compatibility
    f.write("\xEF\xBB\xBF");
    f.write(scriptContent.toUtf8());
    f.close();

    const std::wstring params = QString("-NoProfile -ExecutionPolicy Bypass -File \"%1\"").arg(tempPath).toStdWString();

    SHELLEXECUTEINFOW sei = {sizeof(SHELLEXECUTEINFOW)};
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = L"powershell.exe";
    sei.lpParameters = params.c_str();
    sei.nShow = SW_HIDE;

    if (!ShellExecuteExW(&sei)) {
        QFile::remove(tempPath);
        return false;
    }

    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 15000);
        DWORD exitCode = 1;
        GetExitCodeProcess(sei.hProcess, &exitCode);
        CloseHandle(sei.hProcess);
        QFile::remove(tempPath);
        return (exitCode == 0);
    }

    QFile::remove(tempPath);
    return true;
}
#endif

void DnsEngine::applySystemAdapterDns() {
#ifdef _WIN32
    const DnsProfile &prof = m_profiles[qBound(0, m_selectedProfileIndex, m_profiles.size() - 1)];
    const QString ip1 = prof.primaryIp.trimmed();
    const QString ip2 = prof.secondaryIp.trimmed();
    const QString doh = prof.dohUrl.trimmed();

    QRegularExpression ipv4Re(R"(^\d{1,3}(\.\d{1,3}){3}$)");
    if (!ipv4Re.match(ip1).hasMatch()) {
        setSystemFeedback(trMsg("Geçersiz birincil IPv4 adresi!", "Invalid primary IPv4 address!"), false);
        return;
    }

    QString script = QString(
        "$ErrorActionPreference = 'Stop'\n"
        "$r = Get-NetRoute -DestinationPrefix '0.0.0.0/0' | Sort-Object RouteMetric | Select-Object -First 1\n"
        "if (-not $r) { exit 1 }\n"
        "$idx = $r.InterfaceIndex\n"
        "$guid = (Get-NetAdapter -InterfaceIndex $idx).InterfaceGuid\n"
        "try { Add-DnsClientDohServerAddress -ServerAddress '%1' -DohTemplate '%3' -AllowFallbackToUdp $true -AutoUpgrade $true -ErrorAction SilentlyContinue } catch {}\n"
        "try { Set-DnsClientDohServerAddress -ServerAddress '%1' -DohTemplate '%3' -AllowFallbackToUdp $true -AutoUpgrade $true -ErrorAction SilentlyContinue } catch {}\n"
    ).arg(ip1, ip2, doh);

    if (ipv4Re.match(ip2).hasMatch()) {
        script += QString(
            "try { Add-DnsClientDohServerAddress -ServerAddress '%1' -DohTemplate '%2' -AllowFallbackToUdp $true -AutoUpgrade $true -ErrorAction SilentlyContinue } catch {}\n"
            "try { Set-DnsClientDohServerAddress -ServerAddress '%1' -DohTemplate '%2' -AllowFallbackToUdp $true -AutoUpgrade $true -ErrorAction SilentlyContinue } catch {}\n"
            "Set-DnsClientServerAddress -InterfaceIndex $idx -ServerAddresses @('%3','%1')\n"
        ).arg(ip2, doh, ip1);
    } else {
        script += QString("Set-DnsClientServerAddress -InterfaceIndex $idx -ServerAddresses @('%1')\n").arg(ip1);
    }

    script += QString(
        "if ($guid) {\n"
        "  $base = \"HKLM:\\SYSTEM\\CurrentControlSet\\Services\\Dnscache\\InterfaceSpecificParameters\\$guid\\DohInterfaceSettings\\Doh\"\n"
        "  foreach ($srv in @('%1','%2')) {\n"
        "    if ($srv) {\n"
        "      $p = Join-Path $base $srv\n"
        "      New-Item -Path $p -Force | Out-Null\n"
        "      New-ItemProperty -Path $p -Name 'DohFlags' -PropertyType QWord -Value 1 -Force | Out-Null\n"
        "    }\n"
        "  }\n"
        "}\n"
        "Clear-DnsClientCache\n"
    ).arg(ip1, ipv4Re.match(ip2).hasMatch() ? ip2 : "");

    if (runElevatedPowerShellScript(script)) {
        setSystemFeedback(trMsg("%1 Windows ağ kartına Şifreli DoH olarak uygulandı!",
                                "%1 applied to Windows adapter with Encrypted DoH!").arg(prof.name), true);
        refreshSystemAdapterInfo();
    } else {
        setSystemFeedback(trMsg("İşlem iptal edildi veya Yönetici izni verilmedi.",
                                "Operation cancelled or Administrator permission denied."), false);
    }
#endif
}

void DnsEngine::resetSystemAdapterDns() {
#ifdef _WIN32
    const QString script =
        "$ErrorActionPreference = 'Stop'\n"
        "$r = Get-NetRoute -DestinationPrefix '0.0.0.0/0' | Sort-Object RouteMetric | Select-Object -First 1\n"
        "if (-not $r) { exit 1 }\n"
        "Set-DnsClientServerAddress -InterfaceIndex $r.InterfaceIndex -ResetServerAddresses\n"
        "Clear-DnsClientCache\n";

    if (runElevatedPowerShellScript(script)) {
        QFile::remove(tunDir() + "/dns_backup.txt");
        setSystemFeedback(trMsg("Windows DNS ayarları otomatik (DHCP) varsayılana sıfırlandı.",
                                "Windows DNS reset to automatic (DHCP) defaults."), true);
        refreshSystemAdapterInfo();
    } else {
        setSystemFeedback(trMsg("Sıfırlama iptal edildi veya Yönetici izni verilmedi.",
                                "Reset cancelled or Administrator permission denied."), false);
    }
#endif
}

void DnsEngine::flushDnsCache() {
    auto *proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int exitCode, QProcess::ExitStatus) {
        proc->deleteLater();
        if (exitCode == 0) {
            setSystemFeedback(trMsg("Windows DNS önbelleği başarıyla temizlendi (ipconfig /flushdns).",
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
    QSettings winInet("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings",
                      QSettings::NativeFormat);
    winInet.setValue("ProxyEnable", 0);
    winInet.sync();

    QSettings appCfg("YuYuDev", "YuYuDNS");
    appCfg.setValue("ProxyBackup/dirty", false);
    appCfg.sync();

    notifyWinInetRefresh();
#endif
    setSystemFeedback(trMsg("Windows Sistem Proxy tamamen kapatıldı ve varsayılana döndürüldü.",
                            "Windows System Proxy cleared and restored to direct mode."), true);
}

void DnsEngine::regenerateWarpIdentity() {
    const bool wasConnected = m_connected || m_connecting;
    if (wasConnected) {
        disconnectTunnel();
    }
    QFile::remove(usqueConfigPath());
    setSystemFeedback(trMsg("Eski WARP anahtarı silindi. Tekrar bağlandığınızda yeni cihaz kimliği oluşturulacak.",
                            "WARP key cleared. A fresh Cloudflare identity will be enrolled on next connect."), true);
    if (wasConnected) {
        QTimer::singleShot(350, this, &DnsEngine::connectTunnel);
    }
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

// ═══════════════════════════════════════════════════════════════════════════
// Full-System Tunnel (WinTun adapter + MASQUE over HTTP/2, TCP 443)
// Routes every app (games TCP+UDP, Discord, browsers) and DNS through WARP.
// usque runs elevated inside a small PowerShell supervisor that:
//   - pins a host route for the MASQUE endpoint via the physical gateway (no routing loop)
//   - points the physical adapter DNS at the selected resolver (no campus DNS leak/block)
//   - stops usque and restores routes/DNS when YuYuDNS asks or when YuYuDNS exits/crashes
// ═══════════════════════════════════════════════════════════════════════════

QString DnsEngine::tunDir() const {
    return QFileInfo(usqueConfigPath()).absolutePath();
}

QString DnsEngine::tunFile(const QString &prefix, const QString &ext) const {
    return QDir::toNativeSeparators(QString("%1/%2_%3.%4").arg(tunDir(), prefix, m_tunToken, ext));
}

QString DnsEngine::readTunLogTail() const {
    for (const QString &name : {tunFile("tun_err", "txt"), tunFile("tun_log", "txt")}) {
        QFile f(name);
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QStringList lines = QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts);
        for (int i = lines.size() - 1; i >= 0; --i) {
            const QString l = lines[i].trimmed();
            if (!l.isEmpty()) return l.right(160);
        }
    }
    return QString();
}

void DnsEngine::launchForMode(const QString &exePath, const QString &configPath, int session, bool useHttp2) {
    if (m_connectionMode == ModeFullSystemTun) {
        launchTunRunner(exePath, configPath, session);
    } else {
        launchUsqueProcess(exePath, configPath, session, useHttp2);
    }
}

void DnsEngine::requestTunStop() {
    if (m_tunPollTimer) m_tunPollTimer->stop();
    if (!m_tunRunnerActive) return;
    m_tunRunnerActive = false;

    QFile f(tunFile("tun_stop", "flag"));
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write("stop");
        f.close();
    }
}

static bool writeTextFile(const QString &path, const QString &content, bool bom) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    if (bom) f.write("\xEF\xBB\xBF");
    f.write(content.toUtf8());
    f.close();
    return true;
}

void DnsEngine::launchTunRunner(const QString &exePath, const QString &configPath, int session) {
#ifdef _WIN32
    auto failNow = [this](const QString &msg) {
        m_connecting = false;
        m_tunRunnerActive = false;
        emit connectionStateChanged();
        setStatus(msg);
    };

    const QString exeDir = QFileInfo(exePath).absolutePath();
    if (!QFileInfo::exists(exeDir + "/wintun.dll")) {
        failNow(trMsg("Hata: wintun.dll bulunamadı (usque.exe ile aynı klasörde olmalı).",
                      "Error: wintun.dll not found (must be next to usque.exe)."));
        return;
    }

    QString endpoint;
    {
        QFile cf(configPath);
        if (cf.open(QIODevice::ReadOnly)) {
            const QJsonObject o = QJsonDocument::fromJson(cf.readAll()).object();
            endpoint = o.value("endpoint_h2_v4").toString().trimmed();
            if (endpoint.isEmpty()) endpoint = o.value("endpoint_v4").toString().trimmed();
        }
    }
    if (endpoint.isEmpty()) endpoint = "162.159.198.2";

    const DnsProfile &prof = m_profiles[qBound(0, m_selectedProfileIndex, m_profiles.size() - 1)];
    QRegularExpression ipv4Re(R"(^\d{1,3}(\.\d{1,3}){3}$)");
    const QString dns1 = ipv4Re.match(prof.primaryIp.trimmed()).hasMatch() ? prof.primaryIp.trimmed() : "1.1.1.1";
    const QString dns2 = ipv4Re.match(prof.secondaryIp.trimmed()).hasMatch() ? prof.secondaryIp.trimmed() : "1.0.0.1";

    m_tunToken = QString::number(QDateTime::currentMSecsSinceEpoch());
    m_tunSession = session;
    m_tunPollTicks = 0;

    const QString dir = QDir::toNativeSeparators(tunDir());
    const QString stateFile = tunFile("tun_state", "txt");
    const QString upBat = tunFile("tun_up", "bat");
    const QString downBat = tunFile("tun_down", "bat");
    const QString runner = tunFile("tun_runner", "ps1");

    // Clean leftovers of older sessions (best effort)
    const QStringList oldFiles = QDir(tunDir()).entryList({"tun_*_*.txt", "tun_*_*.bat", "tun_*_*.ps1", "tun_*_*.flag"}, QDir::Files);
    for (const QString &old : oldFiles) {
        QFile::remove(tunDir() + "/" + old);
    }

    writeTextFile(stateFile, "starting", false);

    const QString upContent = QString(
        "@echo off\r\n"
        "setlocal\r\n"
        "netsh interface ipv4 set interface \"%USQUE_IFACE%\" metric=1 >nul 2>&1\r\n"
        "netsh interface ipv4 delete route prefix=0.0.0.0/1 interface=\"%USQUE_IFACE%\" >nul 2>&1\r\n"
        "netsh interface ipv4 delete route prefix=128.0.0.0/1 interface=\"%USQUE_IFACE%\" >nul 2>&1\r\n"
        "netsh interface ipv4 add route prefix=0.0.0.0/1 interface=\"%USQUE_IFACE%\" nexthop=0.0.0.0 metric=1 store=active >nul 2>&1\r\n"
        "netsh interface ipv4 add route prefix=128.0.0.0/1 interface=\"%USQUE_IFACE%\" nexthop=0.0.0.0 metric=1 store=active >nul 2>&1\r\n"
        "netsh interface ipv4 set dnsservers name=\"%USQUE_IFACE%\" source=static address=%1 register=none validate=no >nul 2>&1\r\n"
        "netsh interface ipv4 add dnsservers name=\"%USQUE_IFACE%\" address=%2 index=2 validate=no >nul 2>&1\r\n"
        "ipconfig /flushdns >nul 2>&1\r\n"
        "(echo connected)> \"%3\"\r\n"
    ).arg(dns1, dns2, stateFile);

    const QString downContent = QString(
        "@echo off\r\n"
        "(echo reconnecting)> \"%1\"\r\n"
    ).arg(stateFile);

    const QString runnerContent = QString(
        "param([string]$Usque,[string]$Config,[string]$Dir,[int]$ParentPid,[string]$Endpoint,[string]$Dns1,[string]$Dns2,\r\n"
        "      [string]$StateFile,[string]$StopFile,[string]$UpBat,[string]$DownBat,[string]$LogFile,[string]$ErrFile)\r\n"
        "$ErrorActionPreference = 'Continue'\r\n"
        "Set-Content -Path $StateFile -Value 'starting' -Encoding ASCII\r\n"
        "Remove-Item $StopFile -ErrorAction SilentlyContinue\r\n"
        "$r = Get-NetRoute -DestinationPrefix '0.0.0.0/0' -ErrorAction SilentlyContinue | Where-Object { $_.NextHop -ne '0.0.0.0' } | Sort-Object RouteMetric | Select-Object -First 1\r\n"
        "if (-not $r) { Add-Content $ErrFile 'No default gateway found'; Set-Content $StateFile 'failed' -Encoding ASCII; exit 1 }\r\n"
        "$gw = $r.NextHop; $ifIdx = $r.InterfaceIndex\r\n"
        "& route.exe delete $Endpoint 2>$null | Out-Null\r\n"
        "& route.exe add $Endpoint mask 255.255.255.255 $gw metric 1 IF $ifIdx | Out-Null\r\n"
        "$staticNs = ''\r\n"
        "try { $guid = (Get-NetAdapter -InterfaceIndex $ifIdx -ErrorAction Stop).InterfaceGuid; $staticNs = (Get-ItemProperty \"HKLM:\\SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters\\Interfaces\\$guid\" -ErrorAction Stop).NameServer } catch {}\r\n"
        "$backup = Join-Path $Dir 'dns_backup.txt'\r\n"
        "Set-Content -Path $backup -Value \"$ifIdx|$staticNs\" -Encoding ASCII\r\n"
        "try { Set-DnsClientServerAddress -InterfaceIndex $ifIdx -ServerAddresses @($Dns1,$Dns2) } catch {}\r\n"
        "Clear-DnsClientCache\r\n"
        "$exeDir = Split-Path -Path $Usque -Parent\r\n"
        "$argLine = \"-c `\"$Config`\" nativetun --http2 --always-reconnect -S -n YuYuDNS --on-connect `\"$UpBat`\" --on-disconnect `\"$DownBat`\"\"\r\n"
        "$p = Start-Process -FilePath $Usque -ArgumentList $argLine -WorkingDirectory $exeDir -NoNewWindow -PassThru -RedirectStandardOutput $LogFile -RedirectStandardError $ErrFile\r\n"
        "$requested = $false\r\n"
        "while ($true) {\r\n"
        "  Start-Sleep -Milliseconds 500\r\n"
        "  if (Test-Path $StopFile) { $requested = $true; break }\r\n"
        "  if (-not (Get-Process -Id $ParentPid -ErrorAction SilentlyContinue)) { $requested = $true; break }\r\n"
        "  if ($p.HasExited) { break }\r\n"
        "}\r\n"
        "if (-not $p.HasExited) { try { Stop-Process -Id $p.Id -Force } catch {}; Start-Sleep -Milliseconds 500 }\r\n"
        "& route.exe delete $Endpoint | Out-Null\r\n"
        "try {\r\n"
        "  if ($staticNs) { Set-DnsClientServerAddress -InterfaceIndex $ifIdx -ServerAddresses (($staticNs -split '[ ,]+') | Where-Object { $_ }) }\r\n"
        "  else { Set-DnsClientServerAddress -InterfaceIndex $ifIdx -ResetServerAddresses }\r\n"
        "  Remove-Item $backup -ErrorAction SilentlyContinue\r\n"
        "} catch {}\r\n"
        "Clear-DnsClientCache\r\n"
        "Remove-Item $StopFile -ErrorAction SilentlyContinue\r\n"
        "if ($requested) { Set-Content $StateFile 'stopped' -Encoding ASCII } else { Set-Content $StateFile 'failed' -Encoding ASCII }\r\n"
    );

    if (!writeTextFile(upBat, upContent, false) || !writeTextFile(downBat, downContent, false)
        || !writeTextFile(runner, runnerContent, true)) {
        failNow(trMsg("Hata: TUN betikleri yazılamadı.", "Error: could not write TUN helper scripts."));
        return;
    }

    auto q = [](const QString &s) { return QString("\"%1\"").arg(s); };
    const QString params = QString("-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File %1 "
                                   "-Usque %2 -Config %3 -Dir %4 -ParentPid %5 -Endpoint %6 -Dns1 %7 -Dns2 %8 "
                                   "-StateFile %9 -StopFile %10 -UpBat %11 -DownBat %12 -LogFile %13 -ErrFile %14")
                               .arg(q(runner), q(QDir::toNativeSeparators(exePath)), q(configPath), q(dir))
                               .arg(QCoreApplication::applicationPid())
                               .arg(endpoint, dns1, dns2, q(stateFile))
                               .arg(q(tunFile("tun_stop", "flag")), q(upBat), q(downBat),
                                    q(tunFile("tun_log", "txt")), q(tunFile("tun_err", "txt")));

    const std::wstring wParams = params.toStdWString();
    SHELLEXECUTEINFOW sei = {sizeof(SHELLEXECUTEINFOW)};
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = L"powershell.exe";
    sei.lpParameters = wParams.c_str();
    sei.nShow = SW_HIDE;

    if (!ShellExecuteExW(&sei)) {
        failNow(trMsg("Tam Sistem modu için Yönetici izni verilmedi (UAC iptal edildi).",
                      "Administrator permission was denied for Full-System mode (UAC cancelled)."));
        return;
    }
    if (sei.hProcess) CloseHandle(sei.hProcess);

    m_tunRunnerActive = true;
    setStatus(trMsg("WinTun adaptörü oluşturuluyor ve Cloudflare'a bağlanılıyor (TCP 443)...",
                    "Creating WinTun adapter and connecting to Cloudflare (TCP 443)..."));
    m_tunPollTimer->start();
#else
    Q_UNUSED(exePath); Q_UNUSED(configPath); Q_UNUSED(session);
#endif
}

void DnsEngine::pollTunState() {
    if (m_tunSession != m_sessionCounter || !m_tunRunnerActive) {
        m_tunPollTimer->stop();
        return;
    }

    QString state;
    {
        QFile f(tunFile("tun_state", "txt"));
        if (f.open(QIODevice::ReadOnly)) state = QString::fromUtf8(f.readAll()).trimmed().toLower();
    }

    const bool dead = (state == "failed" || state == "stopped");

    if (m_connected) {
        if (dead) {
            m_tunRunnerActive = false;
            disconnectTunnel();
            setStatus(trMsg("Tam Sistem tüneli kapandı • Ağ ayarları geri yüklendi. ", "Full-System tunnel closed • Network settings restored. ")
                      + readTunLogTail());
        }
        return;
    }

    if (!m_connecting) {
        m_tunPollTimer->stop();
        return;
    }

    ++m_tunPollTicks;

    if (state == "connected") {
        m_tunPollTimer->stop();
        setStatus(trMsg("Tünel kuruldu • Tüm trafik doğrulanıyor...", "Tunnel up • Verifying system-wide traffic..."));
        verifyTunDirect(m_tunSession, 1);
        return;
    }

    if (dead) {
        m_tunPollTimer->stop();
        m_tunRunnerActive = false;
        m_connecting = false;
        emit connectionStateChanged();
        const QString tail = readTunLogTail();
        setStatus(trMsg("Tam Sistem tüneli başlatılamadı. ", "Full-System tunnel failed to start. ")
                  + (tail.isEmpty() ? QString() : tail));
        return;
    }

    if (m_tunPollTicks > 100) { // ~50 s
        disconnectTunnel();
        setStatus(trMsg("Zaman aşımı: WinTun tüneli kurulamadı. ", "Timeout: WinTun tunnel could not be established. ")
                  + readTunLogTail());
    }
}

void DnsEngine::verifyTunDirect(int session, int attempt) {
    if (session != m_sessionCounter || m_connected || !m_tunRunnerActive) return;

    // No proxy on purpose: if WARP answers, the OS routing table really sends traffic through the tunnel
    auto *nam = new QNetworkAccessManager(this);
    nam->setProxy(QNetworkProxy::NoProxy);

    QNetworkRequest req(QUrl("https://www.cloudflare.com/cdn-cgi/trace"));
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.0");

    auto *timer = new QElapsedTimer();
    timer->start();
    QNetworkReply *reply = nam->get(req);

    QTimer *timeout = new QTimer(reply);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, reply, [reply]() {
        if (reply->isRunning()) reply->abort();
    });
    timeout->start(7000);

    connect(reply, &QNetworkReply::finished, this, [this, reply, nam, timer, session, attempt]() {
        const qint64 elapsed = timer->elapsed();
        delete timer;
        const QString body = QString::fromUtf8(reply->readAll());
        const bool ok = reply->error() == QNetworkReply::NoError
                        && (body.contains("warp=on") || body.contains("warp=plus"));
        reply->deleteLater();
        nam->deleteLater();

        if (session != m_sessionCounter || m_connected || !m_tunRunnerActive) return;

        if (ok) {
            const auto ipMatch = QRegularExpression("(?m)^ip=(.+)$").match(body);
            if (ipMatch.hasMatch()) m_exitIp = ipMatch.captured(1).trimmed();
            const auto coloMatch = QRegularExpression("(?m)^colo=(.+)$").match(body);
            if (coloMatch.hasMatch()) {
                m_coloCode = coloMatch.captured(1).trimmed().toUpper();
                m_coloCity = mapColoToCity(m_coloCode, m_language);
            }
            m_currentLatencyMs = static_cast<int>(elapsed);
            m_activeProtocolLabel = "WinTun • MASQUE HTTP/2 (TCP 443) • Tam Sistem";
            m_dohNam->setProxy(QNetworkProxy::NoProxy);

            m_connecting = false;
            m_connected = true;
            m_connectedSinceEpochSec = QDateTime::currentSecsSinceEpoch();
            m_uptimeString = "00:00:00";
            m_uptimeTimer->start();
            m_keepaliveTimer->start();
            m_tunPollTimer->start(); // keep watching the supervisor

            setStatus(trMsg("Tam Sistem Aktif • Oyunlar, Discord, tarayıcılar ve DNS WARP üzerinden",
                            "Full-System Active • Games, Discord, browsers and DNS through WARP"));
            emit connectionStateChanged();
            emit uptimeChanged();
            emit tunnelDetailsChanged();
            return;
        }

        if (attempt < 6) {
            QTimer::singleShot(1200, this, [this, session, attempt]() { verifyTunDirect(session, attempt + 1); });
        } else {
            disconnectTunnel();
            setStatus(trMsg("Tünel kuruldu ama trafik WARP'a yönlenmedi. ", "Tunnel came up but traffic is not routed through WARP. ")
                      + readTunLogTail());
        }
    });
}
