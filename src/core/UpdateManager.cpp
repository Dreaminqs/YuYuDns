#include "UpdateManager.h"
#include "UpdateSecurity.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

UpdateManager::UpdateManager(QObject *parent)
    : QObject(parent)
{
    loadCachedChangelog();
}

UpdateManager::~UpdateManager() {
    cancelDownload();
    abortReply(m_checkReply);
    abortReply(m_changelogReply);
}

void UpdateManager::abortReply(QNetworkReply *&reply) {
    if (!reply) return;
    QNetworkReply *r = reply;
    reply = nullptr;
    // abort() emits finished() synchronously; our handlers must not run for a reply we are discarding
    r->disconnect();
    r->abort();
    r->deleteLater();
}

void UpdateManager::checkForUpdates(bool silent) {
    if (m_checking || m_downloading) return;

    m_isSilentCheck = silent;
    m_checking = true;
    emit checkingChanged();

    m_statusMessage = "Güncellemeler kontrol ediliyor...";
    emit statusMessageChanged();

    sendCheckRequest(m_githubApi + "/releases/latest", &UpdateManager::onCheckReplyFinished);
}

void UpdateManager::sendCheckRequest(const QString &url, ReplyHandler handler) {
    QNetworkRequest req((QUrl(url)));
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.9 (Windows NT 10.0; Win64; x64)");
    if (url.startsWith(m_githubApi)) req.setRawHeader("Accept", "application/vnd.github+json");
    // The release page tells the latest version by where it redirects to
    const bool follow = handler != &UpdateManager::onLatestPageFinished;
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     follow ? QNetworkRequest::NoLessSafeRedirectPolicy : QNetworkRequest::ManualRedirectPolicy);

    abortReply(m_checkReply);
    m_checkReply = m_netManager.get(req);
    connect(m_checkReply, &QNetworkReply::finished, this, handler);
}

void UpdateManager::finishCheck(bool answered, const QString &failureMessage) {
    m_checking = false;
    emit checkingChanged();
    if (!answered) {
        m_updateAvailable = false;
        m_statusMessage = failureMessage;
        emit statusMessageChanged();
        emit updateAvailableChanged();
    }
    emit updateCheckFinished(answered && m_updateAvailable, answered ? m_latestVersion : m_currentVersion, m_isSilentCheck);
}

void UpdateManager::onCheckReplyFinished() {
    if (!m_checkReply) return;
    QNetworkReply *reply = m_checkReply;
    m_checkReply = nullptr;
    reply->deleteLater();

    if (reply->error() == QNetworkReply::NoError) {
        finishCheck(applyReleaseJson(reply->readAll()), "Geçersiz güncelleme yanıtı.");
    } else if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 404) {
        finishCheck(false, "Uygulama güncel (v" + m_currentVersion + ")."); // nothing has been released
    } else {
        // The API is limited per address, and users of a tunnel share theirs with many others. The pages are not.
        sendCheckRequest(m_githubWeb + "/releases/latest", &UpdateManager::onLatestPageFinished);
    }
}

void UpdateManager::onLatestPageFinished() {
    if (!m_checkReply) return;
    QNetworkReply *reply = m_checkReply;
    m_checkReply = nullptr;
    reply->deleteLater();

    static const QRegularExpression tagAtEnd("/releases/tag/(v?[0-9]+(?:\\.[0-9]+)*)$");
    const QString target = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl().path();
    const QString tag = tagAtEnd.match(target).captured(1);
    if (tag.isEmpty()) {
        finishCheck(false, "Güncelleme sunucusuna ulaşılamadı.");
        return;
    }
    applyRelease(tag, {}, {}, {});
    if (!m_updateAvailable) {
        finishCheck(true);
        return;
    }
    sendCheckRequest(m_githubWeb + "/releases/expanded_assets/" + tag, &UpdateManager::onAssetsPageFinished);
}

