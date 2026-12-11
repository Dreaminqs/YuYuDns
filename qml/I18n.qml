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
            "segFull": "Tam Sistem · Oyun",
            "segEduroam": "Eduroam · TCP 443",
            "segQuic": "Hızlı · QUIC",
            "segLocal": "Yalnızca yerel",

            "descFull": "Oyunlar (TCP + UDP), Discord Ses ve Firefox/Chrome dahil tüm sistem trafiğini ve DNS'i tek bir HTTPS (TCP 443) tünelinden geçirir. WinDivert içermez, EAC uyumludur.",
            "descEduroam": "Okul ve yurt ağlarındaki UDP engellerini HTTPS portundan aşar. Tarayıcıdaki siteler ve Discord masaüstü sorunsuz açılır.",
            "descQuic": "Ev internetinde en düşük gecikmeli HTTP/3 QUIC protokolü. UDP engeli algılanırsa otomatik olarak TCP 443 moduna geçer.",
            "descLocal": "Windows sistem proxy ayarlarına dokunmadan yalnızca yerel 127.0.0.1:40808 (Proxy) ve 127.0.0.1:5353 (DoH) portlarını açar.",

            "dnsHeader": "DNS SUNUCUSU",
            "benchmarkAll": "Tümünü hız testi yap",
            "benchmarking": "Hız testi yapılıyor...",
            "changeBtn": "Değiştir",
            "queryBtn": "Sorgula",
            "domainPlaceholder": "turkanime.to",

            "adapterHeaderPrefix": "WINDOWS AĞ KARTI · ",
            "currentDnsPrefix": "Mevcut DNS ",
            "applyDnsBtn": "Seçili DNS'i uygula",
            "resetDhcpBtn": "DHCP'ye sıfırla",

            "campusTitle": "Üniversite ve resmi siteler doğrudan açılsın",
            "campusDesc": "*.edu.tr ve *.gov.tr tünel dışında kalır",

            "eacFooter": "EAC · Eduroam güvenli",
            "toolsBtn": "Araçlar",

            "dnsModalTitle": "Şifreli DNS Sunucusu Seç",
            "pickFastest": "En hızlıyı seç",
            "customDnsSave": "Özel DNS kaydet",

            "toolsModalTitle": "Araçlar & Görünüm",
            "logoSection": "UYGULAMA LOGOSU (.GIF / .PNG / .JPG)",
            "pickLogoBtn": "Logo seç (.gif / .png)",
            "resetLogoBtn": "Varsayılan logo",
            "orbLogoSwitch": "Logoyu güç butonunun ortasında da göster",
            "opacityLabel": "Arka plan cam koyuluğu",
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
            "segFull": "Full System · Game",
            "segEduroam": "Eduroam · TCP 443",
            "segQuic": "Fast · QUIC",
            "segLocal": "Local only",

            "descFull": "Tunnels all system traffic — Games (TCP + UDP), Discord Voice, Firefox/Chrome, and DNS — over TCP 443 HTTPS. Zero WinDivert, 100% EAC-safe.",
            "descEduroam": "Bypasses campus UDP blocks over standard HTTPS TCP 443. Unlocks browser sites and Discord desktop.",
            "descQuic": "Lowest-latency HTTP/3 QUIC tunnel for home networks. Automatically falls back to TCP 443 if UDP is blocked.",
            "descLocal": "Exposes local 127.0.0.1:40808 (Proxy) and 127.0.0.1:5353 (DoH) without modifying Windows system proxy.",

            "dnsHeader": "DNS SERVER",
            "benchmarkAll": "Benchmark all",
            "benchmarking": "Benchmarking...",
            "changeBtn": "Change",
            "queryBtn": "Query",
            "domainPlaceholder": "turkanime.to",

            "adapterHeaderPrefix": "WINDOWS ADAPTER · ",
            "currentDnsPrefix": "Current DNS ",
            "applyDnsBtn": "Apply selected DNS",
            "resetDhcpBtn": "Reset to DHCP",

            "campusTitle": "Open university & gov sites directly",
            "campusDesc": "*.edu.tr and *.gov.tr bypass the tunnel",

            "eacFooter": "EAC · Eduroam safe",
            "toolsBtn": "Tools",

            "dnsModalTitle": "Select Encrypted DNS Server",
            "pickFastest": "Select fastest",
            "customDnsSave": "Save custom DNS",

            "toolsModalTitle": "Tools & Appearance",
            "logoSection": "APPLICATION LOGO (.GIF / .PNG / .JPG)",
            "pickLogoBtn": "Choose logo (.gif / .png)",
            "resetLogoBtn": "Default logo",
            "orbLogoSwitch": "Display custom logo inside power orb",
            "opacityLabel": "Background glass tint",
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
