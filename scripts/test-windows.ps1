param([string]$Player = 'dist/NoxPlayer.exe')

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

    $process = Start-Process -FilePath $Player -ArgumentList ('"' + $sample + '"') -PassThru
    $playing = $false
    for ($i = 0; $i -lt 60; $i++) {
        $process.Refresh()
        if ($process.HasExited) { throw "Player exited before playback with code $($process.ExitCode)." }
        if ($process.MainWindowTitle -like 'smoke.y4m*NoxPlayer' -and (Test-Path $log)) {
            if (Select-String -LiteralPath $log -Pattern '[info] Playback restarted' -SimpleMatch -Quiet) {
                $playing = $true
                break
            }
        }
        Start-Sleep -Milliseconds 500
    }
    if (!$playing) {
        throw "Playback timed out. Window handle $($process.MainWindowHandle). Title '$($process.MainWindowTitle)'. Log present: $(Test-Path $log)."
    }
    if (!$process.CloseMainWindow() -or !$process.WaitForExit(15000) -or $process.ExitCode -ne 0) {
        throw 'Player did not close cleanly.'
    }
}
finally {
    $env:NOXPLAYER_CONFIG_DIR = $previousConfig
    if ($process -and !$process.HasExited) { $process.Kill(); $process.WaitForExit() }
    if (Test-Path $log) { Get-Content -LiteralPath $log -Tail 40 }
    Remove-Item -LiteralPath $work -Recurse -Force
}