// Finds the installer and its hash in the list of files. Without a hash the update is shown but never installed.
void UpdateManager::onAssetsPageFinished() {
    if (!m_checkReply) return;
    QNetworkReply *reply = m_checkReply;
    m_checkReply = nullptr;
    reply->deleteLater();

    if (reply->error() == QNetworkReply::NoError) {
        const QString page = QString::fromUtf8(reply->readAll());
        const QString folder = QUrl(m_githubWeb).path() + "/releases/download/" + m_latestVersion + "/";
        const QRegularExpression installer("href=\"" + QRegularExpression::escape(folder) + "([\\w.-]*Setup[\\w.-]*\\.exe)\"");
        const QRegularExpressionMatch file = installer.match(page);
        if (file.hasMatch()) {
            static const QRegularExpression digest("sha256:[0-9a-f]{64}");
            const QString details = page.mid(file.capturedEnd()).section("/releases/download/", 0, 0); // up to the next file
            applyRelease(m_latestVersion, {},
                         m_githubWeb + "/releases/download/" + m_latestVersion + "/" + file.captured(1),
                         UpdateSecurity::sha256FromDigest(digest.match(details).captured()));
        }
    }
    finishCheck(true);
}

bool UpdateManager::applyReleaseJson(const QByteArray &data) {
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isObject()) return false;

    const QJsonObject rootObj = doc.object();
    const QString tagName = rootObj.value("tag_name").toString().trimmed();
    const QString body = rootObj.value("body").toString().trimmed();
    const QJsonArray assets = rootObj.value("assets").toArray();

    QString foundDownloadUrl;
    QString foundDigest;
    for (const auto &val : assets) {
        const QJsonObject asset = val.toObject();
        const QString name = asset.value("name").toString();
        if (name.endsWith(".exe", Qt::CaseInsensitive)) {
            foundDownloadUrl = asset.value("browser_download_url").toString();
            foundDigest = asset.value("digest").toString();
            if (name.contains("Setup", Qt::CaseInsensitive)) {
                break;
            }
        }
    }

    applyRelease(tagName, body, foundDownloadUrl, UpdateSecurity::sha256FromDigest(foundDigest));
    return true;
}

void UpdateManager::applyRelease(const QString &tag, const QString &notes, const QString &installerUrl,
                                 const QString &sha256) {
    m_latestVersion = tag;
    emit latestVersionChanged();

    m_releaseNotes = notes;
    emit releaseNotesChanged();

    m_downloadUrl = installerUrl;
    m_expectedSha256 = sha256;
    emit downloadUrlChanged();

    if (isNewerVersion(tag, m_currentVersion)) {
        m_updateAvailable = true;
        m_statusMessage = QString("Yeni sürüm mevcut: %1").arg(tag);
    } else {
        m_updateAvailable = false;
        m_statusMessage = "Uygulama güncel (v" + m_currentVersion + ").";
    }

    emit updateAvailableChanged();
    emit statusMessageChanged();
}

QString UpdateManager::createDownloadDir() {
    return UpdateSecurity::createAdminOnlyDir(UpdateSecurity::programDataPath());
}

bool UpdateManager::launchInstaller(const QString &path) {
    return QProcess::startDetached(QDir::toNativeSeparators(path), {
        "/VERYSILENT",
        "/SUPPRESSMSGBOXES",
        "/NORESTART",
        "/CLOSEAPPLICATIONS"
    });
}

bool UpdateManager::isNewerVersion(const QString &latestStr, const QString &currentStr) {
    auto parseNums = [](const QString &v) -> QList<int> {
        QString s = v.trimmed();
        if (s.startsWith("v", Qt::CaseInsensitive)) s.remove(0, 1);
        const QStringList parts = s.split(QRegularExpression("[^0-9]+"), Qt::SkipEmptyParts);
        QList<int> nums;
        for (const QString &p : parts) nums.append(p.toInt());
        while (nums.size() < 3) nums.append(0);
        return nums;
    };

    const QList<int> lat = parseNums(latestStr);
    const QList<int> cur = parseNums(currentStr);
    for (int i = 0; i < 3; ++i) {
        if (lat[i] > cur[i]) return true;
        if (lat[i] < cur[i]) return false;
    }
    return false;
}

