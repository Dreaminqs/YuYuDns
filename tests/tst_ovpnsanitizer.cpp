#include <QtTest>

#include "OvpnSanitizer.h"

namespace {
const QString kPem = QStringLiteral("-----BEGIN CERTIFICATE-----\nMIIBszCCARygAwIBAgIE\nAbCd+/==\n-----END CERTIFICATE-----\n");
const QString kKey = QStringLiteral("-----BEGIN RSA PRIVATE KEY-----\nMIICXAIBAAKBgQ==\n-----END RSA PRIVATE KEY-----\n");

QString validConfig(const QString &extra = QString()) {
    return QStringLiteral("# comment\r\ndev tun\r\nproto tcp\r\nremote 203.0.113.7 995\r\ncipher AES-128-CBC\r\n"
                          "data-ciphers AES-128-CBC\r\nauth SHA1\r\nresolv-retry infinite\r\nnobind\r\npersist-key\r\n"
                          "persist-tun\r\nclient\r\nverb 3\r\n")
           + extra + "<ca>\n" + kPem + "</ca>\n<cert>\n" + kPem + "</cert>\n<key>\n" + kKey + "</key>\n";
}
} // namespace

class TestOvpnSanitizer : public QObject {
    Q_OBJECT

private slots:
    void keepsEverythingARealVpnGateConfigNeeds() {
        const QString out = OvpnSanitizer::sanitize(validConfig());
        const QStringList lines = out.split('\n');
        for (const char *expected : {"dev tun", "proto tcp", "remote 203.0.113.7 995", "cipher AES-128-CBC",
                                     "data-ciphers AES-128-CBC", "auth SHA1", "resolv-retry infinite", "nobind",
                                     "persist-key", "persist-tun", "client", "verb 3"}) {
            QVERIFY2(lines.contains(QLatin1String(expected)), expected);
        }
        QVERIFY(out.contains("<ca>\n" + kPem + "</ca>\n"));
        QVERIFY(out.contains("<cert>\n" + kPem + "</cert>\n"));
        QVERIFY(out.contains("<key>\n" + kKey + "</key>\n"));
    }

    void dropsDirectivesThatAreNotAllowed_data() {
        QTest::addColumn<QString>("line");
        for (const char *l : {"script-security 2", "up \"C:/x/evil.bat\"", "UP evil.bat", "--up evil.bat", "\tup evil.bat",
                              "\"up\" evil.bat", "down evil.bat", "route-up evil.bat", "tls-verify evil.bat",
                              "plugin evil.dll", "config other.ovpn", "log C:/Windows/evil.log", "writepid evil.pid",
                              "management 0.0.0.0 1", "setenv PATH evil", "engine evil", "pkcs11-providers evil.dll",
                              "ca \\\\evil\\share\\ca.crt", "auth-user-pass evil.txt"}) {
            QTest::newRow(l) << QString::fromLatin1(l);
        }
    }
    void dropsDirectivesThatAreNotAllowed() {
        QFETCH(QString, line);
        QCOMPARE(OvpnSanitizer::sanitize(validConfig(line + "\n")), OvpnSanitizer::sanitize(validConfig()));
        QVERIFY(!OvpnSanitizer::sanitize(validConfig(line + "\n")).contains("evil"));
    }

    void dropsAllowedDirectivesWithUnsafeArguments_data() {
        QTest::addColumn<QString>("line");
        for (const char *l : {"dev tap", "dev-node evil", "remote evil;x 1", "remote -evil 1", "remote evil.example 99999",
                              "remote evil.example 1 tcp extra", "cipher \"evil", "verb 3 evil", "client evil"}) {
            QTest::newRow(l) << QString::fromLatin1(l);
        }
    }
    void dropsAllowedDirectivesWithUnsafeArguments() {
        QFETCH(QString, line);
        QCOMPARE(OvpnSanitizer::sanitize(validConfig(line + "\n")), OvpnSanitizer::sanitize(validConfig()));
        QVERIFY(!OvpnSanitizer::sanitize(validConfig()).isEmpty());
    }

    void dropsUnknownInlineBlocksWithTheirContents() {
        const QString out = OvpnSanitizer::sanitize(validConfig("<connection>\nup evil.bat\n</connection>\n"));
        QCOMPARE(out, OvpnSanitizer::sanitize(validConfig()));
        QVERIFY(!out.contains("evil"));
    }

    void rejectsMalformedConfigs_data() {
        QTest::addColumn<QString>("config");
        QTest::newRow("empty") << QString();
        QTest::newRow("no remote") << validConfig().remove("remote 203.0.113.7 995\r\n");
        QTest::newRow("no ca") << QStringLiteral("client\ndev tun\nproto tcp\nremote 203.0.113.7 995\n");
        QTest::newRow("directive smuggled in pem") << validConfig().replace("AbCd+/==", "up evil.bat");
        QTest::newRow("unterminated block") << validConfig() + "<ca>\n" + kPem;
        QTest::newRow("unterminated pem") << validConfig().replace("-----END CERTIFICATE-----\n", "");
    }
    void rejectsMalformedConfigs() {
        QFETCH(QString, config);
        QCOMPARE(OvpnSanitizer::sanitize(config), QString());
    }

    void dnsServerMustBePlainIpv4() {
        QCOMPARE(OvpnSanitizer::ipv4OrDefault(" 9.9.9.9 ", "1.1.1.1"), QString("9.9.9.9"));
        for (const char *bad : {"", "9.9.9", "9.9.9.999", "dns.example", "9.9.9.9\nup evil.bat"}) {
            QCOMPARE(OvpnSanitizer::ipv4OrDefault(QString::fromLatin1(bad), "1.1.1.1"), QString("1.1.1.1"));
        }
    }
};

QTEST_APPLESS_MAIN(TestOvpnSanitizer)
#include "tst_ovpnsanitizer.moc"
