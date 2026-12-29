#include <QtTest>

#include <QNetworkProxy>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <windows.h>

#include "DnsEngine.h"

// DoH endpoint that answers every query with NXDOMAIN, like a filtering resolver does for a blocked name.
class NxDomainServer : public QTcpServer {
public:
    int queries = 0;
    NxDomainServer() {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this]() {
            QTcpSocket *s = nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, this, [this, s]() {
                const QByteArray all = s->property("buf").toByteArray() + s->readAll();
                s->setProperty("buf", all);
                const int body = all.indexOf("\r\n\r\n") + 4;
                if (body < 4 || all.size() < body + 12) return;
                s->setProperty("buf", QByteArray());
                ++queries;
                QByteArray dns = all.mid(body);
                dns[2] = char(0x81);
                dns[3] = char(0x83);
                s->write("HTTP/1.1 200 OK\r\nContent-Type: application/dns-message\r\nContent-Length: "
                         + QByteArray::number(dns.size()) + "\r\n\r\n" + dns);
            });
        });
    }
    QString url() const { return QString("http://127.0.0.1:%1/dns-query").arg(serverPort()); }
};

// Runs the real engine against a throwaway registry hive and fake tunnel executables.
class TestDnsEngine : public QObject {
    Q_OBJECT
    HKEY m_hive = nullptr;
    const wchar_t *m_hivePath = L"Software\\YuYuDNS-UnitTest";

