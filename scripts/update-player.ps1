param([long]$Dialog = 0, [string]$ResultPath)

$ProgressPreference = "SilentlyContinue"
$ErrorActionPreference = 'Stop'

Add-Type -Namespace NoxPlayer -Name UpdatePaths -MemberDefinition @'
    [System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
    public static extern uint GetLongPathName(string path, System.Text.StringBuilder output, uint capacity);

    public enum Notice { Info = 1, Error, Offer, Busy }

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct CopyData {
        public IntPtr kind;
        public int bytes;
        public string text;
    }

    [DllImport("user32.dll")]
    private static extern IntPtr SendMessageTimeoutW(IntPtr window, uint message, IntPtr sender,
        ref CopyData data, uint flags, uint timeout, out IntPtr result);

    public static bool Notify(IntPtr window, int pid, Notice kind, string text) {
        var data = new CopyData { kind = (IntPtr)kind, bytes = text.Length * 2, text = text };
        // WM_COPYDATA copies the UTF-16 text into the dialog process. Closing it declines the offer.
        while (true) {
            IntPtr reply;
            if (SendMessageTimeoutW(window, 0x4A, (IntPtr)pid, ref data, 2, 5000, out reply) == IntPtr.Zero)
                return false;
            if (kind != Notice.Offer || reply != (IntPtr)2) return reply == (IntPtr)1;
            System.Threading.Thread.Sleep(250);
        }
    }

    [System.Runtime.InteropServices.DllImport("user32.dll")]
    public static extern bool PostMessageW(IntPtr window, uint message, IntPtr sender, IntPtr value);
'@

function Send-UpdateProgress([int]$percent) {
    if ($Dialog) {
        $null = [NoxPlayer.UpdatePaths]::PostMessageW([IntPtr]$Dialog, 0x802A, [IntPtr]$PID, [IntPtr]$percent)
    }
}

function Save-Installer($url, $path) {
    $request = [Net.WebRequest]::Create($url)
    $request.Timeout = 300000
    $response = $inputStream = $output = $null
    try {
        $response = $request.GetResponse()
        $inputStream = $response.GetResponseStream()
        $output = [IO.File]::Create($path)
        $buffer = New-Object byte[] 131072
        $last = 0
        while (($count = $inputStream.Read($buffer, 0, $buffer.Length)) -gt 0) {
            $output.Write($buffer, 0, $count)
            if ($response.ContentLength -le 0) { continue }
            $percent = [Math]::Floor(100.0 * $output.Position / $response.ContentLength)
            if ($percent -gt $last) {
                Send-UpdateProgress $percent
                $last = $percent
            }
        }
        Send-UpdateProgress 100
    }
    finally {
        if ($output) { $output.Dispose() }
        if ($inputStream) { $inputStream.Dispose() }
        if ($response) { $response.Dispose() }
    }
}

function Get-LongPath($path) {
    if (!$path) { return }
    $output = New-Object System.Text.StringBuilder 32768
    $length = [NoxPlayer.UpdatePaths]::GetLongPathName($path, $output, $output.Capacity)
    if ($length -gt 0 -and $length -lt $output.Capacity) { $output.ToString().TrimEnd('\') }
}

function Send-UpdateStatus($text, $kind = 'Info') {
    $sent = [NoxPlayer.UpdatePaths]::Notify([IntPtr]$Dialog, $PID, $kind, $text)
    # Setup normally closes the player. Keep the final result for the next Settings dialog.
    if (!$sent -and $approved -and $ResultPath -and $kind -in 'Info', 'Error') {
        try { [IO.File]::WriteAllText($ResultPath, "[Update]`r`n$kind=$text`r`n", [Text.Encoding]::Unicode) }
        catch { Write-Warning $_.Exception.Message }
    }
    return $sent
}

$mutex = New-Object System.Threading.Mutex($false, 'Local\NoxPlayer.Update')
$ownsMutex = $false
$approved = $false
$workDir = $null
$installerFile = $null
$failure = 'Не удалось запустить проверку обновлений.'
try {
    try { $ownsMutex = $mutex.WaitOne(0) }
    catch [System.Threading.AbandonedMutexException] { $ownsMutex = $true }
    if (!$ownsMutex) {
        $null = Send-UpdateStatus 'Проверка или установка обновления уже выполняется.'
        return
    }

    $installDir = Get-LongPath $PSScriptRoot
    if (!$installDir) {
        $null = Send-UpdateStatus 'Не удалось определить папку плеера.' Error
        return
    }
    $player = Join-Path $installDir 'NoxPlayer.exe'
    $registryPath = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{8F6A2C9D-4A9E-4B1E-9B0A-45D1C8E7A201}_is1'
    $registration = Get-ItemProperty -LiteralPath $registryPath -ErrorAction SilentlyContinue
    if ((Get-LongPath $registration.InstallLocation) -ne $installDir -or
        !(Test-Path -LiteralPath $player -PathType Leaf)) {
        $null = Send-UpdateStatus 'Автообновление доступно только после установки NoxPlayer.'
        return
    }

    $installed = [version](Get-Item -LiteralPath $player).VersionInfo.FileVersion
    $releases = 'https://github.com/evgen8246/NoxPlayer/releases'
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $failure = 'Не удалось проверить обновления. Проверьте подключение к интернету.'
    $checksums = (Invoke-WebRequest -Uri "$releases/latest/download/SHA256SUMS.txt" -UseBasicParsing -TimeoutSec 20).Content
    if ($checksums -is [byte[]]) { $checksums = [Text.Encoding]::ASCII.GetString($checksums) }
    $entries = [regex]::Matches($checksums, '(?m)^([a-f0-9]{64})  (NoxPlayer_Setup_([0-9]+\.[0-9]+\.[0-9]+)\.exe)\r?$')
    if ($entries.Count -ne 1) {
        $null = Send-UpdateStatus 'Не удалось определить контрольную сумму установщика.' Error
        return
    }
    $expectedHash = $entries[0].Groups[1].Value
    $name = $entries[0].Groups[2].Value
    $version = $entries[0].Groups[3].Value
    $target = [version]"$version.0"
    if ($target -le $installed) {
        $null = Send-UpdateStatus 'Установлена последняя версия NoxPlayer.'
        return
    }

    $approved = Send-UpdateStatus "Доступен NoxPlayer $version.`r`nПри установке плеер закроется." Offer
    if (!$approved) { return }

    $failure = 'Не удалось скачать обновление. Повторите попытку.'
    $workDir = Join-Path ([IO.Path]::GetTempPath()) ('NoxPlayer-update-' + [guid]::NewGuid().ToString('N'))
    New-Item -Path $workDir -ItemType Directory | Out-Null
    $installer = Join-Path $workDir $name
    Save-Installer "$releases/download/v$version/$name" $installer
    $failure = 'Не удалось проверить установщик.'
    $null = Send-UpdateStatus 'Проверяем установщик…' Busy
    $installerFile = [IO.File]::OpenRead($installer)
    if ((Get-FileHash -InputStream $installerFile -Algorithm SHA256).Hash -ne $expectedHash) {
        $null = Send-UpdateStatus 'Контрольная сумма не совпала. Установка отменена.' Error
        return
    }
    if ([version](Get-Item -LiteralPath $player).VersionInfo.FileVersion -ge $target) {
        $null = Send-UpdateStatus 'Плеер уже обновлён.'
        return
    }

    $failure = 'Установка отменена или не удалось запустить установщик.'
    $null = Send-UpdateStatus 'Устанавливаем обновление…' Busy
    $arguments = '/SP- /VERYSILENT /SUPPRESSMSGBOXES /CLOSEAPPLICATIONS /NOFORCECLOSEAPPLICATIONS /NORESTARTAPPLICATIONS /NORESTART /RESTARTEXITCODE=3010 /DIR="{0}"' -f $installDir
    $setup = Start-Process -FilePath $installer -ArgumentList $arguments -WorkingDirectory $workDir -Wait -PassThru
    if ($setup.ExitCode -eq 3010) {
        $null = Send-UpdateStatus 'Для завершения обновления требуется перезагрузка Windows.'
        return
    }
    $failure = "Установка не завершена. Код установщика: $($setup.ExitCode)."
    if ($setup.ExitCode -ne 0 -or [version](Get-Item -LiteralPath $player).VersionInfo.FileVersion -ne $target) {
        $null = Send-UpdateStatus $failure Error
        return
    }
    $failure = 'Обновление установлено. Запустите плеер вручную.'
    $null = Send-UpdateStatus "NoxPlayer обновлён до версии $version."
    Start-Process -FilePath $player -WorkingDirectory $installDir
}
catch {
    $null = Send-UpdateStatus $failure Error
}
finally {
    if ($installerFile) { $installerFile.Dispose() }
    if ($workDir) { Remove-Item -LiteralPath $workDir -Recurse -Force -ErrorAction SilentlyContinue }
    if ($ownsMutex) { $mutex.ReleaseMutex() }
    $mutex.Dispose()
}
