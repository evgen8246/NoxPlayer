# Автоматическая установка и регистрация расширения NoxPlayer Bridge
# Запускается через install.bat (права администратора не требуются).

$ErrorActionPreference = 'Stop'
$extDir = (Resolve-Path $PSScriptRoot).Path

function Find-NoxPlayerExe {
    $candidates = @(
        (Join-Path $extDir '..\dist\NoxPlayer.exe'),
        (Join-Path $extDir '..\NoxPlayer.exe'),
        (Join-Path $env:ProgramFiles 'NoxPlayer\NoxPlayer.exe'),
        (Join-Path ${env:ProgramFiles(x86)} 'NoxPlayer\NoxPlayer.exe'),
        (Join-Path $env:LOCALAPPDATA 'Programs\NoxPlayer\NoxPlayer.exe')
    )
    foreach ($c in $candidates) {
        if ($c -and (Test-Path -LiteralPath $c)) {
            return (Resolve-Path -LiteralPath $c).Path
        }
    }
    return $null
}

function Find-InstalledExtensionId {
    param([string]$TargetPath)
    $normalized = $TargetPath.TrimEnd('\').ToLowerInvariant()
    $profileRoots = @(
        (Join-Path $env:LOCALAPPDATA 'Google\Chrome\User Data'),
        (Join-Path $env:LOCALAPPDATA 'Microsoft\Edge\User Data'),
        (Join-Path $env:LOCALAPPDATA 'BraveSoftware\Brave-Browser\User Data'),
        (Join-Path $env:LOCALAPPDATA 'Yandex\YandexBrowser\User Data')
    )
    foreach ($root in $profileRoots) {
        if (!(Test-Path -LiteralPath $root)) { continue }
        $prefFiles = Get-ChildItem -LiteralPath $root -Directory -ErrorAction SilentlyContinue |
            ForEach-Object {
                @(
                    (Join-Path $_.FullName 'Secure Preferences'),
                    (Join-Path $_.FullName 'Preferences')
                )
            } | Where-Object { Test-Path -LiteralPath $_ }

        foreach ($pref in $prefFiles) {
            try {
                $json = Get-Content -LiteralPath $pref -Raw -Encoding UTF8 | ConvertFrom-Json
                $settings = $json.extensions.settings
                if (-not $settings) { continue }
                foreach ($prop in $settings.PSObject.Properties) {
                    $ext = $prop.Value
                    if ($ext.path -and ($ext.path.TrimEnd('\').ToLowerInvariant() -eq $normalized)) {
                        if ($prop.Name -match '^[a-p]{32}$') {
                            return $prop.Name
                        }
                    }
                }
            } catch {
                # Повреждённый или занятый файл профиля — пропускаем
            }
        }
    }
    return $null
}

function Find-BrowserExe {
    $candidates = @(
        (Join-Path $env:ProgramFiles 'Google\Chrome\Application\chrome.exe'),
        (Join-Path ${env:ProgramFiles(x86)} 'Google\Chrome\Application\chrome.exe'),
        (Join-Path $env:LOCALAPPDATA 'Google\Chrome\Application\chrome.exe'),
        (Join-Path ${env:ProgramFiles(x86)} 'Microsoft\Edge\Application\msedge.exe'),
        (Join-Path $env:ProgramFiles 'Microsoft\Edge\Application\msedge.exe')
    )
    foreach ($c in $candidates) {
        if ($c -and (Test-Path -LiteralPath $c)) {
            return $c
        }
    }
    return $null
}

Write-Host '=== Установка NoxPlayer Bridge ===' -ForegroundColor Cyan
Write-Host "Папка расширения: $extDir"
Write-Host ''

# 1. Ищем NoxPlayer.exe
$exe = Find-NoxPlayerExe
if (-not $exe) {
    Write-Host 'NoxPlayer.exe не найден автоматически.' -ForegroundColor Yellow
    $inputExe = Read-Host 'Укажите полный путь к NoxPlayer.exe'
    $inputExe = $inputExe.Trim('"').Trim()
    if (-not (Test-Path -LiteralPath $inputExe)) {
        Write-Host 'Файл не найден. Установка отменена.' -ForegroundColor Red
        exit 1
    }
    $exe = (Resolve-Path -LiteralPath $inputExe).Path
}
Write-Host "Найден NoxPlayer: $exe" -ForegroundColor Green

# 2. Пробуем найти уже загруженное расширение в Chrome/Edge
$extId = Find-InstalledExtensionId -TargetPath $extDir
if ($extId) {
    Write-Host "Расширение уже найдено в браузере! ID: $extId" -ForegroundColor Green
} else {
    Write-Host ''
    Write-Host 'Браузеры не позволяют тихо ставить распакованные расширения,' -ForegroundColor Yellow
    Write-Host 'но путь к папке уже скопирован в буфер обмена.' -ForegroundColor Yellow
    try { Set-Clipboard -Value $extDir } catch {}

    $browser = Find-BrowserExe
    if ($browser) {
        $extUrl = if ($browser -match 'msedge\.exe$') { 'edge://extensions' } else { 'chrome://extensions' }
        Write-Host "Открываю $extUrl ..."
        Start-Process -FilePath $browser -ArgumentList $extUrl | Out-Null
    } else {
        Write-Host 'Откройте chrome://extensions или edge://extensions вручную.'
    }

    Write-Host ''
    Write-Host 'В открывшемся окне браузера:'
    Write-Host '  1. Включите "Режим разработчика" (Developer mode).'
    Write-Host '  2. Нажмите "Загрузить распакованное" (Load unpacked) и вставьте путь (Ctrl+V).'
    Write-Host '  3. Скопируйте ID расширения (32 символа a-p) или просто нажмите Enter для автопоиска.'
    Write-Host ''

    while (-not $extId) {
        $raw = (Read-Host 'Вставьте ID расширения (или Enter для автопоиска)').Trim()
        if ([string]::IsNullOrWhiteSpace($raw)) {
            $extId = Find-InstalledExtensionId -TargetPath $extDir
            if ($extId) {
                Write-Host "Найден ID: $extId" -ForegroundColor Green
                break
            }
            Write-Host 'Пока не найдено. Проверьте, что расширение загружено именно из этой папки.' -ForegroundColor Yellow
            continue
        }
        if ($raw -match '^[a-p]{32}$') {
            $extId = $raw
        } else {
            Write-Host 'Неверный формат ID (нужны 32 строчные латинские буквы a-p).' -ForegroundColor Red
        }
    }
}

# 3. Регистрируем Native Messaging Host
Write-Host ''
Write-Host "Регистрация Native Messaging для ID: $extId ..."
& $exe --register-browser $extId
if ($LASTEXITCODE -ne 0) {
    Write-Host "Ошибка регистрации (код $LASTEXITCODE)." -ForegroundColor Red
    exit $LASTEXITCODE
}

# 4. Проверяем результат
$manifest = Join-Path $env:APPDATA 'MiniPlayer\native_host.json'
$chromeKey = 'HKCU:\Software\Google\Chrome\NativeMessagingHosts\com.miniplayer.bridge'
$edgeKey   = 'HKCU:\Software\Microsoft\Edge\NativeMessagingHosts\com.miniplayer.bridge'

$okManifest = Test-Path -LiteralPath $manifest
$okReg = (Test-Path $chromeKey) -or (Test-Path $edgeKey)

if ($okManifest -and $okReg) {
    Write-Host ''
    Write-Host '[OK] NoxPlayer Bridge успешно установлен и зарегистрирован!' -ForegroundColor Green
    Write-Host "Манифест: $manifest"
    Write-Host 'Перезагрузите вкладку с видео и нажмите на иконку расширения.'
} else {
    Write-Host ''
    Write-Host '[!] Проверьте регистрацию вручную:' -ForegroundColor Yellow
    Write-Host "  manifest exists: $okManifest ($manifest)"
    Write-Host "  registry exists: $okReg"
    exit 1
}
