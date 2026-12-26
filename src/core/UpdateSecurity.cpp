#include "UpdateSecurity.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QUuid>

#ifdef _WIN32
#include <windows.h>
#include <sddl.h>
#include <shlobj.h>
#endif

namespace UpdateSecurity {

static const QString kDirPrefix = QStringLiteral("YuYuDNS-update-");

QString sha256FromDigest(const QString &digest) {
    static const QRegularExpression re(QRegularExpression::anchoredPattern("sha256:([0-9a-fA-F]{64})"));
    return re.match(digest).captured(1).toLower();
}

bool fileMatchesSha256(const QString &path, const QString &expectedHex) {
    QFile f(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (expectedHex.isEmpty() || !f.open(QIODevice::ReadOnly) || !hash.addData(&f)) return false;
    return QString::fromLatin1(hash.result().toHex()) == expectedHex;
}

QString createAdminOnlyDir(const QString &parent) {
#ifdef _WIN32
    if (parent.isEmpty()) return QString();
    // Owner must be Administrators too, since an owner can always rewrite the DACL.
    std::wstring sddl = L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)";
    if (IsUserAnAdmin()) sddl = L"O:BA" + sddl;

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1,
                                                              &sa.lpSecurityDescriptor, nullptr)) {
        return QString();
    }
    const QString path = QDir(parent).filePath(kDirPrefix + QUuid::createUuid().toString(QUuid::WithoutBraces));
    // Fails if the directory already exists, so a pre-created one is never reused.
    const BOOL ok = CreateDirectoryW(QDir::toNativeSeparators(path).toStdWString().c_str(), &sa);
    LocalFree(sa.lpSecurityDescriptor);
    return ok ? path : QString();
#else
    Q_UNUSED(parent);
    return QString();
#endif
}

void removeStaleDownloadDirs(const QString &parent) {
    if (parent.isEmpty()) return;
    const QDir root(parent);
    const QStringList dirs = root.entryList({kDirPrefix + "*"}, QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &d : dirs) {
        QFile::remove(root.filePath(d + "/YuYuDNS_Setup.exe"));
        root.rmdir(d); // only succeeds when empty
    }
}

QString programDataPath() {
#ifdef _WIN32
    PWSTR raw = nullptr;
    QString path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramData, 0, nullptr, &raw))) {
        path = QDir::fromNativeSeparators(QString::fromWCharArray(raw));
    }
    CoTaskMemFree(raw);
    return path;
#else
    return QString();
#endif
}

} // namespace UpdateSecurity
