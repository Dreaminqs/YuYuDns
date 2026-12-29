#include <QtTest>

#include <QHostInfo>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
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

    // The next hop of the route that keeps the tunnel's own traffic out of the tunnel, 0 without such a route
    static quint32 endpointGateway() {
        PMIB_IPFORWARD_TABLE2 table = nullptr;
        if (GetIpForwardTable2(AF_INET, &table) != NO_ERROR) return 0;
        quint32 gateway = 0;
        for (ULONG i = 0; i < table->NumEntries; ++i) {
            const auto &r = table->Table[i];
            if (r.DestinationPrefix.PrefixLength == 32
                && ntohl(r.DestinationPrefix.Prefix.Ipv4.sin_addr.s_addr) == QHostAddress("192.0.2.1").toIPv4Address()) {
                gateway = r.NextHop.Ipv4.sin_addr.s_addr;
            }
        }
        FreeMibTable(table);
        return gateway;
    }
    bool physicalDefaultRoute(MIB_IPFORWARD_ROW2 &row) {
        PMIB_IPFORWARD_TABLE2 table = nullptr;
        if (GetIpForwardTable2(AF_INET, &table) != NO_ERROR) return false;
        bool found = false;
        for (ULONG i = 0; i < table->NumEntries && !found; ++i) {
            GUID id{};
            ConvertInterfaceLuidToGuid(&table->Table[i].InterfaceLuid, &id);
            found = table->Table[i].DestinationPrefix.PrefixLength == 0
                    && QUuid(id).toString(QUuid::WithBraces).compare(guid, Qt::CaseInsensitive) == 0;
            if (found) row = table->Table[i];
        }
        FreeMibTable(table);
        return found;
    }

    // An address of the network that the user is about to leave
    bool borrowAddress(MIB_UNICASTIPADDRESS_ROW &row, const QString &address) {
        MIB_IPFORWARD_ROW2 home{};
        if (!physicalDefaultRoute(home)) return false;
        InitializeUnicastIpAddressEntry(&row);
        row.InterfaceLuid = home.InterfaceLuid;
        row.Address.Ipv4.sin_family = AF_INET;
        row.Address.Ipv4.sin_addr.s_addr = htonl(QHostAddress(address).toIPv4Address());
        row.OnLinkPrefixLength = 32;
        row.SkipAsSource = TRUE;
        row.DadState = IpDadStatePreferred;
        return CreateUnicastIpAddressEntry(&row) == NO_ERROR;
    }
    QHostAddress ownAddress() {
        QUdpSocket s;
        s.connectToHost(QHostAddress("192.0.2.77"), 9); // sends nothing, only picks the address
        return s.waitForConnected(1000) ? s.localAddress() : QHostAddress();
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

    void followsTheUserToAnotherNetwork() {
        set("DhcpNetworkHint", "AAAA");
        DnsEngine e;
        connectAndWait(e);
        if (QTest::currentTestFailed()) return;
        MIB_IPFORWARD_ROW2 home{};
        QVERIFY(physicalDefaultRoute(home));
        const quint32 homeGateway = home.NextHop.Ipv4.sin_addr.s_addr;
        QCOMPARE(endpointGateway(), homeGateway);

        // Another network: a different gateway, and servers from DHCP
        MIB_IPFORWARD_ROW2 other = home;
        other.NextHop.Ipv4.sin_addr.s_addr = htonl(ntohl(homeGateway) + 1);
        const auto goHome = qScopeGuard([&]() {
            DeleteIpForwardEntry2(&other);
            CreateIpForwardEntry2(&home);
        });
        moveToNetwork("BBBB");
        set("NameServer", "");
        QCOMPARE(DeleteIpForwardEntry2(&home), DWORD(NO_ERROR));
        QCOMPARE(CreateIpForwardEntry2(&other), DWORD(NO_ERROR));

        QTRY_COMPARE_WITH_TIMEOUT(endpointGateway(), quint32(other.NextHop.Ipv4.sin_addr.s_addr), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(get("NameServer"), ours, 5000);
        QVERIFY(e.isConnecting()); // the tunnel was kept

        e.disconnectTunnel();
        QCOMPARE(endpointGateway(), quint32(0));
        QCOMPARE(get("AAAA/NameServer"), QString());
        QCOMPARE(get("NameServer"), QString());
        QTRY_COMPARE(activeServers(), dhcpServers);
    }

    // usque does not notice that its connection died with the old network. It must be made to connect again.
    void makesTheEngineLeaveTheOldNetwork() {
        const QString oldAddress = "198.51.100.7"; // reserved for documentation
        MIB_UNICASTIPADDRESS_ROW borrowed{};
        QVERIFY(borrowAddress(borrowed, oldAddress));
        const auto giveBack = qScopeGuard([&]() { DeleteUnicastIpAddressEntry(&borrowed); });
        const QHostAddress self = ownAddress();
        QTcpServer server;
        QVERIFY(server.listen(self));
        QList<QTcpSocket *> connections;
        connect(&server, &QTcpServer::newConnection, &server, [&]() { connections << server.nextPendingConnection(); });
        qputenv("YUYU_FAKE_SERVER", QString("%1 %2 %3").arg(self.toString()).arg(server.serverPort()).arg(oldAddress).toLatin1());
        const auto unset = qScopeGuard([]() { qunsetenv("YUYU_FAKE_SERVER"); });

        DnsEngine e;
        connectAndWait(e);
        if (QTest::currentTestFailed()) return;
        QTRY_COMPARE(connections.size(), 1);
        QCOMPARE(connections[0]->peerAddress(), QHostAddress(oldAddress));

        MIB_IPFORWARD_ROW2 home{};
        QVERIFY(physicalDefaultRoute(home));
        QCOMPARE(DeleteUnicastIpAddressEntry(&borrowed), DWORD(NO_ERROR));
        QCOMPARE(DeleteIpForwardEntry2(&home), DWORD(NO_ERROR));
        QCOMPARE(CreateIpForwardEntry2(&home), DWORD(NO_ERROR));
        QTRY_COMPARE_WITH_TIMEOUT(connections.size(), 2, 4000);
        QVERIFY(e.isConnecting()); // the tunnel was kept

        // Another change of network that leaves the connection alone must not cut it
        QCOMPARE(DeleteIpForwardEntry2(&home), DWORD(NO_ERROR));
        QCOMPARE(CreateIpForwardEntry2(&home), DWORD(NO_ERROR));
        QTest::qWait(1500);
        QCOMPARE(connections.size(), 2);

        // On the same network it is cut once the checks fail
        e.m_connecting = false;
        e.m_connected = true;
        e.handleProbeResult(e.m_sessionCounter, true, 5);
        e.handleProbeResult(e.m_sessionCounter, false, 0);
        QTest::qWait(500);
        QCOMPARE(connections.size(), 2);
        e.handleProbeResult(e.m_sessionCounter, false, 0);
        QTRY_COMPARE_WITH_TIMEOUT(connections.size(), 3, 4000);
        e.disconnectTunnel();
        QTRY_COMPARE(activeServers(), dhcpServers);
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
