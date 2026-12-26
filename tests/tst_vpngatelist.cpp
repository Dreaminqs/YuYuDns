#include <QtTest>

#include "VpnGateList.h"

namespace {
QByteArray row(const QByteArray &host, const QByteArray &cc, const QByteArray &proto = "tcp", int score = 100,
               const QByteArray &config = QByteArray()) {
    const QByteArray pem = "-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n";
    const QByteArray ovpn = !config.isEmpty() ? config
        : "client\ndev tun\nproto " + proto + "\nremote 203.0.113.7 995\n<ca>\n" + pem + "</ca>\n";
    return host + ",203.0.113.7," + QByteArray::number(score) + ",5,2000000,Name," + cc + ",1,1,1,1,log,op,msg,"
           + ovpn.toBase64() + "\r\n";
}
VpnGateServer server(const QString &host, int ping = -1) {
    VpnGateServer s;
    s.hostName = host;
    s.ip = "203.0.113.7";
    s.pingMs = ping;
    return s;
}
} // namespace

class TestVpnGateList : public QObject {
    Q_OBJECT
private slots:
    void parsesUsableRowsOnly() {
        const auto rows = VpnGateList::parseRows("*vpn_servers\r\n#HostName,IP\r\n" + row("a", "jp") + row("bad", "JP", "tcp", 1, "up evil.bat")
                                                 + "short,row\r\n" + row("b", "KR", "udp") + "*\r\n");
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows[0].hostName, QString("a"));
        QCOMPARE(rows[0].countryCode, QString("JP"));
        QCOMPARE(rows[0].port, 995);
        QCOMPARE(rows[0].proto, QString("TCP"));
        QCOMPARE(rows[0].speedMbps, 2.0);
        QCOMPARE(rows[1].proto, QString("UDP"));
    }

    void ranksTcpThenScoreWithFourPerCountry() {
        QByteArray csv = row("udp", "KR", "udp", 999);
        for (int i = 0; i < 6; ++i) csv += row("jp" + QByteArray::number(i), "JP", "tcp", i);
        QStringList hosts;
        for (const auto &s : VpnGateList::rank(VpnGateList::parseRows(csv))) hosts << s.hostName;
        QCOMPARE(hosts, QStringList({"jp5", "jp4", "jp3", "jp2", "udp"}));
    }

    void findsAServerAfterTheListIsReordered() {
        const QVector<VpnGateServer> list = {server("x"), server("y"), server("z")};
        QCOMPARE(VpnGateList::indexOf(list, server("z").key()), 2);
        QCOMPARE(VpnGateList::indexOf(list, server("gone").key()), -1);
    }

    void keepsMeasuredPings() {
        QVector<VpnGateServer> fresh = {server("new"), server("old")};
        VpnGateList::carryOverPings(fresh, {server("old", 42)});
        QCOMPARE(fresh[0].pingMs, -1);
        QCOMPARE(fresh[1].pingMs, 42);
    }
};

QTEST_APPLESS_MAIN(TestVpnGateList)
#include "tst_vpngatelist.moc"
