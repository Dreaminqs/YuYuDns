@echo off
setlocal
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
copy /Y assets\app.ico build\assets\ >nul 2>&1
if exist bin\usque.exe copy /Y bin\usque.exe build\usque.exe >nul 2>&1
if exist bin\wintun.dll copy /Y bin\wintun.dll build\wintun.dll >nul 2>&1

echo === Deploying Qt 6 Runtime ===
"C:\Qt\6.8.2\msvc2022_64\bin\windeployqt.exe" --release --no-translations --compiler-runtime --qmldir qml build\YuYuDNS.exe
if %errorlevel% neq 0 exit /b %errorlevel%

echo === Build Successful! ===
