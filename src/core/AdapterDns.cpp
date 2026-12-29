#include "AdapterDns.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>

namespace {

const QString kServers = QStringLiteral("NameServer");
const QString kNetwork = QStringLiteral("DhcpNetworkHint"); // absent on wired adapters

QStringList serverList(const QString &servers) {
    static const QRegularExpression separators(QStringLiteral("[,;\\s]+"));
    return servers.split(separators, Qt::SkipEmptyParts);
}

} // namespace

namespace AdapterDns {

AdapterDnsBackup snapshot(const QString &guid, const QString &applied, const QString &interfacesKey) {
    AdapterDnsBackup backup{guid, applied, {}};
    const QSettings adapter(interfacesKey + '\\' + guid, QSettings::NativeFormat);
    const QStringList networks = adapter.childGroups();
    for (const QString &network : networks) {
        backup.previous.insert(network, adapter.value(network + '/' + kServers).toString());
    }
    backup.previous.insert(adapter.value(kNetwork).toString(), adapter.value(kServers).toString());
    return backup;
}

bool isApplied(const AdapterDnsBackup &backup, const QString &interfacesKey) {
    const QSettings adapter(interfacesKey + '\\' + backup.guid, QSettings::NativeFormat);
    return serverList(adapter.value(kServers).toString()) == serverList(backup.applied);
}

bool restore(const AdapterDnsBackup &backup, const std::function<bool(const QString &)> &setConnected,
             const QString &interfacesKey) {
    const QStringList applied = serverList(backup.applied);
    if (applied.isEmpty()) return true;

    QSettings adapter(interfacesKey + '\\' + backup.guid, QSettings::NativeFormat);
    const auto isLeftover = [&](const QString &network, const QString &servers) {
        return serverList(servers) == applied && serverList(backup.previous.value(network)) != applied;
    };

    bool ok = true;
    // The connected network goes first, so that Windows cannot park our servers again if the user switches right now
    const QString connected = adapter.value(kNetwork).toString();
    if (isLeftover(connected, adapter.value(kServers).toString())) {
        ok = setConnected(backup.previous.value(connected));
    }
    const QStringList networks = adapter.childGroups();
    for (const QString &network : networks) {
        const QString key = network + '/' + kServers;
        if (isLeftover(network, adapter.value(key).toString())) adapter.setValue(key, backup.previous.value(network));
    }
    adapter.sync();
    return ok && adapter.status() == QSettings::NoError;
}

void saveBackup(QSettings &cfg, const AdapterDnsBackup &backup) {
    QJsonObject previous;
    for (auto it = backup.previous.cbegin(); it != backup.previous.cend(); ++it) previous.insert(it.key(), it.value());
    cfg.setValue("TunBackup/guid", backup.guid);
    cfg.setValue("TunBackup/appliedDns", backup.applied);
    cfg.setValue("TunBackup/networkDns", QString::fromUtf8(QJsonDocument(previous).toJson(QJsonDocument::Compact)));
}

AdapterDnsBackup loadBackup(const QSettings &cfg) {
    AdapterDnsBackup backup{cfg.value("TunBackup/guid").toString(), cfg.value("TunBackup/appliedDns").toString(), {}};
    const QJsonObject previous =
        QJsonDocument::fromJson(cfg.value("TunBackup/networkDns").toString().toUtf8()).object();
    for (auto it = previous.begin(); it != previous.end(); ++it) backup.previous.insert(it.key(), it.value().toString());
    return backup;
}

} // namespace AdapterDns
