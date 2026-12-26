#include "OvpnSanitizer.h"

#include <QHash>
#include <QRegularExpression>
#include <QStringList>

namespace {

bool matches(const QString &value, const QString &pattern) {
    // anchoredPattern uses \A...\z, so a trailing newline cannot slip through as it would with $
    return QRegularExpression(QRegularExpression::anchoredPattern(pattern)).match(value).hasMatch();
}

// Allowed directives and the exact shape of their arguments (single-space separated).
const QHash<QString, QString> &allowedDirectives() {
    static const QString cipherList = QStringLiteral("[A-Za-z0-9][A-Za-z0-9:-]*");
    static const QHash<QString, QString> allowed = {
        {"client", ""},
        {"dev", "tun"},
        {"proto", "(tcp|tcp-client|udp)"},
        {"remote", "[A-Za-z0-9][A-Za-z0-9.-]* [0-9]{1,5}( (tcp|tcp-client|udp))?"},
        {"cipher", cipherList},
        {"data-ciphers", cipherList},
        {"auth", cipherList},
        {"resolv-retry", "(infinite|[0-9]{1,4})"},
        {"nobind", ""},
        {"persist-key", ""},
        {"persist-tun", ""},
        {"remote-cert-tls", "server"},
        {"verb", "[0-4]"},
    };
    return allowed;
}

bool isAllowed(const QString &name, const QString &args) {
    const auto it = allowedDirectives().constFind(name);
    if (it == allowedDirectives().constEnd() || !matches(args, it.value())) return false;
    if (name != "remote") return true;
    const int port = args.section(' ', 1, 1).toInt();
    return port >= 1 && port <= 65535;
}

// Returns the PEM objects found in an inline block, or an empty string if anything inside them is not PEM.
QString extractPem(const QStringList &lines) {
    QString out;
    QString label;
    for (const QString &line : lines) {
        if (label.isEmpty()) {
            if (matches(line, "-----BEGIN [A-Z0-9 ]+-----")) {
                label = line.mid(11, line.size() - 16);
                out += line + '\n';
            }
            continue;
        }
        if (line == "-----END " + label + "-----") {
            label.clear();
        } else if (!matches(line, "[A-Za-z0-9+/=]{1,128}")) {
            return QString();
        }
        out += line + '\n';
    }
    return label.isEmpty() ? out : QString();
}

} // namespace

namespace OvpnSanitizer {

QString sanitize(const QString &untrustedConfig) {
    static const QStringList allowedBlocks = {"ca", "cert", "key"};

    QString out;
    bool hasRemote = false;
    bool hasCa = false;
    QString block;
    QStringList blockLines;

    const QStringList lines = untrustedConfig.split('\n');
    for (const QString &rawLine : lines) {
        const QString line = rawLine.simplified();

        if (!block.isEmpty()) {
            if (line != "</" + block + ">") {
                blockLines.append(line);
                continue;
            }
            if (allowedBlocks.contains(block)) {
                const QString pem = extractPem(blockLines);
                if (pem.isEmpty()) return QString();
                out += "<" + block + ">\n" + pem + "</" + block + ">\n";
                hasCa = hasCa || block == "ca";
            }
            block.clear();
            blockLines.clear();
            continue;
        }

        if (matches(line, "<[a-z0-9-]+>")) {
            block = line.mid(1, line.size() - 2);
            continue;
        }

        const QString name = line.section(' ', 0, 0);
        if (isAllowed(name, line.section(' ', 1))) {
            out += line + '\n';
            hasRemote = hasRemote || name == "remote";
        }
    }

    return (block.isEmpty() && hasRemote && hasCa) ? out : QString();
}

QString ipv4OrDefault(const QString &value, const QString &fallback) {
    static const QString octet = QStringLiteral("(25[0-5]|2[0-4][0-9]|1[0-9]{2}|[1-9]?[0-9])");
    const QString ip = value.trimmed();
    return matches(ip, octet + "(\\." + octet + "){3}") ? ip : fallback;
}

} // namespace OvpnSanitizer
