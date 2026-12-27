$ErrorActionPreference = 'Stop'

Add-Type -AssemblyName System.Windows.Forms
Add-Type -Namespace NoxPlayer -Name UpdatePaths -MemberDefinition @'
    [System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
    public static extern uint GetLongPathName(string path, System.Text.StringBuilder output, uint capacity);
'@

function Get-LongPath($path) {
    if (!$path) { return }
    $output = New-Object System.Text.StringBuilder 32768
    $length = [NoxPlayer.UpdatePaths]::GetLongPathName($path, $output, $output.Capacity)
    if ($length -gt 0 -and $length -lt $output.Capacity) { $output.ToString().TrimEnd('\') }
}

function Show-UpdateMessage($text, $buttons = 'OK', $icon = 'Information') {
    $default = if ($buttons -eq 'YesNo') { 'Button2' } else { 'Button1' }
    [System.Windows.Forms.MessageBox]::Show(
        $text, 'Обновление NoxPlayer', $buttons, $icon,
        $default,
        [System.Windows.Forms.MessageBoxOptions]::DefaultDesktopOnly)
}

$mutex = New-Object System.Threading.Mutex($false, 'Local\NoxPlayer.Update')
$ownsMutex = $false
$workDir = $null
$installerFile = $null
try {
    try { $ownsMutex = $mutex.WaitOne(0) }
    catch [System.Threading.AbandonedMutexException] { $ownsMutex = $true }
    if (!$ownsMutex) {
        $null = Show-UpdateMessage 'Проверка или установка обновления уже выполняется.'
        return
    }

    $installDir = Get-LongPath $PSScriptRoot
    if (!$installDir) { throw 'Не удалось определить папку плеера.' }
    $player = Join-Path $installDir 'NoxPlayer.exe'
    $registryPath = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{8F6A2C9D-4A9E-4B1E-9B0A-45D1C8E7A201}_is1'
    $registration = Get-ItemProperty -LiteralPath $registryPath -ErrorAction SilentlyContinue
    if ((Get-LongPath $registration.InstallLocation) -ne $installDir -or
        !(Test-Path -LiteralPath $player -PathType Leaf)) {
        $null = Show-UpdateMessage 'Автообновление доступно для копии NoxPlayer, установленной через установщик.'
        return
    }

    $installed = [version](Get-Item -LiteralPath $player).VersionInfo.FileVersion
    $repo = 'evgen8246/NoxPlayer'
    $api = "https://api.github.com/repos/$repo/releases/latest"
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    Write-Host 'Проверка обновлений NoxPlayer…'
    $release = Invoke-RestMethod -Uri $api -TimeoutSec 20 -Headers @{ Accept = 'application/vnd.github+json' }
    if ($release.draft -or $release.prerelease -or $release.tag_name -cnotmatch '\Av(\d+)\.(\d+)\.(\d+)\z') {
        throw 'GitHub не вернул стабильный релиз плеера.'
    }
    $version = "$($Matches[1]).$($Matches[2]).$($Matches[3])"
    $target = [version]"$version.0"
    if ($target -le $installed) {
        $null = Show-UpdateMessage 'Установлена последняя версия NoxPlayer.'
        return
    }

    $name = "NoxPlayer_Setup_$version.exe"
    $assets = @($release.assets | Where-Object { $_.name -ceq $name -and $_.state -eq 'uploaded' })
    if ($assets.Count -ne 1 -or $assets[0].digest -cnotmatch '\Asha256:([a-f0-9]{64})\z') {
        throw 'Для установщика не найдена контрольная сумма SHA-256.'
    }
    $expectedHash = $Matches[1]

    if ((Show-UpdateMessage "Доступен NoxPlayer $version. Скачать и установить обновление? Во время установки плеер закроется." 'YesNo' 'Question') -ne 'Yes') {
        return
    }

    $workDir = Join-Path ([IO.Path]::GetTempPath()) ('NoxPlayer-update-' + [guid]::NewGuid().ToString('N'))
    New-Item -Path $workDir -ItemType Directory | Out-Null
    $installer = Join-Path $workDir $name
    Write-Host "Скачивание NoxPlayer $version…"
    Invoke-WebRequest -Uri "https://github.com/$repo/releases/download/v$version/$name" -UseBasicParsing -OutFile $installer -TimeoutSec 300
    $installerFile = [IO.File]::OpenRead($installer)
    if ((Get-FileHash -InputStream $installerFile -Algorithm SHA256).Hash -ne $expectedHash) {
        throw 'Контрольная сумма установщика не совпала.'
    }
    if ([version](Get-Item -LiteralPath $player).VersionInfo.FileVersion -ge $target) {
        $null = Show-UpdateMessage 'Плеер уже обновлён.'
        return
    }

    Write-Host 'Установка обновления…'
    $arguments = '/SP- /SILENT /SUPPRESSMSGBOXES /CLOSEAPPLICATIONS /NOFORCECLOSEAPPLICATIONS /NORESTARTAPPLICATIONS /NORESTART /RESTARTEXITCODE=3010 /DIR="{0}"' -f $installDir
    $setup = Start-Process -FilePath $installer -ArgumentList $arguments -WorkingDirectory $workDir -Wait -PassThru
    if ($setup.ExitCode -eq 3010) {
        $null = Show-UpdateMessage 'Для завершения обновления требуется перезагрузка Windows.'
        return
    }
    if ($setup.ExitCode -ne 0 -or [version](Get-Item -LiteralPath $player).VersionInfo.FileVersion -ne $target) {
        throw "Установка не завершена. Код установщика: $($setup.ExitCode)."
    }
    Start-Process -FilePath $player -WorkingDirectory $installDir
}
catch {
    $null = Show-UpdateMessage ("Не удалось обновить NoxPlayer. " + $_.Exception.Message) 'OK' 'Error'
}
finally {
    if ($installerFile) { $installerFile.Dispose() }
    if ($workDir) { Remove-Item -LiteralPath $workDir -Recurse -Force -ErrorAction SilentlyContinue }
    if ($ownsMutex) { $mutex.ReleaseMutex() }
    $mutex.Dispose()
}
