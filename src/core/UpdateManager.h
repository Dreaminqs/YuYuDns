#pragma once

#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QString>
#include <QVariantList>

class UpdateManager : public QObject {
    Q_OBJECT

    // Auto-update properties (matching YuYuInstaller)
    Q_PROPERTY(bool checking READ isChecking NOTIFY checkingChanged)
    Q_PROPERTY(bool updateAvailable READ isUpdateAvailable NOTIFY updateAvailableChanged)
    Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY latestVersionChanged)
    Q_PROPERTY(QString releaseNotes READ releaseNotes NOTIFY releaseNotesChanged)
    Q_PROPERTY(QString downloadUrl READ downloadUrl NOTIFY downloadUrlChanged)
    Q_PROPERTY(bool downloading READ isDownloading NOTIFY downloadingChanged)
    Q_PROPERTY(bool installing READ isInstalling NOTIFY installingChanged)
    Q_PROPERTY(int downloadProgress READ downloadProgress NOTIFY downloadProgressChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

    // Live GitHub commit changelog properties
    Q_PROPERTY(QVariantList changelogItems READ changelogItems NOTIFY changelogChanged)
    Q_PROPERTY(bool changelogLoading READ isChangelogLoading NOTIFY changelogChanged)
    Q_PROPERTY(QString changelogError READ changelogError NOTIFY changelogChanged)

public:
    explicit UpdateManager(QObject *parent = nullptr);
    ~UpdateManager() override;

    bool isChecking() const { return m_checking; }
    bool isUpdateAvailable() const { return m_updateAvailable; }
    QString currentVersion() const { return m_currentVersion; }
    QString latestVersion() const { return m_latestVersion; }
    QString releaseNotes() const { return m_releaseNotes; }
    QString downloadUrl() const { return m_downloadUrl; }
    bool isDownloading() const { return m_downloading; }
    bool isInstalling() const { return m_installing; }
    int downloadProgress() const { return m_downloadProgress; }
    QString statusMessage() const { return m_statusMessage; }

    QVariantList changelogItems() const { return m_changelogItems; }
    bool isChangelogLoading() const { return m_changelogLoading; }
    QString changelogError() const { return m_changelogError; }

    Q_INVOKABLE void checkForUpdates(bool silent = false);
    Q_INVOKABLE void startDownloadAndInstall();
    Q_INVOKABLE void cancelDownload();
    Q_INVOKABLE void fetchChangelog(bool forceRefresh = false);

signals:
    void checkingChanged();
    void updateAvailableChanged();
    void latestVersionChanged();
    void releaseNotesChanged();
    void downloadUrlChanged();
    void downloadingChanged();
    void installingChanged();
    void downloadProgressChanged();
    void statusMessageChanged();
    void updateCheckFinished(bool updateAvailable, const QString &version, bool silent);
    void updateDownloadFinished(bool success, const QString &errorOrPath);
    void requestPrepareForUpdateQuit();
    void changelogChanged();

protected:
    // Reads version, notes, installer URL and its published hash from a GitHub "latest release" response.
    bool applyReleaseJson(const QByteArray &data);
    virtual QString createDownloadDir();
    virtual bool launchInstaller(const QString &path);

    QString m_githubApi = "https://api.github.com/repos/Dreaminqs/YuYuDns";
    QString m_githubWeb = "https://github.com/Dreaminqs/YuYuDns";

private slots:
    void onCheckReplyFinished();
    void onLatestPageFinished();
    void onAssetsPageFinished();
    void onDownloadProgress(qint64 bytesReceived, qint64 bytesTotal);
    void onDownloadReadyRead();
    void onDownloadFinished();
    void onChangelogReplyFinished();

private:
    using ReplyHandler = void (UpdateManager::*)();
    void sendCheckRequest(const QString &url, ReplyHandler handler);
    void applyRelease(const QString &tag, const QString &notes, const QString &installerUrl, const QString &sha256);
    void finishCheck(bool answered, const QString &failureMessage = {});
    static bool isNewerVersion(const QString &latest, const QString &current);
    void loadCachedChangelog();
    void removeDownloadedFile();
    static void abortReply(QNetworkReply *&reply);
    bool parseCommitsJson(const QByteArray &jsonData);

    QNetworkAccessManager m_netManager;
    QNetworkReply *m_checkReply = nullptr;
    QNetworkReply *m_downloadReply = nullptr;
    QNetworkReply *m_changelogReply = nullptr;
    QFile *m_tempFile = nullptr;
    QString m_tempFilePath;
    QString m_expectedSha256;

    bool m_checking = false;
    bool m_updateAvailable = false;
    bool m_downloading = false;
    bool m_installing = false;
    int m_downloadProgress = 0;
    bool m_isSilentCheck = false;

    QString m_currentVersion = "1.1.9";
    QString m_latestVersion;
    QString m_releaseNotes;
    QString m_downloadUrl;
    QString m_statusMessage;

    QVariantList m_changelogItems;
    bool m_changelogLoading = false;
    bool m_changelogFetchedOnce = false;
    QString m_changelogError;
};
