#include "VpnGateList.h"

#include "OvpnSanitizer.h"

#include <QHash>
#include <QRegularExpression>
#include <algorithm>

namespace VpnGateList {

QVector<VpnGateServer> parseRows(const QByteArray &csv) {
    static const QRegularExpression tcpRe(R"((?m)^proto tcp)");
    static const QRegularExpression remotePortRe(R"((?m)^remote \S+ (\d+))");

    QVector<VpnGateServer> rows;
    const QList<QByteArray> lines = csv.split('\n');
    for (const QByteArray &rawLine : lines) {
        const QByteArray line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith('*') || line.startsWith('#')) continue;
        const QList<QByteArray> cols = line.split(',');
        if (cols.size() < 15) continue;

        // The list arrives over plain HTTP and is cached in a user-writable file: never trust the raw config
        const QString ovpn = OvpnSanitizer::sanitize(QString::fromUtf8(QByteArray::fromBase64(cols[14].trimmed())));
        if (ovpn.isEmpty()) continue;

        VpnGateServer s;
        s.hostName = QString::fromUtf8(cols[0]).trimmed();
        s.ip = QString::fromUtf8(cols[1]).trimmed();
        s.score = cols[2].trimmed().toLongLong();
        s.pingMs = -1; // Measured directly from user's PC via TCP probe (CSV ping is from Japan)
        s.speedMbps = cols[4].trimmed().toDouble() / 1000000.0;
        s.countryName = QString::fromUtf8(cols[5]).trimmed();
        s.countryCode = QString::fromUtf8(cols[6]).trimmed().toUpper();
        if (s.countryCode.isEmpty()) s.countryCode = "VP";
        s.proto = ovpn.contains(tcpRe) ? QStringLiteral("TCP") : QStringLiteral("UDP");
        s.port = remotePortRe.match(ovpn).captured(1).toInt();
        s.ovpnConfig = ovpn;
        rows.push_back(s);
    }
    return rows;
}

QVector<VpnGateServer> rank(QVector<VpnGateServer> rows) {
    // Prefer TCP (works on UDP-restricted networks), then highest score & speed
    std::sort(rows.begin(), rows.end(), [](const VpnGateServer &a, const VpnGateServer &b) {
        const bool aTcp = (a.proto == "TCP");
        const bool bTcp = (b.proto == "TCP");
        if (aTcp != bTcp) return aTcp > bTcp;
        if (a.score != b.score) return a.score > b.score;
        return a.speedMbps > b.speedMbps;
    });

    // Keep up to 4 best servers per country so every country stays visible
    QHash<QString, int> perCountry;
    QVector<VpnGateServer> balanced;
    for (const auto &s : rows) {
        if (perCountry[s.countryCode] >= 4) continue;
        perCountry[s.countryCode]++;
        balanced.push_back(s);
        if (balanced.size() >= 40) break;
    }
    return balanced;
}

int indexOf(const QVector<VpnGateServer> &servers, const QString &key) {
    for (int i = 0; i < servers.size(); ++i) {
        if (servers[i].key() == key) return i;
    }
    return -1;
}

void carryOverPings(QVector<VpnGateServer> &servers, const QVector<VpnGateServer> &previous) {
    for (auto &s : servers) {
        const int i = indexOf(previous, s.key());
        if (i >= 0) s.pingMs = previous[i].pingMs;
    }
}

} // namespace VpnGateList