    static int pretendConnected(DnsEngine &e, const QString &status) {
        ++e.m_sessionCounter;
        e.m_connected = true;
        e.m_keepaliveTimer->start();
        e.setStatus(status);
        return e.m_sessionCounter;
    }

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation).contains("qttest"));
        QCOMPARE(RegCreateKeyExW(HKEY_CURRENT_USER, m_hivePath, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &m_hive, nullptr),
                 LSTATUS(ERROR_SUCCESS));
        QCOMPARE(RegOverridePredefKey(HKEY_CURRENT_USER, m_hive), LSTATUS(ERROR_SUCCESS));
        QVERIFY(QSettings("YuYuDev", "YuYuDNS").allKeys().isEmpty()); // proves the real settings are out of reach
    }
    void cleanupTestCase() {
        RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
        if (m_hive) RegCloseKey(m_hive);
        RegDeleteTreeW(HKEY_CURRENT_USER, m_hivePath);
    }

    void changingModeWhileConnectingRestartsTheAttempt() {
        DnsEngine e;
        e.setConnectionMode(DnsEngine::ModeEduroamTcpWarp);
        e.connectTunnel();
        QVERIFY(e.isConnecting());
        bool stopped = false;
        connect(&e, &DnsEngine::connectionStateChanged, &e, [&]() { stopped = stopped || !e.isConnecting(); });
        e.setConnectionMode(DnsEngine::ModeQuickUdpWarp);
        QVERIFY(stopped);
        QTRY_VERIFY(e.isConnecting());
    }

    void disconnectingCancelsAPendingRestart() {
        DnsEngine e;
        e.setConnectionMode(DnsEngine::ModeEduroamTcpWarp);
        e.connectTunnel();
        e.setConnectionMode(DnsEngine::ModeQuickUdpWarp);
        e.disconnectTunnel();
        QTest::qWait(600);
        QVERIFY(!e.isConnecting());
    }

    void changingDnsProfileWhileConnectingRestartsTheAttempt() {
        DnsEngine e;
        e.setConnectionMode(DnsEngine::ModeEduroamTcpWarp);
        e.connectTunnel();
        bool stopped = false;
        connect(&e, &DnsEngine::connectionStateChanged, &e, [&]() { stopped = stopped || !e.isConnecting(); });
        e.selectDnsProfile(1);
        QVERIFY(stopped);
        QTRY_VERIFY(e.isConnecting());
    }

    void pingsVpnServersDirectlyInsteadOfThroughTheConfiguredProxy() {
        QTcpServer proxy;
        QVERIFY(proxy.listen(QHostAddress::LocalHost));
        // Not a loopback address, because Qt never uses a proxy for those. 192.0.2.0/24 is reserved for documentation.
        const QByteArray config = "client\ndev tun\nproto tcp\nremote 192.0.2.1 443\n<ca>\n"
                                  "-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n</ca>\n";
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/vpngate";
        QVERIFY(QDir().mkpath(dir));
        QFile cache(dir + "/servers.csv");
        QVERIFY(cache.open(QIODevice::WriteOnly));
        cache.write("relay,192.0.2.1,1,5,2000000,Name,JP,1,1,1,1,log,op,msg," + config.toBase64() + "\n");
        cache.close();

        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", proxy.serverPort()));
        const auto cleanup = qScopeGuard([&]() {
            QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
            cache.remove();
        });
        DnsEngine e;
        QCOMPARE(e.vpnGateServers().size(), 1);
        QVERIFY(!proxy.waitForNewConnection(500));
    }

    void aDeadLinkIsNotShownAsConnected() {
        DnsEngine e;
        const int session = pretendConnected(e, "Active");
        e.handleProbeResult(session, true, 20);
        e.handleProbeResult(session, false, 6000);
        QVERIFY(e.isConnected()); // one lost answer proves nothing
        QVERIFY(e.m_keepaliveTimer->interval() <= 5000); // but the next check must come soon

        e.handleProbeResult(session, false, 6000);
        QVERIFY(!e.isConnected());
        QVERIFY(e.isConnecting()); // the engine keeps trying, so the tunnel stays up
        QVERIFY(e.statusText() != "Active");
        QVERIFY(e.m_keepaliveTimer->isActive());

        e.handleProbeResult(session, true, 30);
        QVERIFY(e.isConnected());
        QVERIFY(!e.isConnecting());
        QCOMPARE(e.statusText(), QString("Active"));
        QCOMPARE(e.currentLatencyMs(), 30);
        QCOMPARE(e.m_keepaliveTimer->interval(), 25000);
    }

    void aCheckThatNeverWorkedDoesNotCountAsADeadLink() {
        DnsEngine e;
        const int session = pretendConnected(e, "Active");
        for (int i = 0; i < 5; ++i) e.handleProbeResult(session, false, 6000);
        QVERIFY(e.isConnected());
    }

    void lateChecksDoNotReviveAStoppedTunnel() {
        DnsEngine e;
        const int session = pretendConnected(e, "Active");
        e.handleProbeResult(session, true, 20);
        e.handleProbeResult(session, false, 6000);
        e.handleProbeResult(session, false, 6000);
        QVERIFY(!e.isConnected());
        e.disconnectTunnel();
        QVERIFY(!e.isConnecting());
        e.handleProbeResult(session, true, 20);
        QVERIFY(!e.isConnected());
        QVERIFY(!e.isConnecting());
    }

    void dpiModeHonoursTheSelectedResolversNegativeAnswer() {
        NxDomainServer doh;
        DnsEngine e;
        e.saveCustomDns("127.0.0.1", "127.0.0.1", doh.url());
        e.setConnectionMode(DnsEngine::ModeByeDpi);
        e.connectTunnel();
        QTcpSocket client;
        client.setProxy(QNetworkProxy::NoProxy);
        client.connectToHost(QHostAddress::LocalHost, 40808);
        QVERIFY(client.waitForConnected(2000));
        client.write("CONNECT blocked.test:443 HTTP/1.1\r\n\r\n");
        QTRY_VERIFY_WITH_TIMEOUT(client.bytesAvailable() > 0, 2500);
        QVERIFY(client.readAll().startsWith("HTTP/1.1 502 "));
        QVERIFY(doh.queries > 0);
    }
};

QTEST_GUILESS_MAIN(TestDnsEngine)
#include "tst_dnsengine.moc"