void UpdateManager::startDownloadAndInstall() {
    if (m_downloading) return;
    if (m_downloadUrl.isEmpty()) {
        m_statusMessage = "Bu sürümde kurulum (.exe) paketi bulunamadı.";
        emit statusMessageChanged();
        return;
    }

    if (m_expectedSha256.isEmpty()) {
        m_statusMessage = "Güncelleme doğrulanamıyor: sürümde SHA-256 özeti yok.";
        emit statusMessageChanged();
        return;
    }

    const QString downloadDir = createDownloadDir();
    if (downloadDir.isEmpty()) {
        m_statusMessage = "Güvenli indirme klasörü oluşturulamadı.";
        emit statusMessageChanged();
        return;
    }
    m_tempFilePath = downloadDir + "/YuYuDNS_Setup.exe";

    m_tempFile = new QFile(m_tempFilePath, this);
    if (!m_tempFile->open(QIODevice::WriteOnly)) {
        m_statusMessage = "Geçici kurulum dosyası oluşturulamadı.";
        emit statusMessageChanged();
        delete m_tempFile;
        m_tempFile = nullptr;
        removeDownloadedFile();
        return;
    }

    m_downloading = true;
    m_downloadProgress = 0;
    emit downloadingChanged();
    emit downloadProgressChanged();

    m_statusMessage = "Güncelleme indiriliyor...";
    emit statusMessageChanged();

    QNetworkRequest req((QUrl(m_downloadUrl)));
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.9 (Windows NT 10.0; Win64; x64)");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

    m_downloadReply = m_netManager.get(req);
    connect(m_downloadReply, &QNetworkReply::downloadProgress, this, &UpdateManager::onDownloadProgress);
    connect(m_downloadReply, &QNetworkReply::readyRead, this, &UpdateManager::onDownloadReadyRead);
    connect(m_downloadReply, &QNetworkReply::finished, this, &UpdateManager::onDownloadFinished);
}

void UpdateManager::onDownloadProgress(qint64 bytesReceived, qint64 bytesTotal) {
    if (bytesTotal > 0) {
        const int pct = static_cast<int>((bytesReceived * 100) / bytesTotal);
        if (pct != m_downloadProgress) {
            m_downloadProgress = pct;
            emit downloadProgressChanged();
        }
    }
}

void UpdateManager::onDownloadReadyRead() {
    if (m_downloadReply && m_tempFile && m_tempFile->isOpen()) {
        m_tempFile->write(m_downloadReply->readAll());
    }
}

void UpdateManager::onDownloadFinished() {
    if (!m_downloadReply) return;

    bool success = false;
    QString errString;

    if (m_downloadReply->error() == QNetworkReply::NoError && m_tempFile) {
        m_tempFile->flush();
        m_tempFile->close();
        if (UpdateSecurity::fileMatchesSha256(m_tempFilePath, m_expectedSha256)) {
            success = true;
        } else {
            errString = "Kurulum dosyasının SHA-256 özeti yayımlananla eşleşmiyor.";
        }
    } else {
        errString = m_downloadReply->errorString();
    }

    m_downloadReply->deleteLater();
    m_downloadReply = nullptr;

    delete m_tempFile;
    m_tempFile = nullptr;

    if (success) {
        m_installing = true;
        emit installingChanged();
    }

    m_downloading = false;
    emit downloadingChanged();

    if (success) {
        m_downloadProgress = 100;
        emit downloadProgressChanged();

        m_statusMessage = "Kurulum başlatılıyor ve uygulama yeniden başlatılıyor...";
        emit statusMessageChanged();
        emit updateDownloadFinished(true, m_tempFilePath);

        // Cleanly tear down active tunnel/proxy before launching installer
        emit requestPrepareForUpdateQuit();

        if (launchInstaller(m_tempFilePath)) {
            m_tempFilePath.clear(); // now owned by the running installer; removed on a later start
            QTimer::singleShot(700, []() {
                QCoreApplication::quit();
            });
        } else {
            removeDownloadedFile();
            m_installing = false;
            emit installingChanged();
            m_statusMessage = "Kurulum dosyası başlatılamadı.";
            emit statusMessageChanged();
        }
    } else {
        removeDownloadedFile();
        m_statusMessage = "İndirme başarısız: " + errString;
        emit statusMessageChanged();
        emit updateDownloadFinished(false, errString);
    }
}

