param(
    [Parameter(Mandatory = $true)]
    [string]$ExtensionId
)

$ErrorActionPreference = 'Stop'

try {
    if ($ExtensionId -cnotmatch '\A[a-p]{32}\z') {
        throw 'Invalid Chrome Web Store extension ID.'
    }

    $chrome = @(
        foreach ($key in @(
            'HKCU:\Software\Microsoft\Windows\CurrentVersion\App Paths\chrome.exe',
            'HKLM:\Software\Microsoft\Windows\CurrentVersion\App Paths\chrome.exe',
            'HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\App Paths\chrome.exe'
        )) {
            $appPath = Get-Item -LiteralPath $key -ErrorAction SilentlyContinue
            if ($appPath) { $appPath.GetValue('') }
        }
        foreach ($root in $env:LOCALAPPDATA, $env:ProgramFiles, ${env:ProgramFiles(x86)}) {
            if ($root) { Join-Path $root 'Google\Chrome\Application\chrome.exe' }
        }
    ) | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) } | Select-Object -First 1

    if (!$chrome) {
        throw 'Google Chrome was not found. Install Chrome and open the NoxPlayer Bridge shortcut from the Start menu.'
    }

    $player = Join-Path $PSScriptRoot '..\NoxPlayer.exe'
    $registration = Start-Process -FilePath $player -ArgumentList @('--register-chrome-store', $ExtensionId) -Wait -PassThru
    if ($registration.ExitCode -ne 0) {
        throw "Could not register NoxPlayer Native Messaging (exit code $($registration.ExitCode))."
    }

    Start-Process -FilePath $chrome -ArgumentList "https://chromewebstore.google.com/detail/$ExtensionId"
} catch {
    Add-Type -AssemblyName System.Windows.Forms
    [void][System.Windows.Forms.MessageBox]::Show($_.Exception.Message, 'NoxPlayer Bridge')
    exit 1
}
