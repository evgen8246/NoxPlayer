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
New-Item -ItemType Directory -Path $config -Force | Out-Null
# Seed a preference in the format written by 1.0.0.
Set-Content -LiteralPath (Join-Path $config 'player.ini') -Value 'volume=37.0' -Encoding ascii
try {
    # YUV4MPEG2 allows generating silent video without a codec tool.
    $stream = [IO.File]::Create($sample)
    try {
        $header = [Text.Encoding]::ASCII.GetBytes("YUV4MPEG2 W64 H64 F25:1 Ip A1:1 C420jpeg`n")
        $frame = [Text.Encoding]::ASCII.GetBytes("FRAME`n")
        $pixels = [byte[]]::new(6144)
        for ($i = 0; $i -lt $pixels.Length; $i++) { $pixels[$i] = 128 }
        $stream.Write($header, 0, $header.Length)
        for ($i = 0; $i -lt 400; $i++) {
            $pixels[0] = 32 + ($i % 150)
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
using System.Text;
public static class NoxSmokeWindow {
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool PostMessage(IntPtr hwnd, uint message, UIntPtr wParam, IntPtr lParam);

    [StructLayout(LayoutKind.Sequential)]
    private struct Rect { public int Left, Top, Right, Bottom; }
    private delegate bool EnumWindow(IntPtr hwnd, IntPtr context);

    [DllImport("user32.dll")]
    private static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
    [DllImport("user32.dll")]
    private static extern bool EnumThreadWindows(uint id, EnumWindow callback, IntPtr context);
    [DllImport("user32.dll")]
    private static extern IntPtr GetWindow(IntPtr hwnd, uint command);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern int GetClassName(IntPtr hwnd, StringBuilder name, int capacity);
    [DllImport("user32.dll")]
    private static extern bool GetClientRect(IntPtr hwnd, out Rect rect);
    [DllImport("user32.dll")]
    private static extern uint GetDpiForWindow(IntPtr hwnd);

    [DllImport("user32.dll")]
    private static extern bool GetWindowRect(IntPtr hwnd, out Rect rect);
    [DllImport("user32.dll", SetLastError = true)]
    private static extern bool SetWindowPos(IntPtr hwnd, IntPtr after, int x, int y, int width, int height, uint flags);

    public static bool MoveAndResize(IntPtr hwnd) {
        if (!GetWindowRect(hwnd, out Rect rect)) return false;
        const uint noZOrderOrActivation = 0x0004 | 0x0010;
        double scale = GetDpiForWindow(hwnd) / 96.0;
        return scale > 0 &&
            SetWindowPos(hwnd, IntPtr.Zero, rect.Left + 8, rect.Top + 8, 0, 0, noZOrderOrActivation | 0x0001) &&
            SetWindowPos(hwnd, IntPtr.Zero, 0, 0, (int)Math.Round(560 * scale), (int)Math.Round(440 * scale),
                         noZOrderOrActivation | 0x0002);
    }

    public static IntPtr FindOverlay(IntPtr owner) {
        IntPtr overlay = IntPtr.Zero;
        EnumThreadWindows(GetWindowThreadProcessId(owner, out _), (hwnd, _) => {
            if (GetWindow(hwnd, 4) != owner) return true; // GW_OWNER
            var name = new StringBuilder(128);
            GetClassName(hwnd, name, name.Capacity);
            if (name.ToString() != "MiniPlayerOverlayWindowClass") return true;
            overlay = hwnd;
            return false;
        }, IntPtr.Zero);
        return overlay;
    }

    // Follow the HUD's DIP layout and deliver mouse messages to its window.
    public static bool SendTimelineMouse(IntPtr hwnd, uint message, double fraction) {
        if (hwnd == IntPtr.Zero || !GetClientRect(hwnd, out Rect rect)) return false;
        double scale = GetDpiForWindow(hwnd) / 96.0;
        if (scale <= 0) return false;
        double width = (rect.Right - rect.Left) / scale;
        double maxPad = Math.Min(160, Math.Max(12, (width - 64 - 258 - 24 - 100) / 2));
        double pad = Math.Min(maxPad, Math.Max(12, width * 0.125));
        double left = pad + 64 + 12;
        double right = width - pad - 258 - 12;
        bool showTimes = right - left >= 210;
        left += showTimes ? 72 : 20;
        right -= showTimes ? 78 : 20;
        if (right <= left) return false;
        int x = (int)Math.Round((left + (right - left) * fraction) * scale);
        int y = rect.Bottom - (int)Math.Round((28 + 32) * scale);
        var position = new IntPtr((y << 16) | (x & 0xFFFF));
        return PostMessage(hwnd, message, new UIntPtr(message == 0x0202 ? 0u : 1u), position);
    }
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
    $watchLater = Join-Path $config 'watch_later'
    # libmpv may already have saved the previous playlist item.
    $previousEntries = @(Get-ChildItem -LiteralPath $watchLater -File | ForEach-Object Name)
    if (![NoxSmokeWindow]::PostMessage($process.MainWindowHandle, 0x0100, [UIntPtr]0x20, [IntPtr]0)) {
        throw 'Could not pause playback before scrubbing.'
    }
    if (![NoxSmokeWindow]::MoveAndResize($process.MainWindowHandle)) {
        throw 'Could not move and resize the playback window.'
    }
    $overlay = [NoxSmokeWindow]::FindOverlay($process.MainWindowHandle)
    if (![NoxSmokeWindow]::SendTimelineMouse($overlay, 0x0201, 0.25)) {
        throw 'Could not press the playback timeline.'
    }
    Wait-ForPlayback '10.mkv' 3
    if (![NoxSmokeWindow]::SendTimelineMouse($overlay, 0x0200, 0.50) -or
        ![NoxSmokeWindow]::SendTimelineMouse($overlay, 0x0202, 0.75)) {
        throw 'Could not drag and release the playback timeline.'
    }
    Wait-ForPlayback '10.mkv' 4
    if (!$process.CloseMainWindow() -or !$process.WaitForExit(15000) -or $process.ExitCode -ne 0) {
        throw 'Player did not close cleanly.'
    }
    function Get-TestResumeEntry() {
        Get-ChildItem -LiteralPath $watchLater -File |
            Where-Object { $_.Name -notin $previousEntries } |
            Select-String -Pattern '^start=(\d+(?:\.\d+)?)$'
    }

    $entry = @(Get-TestResumeEntry)
    if ($entry.Count -ne 1) { throw 'Expected one new resume entry after scrubbing.' }
    $position = [double]::Parse($entry[0].Matches[0].Groups[1].Value, [Globalization.CultureInfo]::InvariantCulture)
    if ([Math]::Abs($position - 12.0) -gt 0.2) {
        throw "Expected the final timeline position near 12 seconds. Saved position: $position"
    }
    Write-Host "Verified timeline drag and persisted seek position: $position s."

    $writtenAt = (Get-Item -LiteralPath $entry[0].Path).LastWriteTimeUtc
    $restartCount = @(Select-String -LiteralPath $log -Pattern '[info] Playback restarted' -SimpleMatch).Count
    $reopenedFile = Join-Path $folder.FullName '10.mkv'
    $process = Start-Process -FilePath $Player -ArgumentList ('"' + $reopenedFile + '"') -PassThru
    Wait-ForPlayback '10.mkv' ($restartCount + 1)
    if (!$process.CloseMainWindow() -or !$process.WaitForExit(15000) -or $process.ExitCode -ne 0) {
        throw 'Player did not close cleanly after reopening the file.'
    }
    $entry = @(Get-TestResumeEntry)
    if ($entry.Count -ne 1 -or (Get-Item -LiteralPath $entry[0].Path).LastWriteTimeUtc -le $writtenAt) {
        throw 'Reopened playback did not write a fresh resume entry.'
    }
    $resumed = [double]::Parse($entry[0].Matches[0].Groups[1].Value, [Globalization.CultureInfo]::InvariantCulture)
    if ($resumed -lt 11.8 -or $resumed -gt 14.5) {
        throw "Reopened playback did not resume near the saved position. Saved position: $resumed"
    }
    Write-Host "Verified playback resumes after reopening the file: $resumed s."
    $settings = Join-Path $config 'player.ini'
    if (!(Test-Path $settings) -or
        !(Select-String -LiteralPath $settings -Pattern '^volume=37(?:\.0+)?$' -Quiet) -or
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
