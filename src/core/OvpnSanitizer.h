#pragma once

#include <QString>

// VPN Gate configs come from an unauthenticated plain-HTTP list and are executed by an elevated openvpn.exe,
// so nothing from them may reach OpenVPN except explicitly allowed, validated directives.
namespace OvpnSanitizer {

// Rebuilds the config from allowed directives only. Returns an empty string if it is malformed or unusable.
QString sanitize(const QString &untrustedConfig);

// Returns value if it is a plain dotted IPv4 address, otherwise fallback.
QString ipv4OrDefault(const QString &value, const QString &fallback);

} // namespace OvpnSanitizer
