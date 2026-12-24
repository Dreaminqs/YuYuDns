package com.yuyudev.yuyudns.model

enum class ConnectionMode(val id: Int) {
    HTTPS_TCP_443(0), // WARP MASQUE HTTP/2 TCP 443 + Full-System TUN
    FAST_QUIC(1),     // WARP MASQUE HTTP/3 UDP 443 + auto-fallback to TCP 443
    DOH_ONLY(2),      // Pure local TUN Encrypted DoH (0% VPN overhead, keeps real IP for mobile games)
    VPN_GATE(3),      // Free live VPN Gate OpenVPN relays (no account required)
    BYEDPI(4);        // Driverless 0ms TLS-split DPI bypass (ciadpi SOCKS5 + hev-socks5-tunnel full TUN)

    companion object {
        fun fromId(id: Int): ConnectionMode = entries.firstOrNull { it.id == id } ?: HTTPS_TCP_443
    }
}

data class VpnGateServer(
    val hostName: String,
    val ip: String,
    val countryCode: String,
    val countryName: String,
    val pingMs: Int,
    val speedMbps: Double,
    val score: Long,
    val proto: String,
    val ovpnConfig: String
)

data class DnsProfile(
    val id: String,
    val name: String,
    val badgeTr: String,
    val badgeEn: String,
    val primaryIp: String,
    val secondaryIp: String,
    val dohUrl: String,
    val latencyMs: Int = -1
)

data class ChangelogCommit(
    val sha: String,
    val title: String,
    val author: String,
    val date: String,
    val url: String
)

data class ReleaseUpdateInfo(
    val latestVersion: String = "",
    val releaseNotes: String = "",
    val apkDownloadUrl: String = "",
    val updateAvailable: Boolean = false
)

object DefaultDnsProfiles {
    fun list(
        customIp1: String = "1.1.1.1",
        customIp2: String = "1.0.0.1",
        customDoh: String = "https://cloudflare-dns.com/dns-query"
    ): List<DnsProfile> = listOf(
        DnsProfile(
            id = "cloudflare",
            name = "Cloudflare 1.1.1.1",
            badgeTr = "Ultra Hızlı · Önerilen",
            badgeEn = "Ultra Fast · Recommended",
            primaryIp = "1.1.1.1",
            secondaryIp = "1.0.0.1",
            dohUrl = "https://cloudflare-dns.com/dns-query"
        ),
        DnsProfile(
            id = "google",
            name = "Google Public DNS",
            badgeTr = "Yüksek Kararlılık",
            badgeEn = "High Reliability",
            primaryIp = "8.8.8.8",
            secondaryIp = "8.8.4.4",
            dohUrl = "https://dns.google/dns-query"
        ),
        DnsProfile(
            id = "adguard",
            name = "AdGuard DNS",
            badgeTr = "Reklam & İzleyici Engelleyici",
            badgeEn = "Ad & Tracker Blocker",
            primaryIp = "94.140.14.14",
            secondaryIp = "94.140.15.15",
            dohUrl = "https://dns.adguard-dns.com/dns-query"
        ),
        DnsProfile(
            id = "opendns",
            name = "Cisco OpenDNS",
            badgeTr = "Güvenlik & Hızlı Yanıt",
            badgeEn = "Security & Fast Response",
            primaryIp = "208.67.222.222",
            secondaryIp = "208.67.220.220",
            dohUrl = "https://doh.opendns.com/dns-query"
        ),
        DnsProfile(
            id = "controld",
            name = "Control D DNS",
            badgeTr = "Sıfır Kayıt · Gizlilik",
            badgeEn = "Zero-Log Privacy",
            primaryIp = "76.76.2.0",
            secondaryIp = "76.76.10.0",
            dohUrl = "https://freedns.controld.com/p0"
        ),
        DnsProfile(
            id = "custom",
            name = "Özel DNS / Custom DoH",
            badgeTr = "Kullanıcı Tanımlı",
            badgeEn = "User Defined",
            primaryIp = customIp1.ifBlank { "1.1.1.1" },
            secondaryIp = customIp2.ifBlank { "1.0.0.1" },
            dohUrl = customDoh.ifBlank { "https://cloudflare-dns.com/dns-query" }
        )
    )
}
