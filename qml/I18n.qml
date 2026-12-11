pragma Singleton
import QtQuick

QtObject {
    id: root

    property string language: (typeof dnsEngine !== "undefined" && dnsEngine) ? dnsEngine.language : "tr"

    readonly property var dict: ({
        "tr": {
            "appName": "YuYuDNS",
            "appVersion": "v1.0.0 Pro",
            "appSubtitle": "EAC Uyumlu Şifreli DNS & Eduroam WARP Kalkanı",

            "navShield": "Kalkan & Tünel",
            "navDns": "DNS & Hız Testi",
            "navSettings": "Araçlar & Ayarlar",

            "eacSafeBadge": "EAC / VANGUARD UYUMLU • SÜRÜCÜSÜZ",
            "statusConnected": "KALKAN AKTİF",
            "statusConnecting": "BAĞLANIYOR...",
            "statusDisconnected": "KALKAN KAPALI",
            "clickToDisconnect": "Kapatmak için tıklayın",
            "clickToConnect": "Şifreli tüneli başlatmak için tıklayın",

            "cardExitIp": "Sanal Çıkış IP",
            "cardLocation": "Cloudflare Uç Sunucu",
            "cardPing": "Tünel Gecikmesi",
            "cardActiveDns": "Aktif Tünel DNS",
            "notConnected": "Bağlı Değil",

            "modeSectionTitle": "Bağlantı & Tünel Mimarisi",
            "modeFullTunTitle": "Tam Sistem Oyun & Eduroam Kalkanı (WinTun + TCP 443 HTTP/2)",
            "modeFullTunDesc": "ÖNERİLEN: Oyunlar (TCP + UDP), Steam, Riot, Discord Ses ve Firefox/Chrome dahil TÜM sistem trafiğini ve DNS'i tek bir HTTPS (TCP 443) tünelinden geçirir. WinDivert içermez, EAC uyumludur (UAC Yönetici izni ister).",
            "modeEduroamTitle": "Sadece Tarayıcı & Uygulama Proxy Kalkanı (TCP 443 HTTP/2)",
            "modeEduroamDesc": "Yönetici izni istemeden Chrome, Edge, Firefox ve Discord masaüstü trafiğini TCP 443 üzerinden geçirir (oyunların UDP paketlerini kapsamaz; Firefox'ta Windscribe vb. proxy eklentisi varsa kapatılmalıdır).",
            "modeQuicTitle": "Hızlı QUIC Modu (UDP 443 HTTP/3)",
            "modeQuicDesc": "Ev internetinde en düşük gecikmeli MASQUE protokolü. UDP engeli algılanırsa otomatik olarak TCP 443 Eduroam moduna geçer.",
            "modeLocalTitle": "Sadece Yerel DoH & Proxy (Sistem Proxy Değişmez)",
            "modeLocalDesc": "Windows ayarlarına dokunmadan yalnızca 127.0.0.1:40808 (HTTP Proxy) ve 127.0.0.1:5353 (Şifreli DoH) portlarını açar.",

            "campusBypassTitle": "Üniversite & Resmi Siteleri Doğrudan Aç (*.edu.tr / *.gov.tr)",
            "campusBypassDesc": "Eduroam'dayken OBS, öğrenci işleri ve yerel kampüs ağlarına tüneli kapatmadan doğrudan erişmenizi sağlar.",

            "dnsTitle": "Şifreli DNS Profilleri & Hız Testi",
            "dnsSubtitle": "Tünel içi DNS sunucusunu seçin, canlı DoH ping testi yapın veya Windows ağ kartına şifreli DoH olarak uygulayın.",
            "benchmarkBtn": "Tümünü Hız Testi Yap",
            "benchmarkingBtn": "Test Ediliyor...",
            "pickFastestBtn": "En Hızlıyı Seç",
            "fastestBadge": "EN HIZLI",
            "adblockBadge": "REKLAM ENGEL",
            "activeBadge": "SEÇİLİ",
            "useInTunnelBtn": "Seç",

            "sysDnsCardTitle": "Windows Ağ Kartı (Sistem Geneli DoH)",
            "sysDnsAdapter": "Aktif Bağdaştırıcı:",
            "sysDnsCurrent": "Mevcut DNS:",
            "applySysDnsBtn": "Seçili DNS'i Ağ Kartına Uygula (UAC)",
            "resetSysDnsBtn": "Otomatik (DHCP) Sıfırla",

            "dohLookupTitle": "Canlı Şifreli DoH Sorgu Testi (RFC 8484)",
            "dohLookupPlaceholder": "Alan adı yazın (örn. discord.com, turkanime.to)...",
            "dohLookupBtn": "Sorgula",

            "customDnsTitle": "Özel DNS & DoH Tanımla",
            "customPrimaryLbl": "Birincil IPv4",
            "customSecondaryLbl": "İkincil IPv4",
            "customDohLbl": "DoH HTTPS Adresi",
            "saveCustomBtn": "Kaydet ve Seç",

            "settingsTitle": "Araçlar, Tanılama & Ayarlar",
            "settingsSubtitle": "Anti-Cheat uyumluluk durumu, ağ sıfırlama araçları ve yerel port yapılandırması.",
            "eacCardTitle": "Anti-Cheat & Oyun Uyumluluk Raporu",
            "eacCardDesc": "• WinDivert / Paket Enjeksiyon Sürücüsü: KULLANILMIYOR (%100 Temiz)\n• Tam Sistem Modu: Resmi WireGuard / Microsoft imzalı WinTun sanal ağ adaptörü kullanır (Cloudflare 1.1.1.1 ile aynı; EAC, BattlEye ve Riot Vanguard tam uyumludur)\n• Eduroam Oyun Desteği: Oyunların engellenen UDP/TCP portlarını TCP 443 (HTTPS) tüneli içinden geçirerek kampüs ağında oyunlara girişi açar",

            "toolsCardTitle": "Hızlı Ağ Onarım Araçları",
            "flushDnsBtn": "DNS Önbelleğini Temizle (Flush DNS)",
            "resetProxyBtn": "Acil Sistem Proxy Sıfırla",
            "newWarpKeyBtn": "WARP Cihaz Kimliğini Yenile",

            "portsCardTitle": "Yerel Servis Portları",
            "localHttpLbl": "Yerel HTTP/HTTPS Proxy:",
            "localDohLbl": "Yerel RFC 8484 DoH (UDP):",

            "prefsCardTitle": "Uygulama Tercihleri",
            "trayToggleTitle": "Kapatırken Sistem Tepsisine Küçült",
            "trayToggleDesc": "Kalkan aktifken pencere kapatıldığında arka planda korumaya devam eder.",
            "langTitle": "Arayüz Dili / Language",

            "trayBalloonTitle": "YuYuDNS Arka Planda Çalışıyor",
            "trayBalloonMsg": "Şifreli tünel aktif. Pencereyi açmak için tepsi simgesine tıklayın."
        },
        "en": {
            "appName": "YuYuDNS",
            "appVersion": "v1.0.0 Pro",
            "appSubtitle": "EAC-Safe Encrypted DNS & Campus WARP Shield",

            "navShield": "Shield & Tunnel",
            "navDns": "DNS & Benchmark",
            "navSettings": "Tools & Settings",

            "eacSafeBadge": "EAC / VANGUARD SAFE • ZERO-DRIVER",
            "statusConnected": "SHIELD ACTIVE",
            "statusConnecting": "CONNECTING...",
            "statusDisconnected": "SHIELD INACTIVE",
            "clickToDisconnect": "Click to disconnect",
            "clickToConnect": "Click to launch encrypted shield",

            "cardExitIp": "Virtual Exit IP",
            "cardLocation": "Cloudflare Edge PoP",
            "cardPing": "Tunnel Latency",
            "cardActiveDns": "Active Tunnel DNS",
            "notConnected": "Disconnected",

            "modeSectionTitle": "Connection & Tunnel Architecture",
            "modeFullTunTitle": "Full-System Game & Eduroam Shield (WinTun + TCP 443 HTTP/2)",
            "modeFullTunDesc": "RECOMMENDED: Tunnels ALL system traffic — Games (TCP + UDP), Steam, Discord Voice, Firefox/Chrome, and DNS — inside TCP 443 HTTPS. No WinDivert, 100% EAC-safe (prompts UAC once).",
            "modeEduroamTitle": "Browser & App Proxy Shield Only (TCP 443 HTTP/2)",
            "modeEduroamDesc": "No admin prompt; routes browsers and Discord desktop via TCP 443 system proxy (does not route UDP games; disable conflicting browser proxy extensions like Windscribe).",
            "modeQuicTitle": "Fast QUIC Mode (UDP 443 HTTP/3)",
            "modeQuicDesc": "Lowest-latency MASQUE over QUIC for home networks. Automatically falls back to TCP 443 if campus UDP blocking is detected.",
            "modeLocalTitle": "Local DoH & Proxy Only (No System Proxy)",
            "modeLocalDesc": "Exposes 127.0.0.1:40808 (HTTP Proxy) and 127.0.0.1:5353 (Encrypted DoH) without modifying Windows proxy settings.",

            "campusBypassTitle": "Bypass University & Gov Portals (*.edu.tr / *.gov.tr)",
            "campusBypassDesc": "Keeps university intranet and student portals on direct campus Wi-Fi while tunneling external sites.",

            "dnsTitle": "Encrypted DNS Profiles & Benchmark",
            "dnsSubtitle": "Choose your tunnel DNS resolver, run live DoH latency tests, or apply native Encrypted DoH to your Windows adapter.",
            "benchmarkBtn": "Benchmark All DNS",
            "benchmarkingBtn": "Benchmarking...",
            "pickFastestBtn": "Select Fastest",
            "fastestBadge": "FASTEST",
            "adblockBadge": "ADBLOCK",
            "activeBadge": "ACTIVE",
            "useInTunnelBtn": "Select",

            "sysDnsCardTitle": "Windows Network Adapter (System-Wide DoH)",
            "sysDnsAdapter": "Active Adapter:",
            "sysDnsCurrent": "Current DNS:",
            "applySysDnsBtn": "Apply Selected DNS to Windows (UAC)",
            "resetSysDnsBtn": "Reset to Automatic (DHCP)",

            "dohLookupTitle": "Live Encrypted DoH Lookup Test (RFC 8484)",
            "dohLookupPlaceholder": "Enter domain (e.g. discord.com, cloudflare.com)...",
            "dohLookupBtn": "Resolve",

            "customDnsTitle": "Custom DNS & DoH Endpoint",
            "customPrimaryLbl": "Primary IPv4",
            "customSecondaryLbl": "Secondary IPv4",
            "customDohLbl": "DoH HTTPS URL",
            "saveCustomBtn": "Save & Select",

            "settingsTitle": "Tools, Diagnostics & Settings",
            "settingsSubtitle": "Anti-Cheat compatibility verification, network recovery utilities, and local listener ports.",
            "eacCardTitle": "Anti-Cheat & Gaming Compatibility Report",
            "eacCardDesc": "• WinDivert / Packet-Tampering Drivers: NONE (100% Clean)\n• Full-System Mode: Uses official WireGuard / Microsoft-signed WinTun adapter (same as Cloudflare 1.1.1.1; fully compatible with EAC, BattlEye, and Riot Vanguard)\n• Campus Gaming: Encapsulates blocked UDP/TCP game ports over TCP 443 HTTPS so online games connect on Eduroam",

            "toolsCardTitle": "Quick Network Repair Tools",
            "flushDnsBtn": "Flush Windows DNS Cache",
            "resetProxyBtn": "Emergency Reset System Proxy",
            "newWarpKeyBtn": "Regenerate WARP Device Key",

            "portsCardTitle": "Local Service Listeners",
            "localHttpLbl": "Local HTTP/HTTPS Proxy:",
            "localDohLbl": "Local RFC 8484 DoH (UDP):",

            "prefsCardTitle": "Application Preferences",
            "trayToggleTitle": "Minimize to System Tray on Close",
            "trayToggleDesc": "Keep encrypted shield running in system tray when closing window while connected.",
            "langTitle": "Interface Language / Dil",

            "trayBalloonTitle": "YuYuDNS Running in Background",
            "trayBalloonMsg": "Encrypted shield is active. Click the tray icon to restore."
        }
    })

    function t(key) {
        var langObj = dict[language] || dict["tr"]
        return (langObj && langObj[key] !== undefined) ? langObj[key] : key
    }
}
