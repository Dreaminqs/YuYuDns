#include <QtTest>

#include <QHostInfo>
#include <QStandardPaths>
#include <QUuid>
#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <windows.h>
#include <shlobj.h>

#include "DnsEngine.h"
#include "readonlykey.h"

// Starts the full-system tunnel (with a fake engine) on the real network adapter. It cuts the connection for a few
// seconds and needs administrator rights, so it only runs where YUYU_LIVE_NETWORK_TEST is set: on disposable machines.
class TestLiveNetwork : public QObject {
    Q_OBJECT
    HKEY m_hive = nullptr;
    const wchar_t *m_hivePath = L"Software\\YuYuDNS-LiveTest";
    const QString ours = "1.1.1.1,1.0.0.1";
    QString guid;
    QString dhcpServers;

    static QString adapterKey(const QString &id) { return AdapterDns::InterfacesKey + '\\' + id; }
    QString get(const QString &name) {
        return QSettings(adapterKey(guid), QSettings::NativeFormat).value(name).toString();
    }
    void set(const QString &name, const QString &value) {
        QSettings(adapterKey(guid), QSettings::NativeFormat).setValue(name, value);
    }
    // What Windows really uses, not what is in the registry
    QString activeServers() {
        QByteArray buf(65536, 0);
        ULONG size = buf.size();
        auto *a = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buf.data());
        if (GetAdaptersAddresses(AF_INET, 0, nullptr, a, &size) != NO_ERROR) return "error";
        QStringList servers;
        for (; a; a = a->Next) {
            if (QString::fromLatin1(a->AdapterName).compare(guid, Qt::CaseInsensitive) != 0) continue;
            for (auto *d = a->FirstDnsServerAddress; d; d = d->Next) {
                servers << QHostAddress(d->Address.lpSockaddr).toString();
            }
        }
        return servers.join(',');
    }
    void connectAndWait(DnsEngine &e) {
        e.setConnectionMode(DnsEngine::ModeFullSystemTun);
        e.connectTunnel();
        QTRY_COMPARE_WITH_TIMEOUT(activeServers(), ours, 15000);
        QCOMPARE(get("NameServer"), ours);
    }
    // Same bookkeeping as Windows when a Wi-Fi adapter moves on: park the servers of the network it leaves
    void moveToNetwork(const QString &to) {
        set(get("DhcpNetworkHint") + "/NameServer", get("NameServer"));
        set("DhcpNetworkHint", to);
    }

