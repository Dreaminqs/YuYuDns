#include <QtTest>

#include <QTemporaryDir>
#include <windows.h>

#include "AdapterDns.h"
#include "readonlykey.h"

// Works on a made-up adapter in a throwaway key, never on the real network settings.
class TestAdapterDns : public QObject {
    Q_OBJECT
    const QString guid = "{00000000-0000-0000-0000-000000000001}";
    const QString root = "HKEY_CURRENT_USER\\Software\\YuYuDNS-AdapterDnsTest";
    const QString ours = "1.1.1.1,1.0.0.1";
    int liveWrites = 0;

    void set(const QString &key, const QString &value) {
        QSettings s(root + '\\' + guid, QSettings::NativeFormat);
        s.setValue(key, value);
    }
    QString get(const QString &key) {
        return QSettings(root + '\\' + guid, QSettings::NativeFormat).value(key).toString();
    }
    void connectedTo(const QString &network, const QString &servers) {
        set("DhcpNetworkHint", network);
        set("NameServer", servers);
    }
    // Same bookkeeping as Windows: park the servers of the old network, load those of the new one
    void switchNetwork(const QString &to) {
        QSettings s(root + '\\' + guid, QSettings::NativeFormat);
        s.setValue(s.value("DhcpNetworkHint").toString() + "/NameServer", s.value("NameServer"));
        s.setValue("NameServer", s.value(to + "/NameServer", ""));
        s.setValue("DhcpNetworkHint", to);
        s.remove(to);
    }
    bool restore(const AdapterDnsBackup &b) {
        return AdapterDns::restore(b, [this](const QString &servers) {
            ++liveWrites;
            set("NameServer", servers);
            return true;
        }, root);
    }

private slots:
    void init() {
        liveWrites = 0;
        RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\YuYuDNS-AdapterDnsTest");
    }
    void cleanupTestCase() { init(); }

    void restoresTheConnectedNetwork() {
        connectedTo("A1", "");
        const auto b = AdapterDns::snapshot(guid, ours, root);
        set("NameServer", ours);
        QVERIFY(restore(b));
        QCOMPARE(get("NameServer"), QString());
    }

    void restoresTheNetworkTheUserHasLeft() {
        connectedTo("A1", "");
        set("B2/NameServer", "9.9.9.9");
        const auto b = AdapterDns::snapshot(guid, ours, root);
        set("NameServer", ours);
        switchNetwork("B2");
        QVERIFY(restore(b));
        QCOMPARE(get("A1/NameServer"), QString());
        QCOMPARE(get("NameServer"), QString("9.9.9.9")); // not overwritten with the settings of A1
        QCOMPARE(liveWrites, 0);
    }

    void restoresBothNetworksAfterAReconnect() {
        connectedTo("A1", "8.8.8.8");
        set("B2/NameServer", "9.9.9.9");
        const auto b = AdapterDns::snapshot(guid, ours, root);
        set("NameServer", ours);
        switchNetwork("B2");
        set("NameServer", ours); // the tunnel reconnects and writes its servers again
        QVERIFY(restore(b));
        QCOMPARE(get("A1/NameServer"), QString("8.8.8.8"));
        QCOMPARE(get("NameServer"), QString("9.9.9.9"));
    }

    void resetsANetworkFirstSeenDuringTheSession() {
        connectedTo("A1", "");
        const auto b = AdapterDns::snapshot(guid, ours, root);
        set("NameServer", ours);
        switchNetwork("C3");
        set("NameServer", ours);
        QVERIFY(restore(b));
        QCOMPARE(get("NameServer"), QString());
        QCOMPARE(get("A1/NameServer"), QString());
    }

    void keepsServersTheUserChose() {
        connectedTo("A1", "");
        set("B2/NameServer", "1.1.1.1 1.0.0.1"); // same servers, chosen before we started
        const auto b = AdapterDns::snapshot(guid, ours, root);
        set("NameServer", "9.9.9.9"); // changed by hand while the tunnel was up
        QVERIFY(restore(b));
        QCOMPARE(get("NameServer"), QString("9.9.9.9"));
        QCOMPARE(get("B2/NameServer"), QString("1.1.1.1 1.0.0.1"));
        QCOMPARE(liveWrites, 0);
    }

    void worksWithoutANetworkName() { // wired adapter
        set("NameServer", "9.9.9.9");
        const auto b = AdapterDns::snapshot(guid, ours, root);
        set("NameServer", ours);
        QVERIFY(restore(b));
        QCOMPARE(get("NameServer"), QString("9.9.9.9"));
    }

    void noticesThatANewNetworkLacksOurServers() {
        connectedTo("A1", "");
        const auto b = AdapterDns::snapshot(guid, ours, root);
        set("NameServer", "1.1.1.1 1.0.0.1"); // Windows separates them in either way
        QVERIFY(AdapterDns::isApplied(b, root));
        switchNetwork("B2");
        QVERIFY(!AdapterDns::isApplied(b, root));
        set("NameServer", ours);
        QVERIFY(restore(b));
        QCOMPARE(get("NameServer"), QString()); // B2 was unknown when the tunnel started
        QCOMPARE(get("A1/NameServer"), QString());
    }

    void reportsAFailedWrite() {
        connectedTo("A1", "");
        const auto b = AdapterDns::snapshot(guid, ours, root);
        set("NameServer", ours);
        QVERIFY(!AdapterDns::restore(b, [](const QString &) { return false; }, root));
    }

    void reportsANetworkThatCannotBeWritten() {
        connectedTo("A1", "");
        const auto b = AdapterDns::snapshot(guid, ours, root);
        set("NameServer", ours);
        switchNetwork("B2");
        {
            const QString path = "Software\\YuYuDNS-AdapterDnsTest\\" + guid + "\\A1";
            const ReadOnlyKey locked(HKEY_CURRENT_USER, reinterpret_cast<const wchar_t *>(path.utf16()));
            QVERIFY(!restore(b));
            QCOMPARE(get("A1/NameServer"), ours);
        }
        QVERIFY(restore(b)); // a later attempt still knows what to put back
        QCOMPARE(get("A1/NameServer"), QString());
    }

    void backupSurvivesARestart() {
        QTemporaryDir dir;
        QSettings cfg(dir.filePath("s.ini"), QSettings::IniFormat);
        const AdapterDnsBackup b{guid, ours, {{"", "9.9.9.9"}, {"A1", ""}, {"B2", "8.8.8.8,8.8.4.4"}}};
        AdapterDns::saveBackup(cfg, b);
        QVERIFY(AdapterDns::loadBackup(cfg) == b);
    }

    void recognisesBackupsFromOlderVersions() {
        QTemporaryDir dir;
        QSettings cfg(dir.filePath("s.ini"), QSettings::IniFormat);
        cfg.setValue("TunBackup/guid", guid);
        cfg.setValue("TunBackup/prevStaticDns", "9.9.9.9");
        QVERIFY(AdapterDns::loadBackup(cfg).applied.isEmpty());
    }
};

QTEST_APPLESS_MAIN(TestAdapterDns)
#include "tst_adapterdns.moc"
