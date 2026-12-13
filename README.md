# YuYuDNS

Windows için C++20 ve Qt 6 (QML) ile geliştirilmiş modern, şifreli DNS (DoH) ve güvenli ağ tüneli istemcisi.

## Özellikler
- **Şifreli DNS (RFC 8484 DoH):** Cloudflare, Google, AdGuard, Cisco OpenDNS, Control D ve Özel DoH profilleri ile canlı hız testi ve alan adı sorgulama.
- **Esnek Bağlantı Modları:** Sistem Tüneli (WinTun), HTTPS (TCP 443), Hızlı QUIC (UDP 443) ve Yerel Geçit (`127.0.0.1:40808` Proxy / `127.0.0.1:5353` DoH).
- **Windows Ağ Kartı Yönetimi:** Seçili DNS sunucusunu tek tıkla ağ bağdaştırıcısına uygulama, DHCP'ye sıfırlama ve DNS önbelleği temizleme.
- **Güvenli Çıkış & Kurtarma:** Kapanışta veya beklenmedik kesintilerde sistem proxy ve ağ ayarlarını otomatik olarak eski haline döndürür.
- **Otomatik Güncelleme & Changelog:** GitHub Releases üzerinden otomatik sürüm kontrolü ve uygulama içi değişiklik günlüğü.

## Derleme
```bat
build.bat
make_setup.bat
```
- Uygulama: `build\YuYuDNS.exe`
- Kurulum paketi: `setup_output\YuYuDNS_Setup.exe`
