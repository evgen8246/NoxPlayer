@echo off
setlocal enabledelayedexpansion

set "BUILD_DIR=build-release"
set "DIST_DIR=dist"

cmake -S . -B "%BUILD_DIR%" -G "Visual Studio 17 2022" -A x64
if errorlevel 1 (
    echo [ERROR] CMake configure failed.
    exit /b 1
)

cmake --build "%BUILD_DIR%" --config Release --parallel
if errorlevel 1 (
    echo [ERROR] Build failed.
    exit /b 1
)

if exist "%DIST_DIR%" rmdir /s /q "%DIST_DIR%"
mkdir "%DIST_DIR%"

copy /y "%BUILD_DIR%\Release\MiniPlayer.exe" "%DIST_DIR%\" >nul
copy /y "mpv.conf" "%DIST_DIR%\" >nul

if exist "third_party\mpv\bin\libmpv-2.dll" (
    copy /y "third_party\mpv\bin\libmpv-2.dll" "%DIST_DIR%\" >nul
) else (
    echo [WARN] third_party\mpv\bin\libmpv-2.dll not found!
)

if exist "third_party\mpv\bin\ffmpeg.exe" (
    copy /y "third_party\mpv\bin\ffmpeg.exe" "%DIST_DIR%\" >nul
)

echo.
echo [OK] Release ready in "%DIST_DIR%".
endlocal
