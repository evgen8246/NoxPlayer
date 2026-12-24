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

function Get-InstalledBrowsers {
    $catalog = @(
        @{
            Name = 'Google Chrome'
            Url  = 'chrome://extensions'
            UserData = (Join-Path $env:LOCALAPPDATA 'Google\Chrome\User Data')
            Paths = @(
                (Join-Path $env:ProgramFiles 'Google\Chrome\Application\chrome.exe'),
                (Join-Path ${env:ProgramFiles(x86)} 'Google\Chrome\Application\chrome.exe'),
                (Join-Path $env:LOCALAPPDATA 'Google\Chrome\Application\chrome.exe')
            )
        },
        @{
            Name = 'Microsoft Edge'
            Url  = 'edge://extensions'
            UserData = (Join-Path $env:LOCALAPPDATA 'Microsoft\Edge\User Data')
            Paths = @(
                (Join-Path ${env:ProgramFiles(x86)} 'Microsoft\Edge\Application\msedge.exe'),
                (Join-Path $env:ProgramFiles 'Microsoft\Edge\Application\msedge.exe')
            )
        },
        @{
            Name = 'Brave'
            Url  = 'brave://extensions'
            UserData = (Join-Path $env:LOCALAPPDATA 'BraveSoftware\Brave-Browser\User Data')
            Paths = @(
                (Join-Path $env:ProgramFiles 'BraveSoftware\Brave-Browser\Application\brave.exe'),
                (Join-Path ${env:ProgramFiles(x86)} 'BraveSoftware\Brave-Browser\Application\brave.exe'),
                (Join-Path $env:LOCALAPPDATA 'BraveSoftware\Brave-Browser\Application\brave.exe')
            )
        },
        @{
            Name = 'Yandex Browser'
            Url  = 'browser://extensions'
            UserData = (Join-Path $env:LOCALAPPDATA 'Yandex\YandexBrowser\User Data')
            Paths = @(
                (Join-Path $env:LOCALAPPDATA 'Yandex\YandexBrowser\Application\browser.exe'),
                (Join-Path $env:ProgramFiles 'Yandex\YandexBrowser\Application\browser.exe'),
                (Join-Path ${env:ProgramFiles(x86)} 'Yandex\YandexBrowser\Application\browser.exe')
            )
        },
        @{
            Name = 'Vivaldi'
            Url  = 'vivaldi://extensions'
            UserData = (Join-Path $env:LOCALAPPDATA 'Vivaldi\User Data')
            Paths = @(
                (Join-Path $env:LOCALAPPDATA 'Vivaldi\Application\vivaldi.exe'),
                (Join-Path $env:ProgramFiles 'Vivaldi\Application\vivaldi.exe')
            )
        },
        @{
            Name = 'Opera'
            Url  = 'opera://extensions'
            UserData = (Join-Path $env:APPDATA 'Opera Software\Opera Stable')
            Paths = @(
                (Join-Path $env:LOCALAPPDATA 'Programs\Opera\opera.exe'),
                (Join-Path $env:ProgramFiles 'Opera\opera.exe')
            )
        }
    )

    $found = @()
    foreach ($b in $catalog) {
        foreach ($p in $b.Paths) {
            if ($p -and (Test-Path -LiteralPath $p)) {
                $found += [PSCustomObject]@{
                    Name     = $b.Name
                    Exe      = $p
                    Url      = $b.Url
                    UserData = $b.UserData
                }
                break
            }
        }
    }
    return $found
}

