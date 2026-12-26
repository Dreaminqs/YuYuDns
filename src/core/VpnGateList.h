#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

struct VpnGateServer {
    QString hostName;
    QString ip;
    int port{443};
    QString countryCode;
    QString countryName;
    int pingMs{-1};
    double speedMbps{0.0};
    qint64 score{0};
    QString proto;
    QString ovpnConfig;

    QString key() const { return hostName + '|' + ip; }
};

namespace VpnGateList {

// Parses complete CSV lines; rows with an unusable or unsafe OpenVPN config are skipped.
QVector<VpnGateServer> parseRows(const QByteArray &csv);

// TCP first, then score and speed; at most 4 servers per country and 40 in total.
QVector<VpnGateServer> rank(QVector<VpnGateServer> rows);

int indexOf(const QVector<VpnGateServer> &servers, const QString &key);

// Copies pings already measured for the same servers, so a refresh does not blank them.
void carryOverPings(QVector<VpnGateServer> &servers, const QVector<VpnGateServer> &previous);

} // namespace VpnGateList
