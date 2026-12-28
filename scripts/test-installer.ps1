param(
    [Parameter(Mandatory)][string]$Installer,
    [switch]$Upgrade,
    [ValidateSet('1.1.0', '1.6.14', '1.6.19')][string]$UpgradeFrom = '1.1.0',
    [string]$BridgeInstaller,
    [string]$Browser
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$Installer = (Resolve-Path $Installer).Path
$work = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString())
$dest = Join-Path $work 'NoxPlayer installation'
$player = Join-Path $dest 'NoxPlayer.exe'
$uninstaller = Join-Path $dest 'unins000.exe'
New-Item -ItemType Directory -Path $work | Out-Null

function Install-Package([string]$package, [string]$directory = $dest) {
    $options = '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR="' + $directory + '"'
    $setup = Start-Process $package -ArgumentList $options -Wait -PassThru
    if ($setup.ExitCode -ne 0) { throw "Setup failed with code $($setup.ExitCode): $package" }
}

try {
    if ($Upgrade) {
        $baseline = Join-Path $work "NoxPlayer_Setup_$UpgradeFrom.exe"
        if ($UpgradeFrom -eq '1.6.19') {
            $asset = 'v1.6.19/NoxPlayer_Setup_1.6.19.exe'
            $hash = '737dc2ac270254d03aed493095895d84b878a040b2b6038c71fc49e0fcfe74d8'
        } elseif ($UpgradeFrom -eq '1.6.14') {
            $asset = 'v1.6.14/NoxPlayer_Setup_1.6.14.exe'
            $hash = '8878e6bdb9be0d85cdb67492899bff82744a7d978a35ffb8e3dfa2608aa910bd'
        } else {
            $asset = 'v1.6.3/NoxPlayer-test-baseline-setup-1.1.0.exe'
            $hash = '6e3acd18772b5ed12f4b171b314f2c74117c75dd2238bb64af78ad15549521bd'
        }
        Invoke-WebRequest -Uri "https://github.com/evgen8246/NoxPlayer/releases/download/$asset" -OutFile $baseline
        if ((Get-FileHash -LiteralPath $baseline -Algorithm SHA256).Hash -ne $hash) {
            throw "Unexpected checksum for the NoxPlayer $UpgradeFrom installer."
        }
        Install-Package $baseline
        if ((Get-Item -LiteralPath $player).VersionInfo.ProductVersion -ne "$UpgradeFrom.0") {
            throw "The baseline installation is not version $UpgradeFrom."
        }
    }

    Install-Package $Installer
    if ($UpgradeFrom -eq '1.6.19' -and $Upgrade) {
        # Both builds may report the same version during the refactor.
        $candidate = Join-Path $PSScriptRoot '../dist/NoxPlayer.exe'
        if ((Get-FileHash $player).Hash -ne (Get-FileHash $candidate).Hash) {
            throw 'Setup did not replace the baseline executable with the candidate.'
        }
    }
    $basename = [IO.Path]::GetFileName($Installer)
    if ($basename -notmatch '^NoxPlayer_Setup_(\d+\.\d+\.\d+)\.exe$') {
        throw 'Installer name does not contain a release version.'
    }
    $expectedVersion = $Matches[1] + '.0'
    if ((Get-Item -LiteralPath $player).VersionInfo.ProductVersion -ne $expectedVersion) {
        throw "Installed executable does not report version $expectedVersion."
    }
    # Parse the installed file as the Settings button does. Re-encoding a copy can hide a missing BOM.
    $updater = Join-Path $dest 'update-player.ps1'
    & powershell.exe -NoProfile -NonInteractive -Command {
        param($path)
        $tokens = $null
        $parseErrors = $null
        $script = [System.Management.Automation.Language.Parser]::ParseFile($path, [ref]$tokens, [ref]$parseErrors)
        if ($parseErrors.Count -or $script.Extent.Text -cne [IO.File]::ReadAllText($path)) { exit 1 }
    } -Args $updater
    if ($LASTEXITCODE) { throw 'Windows PowerShell could not read the installed updater as UTF-8.' }

    $classes = 'HKLM:\Software\Classes'
    $capabilities = 'HKLM:\Software\NoxPlayer\Capabilities'
    $registered = Get-Item 'HKLM:\Software\RegisteredApplications'
    if ($registered.GetValue('NoxPlayer') -ne 'Software\NoxPlayer\Capabilities') {
        throw 'NoxPlayer was not registered as a default-app candidate.'
    }
    $fileAssociations = Get-Item "$capabilities\FileAssociations"
    foreach ($ext in '.mp4', '.mkv', '.avi', '.mov', '.webm', '.ts', '.m4v', '.mpg', '.mpeg', '.m2ts', '.wmv', '.flv', '.ogv', '.vob') {
        $openWith = Get-Item "$classes\$ext\OpenWithProgids"
        if ($fileAssociations.GetValue($ext) -ne 'NoxPlayer.Video' -or
            'NoxPlayer.Video' -notin $openWith.GetValueNames()) {
            throw "Association for $ext was not registered."
        }
    }
    $command = (Get-Item "$classes\NoxPlayer.Video\shell\open\command").GetValue('')
    if ($command -ne ('"' + $player + '" "%1"')) {
        throw "Unexpected open command: $command"
    }
    $icon = (Get-Item "$classes\NoxPlayer.Video\DefaultIcon").GetValue('')
    if ($icon -ne ('"' + $player + '",0')) {
        throw "Unexpected video icon: $icon"
    }

    $uninstallers = @(Get-ChildItem -LiteralPath $dest -Filter 'unins*.exe')
    if ($uninstallers.Count -ne 1 -or $uninstallers[0].FullName -ne $uninstaller) {
        throw 'Expected a single uninstaller in the installation directory.'
    }

    $bundled = Join-Path $dest 'browser_extension'
    $folders = @($bundled)
    if ($BridgeInstaller) {
        $standalone = Join-Path $work 'Standalone Bridge'
        Install-Package (Resolve-Path -LiteralPath $BridgeInstaller).Path $standalone
        $folders += $standalone
    }
    foreach ($file in 'manifest.json', 'background.js', 'popup.html', 'popup.js', 'stream-label.js', 'install.bat', 'install.ps1') {
        $sourceHash = (Get-FileHash -LiteralPath (Join-Path $PSScriptRoot "../browser_extension/$file")).Hash
        foreach ($folder in $folders) {
            if ((Get-FileHash -LiteralPath (Join-Path $folder $file)).Hash -ne $sourceHash) {
                throw "Incorrect Bridge file in ${folder}: $file"
            }
        }
    }
    if ($BridgeInstaller) {
        $removed = Start-Process (Join-Path $standalone 'unins000.exe') -ArgumentList '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -Wait -PassThru
        if ($removed.ExitCode -ne 0 -or (Test-Path -LiteralPath (Join-Path $standalone 'manifest.json')) -or
            !(Test-Path -LiteralPath (Join-Path $bundled 'install.ps1'))) {
            throw 'Standalone Bridge removal failed or affected the bundled copy.'
        }
    }

    # Exercise the real registration command against the installed executable.
    $hostKey = 'HKCU:\Software\Google\Chrome\NativeMessagingHosts\com.miniplayer.bridge'
    if (Test-Path -LiteralPath $hostKey) { throw 'The installer test requires a clean Native Messaging registry.' }
    $previousConfig = $env:NOXPLAYER_CONFIG_DIR
    $env:NOXPLAYER_CONFIG_DIR = Join-Path $work 'Bridge settings'
    try {
        $extensionId = 'abcdefghijklmnopabcdefghijklmnop'
        $registration = Start-Process $player -ArgumentList '--register-chrome-store', $extensionId -Wait -PassThru
        if ($registration.ExitCode -ne 0) { throw 'Installed player could not register Native Messaging.' }
        $manifestPath = (Get-Item -LiteralPath $hostKey).GetValue('')
        if ($manifestPath -ne (Join-Path $env:NOXPLAYER_CONFIG_DIR 'native_host_chrome.json')) {
            throw "Unexpected Native Messaging manifest path: $manifestPath"
        }
        $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
        if ($manifest.name -ne 'com.miniplayer.bridge' -or $manifest.type -ne 'stdio' -or
            $manifest.path -ne $player -or @($manifest.allowed_origins).Count -ne 1 -or
            $manifest.allowed_origins[0] -ne "chrome-extension://$extensionId/") {
            throw 'Native Messaging manifest does not point to the installed player and expected extension.'
        }
        if ($Browser) {
            $ffmpeg = Join-Path $PSScriptRoot '../third_party/mpv/bin/ffmpeg.exe'
            & $ffmpeg -nostdin -hide_banner -loglevel error -f lavfi -i 'testsrc2=size=160x90:rate=10' -t 4 -c:v libvpx (Join-Path $work 'browser-test.webm')
            if ($LASTEXITCODE) { throw 'Could not create browser playback fixture.' }
            & node (Join-Path $PSScriptRoot 'test-installed-bridge.cjs') (Resolve-Path $Browser).Path $player (Join-Path $dest 'browser_extension') $work
            if ($LASTEXITCODE) { throw 'Installed Bridge browser test failed.' }
        }
    } finally {
        $env:NOXPLAYER_CONFIG_DIR = $previousConfig
        if (Test-Path -LiteralPath $hostKey) { Remove-Item -LiteralPath $hostKey }
    }

    & (Join-Path $PSScriptRoot 'test-windows.ps1') -Player $player -UrlTest
}
finally {
    if (Test-Path -LiteralPath $uninstaller) {
        $removed = Start-Process $uninstaller -ArgumentList '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -Wait -PassThru
        if ($removed.ExitCode -ne 0 -or (Test-Path -LiteralPath $player)) { throw 'Uninstall failed.' }
        if ((Test-Path -LiteralPath 'HKLM:\Software\Classes\NoxPlayer.Video') -or
            (Get-Item 'HKLM:\Software\RegisteredApplications').GetValue('NoxPlayer')) {
            throw 'Uninstall left a registered NoxPlayer association.'
        }
        $openWith = Get-Item 'HKLM:\Software\Classes\.mkv\OpenWithProgids' -ErrorAction SilentlyContinue
        if ($openWith -and 'NoxPlayer.Video' -in $openWith.GetValueNames()) {
            throw 'Uninstall left NoxPlayer in Open with.'
        }
    }
    Remove-Item -LiteralPath $work -Recurse -Force
}
