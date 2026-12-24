@echo off
setlocal enabledelayedexpansion

set "BUILD_DIR=build-release"
set "DIST_DIR=dist"

if defined NOXPLAYER_CMAKE_GENERATOR (
    cmake -S . -B "%BUILD_DIR%" -G "%NOXPLAYER_CMAKE_GENERATOR%"
) else (
    cmake -S . -B "%BUILD_DIR%" -G "Visual Studio 17 2022" -A x64
)
if errorlevel 1 (
    echo [ERROR] CMake configure failed.
    exit /b 1
)

cmake --build "%BUILD_DIR%" --config Release --parallel
if errorlevel 1 (
    echo [ERROR] Build failed.
    exit /b 1
)

if exist "%DIST_DIR%" (
    rmdir /s /q "%DIST_DIR%" || exit /b 1
)
mkdir "%DIST_DIR%" || exit /b 1

copy /y "%BUILD_DIR%\Release\NoxPlayer.exe" "%DIST_DIR%\" >nul || exit /b 1
copy /y "mpv.conf" "%DIST_DIR%\" >nul || exit /b 1
copy /y "third_party\THIRD_PARTY.md" "%DIST_DIR%\" >nul || exit /b 1
copy /y "third_party\LICENSE.LGPL" "%DIST_DIR%\" >nul || exit /b 1
copy /y "third_party\MPV-COPYRIGHT" "%DIST_DIR%\" >nul || exit /b 1
copy /y "third_party\mpv\bin\libmpv-2.dll" "%DIST_DIR%\" >nul || exit /b 1

if exist "third_party\mpv\bin\vulkan-1.dll" (
    copy /y "third_party\mpv\bin\vulkan-1.dll" "%DIST_DIR%\" >nul || exit /b 1
    copy /y "third_party\mpv\bin\VULKAN-LOADER-LICENSE.txt" "%DIST_DIR%\" >nul || exit /b 1
)

if exist "shaders" (
    mkdir "%DIST_DIR%\shaders" >nul 2>&1
    xcopy /e /i /y /q "shaders\*" "%DIST_DIR%\shaders\" >nul || exit /b 1
)

echo.
echo [OK] Release ready in "%DIST_DIR%".
endlocal
