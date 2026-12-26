# Kalıcı imza anahtarını oluşturur. YALNIZCA BİR KEZ çalıştırılır.
# Eski (debug) anahtar yeni anahtarı onaylar; böylece mevcut kullanıcılar uygulamayı silmeden güncelleyebilir.
param(
    [string]$KeyStore = "$env:USERPROFILE\.yuyudns\release.jks",
    [string]$OldKeyStore = "$env:USERPROFILE\.android\debug.keystore",
    [string]$Lineage = "$PSScriptRoot\signing-lineage.bin"
)
$ErrorActionPreference = 'Stop'
$Android = $PSScriptRoot
$sdk = $env:ANDROID_HOME
if (-not $sdk) {
    $line = Get-Content "$Android\local.properties" | Where-Object { $_ -like 'sdk.dir=*' } | Select-Object -First 1
    $sdk = $line.Substring(8).Replace('\:', ':').Replace('\\', '\')
}
$apksigner = Get-ChildItem "$sdk\build-tools\*\apksigner.bat" | Sort-Object { [version]$_.Directory.Name } | Select-Object -Last 1 -ExpandProperty FullName
if (-not $apksigner) { throw 'Android SDK build-tools bulunamadı.' }
$jdk = Get-ChildItem "$env:LOCALAPPDATA\Android\jdk-17\*\bin\java.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
if ($jdk) { $env:JAVA_HOME = $jdk.Directory.Parent.FullName }
if (-not $env:JAVA_HOME) { throw 'JDK 17 bulunamadı: JAVA_HOME ayarlayın.' }

function Read-KeyPassword($prompt) {
    $secure = Read-Host $prompt -AsSecureString
    $ptr = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secure)
    try { [Runtime.InteropServices.Marshal]::PtrToStringBSTR($ptr) } finally { [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($ptr) }
}

function New-KeyPassword {
    $alphabet = 'abcdefghijkmnpqrstuvwxyz23456789' # 32 characters, so "% 32" stays evenly random
    $bytes = New-Object byte[] 20
    $rng = [Security.Cryptography.RandomNumberGenerator]::Create()
    try { $rng.GetBytes($bytes) } finally { $rng.Dispose() }
    $chars = -join ($bytes | ForEach-Object { $alphabet[$_ % 32] })
    ($chars -split '(.{4})' | Where-Object { $_ }) -join '-'
}

if (Test-Path $KeyStore) { throw "Anahtar zaten var, üzerine yazılmadı: $KeyStore" }
if (Test-Path $Lineage) { throw "Geçiş dosyası zaten var, üzerine yazılmadı: $Lineage" }
if (-not (Test-Path $OldKeyStore)) { throw "Yayındaki APK'ları imzalayan eski anahtar bulunamadı: $OldKeyStore" }

$ownPassword = -not $env:YUYU_KEY_PASSWORD
try {
    if ($ownPassword) {
        $first = Read-KeyPassword 'Yeni anahtar için parola (en az 12 karakter; boş bırakırsanız sizin için üretilir)'
        $generated = $first.Length -eq 0
        if ($generated) {
            $first = New-KeyPassword
            Set-Clipboard $first
            Write-Host ''
            Write-Host "Parolanız: $first"
            Write-Host 'Panoya da kopyalandı. ŞİMDİ güvenli bir yere kaydedin; ekrandan silinecek ve bir daha gösterilmeyecek.'
            Write-Host ''
        }
        if ($first.Length -lt 12) { throw 'Parola en az 12 karakter olmalı.' }
        if ($first -cne (Read-KeyPassword 'Parolayı tekrar yazın veya yapıştırın')) { throw 'Parolalar aynı değil. Anahtar oluşturulmadı, komutu yeniden çalıştırın.' }
        if ($generated) { Clear-Host }
        $env:YUYU_KEY_PASSWORD = $first
    }
    New-Item -ItemType Directory -Force (Split-Path $KeyStore) | Out-Null
    & "$env:JAVA_HOME\bin\keytool.exe" -genkeypair -keystore $KeyStore -storetype PKCS12 -alias yuyudns -keyalg RSA -keysize 4096 `
        -validity 14600 -dname 'CN=YuYuDNS' -storepass:env YUYU_KEY_PASSWORD
    if ($LASTEXITCODE -ne 0) { throw 'keytool başarısız oldu.' }

    & $apksigner rotate --out $Lineage --old-signer --ks $OldKeyStore --ks-key-alias androiddebugkey --ks-pass pass:android `
        --new-signer --ks $KeyStore --ks-key-alias yuyudns --ks-pass env:YUYU_KEY_PASSWORD
    if ($LASTEXITCODE -ne 0) {
        Remove-Item $KeyStore
        throw 'Anahtar geçişi oluşturulamadı.'
    }
} finally { if ($ownPassword) { $env:YUYU_KEY_PASSWORD = $null } }

Write-Host ''
Write-Host "Anahtar hazır: $KeyStore"
Write-Host 'ÖNEMLİ: Bu dosyayı ve parolasını güvenli bir yerde yedekleyin.'
Write-Host 'İkisinden biri kaybolursa mevcut kullanıcılara bir daha güncelleme yayınlayamazsınız.'
