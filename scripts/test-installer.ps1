param(
    [Parameter(Mandatory)][string]$Installer,
    [switch]$Upgrade
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$Installer = (Resolve-Path $Installer).Path
$work = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString())
$dest = Join-Path $work 'NoxPlayer installation'
$player = Join-Path $dest 'NoxPlayer.exe'
$uninstaller = Join-Path $dest 'unins000.exe'
New-Item -ItemType Directory -Path $work | Out-Null

function Install-Package([string]$package) {
    $options = '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR="' + $dest + '"'
    $setup = Start-Process $package -ArgumentList $options -Wait -PassThru
    if ($setup.ExitCode -ne 0) { throw "Setup failed with code $($setup.ExitCode): $package" }
}

try {
    if ($Upgrade) {
        $baseline = Join-Path $work 'NoxPlayer_Setup_1.1.0.exe'
        Invoke-WebRequest -Uri 'https://github.com/evgen8246/NoxPlayer/releases/download/v1.1.0/NoxPlayer_Setup_1.1.0.exe' -OutFile $baseline
        if ((Get-FileHash -LiteralPath $baseline -Algorithm SHA256).Hash -ne
            '6e3acd18772b5ed12f4b171b314f2c74117c75dd2238bb64af78ad15549521bd') {
            throw 'Unexpected checksum for the NoxPlayer 1.1.0 installer.'
        }
        Install-Package $baseline
        if ((Get-Item -LiteralPath $player).VersionInfo.ProductVersion -ne '1.1.0.0') {
            throw 'The baseline installation is not version 1.1.0.'
        }
    }

    Install-Package $Installer
    $basename = [IO.Path]::GetFileName($Installer)
    if ($basename -notmatch '^NoxPlayer_Setup_(\d+\.\d+\.\d+)\.exe$') {
        throw 'Installer name does not contain a release version.'
    }
    $expectedVersion = $Matches[1] + '.0'
    if ((Get-Item -LiteralPath $player).VersionInfo.ProductVersion -ne $expectedVersion) {
        throw "Installed executable does not report version $expectedVersion."
    }
    $uninstallers = @(Get-ChildItem -LiteralPath $dest -Filter 'unins*.exe')
    if ($uninstallers.Count -ne 1 -or $uninstallers[0].FullName -ne $uninstaller) {
        throw 'Expected a single uninstaller in the installation directory.'
    }

    & (Join-Path $PSScriptRoot 'test-windows.ps1') -Player $player -UrlTest
}
finally {
    if (Test-Path -LiteralPath $uninstaller) {
        $removed = Start-Process $uninstaller -ArgumentList '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -Wait -PassThru
        if ($removed.ExitCode -ne 0 -or (Test-Path -LiteralPath $player)) { throw 'Uninstall failed.' }
    }
    Remove-Item -LiteralPath $work -Recurse -Force
}
