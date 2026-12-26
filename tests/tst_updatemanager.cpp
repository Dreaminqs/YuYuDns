#include <QtTest>

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#include "UpdateManager.h"
#include "UpdateSecurity.h"

namespace {

// Serves one payload over HTTP; when stalled it sends only the first bytes and keeps the connection open.
class PayloadServer : public QTcpServer {
public:
    PayloadServer(const QByteArray &payload, bool stalled) {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this, payload, stalled]() {
            QTcpSocket *s = nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, s, [s, payload, stalled]() {
                s->readAll();
                s->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(payload.size()) + "\r\n\r\n");
                s->write(stalled ? payload.left(1000) : payload);
            });
        });
    }
    QString url() const { return QString("http://127.0.0.1:%1/YuYuDNS_Setup.exe").arg(serverPort()); }
};

QString digestOf(const QByteArray &data) {
    return "sha256:" + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

QByteArray releaseJson(const QString &url, const QString &digest) {
    QJsonObject asset{{"name", "YuYuDNS_Setup.exe"}, {"browser_download_url", url}};
    if (!digest.isNull()) asset["digest"] = digest;
    return QJsonDocument(QJsonObject{{"tag_name", "v99.0.0"}, {"assets", QJsonArray{asset}}}).toJson();
}

// Replaces only the two operations a test must not perform: writing to ProgramData and running an installer.
// The directory is a base so that it outlives UpdateManager's destructor, which removes the partial download.
struct TempDirHolder {
    QTemporaryDir dir;
};
class TestableUpdateManager : public TempDirHolder, public UpdateManager {
public:
    QByteArray launchedContent;
    int launches = 0;
    using UpdateManager::applyReleaseJson;

    QStringList leftovers() const { return QDir(dir.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot); }

protected:
    QString createDownloadDir() override {
        const QString p = dir.path() + "/dl";
        return QDir().mkpath(p) ? p : QString();
    }
    bool launchInstaller(const QString &path) override {
        ++launches;
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) launchedContent = f.readAll();
        return false; // do not quit the test process
    }
};

} // namespace

class TestUpdateManager : public QObject {
    Q_OBJECT
    const QByteArray payload = QByteArray(600 * 1024, 'x');

private slots:
    void launchesInstallerWhoseHashMatches() {
        PayloadServer server(payload, false);
        TestableUpdateManager m;
        QVERIFY(m.applyReleaseJson(releaseJson(server.url(), digestOf(payload))));
        QVERIFY(m.isUpdateAvailable());
        m.startDownloadAndInstall();
        QTRY_COMPARE(m.launches, 1);
        QCOMPARE(m.launchedContent, payload);
    }