void UpdateManager::cancelDownload() {
    abortReply(m_downloadReply);
    if (m_tempFile) {
        m_tempFile->close();
        delete m_tempFile;
        m_tempFile = nullptr;
    }
    removeDownloadedFile();
    if (m_downloading) {
        m_downloading = false;
        m_downloadProgress = 0;
        m_statusMessage = "Güncelleme iptal edildi.";
        emit downloadingChanged();
        emit downloadProgressChanged();
        emit statusMessageChanged();
    }
}

void UpdateManager::removeDownloadedFile() {
    if (m_tempFilePath.isEmpty()) return;
    QFile::remove(m_tempFilePath);
    QDir().rmdir(QFileInfo(m_tempFilePath).path());
    m_tempFilePath.clear();
}

void UpdateManager::loadCachedChangelog() {
    QSettings s("YuYuDev", "YuYuDNS");
    const QByteArray cached = s.value("Cache/changelogJson").toByteArray();
    if (!cached.isEmpty()) {
        parseCommitsJson(cached);
    }
}

bool UpdateManager::parseCommitsJson(const QByteArray &jsonData) {
    const QJsonDocument doc = QJsonDocument::fromJson(jsonData);
    if (!doc.isArray()) return false;

    QVariantList items;
    const QJsonArray arr = doc.array();
    for (const auto &v : arr) {
        if (!v.isObject()) continue;
        const QJsonObject obj = v.toObject();
        const QString fullSha = obj.value("sha").toString();
        const QString shortSha = fullSha.left(7);
        const QString htmlUrl = obj.value("html_url").toString();

        const QJsonObject commitObj = obj.value("commit").toObject();
        const QString fullMsg = commitObj.value("message").toString().trimmed();
        const QString title = fullMsg.section('\n', 0, 0).trimmed();
        const QString details = fullMsg.section('\n', 1).trimmed();

        const QJsonObject authorObj = commitObj.value("author").toObject();
        const QString author = authorObj.value("name").toString().trimmed();
        const QString isoDate = authorObj.value("date").toString().trimmed();

        QString formattedDate = isoDate;
        const QDateTime dt = QDateTime::fromString(isoDate, Qt::ISODate);
        if (dt.isValid()) {
            formattedDate = dt.toLocalTime().toString("dd.MM.yyyy · HH:mm");
        }

        QVariantMap m;
        m["sha"] = shortSha;
        m["title"] = title;
        m["details"] = details;
        m["author"] = author;
        m["date"] = formattedDate;
        m["url"] = htmlUrl;
        items.append(m);
    }

    m_changelogItems = items;
    return true;
}

void UpdateManager::fetchChangelog(bool forceRefresh) {
    if (m_changelogLoading) return;
    if (m_changelogFetchedOnce && !forceRefresh && !m_changelogItems.isEmpty()) return;

    m_changelogLoading = true;
    m_changelogError.clear();
    emit changelogChanged();

    QNetworkRequest req(QUrl("https://api.github.com/repos/Dreaminqs/YuYuDns/commits?per_page=25"));
    req.setHeader(QNetworkRequest::UserAgentHeader, "YuYuDNS/1.1.9 (Windows NT 10.0; Win64; x64)");
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

    abortReply(m_changelogReply);
    m_changelogReply = m_netManager.get(req);
    connect(m_changelogReply, &QNetworkReply::finished, this, &UpdateManager::onChangelogReplyFinished);
}

void UpdateManager::onChangelogReplyFinished() {
    if (!m_changelogReply) return;

    const bool ok = (m_changelogReply->error() == QNetworkReply::NoError);
    const QByteArray body = m_changelogReply->readAll();
    const QString errStr = m_changelogReply->errorString();
    m_changelogReply->deleteLater();
    m_changelogReply = nullptr;

    m_changelogLoading = false;

    if (ok && parseCommitsJson(body)) {
        m_changelogFetchedOnce = true;
        m_changelogError.clear();
        QSettings s("YuYuDev", "YuYuDNS");
        s.setValue("Cache/changelogJson", body);
        s.sync();
    } else if (m_changelogItems.isEmpty()) {
        m_changelogError = "GitHub değişiklik geçmişi alınamadı: " + errStr;
    }

    emit changelogChanged();
}
