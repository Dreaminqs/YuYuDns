# YuYuDNS

**EAC Uyumlu Şifreli DNS (RFC 8484 DoH) & Eduroam / Kampüs WARP Kalkanı** — C++20 ve Qt 6 Quick / QML ile geliştirilmiş sıfır-sürücülü (Zero-Driver) Windows ağ ve gizlilik aracı.

## Özellikler
- **%100 Anti-Cheat (EAC / BattlEye / Vanguard) Uyumlu:** `WinDivert` veya herhangi bir çekirdek (kernel) sürücüsü yüklemez. Tamamen kullanıcı katmanında (User-Mode) çalışır; oyunlarda ping artırmaz.
- **Eduroam & Kampüs Uyumlu (TCP 443 HTTP/2 MASQUE):** UDP 443 portunu engelleyen okul/yurt ağlarında standart HTTPS portu (`TCP 443`) üzerinden Cloudflare WARP tüneli kurar. Tarayıcılarda (Chrome, Edge, Brave, Opera), Discord ve Spotify'da tüm siteler ve video oynatıcılar sorunsuz çalışır.
- **Akıllı Kampüs Bypass (`*.edu.tr`):** Üniversite öğrenci bilgi sistemleri (OBS) ve yerel kampüs ağları tüneli kapatmaya gerek kalmadan doğrudan açılır.
- **Şifreli DNS Profilleri & Canlı DoH Hız Testi:** Cloudflare `1.1.1.1`, AdGuard DNS (Reklam Engelleyici), Quad9 `9.9.9.9`, Google `8.8.8.8`, Mullvad Privacy DNS ve Özel DoH desteği + tek tıkla paralel ping testi.
- **Yerleşik RFC 8484 DoH Sunucusu (`127.0.0.1:5353`) & Windows 11 Sistem DoH Yapılandırıcı:** İster tünel içinde sıfır izinle, ister doğrudan Windows ağ bağdaştırıcısına şifreli DoH olarak uygulama imkanı.
- **Çökme Korumalı (Crash-Safe) Proxy Kurtarma:** Bilgisayar ani kapansa bile bir sonraki açılışta Windows Sistem Proxy ayarlarını otomatik olarak eski haline döndürür.

## Derleme ve Kurulum Paketi
```bat
build.bat
make_setup.bat
```
- Taşınabilir çalıştırılabilir dosya: `build\YuYuDNS.exe`
- Kurulum paketi: `setup_output\YuYuDNS_Setup.exe`
