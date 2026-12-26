#include "WinProxy.h"

#include <windows.h>
#include <wininet.h>
#include <string>

namespace {

QString takeString(LPWSTR value) {
    const QString s = value ? QString::fromWCharArray(value) : QString();
    if (value) GlobalFree(value);
    return s;
}

} // namespace

namespace WinProxy {

bool query(ProxySnapshot &out, const QString &connection) {
    std::wstring name = connection.toStdWString();
    INTERNET_PER_CONN_OPTIONW opts[4]{};
    opts[0].dwOption = INTERNET_PER_CONN_FLAGS_UI; // unlike FLAGS, also reports auto-detect reliably
    opts[1].dwOption = INTERNET_PER_CONN_PROXY_SERVER;
    opts[2].dwOption = INTERNET_PER_CONN_PROXY_BYPASS;
    opts[3].dwOption = INTERNET_PER_CONN_AUTOCONFIG_URL;

    INTERNET_PER_CONN_OPTION_LISTW list{};
    list.dwSize = sizeof(list);
    list.pszConnection = name.empty() ? nullptr : name.data();
    list.dwOptionCount = 4;
    list.pOptions = opts;

    DWORD size = sizeof(list);
    if (!InternetQueryOptionW(nullptr, INTERNET_OPTION_PER_CONNECTION_OPTION, &list, &size)) return false;

    out.flags = opts[0].Value.dwValue;
    out.server = takeString(opts[1].Value.pszValue);
    out.bypass = takeString(opts[2].Value.pszValue);
    out.pacUrl = takeString(opts[3].Value.pszValue);
    return true;
}

bool apply(const ProxySnapshot &snapshot, const QString &connection) {
    std::wstring name = connection.toStdWString();
    std::wstring server = snapshot.server.toStdWString();
    std::wstring bypass = snapshot.bypass.toStdWString();
    std::wstring pacUrl = snapshot.pacUrl.toStdWString();

    INTERNET_PER_CONN_OPTIONW opts[4]{};
    opts[0].dwOption = INTERNET_PER_CONN_FLAGS;
    opts[0].Value.dwValue = snapshot.flags;
    opts[1].dwOption = INTERNET_PER_CONN_PROXY_SERVER;
    opts[1].Value.pszValue = server.data();
    opts[2].dwOption = INTERNET_PER_CONN_PROXY_BYPASS;
    opts[2].Value.pszValue = bypass.data();
    opts[3].dwOption = INTERNET_PER_CONN_AUTOCONFIG_URL;
    opts[3].Value.pszValue = pacUrl.data();

    INTERNET_PER_CONN_OPTION_LISTW list{};
    list.dwSize = sizeof(list);
    list.pszConnection = name.empty() ? nullptr : name.data();
    list.dwOptionCount = 4;
    list.pOptions = opts;
    return InternetSetOptionW(nullptr, INTERNET_OPTION_PER_CONNECTION_OPTION, &list, sizeof(list));
}

void saveBackup(QSettings &cfg, const ProxySnapshot &snapshot) {
    cfg.setValue("ProxyBackup/prevFlags", snapshot.flags);
    cfg.setValue("ProxyBackup/prevServer", snapshot.server);
    cfg.setValue("ProxyBackup/prevOverride", snapshot.bypass);
    cfg.setValue("ProxyBackup/prevPacUrl", snapshot.pacUrl);
}

ProxySnapshot loadBackup(const QSettings &cfg) {
    ProxySnapshot s;
    s.server = cfg.value("ProxyBackup/prevServer").toString();
    s.bypass = cfg.value("ProxyBackup/prevOverride").toString();
    s.pacUrl = cfg.value("ProxyBackup/prevPacUrl").toString();
    if (cfg.contains("ProxyBackup/prevFlags")) {
        s.flags = cfg.value("ProxyBackup/prevFlags").toUInt();
    } else if (cfg.value("ProxyBackup/prevEnable", 0).toInt() == 1 && !s.server.isEmpty()) {
        s.flags = ProxySnapshot::Direct | ProxySnapshot::Proxy;
    }
    return s;
}

ProxySnapshot withoutLocalProxy(ProxySnapshot snapshot, const QString &localEndpoint) {
    if (snapshot.server.contains(localEndpoint)) {
        snapshot.flags = (snapshot.flags & ~quint32(ProxySnapshot::Proxy)) | ProxySnapshot::Direct;
        snapshot.server.clear();
        snapshot.bypass.clear();
    }
    return snapshot;
}

} // namespace WinProxy
