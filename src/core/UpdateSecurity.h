#pragma once

#include <QString>

namespace UpdateSecurity {

// Extracts the lowercase hex hash from GitHub's "sha256:<hex>" asset digest; empty if missing or malformed.
QString sha256FromDigest(const QString &digest);

bool fileMatchesSha256(const QString &path, const QString &expectedHex);

// Creates a new, uniquely named directory under parent that only Administrators and SYSTEM can access,
// so an unprivileged process cannot swap the installer between verification and launch. Empty on failure.
QString createAdminOnlyDir(const QString &parent);

// Removes installers left behind by earlier updates. Never recurses, so planted links are harmless.
void removeStaleDownloadDirs(const QString &parent);

// %ProgramData%, resolved through the shell API because environment variables are user-controlled.
QString programDataPath();

} // namespace UpdateSecurity
