#pragma once

#include <QSettings>
#include <QString>

// Complete WinINet proxy state, including the PAC URL and auto-detect flags that ProxyEnable alone does not cover.
struct ProxySnapshot {
    enum Flag : quint32 { Direct = 1, Proxy = 2, PacUrl = 4, AutoDetect = 8 }; // PROXY_TYPE_*
    quint32 flags = Direct;
    QString server;
    QString bypass;
    QString pacUrl;

    bool operator==(const ProxySnapshot &) const = default;
};

namespace WinProxy {

// An empty connection name means the default (LAN) settings.
bool query(ProxySnapshot &out, const QString &connection = QString());
bool apply(const ProxySnapshot &snapshot, const QString &connection = QString());

void saveBackup(QSettings &cfg, const ProxySnapshot &snapshot);
// Also understands backups written by versions up to 1.1.5, which stored only enable/server/override.
ProxySnapshot loadBackup(const QSettings &cfg);

// Drops a leftover reference to our own local proxy so it is never "restored".
ProxySnapshot withoutLocalProxy(ProxySnapshot snapshot, const QString &localEndpoint);

} // namespace WinProxy
