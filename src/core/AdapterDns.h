#pragma once

#include <QMap>
#include <QSettings>
#include <QString>
#include <functional>

// What has to be put back after we wrote our own DNS servers to a network adapter.
struct AdapterDnsBackup {
    QString guid;                    // adapter, with braces
    QString applied;                 // the servers we wrote
    QMap<QString, QString> previous; // network -> its static servers before we started, empty for DHCP

    bool operator==(const AdapterDnsBackup &) const = default;
};

// Windows keeps the DNS servers of an adapter per Wi-Fi network. The adapter's own key holds those of the network it is
// connected to, and one subkey per other known network holds the rest. SetInterfaceDnsSettings() only reaches the former,
// so servers written on one network survive there when the user has moved to another one before we restore.
namespace AdapterDns {

inline const QString InterfacesKey =
    QStringLiteral("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters\\Interfaces");

// Take this before writing `applied` to the adapter.
AdapterDnsBackup snapshot(const QString &guid, const QString &applied, const QString &interfacesKey = InterfacesKey);

// Whether the network the adapter is connected to has our servers.
bool isApplied(const AdapterDnsBackup &backup, const QString &interfacesKey = InterfacesKey);

// Puts back every network that has our servers now but did not have them before. Networks where the user picked other
// servers, or had chosen the same ones themselves, stay as they are. setConnected must write the servers of the network
// the adapter is connected to. Returns false if something could not be written.
bool restore(const AdapterDnsBackup &backup, const std::function<bool(const QString &)> &setConnected,
             const QString &interfacesKey = InterfacesKey);

void saveBackup(QSettings &cfg, const AdapterDnsBackup &backup);
// Versions up to 1.1.6 stored no `applied` servers; it is empty for their backups.
AdapterDnsBackup loadBackup(const QSettings &cfg);

} // namespace AdapterDns
