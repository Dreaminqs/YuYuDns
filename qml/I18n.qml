pragma Singleton
import QtQuick

QtObject {
    id: root

    property string language: (typeof dnsEngine !== "undefined" && dnsEngine) ? dnsEngine.language : "tr"

    readonly property var dict: ({
        "tr": {
            "shieldOff": "Kalkan kapalı",
            "shieldConnecting": "Bağlanıyor...",
            "shieldOn": "Kalkan açık",
            "readySubtitle": "Şifreli tünel için hazır",
            "connectBtn": "Bağlan",
            "disconnectBtn": "Bağlantıyı kes",
            "exitIp": "Çıkış IP",
            "latency": "Gecikme",

            "connModeHeader": "BAĞLANTI MODU",
            "segFull": "Sistem Tüneli",
            "segDpi": "DPI · 0ms",
            "segVg": "Ülke · VPN",
            "segHttps": "HTTPS · 443",
            "segQuic": "Hızlı · QUIC",
            "segLocal": "Yerel Geçit",

            "descFull": "Tüm sistem ve uygulama trafiğini (TCP/UDP) sanal ağ bağdaştırıcısı üzerinden şifreli HTTPS tüneliyle yönlendirir.",
            "descDpi": "Sürücüsüz (WinDivert yok) yerel TLS bölme + temiz DNS. İstanbul WARP'a bağlanmaz, 0 ms ekstra ping verir, EAC/Vanguard ile %100 uyumludur.",
            "descVg": "Ücretsiz VPN Gate canlı ülke sunucularından seçtiğin ülkeye OpenVPN + WinTun ile doğrudan bağlanır. Hesap veya dosya gerekmez.",
            "vgTitle": "CANLI ÜLKE SUNUCULARI (VPN GATE)",
            "vgRefreshBtn": "Listeyi yenile",
            "vgLoading": "Canlı ülke sunucuları yükleniyor...",
            "vgEmpty": "Sunucu listesi boş. Yenile butonuna bas.",
            "descHttps": "Sistem proxy trafiğini standart HTTPS (TCP 443) portu üzerinden şifreler. Güvenlik duvarı kısıtlamalı ağlarla tam uyumludur.",
            "descQuic": "HTTP/3 (UDP 443) protokolü ile en düşük gecikmeli bağlantıyı sağlar. UDP kısıtlaması algılanırsa otomatik olarak TCP 443'e geçer.",
            "descLocal": "Sistem ağ ayarlarını değiştirmeden yalnızca yerel 127.0.0.1:40808 (Proxy) ve 127.0.0.1:5353 (DoH) servislerini çalıştırır.",

            "dnsHeader": "DNS SUNUCUSU",
            "benchmarkAll": "Tümünü hız testi yap",
            "benchmarking": "Hız testi yapılıyor...",
            "changeBtn": "Değiştir",
            "queryBtn": "Sorgula",
            "domainPlaceholder": "Örn: https://cloudflare.com",

            "adapterHeaderPrefix": "WINDOWS AĞ KARTI · ",
            "currentDnsPrefix": "Mevcut DNS ",
            "applyDnsBtn": "Seçili DNS'i uygula",
            "resetDhcpBtn": "DHCP'ye sıfırla",

            "campusTitle": "Kurumsal ve resmi alan adlarını doğrudan bağla",
            "campusDesc": "*.edu.tr ve *.gov.tr adresleri tünel dışında tutulur",

            "toolsBtn": "Araçlar",
            "changelogBtn": "Changelog",
            "changelogTitle": "Değişiklik Günlüğü",
            "refreshBtn": "Yenile",
            "checkUpdateBtn": "Güncelleme denetle",
            "checkingUpdate": "Kontrol ediliyor...",
            "updateNowBtn": "Şimdi güncelle",
            "updateLaterBtn": "Sonra",
            "cancelBtn": "İptal",
            "updateModalTitle": "Yeni Güncelleme Mevcut",
            "noCommitsYet": "Değişiklik kaydı yükleniyor...",
            "closeModalTitle": "Bağlantı aktif",
            "closeModalBody": "Çıkış yaparsanız tünel kapanır ve ağ ayarları sıfırlanır.",
            "closeKeepTrayBtn": "Arka planda çalıştır",
            "closeResetQuitBtn": "Sıfırla ve çık",

            "dnsModalTitle": "Şifreli DNS Sunucusu Seç",
            "pickFastest": "En hızlıyı seç",
            "customDnsSave": "Özel DNS kaydet",

            "toolsModalTitle": "Araçlar & Görünüm",
            "logoSection": "UYGULAMA LOGOSU (.GIF / .PNG / .JPG)",
            "pickLogoBtn": "Logo seç (.gif / .png)",
            "resetLogoBtn": "Varsayılan logo",
            "orbLogoSwitch": "Logoyu güç butonunun ortasında da göster",
            "netToolsSection": "AĞ ONARIM ARAÇLARI",
            "flushDnsBtn": "DNS önbelleğini temizle",
            "resetProxyBtn": "Sistem proxy sıfırla",
            "renewWarpBtn": "WARP kimliğini yenile",
            "traySwitch": "Kalkan açıkken kapatınca sistem tepsisine küçült",
            "closeBtn": "Kapat",

            "trayBalloonTitle": "YuYuDNS arka planda aktif",
            "trayBalloonMsg": "Şifreli tünel çalışmaya devam ediyor. Açmak için tepsi simgesine tıklayın."
        },
        "en": {
            "shieldOff": "Shield off",
            "shieldConnecting": "Connecting...",
            "shieldOn": "Shield active",
            "readySubtitle": "Ready for encrypted tunnel",
            "connectBtn": "Connect",
            "disconnectBtn": "Disconnect",
            "exitIp": "Exit IP",
            "latency": "Latency",

            "connModeHeader": "CONNECTION MODE",
            "segFull": "System Tunnel",
            "segDpi": "DPI · 0ms",
            "segVg": "Country · VPN",
            "segHttps": "HTTPS · 443",
            "segQuic": "Fast · QUIC",
            "segLocal": "Local Gateway",

            "descFull": "Routes all system and application traffic (TCP/UDP) through a virtual network adapter over an encrypted HTTPS tunnel.",
            "descDpi": "Driverless (no WinDivert) user-mode TLS split + clean DNS. Skips WARP Istanbul, 0 ms extra ping, 100% EAC/Vanguard safe.",
            "descVg": "Connects directly to your chosen country via free live VPN Gate OpenVPN + WinTun relays. No account or config file needed.",
            "vgTitle": "LIVE COUNTRY SERVERS (VPN GATE)",
            "vgRefreshBtn": "Refresh list",
            "vgLoading": "Fetching live country servers...",
            "vgEmpty": "Server list is empty. Click Refresh.",
            "descHttps": "Encrypts system proxy traffic over standard HTTPS (TCP 443). Fully compatible with firewall-restricted networks.",
            "descQuic": "Delivers lowest-latency HTTP/3 (UDP 443) transport. Automatically falls back to TCP 443 if UDP is restricted.",
            "descLocal": "Runs local 127.0.0.1:40808 (Proxy) and 127.0.0.1:5353 (DoH) endpoints without modifying Windows network settings.",

            "dnsHeader": "DNS SERVER",
            "benchmarkAll": "Benchmark all",
            "benchmarking": "Benchmarking...",
            "changeBtn": "Change",
            "queryBtn": "Query",
            "domainPlaceholder": "e.g. https://cloudflare.com",

            "adapterHeaderPrefix": "WINDOWS ADAPTER · ",
            "currentDnsPrefix": "Current DNS ",
            "applyDnsBtn": "Apply selected DNS",
            "resetDhcpBtn": "Reset to DHCP",

            "campusTitle": "Route academic & government domains directly",
            "campusDesc": "*.edu.tr and *.gov.tr bypass the encrypted tunnel",

            "toolsBtn": "Tools",
            "changelogBtn": "Changelog",
            "changelogTitle": "Changelog",
            "refreshBtn": "Refresh",
            "checkUpdateBtn": "Check updates",
            "checkingUpdate": "Checking...",
            "updateNowBtn": "Update now",
            "updateLaterBtn": "Later",
            "cancelBtn": "Cancel",
            "updateModalTitle": "Update Available",
            "noCommitsYet": "Loading commit history...",
            "closeModalTitle": "Connection active",
            "closeModalBody": "Exiting will stop the tunnel and reset network settings.",
            "closeKeepTrayBtn": "Run in background",
            "closeResetQuitBtn": "Reset & exit",

            "dnsModalTitle": "Select Encrypted DNS Server",
            "pickFastest": "Select fastest",
            "customDnsSave": "Save custom DNS",

            "toolsModalTitle": "Tools & Appearance",
            "logoSection": "APPLICATION LOGO (.GIF / .PNG / .JPG)",
            "pickLogoBtn": "Choose logo (.gif / .png)",
            "resetLogoBtn": "Default logo",
            "orbLogoSwitch": "Display custom logo inside power orb",
            "netToolsSection": "NETWORK REPAIR TOOLS",
            "flushDnsBtn": "Flush DNS cache",
            "resetProxyBtn": "Reset system proxy",
            "renewWarpBtn": "Renew WARP identity",
            "traySwitch": "Minimize to system tray when closing while active",
            "closeBtn": "Close",

            "trayBalloonTitle": "YuYuDNS active in background",
            "trayBalloonMsg": "Encrypted shield is still running. Click the tray icon to restore."
        }
    })

    function t(key) {
        var langObj = dict[language] || dict["tr"]
        return (langObj && langObj[key] !== undefined) ? langObj[key] : key
    }
}
