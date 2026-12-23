param(
    [Parameter(Mandatory)][string]$Player,
    [Parameter(Mandatory)][string]$Video,
    [string]$Baseline,
    [switch]$CompareRelease,
    [switch]$IncludeSpaced,
    [ValidateRange(1, 50)][int]$Runs = 5
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$Player = (Resolve-Path -LiteralPath $Player).Path
$Video = (Resolve-Path -LiteralPath $Video).Path
if ($Baseline) { $Baseline = (Resolve-Path -LiteralPath $Baseline).Path }
$work = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString())
$previousConfig = $env:NOXPLAYER_CONFIG_DIR

if (!('NoxLaunch' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;

public static class NoxLaunch {
    [DllImport("user32.dll")]
    static extern IntPtr SendMessageTimeout(IntPtr hwnd, uint msg, UIntPtr wp, IntPtr lp,
        uint flags, uint timeout, out UIntPtr result);

    // Times include process creation, the Windows loader and an actual WM_NULL
    // round trip. Playback uses the same flushed mpv event on both versions.
    public static long[] Measure(string exe, string video, string log, bool closeEarly) {
        var info = new ProcessStartInfo(exe) {
            UseShellExecute = false, WorkingDirectory = Path.GetDirectoryName(exe)
        };
        if (!closeEarly) info.ArgumentList.Add(video);
        var clock = Stopwatch.StartNew();
        using (var process = Process.Start(info)) {
            long window = -1, playback = -1;
            try {
                while (clock.ElapsedMilliseconds < 30000) {
                    if (process.HasExited) throw new Exception("Player exited during launch.");
                    if (window < 0) {
                        process.Refresh();
                        var hwnd = process.MainWindowHandle;
                        UIntPtr result;
                        if (hwnd != IntPtr.Zero &&
                            SendMessageTimeout(hwnd, 0, UIntPtr.Zero, IntPtr.Zero, 2, 50, out result) != IntPtr.Zero)
                            window = clock.ElapsedMilliseconds;
                    }
                    if (closeEarly && window >= 0) break;
                    if (!closeEarly && playback < 0 && File.Exists(log)) {
                        using (var stream = new FileStream(log, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
                        using (var reader = new StreamReader(stream)) {
                            if (reader.ReadToEnd().Contains("[info] Playback restarted"))
                                playback = clock.ElapsedMilliseconds;
                        }
                    }
                    if (window >= 0 && playback >= 0) break;
                    Thread.Sleep(2);
                }
                if (window < 0 || (!closeEarly && playback < 0)) throw new TimeoutException("Launch timeout.");
                if (!process.CloseMainWindow() || !process.WaitForExit(15000) || process.ExitCode != 0)
                    throw new Exception("Player failed to close after startup.");
                return new long[] { window, playback };
            } finally {
                if (!process.HasExited) { process.Kill(); process.WaitForExit(); }
            }
        }
    }
}
'@
}

function Measure-PlayerLaunch([string]$exe, [string]$name, [int]$iteration, [bool]$closeEarly) {
    $env:NOXPLAYER_CONFIG_DIR = Join-Path $work "$name-$iteration"
    New-Item -ItemType Directory -Path $env:NOXPLAYER_CONFIG_DIR | Out-Null
    $log = Join-Path $env:NOXPLAYER_CONFIG_DIR 'mpv.log'
    $ms = [NoxLaunch]::Measure($exe, $Video, $log, $closeEarly)
    if ($closeEarly) { return }
    Write-Host "Startup $name run=$iteration responsive_ms=$($ms[0]) playback_ms=$($ms[1])"
    if ($name -eq 'current') {
        $stages = @(Get-Content -LiteralPath $log | Where-Object { $_ -like '[[]startup[]]*' })
        foreach ($stage in $stages) { Write-Host $stage }
    }
    [pscustomobject]@{Name=$name; Window=$ms[0]; Playback=$ms[1]}
}

function Get-Median($values) {
    $ordered = @($values | Sort-Object)
    $middle = [int][Math]::Floor($ordered.Count / 2)
    if ($ordered.Count % 2) { return $ordered[$middle] }
    ($ordered[$middle - 1] + $ordered[$middle]) / 2
}

New-Item -ItemType Directory -Path $work | Out-Null
try {
    if ($CompareRelease) {
        $archive = Join-Path $work 'release.zip'
        Invoke-WebRequest 'https://github.com/evgen8246/NoxPlayer/releases/download/v1.6.3/NoxPlayer-test-baseline-1.3.0-win-x64.zip' -OutFile $archive
        if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne
            '24744c9bcccb0f6d7b95e45eaf48acab3a3787343a206aa32a5c89defe164e63') {
            throw 'Unexpected checksum for the NoxPlayer 1.3.0 portable package.'
        }
        Expand-Archive -LiteralPath $archive -DestinationPath (Join-Path $work 'release')
        $Baseline = Join-Path $work 'release/NoxPlayer.exe'
    }

    # Use the new build first, before any warm-up of shared system libraries.
    Measure-PlayerLaunch $Player 'current' 0 $false | Out-Null
    if ($Baseline) { Measure-PlayerLaunch $Baseline 'baseline' 0 $false | Out-Null }

    $intervals = if ($IncludeSpaced) { 0, 1250 } else { 0 }
    foreach ($gap in $intervals) {
        # Sleep outside the timer. Measure both immediate and spaced relaunches.
        $samples = foreach ($i in 1..$Runs) {
            $order = if ($i % 2) { 'current', 'baseline' } else { 'baseline', 'current' }
            foreach ($name in $order) {
                $exe = if ($name -eq 'current') { $Player } else { $Baseline }
                if (!$exe) { continue }
                if ($gap) { Start-Sleep -Milliseconds $gap }
                Measure-PlayerLaunch $exe $name ($i + $gap) $false
            }
        }
        foreach ($group in ($samples | Group-Object Name)) {
            $window = Get-Median $group.Group.Window
            $playback = Get-Median $group.Group.Playback
            Write-Host "Startup median $($group.Name) n=$Runs gap_ms=$gap responsive_ms=$window playback_ms=$playback"
        }
    }
    foreach ($i in 1..3) { Measure-PlayerLaunch $Player 'early-close' $i $true }
    Write-Host 'Verified three early exits during launch.'
} finally {
    $env:NOXPLAYER_CONFIG_DIR = $previousConfig
    Remove-Item -LiteralPath $work -Recurse -Force
}
