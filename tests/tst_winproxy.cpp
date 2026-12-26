#include <QtTest>

#include <QTemporaryDir>

#include "WinProxy.h"

class TestWinProxy : public QObject {
    Q_OBJECT
    // Never call WinProxy::apply() here. WinINet rewrites the user's real proxy settings even when it is given a
    // made-up connection name, so only reading is safe in an automated test.
    QTemporaryDir dir;
    int n = 0;
    QString newIni() { return dir.filePath(QString::number(++n) + ".ini"); }

private slots:
    void readsTheCurrentSettings() {
        ProxySnapshot s;
        s.flags = 0;
        QVERIFY(WinProxy::query(s));
        QVERIFY(s.flags != 0);
    }

    void backupKeepsTheWholeSnapshot() {
        QSettings cfg(newIni(), QSettings::IniFormat);
        const ProxySnapshot s{13, "proxy.example:8080", "<local>", "http://pac.example/proxy.pac"};
        WinProxy::saveBackup(cfg, s);
        QVERIFY(WinProxy::loadBackup(cfg) == s);
    }

    void readsBackupsFromOlderVersions() {
        QSettings cfg(newIni(), QSettings::IniFormat);
        cfg.setValue("ProxyBackup/prevEnable", 1);
        cfg.setValue("ProxyBackup/prevServer", "old.example:1");
        cfg.setValue("ProxyBackup/prevOverride", "<local>");
        QVERIFY(WinProxy::loadBackup(cfg) == (ProxySnapshot{3, "old.example:1", "<local>", ""}));
        cfg.setValue("ProxyBackup/prevEnable", 0);
        QCOMPARE(WinProxy::loadBackup(cfg).flags, quint32(ProxySnapshot::Direct));
    }

    void neverRestoresOurOwnProxy() {
        const ProxySnapshot s{11, "127.0.0.1:40808", "<local>", ""};
        QVERIFY(WinProxy::withoutLocalProxy(s, "127.0.0.1:40808") == (ProxySnapshot{9, "", "", ""}));
        const ProxySnapshot other{3, "proxy.example:8080", "x", ""};
        QVERIFY(WinProxy::withoutLocalProxy(other, "127.0.0.1:40808") == other);
    }
};

QTEST_APPLESS_MAIN(TestWinProxy)
#include "tst_winproxy.moc"