    void refusesInstallerWhoseHashDiffers() {
        PayloadServer server(payload, false);
        TestableUpdateManager m;
        QVERIFY(m.applyReleaseJson(releaseJson(server.url(), digestOf("something else"))));
        QSignalSpy finished(&m, &UpdateManager::updateDownloadFinished);
        m.startDownloadAndInstall();
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished.first().first().toBool(), false);
        QCOMPARE(m.launches, 0);
        QVERIFY(!m.isInstalling());
        QCOMPARE(m.leftovers(), QStringList());
    }

    void refusesToDownloadWithoutAUsableDigest_data() {
        QTest::addColumn<QString>("digest");
        QTest::newRow("missing") << QString();
        QTest::newRow("other algorithm") << QString("sha1:abcdef");
    }
    void refusesToDownloadWithoutAUsableDigest() {
        QFETCH(QString, digest);
        PayloadServer server(payload, false);
        TestableUpdateManager m;
        QVERIFY(m.applyReleaseJson(releaseJson(server.url(), digest)));
        m.startDownloadAndInstall();
        QVERIFY(!m.isDownloading());
        QCOMPARE(m.launches, 0);
    }

    void parsesGitHubDigest() {
        const QString hex(64, 'a');
        QCOMPARE(UpdateSecurity::sha256FromDigest("sha256:" + hex.toUpper()), hex);
        QCOMPARE(UpdateSecurity::sha256FromDigest("sha256:" + hex.left(63)), QString());
        QCOMPARE(UpdateSecurity::sha256FromDigest(hex), QString());
    }

    void downloadDirIsAccessibleOnlyToAdministratorsAndSystem() {
        QTemporaryDir parent;
        const QString path = UpdateSecurity::createAdminOnlyDir(parent.path());
        QVERIFY(!path.isEmpty());
        const QString second = UpdateSecurity::createAdminOnlyDir(parent.path());
        QVERIFY(path != second);
        // Unelevated, the test itself is locked out; as owner it can lift the DACL so QTemporaryDir can clean up
        const auto unlock = qScopeGuard([&]() {
            for (const QString &p : {path, second}) {
                std::wstring name = QDir::toNativeSeparators(p).toStdWString();
                SetNamedSecurityInfoW(name.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, nullptr, nullptr);
            }
        });

        PSECURITY_DESCRIPTOR sd = nullptr;
        const std::wstring w = QDir::toNativeSeparators(path).toStdWString();
        QCOMPARE(GetNamedSecurityInfoW(w.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                                       nullptr, nullptr, nullptr, nullptr, &sd), DWORD(ERROR_SUCCESS));
        LPWSTR text = nullptr;
        QVERIFY(ConvertSecurityDescriptorToStringSecurityDescriptorW(sd, SDDL_REVISION_1, DACL_SECURITY_INFORMATION,
                                                                     &text, nullptr));
        const QString dacl = QString::fromWCharArray(text);
        LocalFree(text);
        LocalFree(sd);
        QVERIFY2(dacl.startsWith("D:P"), qPrintable(dacl)); // protected: nothing inherited from the parent
        QCOMPARE(dacl.count('('), 2);
        QVERIFY(dacl.contains("(A;OICI;FA;;;BA)"));
        QVERIFY(dacl.contains("(A;OICI;FA;;;SY)"));
    }

    void programDataPathExists() {
        QVERIFY(!UpdateSecurity::programDataPath().isEmpty());
        QVERIFY(QDir(UpdateSecurity::programDataPath()).exists());
    }

    void removesOnlyItsOwnStaleInstallers() {
        QTemporaryDir parent;
        const QDir root(parent.path());
        const auto touch = [&root](const QString &file) {
            QVERIFY(root.mkpath(QFileInfo(file).path()));
            QFile f(root.filePath(file));
            QVERIFY(f.open(QIODevice::WriteOnly));
        };
        touch("YuYuDNS-update-1/YuYuDNS_Setup.exe");
        touch("YuYuDNS-update-2/unrelated.txt"); // e.g. a link planted by another user must never be followed
        touch("Other/YuYuDNS_Setup.exe");
        UpdateSecurity::removeStaleDownloadDirs(parent.path());
        QVERIFY(!root.exists("YuYuDNS-update-1"));
        QVERIFY(root.exists("YuYuDNS-update-2/unrelated.txt"));
        QVERIFY(root.exists("Other/YuYuDNS_Setup.exe"));
    }

    // The next three crashed with a null dereference: abort() emits finished() synchronously.
    void cancellingADownloadLeavesACleanIdleState() {
        PayloadServer server(payload, true);
        TestableUpdateManager m;
        QVERIFY(m.applyReleaseJson(releaseJson(server.url(), digestOf(payload))));
        QSignalSpy finished(&m, &UpdateManager::updateDownloadFinished);
        m.startDownloadAndInstall();
        QVERIFY(m.isDownloading());
        QTest::qWait(200);
        m.cancelDownload();
        QVERIFY(!m.isDownloading());
        QCOMPARE(m.downloadProgress(), 0);
        QCOMPARE(finished.count(), 0);
        QCOMPARE(m.leftovers(), QStringList());
    }

    void destroyingDuringADownloadIsSafe() {
        PayloadServer server(payload, true);
        {
            TestableUpdateManager m;
            QVERIFY(m.applyReleaseJson(releaseJson(server.url(), digestOf(payload))));
            m.startDownloadAndInstall();
            QTest::qWait(200);
        }
    }

    void destroyingDuringAnUpdateCheckIsSafe() {
        UpdateManager m; // aborted before the request leaves the event loop
        m.checkForUpdates(true);
        QVERIFY(m.isChecking());
    }
};

QTEST_GUILESS_MAIN(TestUpdateManager)
#include "tst_updatemanager.moc"
