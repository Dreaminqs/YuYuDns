@echo off
setlocal EnableDelayedExpansion
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
set "PATH=C:\Qt\6.8.2\msvc2022_64\bin;C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"

echo === Configuring CMake ===
cmake -B build -G "Ninja" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="C:/Qt/6.8.2/msvc2022_64"
if %errorlevel% neq 0 exit /b %errorlevel%

echo === Building YuYuDNS ===
cmake --build build --config Release
if %errorlevel% neq 0 exit /b %errorlevel%

if not exist build\assets mkdir build\assets >nul 2>&1
copy /Y assets\logo.png build\assets\ >nul 2>&1
copy /Y assets\header_logo.png build\assets\ >nul 2>&1
copy /Y assets\app.ico build\assets\ >nul 2>&1
if exist bin\usque.exe copy /Y bin\usque.exe build\usque.exe >nul 2>&1
if exist bin\wintun.dll copy /Y bin\wintun.dll build\wintun.dll >nul 2>&1

echo === Deploying Lean Qt 6 Runtime ===
"C:\Qt\6.8.2\msvc2022_64\bin\windeployqt.exe" --release --no-translations --no-compiler-runtime --no-system-d3d-compiler --no-system-dxc-compiler --no-opengl-sw --qmldir qml build\YuYuDNS.exe
if %errorlevel% neq 0 exit /b %errorlevel%

REM Ensure animated GIF plugin is always bundled
if not exist build\imageformats mkdir build\imageformats >nul 2>&1
if exist "C:\Qt\6.8.2\msvc2022_64\plugins\imageformats\qgif.dll" copy /Y "C:\Qt\6.8.2\msvc2022_64\plugins\imageformats\qgif.dll" build\imageformats\ >nul 2>&1

REM Bundle lightweight VC++ Redistributable CRT DLLs (~1 MB) so fresh Windows PCs never need vc_redist.x64.exe
for /d %%D in ("C:\Program Files\Microsoft Visual Studio\18\Community\VC\Redist\MSVC\*") do (
    if exist "%%D\x64\Microsoft.VC145.CRT\vcruntime140.dll" set "VCRT_DIR=%%D\x64\Microsoft.VC145.CRT"
    if not defined VCRT_DIR if exist "%%D\x64\Microsoft.VC143.CRT\vcruntime140.dll" set "VCRT_DIR=%%D\x64\Microsoft.VC143.CRT"
)
if defined VCRT_DIR (
    for %%F in (msvcp140.dll msvcp140_1.dll msvcp140_2.dll vcruntime140.dll vcruntime140_1.dll concrt140.dll) do (
        if exist "!VCRT_DIR!\%%F" copy /Y "!VCRT_DIR!\%%F" build\ >nul 2>&1
    )
)

echo === Pruning Unused Bloat Files ===
for %%F in (
    build\vc_redist.x64.exe
    build\YuYuDNS.old.exe
    build\dxcompiler.dll
    build\dxil.dll
    build\d3dcompiler_47.dll
    build\opengl32sw.dll
    build\Qt6QuickControls2Imagine.dll
    build\Qt6QuickControls2ImagineStyleImpl.dll
    build\Qt6QuickControls2Material.dll
    build\Qt6QuickControls2MaterialStyleImpl.dll
    build\Qt6QuickControls2Fusion.dll
    build\Qt6QuickControls2FusionStyleImpl.dll
    build\Qt6QuickControls2Universal.dll
    build\Qt6QuickControls2UniversalStyleImpl.dll
    build\Qt6QuickControls2FluentWinUI3StyleImpl.dll
    build\Qt6QuickControls2WindowsStyleImpl.dll
    build\Qt6QuickEffects.dll
    build\Qt6QuickShapes.dll
) do (
    if exist "%%F" del /F /Q "%%F" >nul 2>&1
)

for %%S in (
    "build\qml\QtQuick\Controls\FluentWinUI3"
    "build\qml\QtQuick\Controls\Imagine"
    "build\qml\QtQuick\Controls\Material"
    "build\qml\QtQuick\Controls\Fusion"
    "build\qml\QtQuick\Controls\Universal"
    "build\qml\QtQuick\Controls\Windows"
    "build\qml\QtQuick\Effects"
    "build\qml\QtQuick\Shapes"
    "build\qml\QtQuick\NativeStyle"
) do (
    if exist %%S rmdir /S /Q %%S >nul 2>&1
)

echo === Build Successful! ===