function Select-Browser {
    param([array]$Browsers)
    Write-Host ''
    Write-Host 'Выберите браузер для установки расширения:' -ForegroundColor Cyan
    for ($i = 0; $i -lt $Browsers.Count; $i++) {
        Write-Host ("  [{0}] {1} ({2})" -f ($i + 1), $Browsers[$i].Name, $Browsers[$i].Exe)
    }
    Write-Host '  [0] Указать путь к другому браузеру вручную'

    while ($true) {
        $choice = (Read-Host 'Номер браузера').Trim()
        if ($choice -eq '0') {
            $custom = (Read-Host 'Полный путь к .exe браузера').Trim('"').Trim()
            if ($custom -and (Test-Path -LiteralPath $custom)) {
                return [PSCustomObject]@{
                    Name     = [IO.Path]::GetFileNameWithoutExtension($custom)
                    Exe      = (Resolve-Path -LiteralPath $custom).Path
                    Url      = 'chrome://extensions'
                    UserData = $null
                }
            }
            Write-Host 'Файл не найден. Попробуйте снова.' -ForegroundColor Red
            continue
        }
        $idx = 0
        if ([int]::TryParse($choice, [ref]$idx) -and $idx -ge 1 -and $idx -le $Browsers.Count) {
            return $Browsers[$idx - 1]
        }
        Write-Host ("Введите число от 0 до {0}." -f $Browsers.Count) -ForegroundColor Yellow
    }
}

function Find-InstalledExtensionId {
    param(
        [string]$TargetPath,
        [string]$PreferredUserData
    )
    $normalized = $TargetPath.TrimEnd('\').ToLowerInvariant()
    $profileRoots = @()
    if ($PreferredUserData) { $profileRoots += $PreferredUserData }
    $profileRoots += @(
        (Join-Path $env:LOCALAPPDATA 'Google\Chrome\User Data'),
        (Join-Path $env:LOCALAPPDATA 'Microsoft\Edge\User Data'),
        (Join-Path $env:LOCALAPPDATA 'BraveSoftware\Brave-Browser\User Data'),
        (Join-Path $env:LOCALAPPDATA 'Yandex\YandexBrowser\User Data'),
        (Join-Path $env:LOCALAPPDATA 'Vivaldi\User Data'),
        (Join-Path $env:APPDATA 'Opera Software\Opera Stable')
    )
    $profileRoots = $profileRoots | Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -Unique

    foreach ($root in $profileRoots) {
        $dirs = @($root) + @(Get-ChildItem -LiteralPath $root -Directory -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName })
        $prefFiles = $dirs | ForEach-Object {
            @(
                (Join-Path $_ 'Secure Preferences'),
                (Join-Path $_ 'Preferences')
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

# 2. Выбор браузера
$browsers = @(Get-InstalledBrowsers)
$selectedBrowser = Select-Browser -Browsers $browsers
Write-Host "Выбран браузер: $($selectedBrowser.Name)" -ForegroundColor Green

# 3. Пробуем найти уже загруженное расширение в выбранном браузере
$extId = Find-InstalledExtensionId -TargetPath $extDir -PreferredUserData $selectedBrowser.UserData
if ($extId) {
    Write-Host "Расширение уже найдено в браузере! ID: $extId" -ForegroundColor Green
} else {
    Write-Host ''
    Write-Host 'Браузеры не позволяют тихо ставить распакованные расширения,' -ForegroundColor Yellow
    Write-Host 'но путь к папке уже скопирован в буфер обмена.' -ForegroundColor Yellow
    try { Set-Clipboard -Value $extDir } catch {}

    Write-Host "Открываю $($selectedBrowser.Url) в $($selectedBrowser.Name) ..."
    try {
        Start-Process -FilePath $selectedBrowser.Exe -ArgumentList $selectedBrowser.Url | Out-Null
    } catch {
        Write-Host "Не удалось автоматически открыть браузер. Откройте $($selectedBrowser.Url) вручную." -ForegroundColor Yellow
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
            $extId = Find-InstalledExtensionId -TargetPath $extDir -PreferredUserData $selectedBrowser.UserData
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

# 4. Регистрируем Native Messaging Host
Write-Host ''
Write-Host "Регистрация Native Messaging для ID: $extId ..."
& $exe --register-browser $extId
if ($LASTEXITCODE -ne 0) {
    Write-Host "Ошибка регистрации (код $LASTEXITCODE)." -ForegroundColor Red
    exit $LASTEXITCODE
}

# 5. Проверяем результат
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