private slots:
    void initTestCase() {
        if (!qEnvironmentVariableIsSet("YUYU_LIVE_NETWORK_TEST")) QSKIP("Changes the real network settings");
        QVERIFY(IsUserAnAdmin());
        QStandardPaths::setTestModeEnabled(true);
        QCOMPARE(RegCreateKeyExW(HKEY_CURRENT_USER, m_hivePath, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &m_hive, nullptr),
                 LSTATUS(ERROR_SUCCESS));
        QCOMPARE(RegOverridePredefKey(HKEY_CURRENT_USER, m_hive), LSTATUS(ERROR_SUCCESS));

        // The tunnel server is an address reserved for documentation, so nothing real is contacted
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/usque";
        QVERIFY(QDir().mkpath(dir));
        QFile config(dir + "/config.json");
        QVERIFY(config.open(QIODevice::WriteOnly));
        config.write(R"({"endpoint_h2_v4":"192.0.2.1"})");

        DWORD index = 0;
        QCOMPARE(GetBestInterface(htonl(0x08080808), &index), DWORD(NO_ERROR));
        NET_LUID luid{};
        GUID id{};
        QCOMPARE(ConvertInterfaceIndexToLuid(index, &luid), DWORD(NO_ERROR));
        QCOMPARE(ConvertInterfaceLuidToGuid(&luid, &id), DWORD(NO_ERROR));
        guid = QUuid(id).toString(QUuid::WithBraces).toUpper();
        dhcpServers = activeServers();
        qInfo() << "adapter" << guid << "dns" << dhcpServers << "static" << get("NameServer");
        QVERIFY(!dhcpServers.isEmpty());
        QCOMPARE(get("NameServer"), QString()); // the machine must start with servers from DHCP
    }
    void init() { QSettings("YuYuDev", "YuYuDNS").clear(); }
    void cleanup() {
        if (guid.isEmpty()) return;
        QSettings adapter(adapterKey(guid), QSettings::NativeFormat);
        adapter.remove("DhcpNetworkHint");
        adapter.remove("AAAA");
        adapter.remove("BBBB");
    }
    void cleanupTestCase() {
        if (!m_hive) return;
        RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
        RegCloseKey(m_hive);
        RegDeleteTreeW(HKEY_CURRENT_USER, m_hivePath);
    }

    void returnsToTheServersFromDhcp() {
        DnsEngine e;
        connectAndWait(e);
        if (QTest::currentTestFailed()) return;
        e.disconnectTunnel();
        QTRY_COMPARE(activeServers(), dhcpServers);
        QCOMPARE(get("NameServer"), QString());
        QTRY_COMPARE_WITH_TIMEOUT(QHostInfo::fromName("github.com").error(), QHostInfo::NoError, 20000);
    }

    void cleansTheNetworkThatWasLeft() {
        set("DhcpNetworkHint", "AAAA");
        DnsEngine e;
        connectAndWait(e);
        if (QTest::currentTestFailed()) return;
        moveToNetwork("BBBB");
        e.disconnectTunnel();
        QTRY_COMPARE(activeServers(), dhcpServers);
        QCOMPARE(get("AAAA/NameServer"), QString());
        QCOMPARE(get("NameServer"), QString());
    }

    void cleansUpAfterACrash() {
        set("DhcpNetworkHint", "AAAA");
        DnsEngine crashed;
        connectAndWait(crashed);
        if (QTest::currentTestFailed()) return;
        moveToNetwork("BBBB");
        DnsEngine::emergencyRestoreSystemProxyStatic(); // what the next start and the uninstaller run
        QTRY_COMPARE(activeServers(), dhcpServers);
        QCOMPARE(get("AAAA/NameServer"), QString());
        QVERIFY(!QSettings("YuYuDev", "YuYuDNS").value("TunBackup/dirty").toBool());
    }

    void keepsTheBackupWhenItCannotBeRestored() {
        const QString other = "{00000000-0000-0000-0000-00000000DEAD}"; // made-up adapter
        const QString key = adapterKey(other);
        QSettings(key, QSettings::NativeFormat).setValue("AAAA/NameServer", ours);
        const auto removeKey = qScopeGuard([&]() { QSettings(key, QSettings::NativeFormat).clear(); });
        const AdapterDnsBackup backup{other, ours, {{"AAAA", "9.9.9.9"}}};
        {
            QSettings cfg("YuYuDev", "YuYuDNS");
            AdapterDns::saveBackup(cfg, backup);
            cfg.setValue("TunBackup/dirty", true);
        }
        {
            const QString path = key.section('\\', 1) + "\\AAAA";
            const ReadOnlyKey locked(HKEY_LOCAL_MACHINE, reinterpret_cast<const wchar_t *>(path.utf16()));
            DnsEngine e;
            e.setConnectionMode(DnsEngine::ModeFullSystemTun);
            e.connectTunnel();
            const QSettings cfg("YuYuDev", "YuYuDNS");
            QVERIFY(AdapterDns::loadBackup(cfg) == backup);
            QVERIFY(cfg.value("TunBackup/dirty").toBool());
            QVERIFY(!e.isConnecting());
            QCOMPARE(activeServers(), dhcpServers);
        }
        DnsEngine::emergencyRestoreSystemProxyStatic();
        QCOMPARE(QSettings(key, QSettings::NativeFormat).value("AAAA/NameServer").toString(), QString("9.9.9.9"));
    }
};

QTEST_GUILESS_MAIN(TestLiveNetwork)
#include "tst_livenetwork.moc"
