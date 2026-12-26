# APK'ları derler, kalıcı anahtarla imzalar ve setup_output klasörüne koyar.
param(
    [string]$KeyStore = "$env:USERPROFILE\.yuyudns\release.jks",
    [string]$Lineage = "$PSScriptRoot\signing-lineage.bin",
    [string]$OutDir = "$PSScriptRoot\..\setup_output",
    [switch]$SkipBuild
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

if (-not (Test-Path $KeyStore) -or -not (Test-Path $Lineage)) { throw 'İmza anahtarı yok. Önce create-release-key.ps1 çalıştırın.' }

if (-not $SkipBuild) {
    $gradle = "$env:LOCALAPPDATA\Android\gradle-8.10.2\bin\gradle.bat"
    if (-not (Test-Path $gradle)) { $gradle = 'gradle' }
    & $gradle -p $Android --console=plain :app:testDebugUnitTest :app:assembleRelease
    if ($LASTEXITCODE -ne 0) { throw 'Derleme veya testler başarısız oldu.' }
}

$ownPassword = -not $env:YUYU_KEY_PASSWORD
try {
    if ($ownPassword) { $env:YUYU_KEY_PASSWORD = Read-KeyPassword 'İmza anahtarının parolası' }
    New-Item -ItemType Directory -Force $OutDir | Out-Null
    $names = [ordered]@{ 'arm64-v8a' = 'YuYuDNS-Android.apk'; 'x86_64' = 'YuYuDNS-Android-x86_64.apk' }
    foreach ($abi in $names.Keys) {
        $in = "$Android\app\build\outputs\apk\release\app-$abi-release-unsigned.apk"
        $tmp = "$Android\app\build\outputs\apk\release\app-$abi-release-signed.apk"
        # Android 10 is the oldest supported version, so signature scheme v3 (which carries the key change) is enough
        & $apksigner sign --ks $KeyStore --ks-key-alias yuyudns --ks-pass env:YUYU_KEY_PASSWORD --lineage $Lineage `
            --rotation-min-sdk-version 28 --v1-signing-enabled false --v2-signing-enabled false --v4-signing-enabled false --out $tmp $in
        if ($LASTEXITCODE -ne 0) { throw "$abi imzalanamadı (parola yanlış olabilir)." }
        & $apksigner verify $tmp
        if ($LASTEXITCODE -ne 0) { throw "$abi imzası doğrulanamadı." }
        Move-Item -Force $tmp (Join-Path $OutDir $names[$abi])
        Write-Host "Hazır: $($names[$abi])"
    }
} finally { if ($ownPassword) { $env:YUYU_KEY_PASSWORD = $null } }
