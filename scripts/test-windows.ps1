param([string]$Player = 'dist/NoxPlayer.exe', [string]$ThumbnailTest)

$ErrorActionPreference = 'Stop'
$Player = (Resolve-Path $Player).Path
$work = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString())
$sample = Join-Path $work 'smoke.y4m'
$config = Join-Path $work 'config'
$previousConfig = $env:NOXPLAYER_CONFIG_DIR
$env:NOXPLAYER_CONFIG_DIR = $config
$log = Join-Path $config 'mpv.log'
$process = $null
New-Item -ItemType Directory -Path $work | Out-Null
try {
    # YUV4MPEG2 allows generating silent video without a codec tool.
    $stream = [IO.File]::Create($sample)
    try {
        $header = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F25:1 Ip A1:1 C420jpeg`n")
        $frame = [Text.Encoding]::ASCII.GetBytes("FRAME`n")
        $pixels = [byte[]]::new(6144)
        for ($i = 0; $i -lt $pixels.Length; $i++) { $pixels[$i] = 128 }
        $stream.Write($header, 0, $header.Length)
        for ($i = 0; $i -lt 50; $i++) {
            $pixels[0] = 32 + $i
            $stream.Write($frame, 0, $frame.Length)
            $stream.Write($pixels, 0, $pixels.Length)
        }
    }
    finally { $stream.Dispose() }

    $ffmpeg = Join-Path (Split-Path $Player) 'ffmpeg.exe'
    $preview = Join-Path $work 'preview.png'
    & $ffmpeg -nostdin -hide_banner -loglevel error -ss 1 -i $sample -frames:v 1 -y $preview
    if ($LASTEXITCODE -ne 0 -or !(Test-Path $preview) -or (Get-Item $preview).Length -lt 8) {
        throw 'FFmpeg did not extract a preview frame.'
    }

    $folder = New-Item -ItemType Directory -Path (Join-Path $work 'media files')
    $first = Join-Path $folder.FullName '2.mkv'
    & $ffmpeg -nostdin -hide_banner -loglevel error -i $sample -c:v ffv1 -y $first
    if ($LASTEXITCODE -ne 0) { throw 'Failed to encode the sample Matroska video.' }
    Copy-Item $first (Join-Path $folder.FullName '10.mkv')

    if ($ThumbnailTest) {
        & $ThumbnailTest $first (Join-Path $folder.FullName '10.mkv')
        if ($LASTEXITCODE -ne 0) { throw 'Thumbnail worker regression test failed.' }
    }

    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class NoxSmokeWindow {
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool PostMessage(IntPtr hwnd, uint message, UIntPtr wParam, IntPtr lParam);
}
'@

    function Wait-ForPlayback($title, $restarts) {
        for ($i = 0; $i -lt 60; $i++) {
            $process.Refresh()
            if ($process.HasExited) { throw "Player exited before playback with code $($process.ExitCode)." }
            if ($process.MainWindowTitle -like "$title*NoxPlayer" -and (Test-Path $log)) {
                $count = @(Select-String -LiteralPath $log -Pattern '[info] Playback restarted' -SimpleMatch).Count
                if ($count -ge $restarts) { return }
            }
            Start-Sleep -Milliseconds 500
        }
        throw "Playback timed out waiting for $title. Window handle $($process.MainWindowHandle). Title '$($process.MainWindowTitle)'. Log present: $(Test-Path $log)."
    }

    $process = Start-Process -FilePath $Player -ArgumentList ('"' + $folder.FullName + '"') -PassThru
    Wait-ForPlayback '2.mkv' 1
    # WM_KEYDOWN and VK_NEXT exercise the player's Page Down handler.
    if (![NoxSmokeWindow]::PostMessage($process.MainWindowHandle, 0x0100, [UIntPtr]0x22, [IntPtr]0)) {
        throw 'Could not post Page Down to the player.'
    }
    Wait-ForPlayback '10.mkv' 2
    if (!$process.CloseMainWindow() -or !$process.WaitForExit(15000) -or $process.ExitCode -ne 0) {
        throw 'Player did not close cleanly.'
    }
    $settings = Join-Path $config 'player.ini'
    if (!(Test-Path $settings) -or
        !(Select-String -LiteralPath $settings -Pattern '^volume=\d+(\.\d+)?$' -Quiet) -or
        (Get-ChildItem -LiteralPath $config -Filter 'player.*.tmp')) {
        throw 'Player settings were not saved or a temporary settings file remains.'
    }
}
finally {
    $env:NOXPLAYER_CONFIG_DIR = $previousConfig
    if ($process -and !$process.HasExited) { $process.Kill(); $process.WaitForExit() }
    if (Test-Path $log) { Get-Content -LiteralPath $log -Tail 40 }
    Remove-Item -LiteralPath $work -Recurse -Force
}
