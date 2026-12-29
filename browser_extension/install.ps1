# Автоматическая установка и регистрация расширения NoxPlayer Bridge
# Запускается через install.bat (права администратора не требуются).

param([string]$ExtensionDir = $PSScriptRoot)

$ErrorActionPreference = 'Stop'
$extDir = (Resolve-Path -LiteralPath $ExtensionDir).Path
if (!(Test-Path -LiteralPath (Join-Path $extDir 'manifest.json') -PathType Leaf)) {
    throw "Не найден manifest.json в папке $extDir"
}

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

$browserCatalog = @(
    @{
        Name = 'Google Chrome'
        Url  = 'chrome://extensions/'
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
        Url  = 'browser://extensions/'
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

function Get-InstalledBrowsers {
    $found = @()
    foreach ($b in $browserCatalog) {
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
                foreach ($known in $Browsers) {
                    if ([IO.Path]::GetFullPath($custom) -eq $known.Exe) { return $known }
                }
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

function Open-ExtensionsTabViaUIAutomation {
    param($Window, $Browser)

    # AppActivate can report success while another application still has focus.
    # Use the browser's own new-tab button and address field, independent of the keyboard layout.
    Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
    if (-not ('NoxPlayer.BrowserWindow' -as [type])) {
        Add-Type -Namespace NoxPlayer -Name BrowserWindow -MemberDefinition @'
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    public static extern bool PostMessage(IntPtr hwnd, uint message, IntPtr wParam, IntPtr lParam);
'@
    }
    $hwnd = $Window.MainWindowHandle
    $root = [System.Windows.Automation.AutomationElement]::FromHandle($hwnd)
    $visual = $root.GetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern)
    if ($visual.Current.WindowVisualState -eq 'Minimized') {
        $visual.SetWindowVisualState([System.Windows.Automation.WindowVisualState]::Normal)
    }
    $scope = [System.Windows.Automation.TreeScope]::Descendants
    $buttons = [System.Windows.Automation.PropertyCondition]::new(
        [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
        [System.Windows.Automation.ControlType]::Button)
    $chrome = $Browser.Name -eq 'Google Chrome'
    $addressClass = if ($chrome) { 'OmniboxViewViews' } else { 'SmartboxEditField' }
    $newTab = @($root.FindAll($scope, $buttons) | Where-Object {
        $_.Current.ClassName -like '*NewTabButton*' -or
            ($chrome -and $_.Current.ClassName -eq 'TabStripControlButton')
    })
    if ($newTab.Count -ne 1) { throw 'Could not identify a unique new tab button.' }
    $newTab[0].GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()

    $address = [System.Windows.Automation.PropertyCondition]::new(
        [System.Windows.Automation.AutomationElement]::ClassNameProperty, $addressClass)
    for ($attempt = 0; $attempt -lt 20; $attempt++) {
        Start-Sleep -Milliseconds 150
        $box = $root.FindFirst($scope, $address)
        if (!$box -or !$box.Current.HasKeyboardFocus) { continue }
        $value = $box.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern)
        $value.SetValue($Browser.Url)
        if ($value.Current.Value -ne $Browser.Url -or !$box.Current.HasKeyboardFocus) { break }
        # Send Enter only to this browser window.
        if (![NoxPlayer.BrowserWindow]::PostMessage($hwnd, 0x100, 13, 0x001C0001)) { break }
        [void][NoxPlayer.BrowserWindow]::PostMessage($hwnd, 0x101, 13, 0xC01C0001)
        return
    }
    throw 'Browser address bar not ready.'
}

function Open-ExtensionsTab {
    param($Browser)

    $processName = [IO.Path]::GetFileNameWithoutExtension($Browser.Exe)
    $useAutomation = $Browser.Name -in 'Yandex Browser', 'Google Chrome'
    if (!$useAutomation) { $shell = New-Object -ComObject WScript.Shell -ErrorAction Stop }
    for ($attempt = 0; $attempt -lt 20; $attempt++) {
        $windows = Get-Process -Name $processName -ErrorAction SilentlyContinue |
            Where-Object { $_.Path -eq $Browser.Exe -and $_.MainWindowHandle -ne 0 }
        foreach ($window in $windows) {
            if ($useAutomation) {
                Open-ExtensionsTabViaUIAutomation -Window $window -Browser $Browser
                return
            }
            if ($shell.AppActivate($window.Id)) {
                # Enter the internal URL through the address bar. Chromium
                # can ignore internal URLs passed on the command line.
                $shell.SendKeys('^t')
                Start-Sleep -Milliseconds 250
                if (-not $shell.AppActivate($window.Id)) {
                    throw 'Could not reactivate the browser window.'
                }
                $shell.SendKeys("^l$($Browser.Url){ENTER}")
                return
            }
        }
        if ($attempt -eq 0 -and -not $windows) {
            Start-Process -FilePath $Browser.Exe -ErrorAction Stop
        }
        Start-Sleep -Milliseconds 250
    }

    throw 'Could not activate a browser window.'
}

function Get-LoadableExtensionPath {
    param([string]$SourcePath)

    $desktopIni = Get-ChildItem -LiteralPath $SourcePath -Filter 'desktop.ini' -File -Force -Recurse |
        Select-Object -First 1
    if (-not $desktopIni) {
        return $SourcePath
    }

    $cleanPath = Join-Path $env:LOCALAPPDATA ('NoxPlayer\Bridge\' + [IO.Path]::GetRandomFileName())
    $files = @(
        'manifest.json', 'background.js', 'popup.html', 'popup.js', 'stream-label.js',
        'icon-16.png', 'icon-32.png', 'icon-48.png', 'icon-128.png'
    )
    New-Item -ItemType Directory -Path $cleanPath | Out-Null
    foreach ($file in $files) {
        Copy-Item -LiteralPath (Join-Path $SourcePath $file) -Destination $cleanPath
    }
    return $cleanPath
}

function Test-BridgeCopy {
    param([string]$Path, [string]$SourcePath)

    # Only accept the bundled installer, standalone installer or our desktop.ini
    # workaround. A display name alone cannot identify a native messaging client.
    if ($Path -ne (Join-Path $env:ProgramFiles 'NoxPlayer\browser_extension') -and
        $Path -ne (Join-Path $env:LOCALAPPDATA 'NoxPlayer\browser_extension') -and
        [IO.Path]::GetDirectoryName($Path) -ne (Join-Path $env:LOCALAPPDATA 'NoxPlayer\Bridge')) {
        return $false
    }
    try {
        foreach ($file in 'manifest.json', 'background.js', 'popup.html', 'popup.js', 'stream-label.js') {
            $source = Get-FileHash -LiteralPath (Join-Path $SourcePath $file)
            $copy = Get-FileHash -LiteralPath (Join-Path $Path $file)
            if (!$source.Hash -or $source.Hash -ne $copy.Hash) { return $false }
        }
    } catch { return $false }
    return $true
}

function Find-InstalledExtensionId {
    param(
        [string]$TargetPath,
        [string]$PreferredUserData,
        [hashtable]$WarnedPaths
    )
    $normalized = [IO.Path]::GetFullPath($TargetPath).TrimEnd('\')
    if (!$PreferredUserData -or !(Test-Path -LiteralPath $PreferredUserData)) {
        return $null
    }

    $copyIds = @()
    $otherPaths = @{}
    $matchedIds = @(
        $root = $PreferredUserData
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
                    if ($prop.Name -cnotmatch '^[a-p]{32}$' -or !$ext.path -or ![IO.Path]::IsPathRooted($ext.path)) { continue }
                    try { $path = [IO.Path]::GetFullPath($ext.path).TrimEnd('\') } catch { continue }
                    if ($path -eq $normalized) {
                        $prop.Name
                    } elseif (Test-BridgeCopy -Path $path -SourcePath $normalized) {
                        $copyIds += $prop.Name
                    } elseif ($null -ne $WarnedPaths -and $ext.location -eq 4 -and $path -match '^[A-Za-z]:\\') {
                        # Unpacked extension. Its name is only a hint, never proof of identity.
                        $otherPaths[$path] = $true
                    }
                }
            } catch {
                # Повреждённый или занятый файл профиля — пропускаем
            }
        }
    ) | Select-Object -Unique
    if (!$matchedIds) { $matchedIds = $copyIds | Select-Object -Unique }
    if (@($matchedIds).Count -eq 1) {
        return @($matchedIds)[0]
    }
    if (!$matchedIds) {
        foreach ($path in $otherPaths.Keys) {
            if ($WarnedPaths.ContainsKey($path)) { continue }
            try {
                $file = Join-Path $path 'manifest.json'
                $manifest = Get-Content -LiteralPath $file -Raw -Encoding UTF8 -ErrorAction Stop | ConvertFrom-Json
                if ($manifest.name -ne 'NoxPlayer Bridge' -or $manifest.version -notmatch '^\d+(\.\d+){0,3}$') { continue }
            } catch { continue }
            $WarnedPaths[$path] = $true
            Write-Host "В выбранном браузере есть другая копия NoxPlayer Bridge $($manifest.version) из папки $path" -ForegroundColor Yellow
            Write-Host 'Если это ваша старая копия, удалите её карточку на странице расширений. Файлы удалять не нужно.'
            Write-Host "Нажмите «Загрузить распакованное расширение» и выберите папку $normalized" -ForegroundColor Cyan
            Write-Host 'Поиск ID продолжится автоматически.'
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
    $extDir = Get-LoadableExtensionPath -SourcePath $extDir
    Write-Host ''
    try {
        Set-Clipboard -Value $extDir -ErrorAction Stop
        Write-Host 'Путь к папке расширения скопирован в буфер обмена.'
    } catch {
        Write-Host 'Скопируйте путь к папке из строки ниже.' -ForegroundColor Yellow
    }
    Write-Host "Папка расширения: $extDir"

    Write-Host "Открываю $($selectedBrowser.Url) в $($selectedBrowser.Name) ..."
    try {
        Open-ExtensionsTab -Browser $selectedBrowser
    } catch {
        Write-Host 'Не удалось открыть вкладку расширений автоматически.' -ForegroundColor Yellow
    }

    Write-Host ''
    Write-Host "Если страница расширений не открылась, введите $($selectedBrowser.Url) в адресной строке."
    Write-Host 'На странице расширений:'
    Write-Host '  1. Включите "Режим разработчика" (Developer mode).'
    Write-Host '  2. Нажмите "Загрузить распакованное" (Load unpacked).'
    Write-Host '     В окне выбора папки нажмите Ctrl+L, вставьте путь (Ctrl+V) и нажмите Enter.'
    Write-Host '     Затем нажмите "Выбор папки".'
    Write-Host '  3. Оставьте это окно открытым. После загрузки расширения скрипт сам найдёт ID.'
    Write-Host '     Браузеру может потребоваться несколько секунд, чтобы сохранить ID.'
    Write-Host ''

    $warnedPaths = @{}
    $deadline = [DateTime]::UtcNow.AddMinutes(2)
    while (-not $extId -and $selectedBrowser.UserData -and [DateTime]::UtcNow -lt $deadline) {
        $extId = Find-InstalledExtensionId -TargetPath $extDir -PreferredUserData $selectedBrowser.UserData -WarnedPaths $warnedPaths
        if (!$extId) { Start-Sleep -Seconds 2 }
    }

    while (-not $extId) {
        $raw = Read-Host 'Вставьте ID расширения или нажмите Enter для повторного поиска'
        if ($null -eq $raw) { exit 1 }
        $raw = $raw.Trim()
        if ([string]::IsNullOrWhiteSpace($raw)) {
            $extId = Find-InstalledExtensionId -TargetPath $extDir -PreferredUserData $selectedBrowser.UserData -WarnedPaths $warnedPaths
            if (-not $extId) {
                Write-Host 'Пока не найдено. Проверьте, что расширение загружено именно из указанной папки.' -ForegroundColor Yellow
            }
            continue
        }
        if ($raw -cmatch '^[a-p]{32}$') {
            $extId = $raw
        } else {
            Write-Host 'Неверный формат ID (нужны 32 строчные латинские буквы a-p).' -ForegroundColor Red
        }
    }
}

# 4. Регистрируем Native Messaging Host
Write-Host ''
Write-Host "Регистрация Native Messaging для ID: $extId ..."
$registration = Start-Process -FilePath $exe -ArgumentList @("--register-browser", $extId) -Wait -PassThru
if ($registration.ExitCode -ne 0) {
    Write-Host "Ошибка регистрации (код $($registration.ExitCode))." -ForegroundColor Red
    exit $registration.ExitCode
}

# 5. Проверяем результат
$configDir = if ($env:NOXPLAYER_CONFIG_DIR) { $env:NOXPLAYER_CONFIG_DIR } else { Join-Path $env:APPDATA 'MiniPlayer' }
$manifest = Join-Path $configDir 'native_host.json'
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
