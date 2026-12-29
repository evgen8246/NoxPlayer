param([string]$Player = 'dist/NoxPlayer.exe', [string]$ThumbnailTest, [switch]$UrlTest)

$ErrorActionPreference = 'Stop'
$Player = (Resolve-Path $Player).Path
$work = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid().ToString())
$sample = Join-Path $work 'smoke.y4m'
$config = Join-Path $work 'config'
$previousConfig = $env:NOXPLAYER_CONFIG_DIR
$env:NOXPLAYER_CONFIG_DIR = $config
$log = Join-Path $config 'mpv.log'
$process = $null
$httpServer = $null
$httpsServer = $null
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

    $ffmpeg = Join-Path $PSScriptRoot '../third_party/mpv/bin/ffmpeg.exe'
    if (!(Test-Path $ffmpeg)) { $ffmpeg = Join-Path (Split-Path $Player) 'ffmpeg.exe' }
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
        $compareRelease = $env:GITHUB_ACTIONS -eq 'true' -and $env:GITHUB_REF_TYPE -ne 'tag'
        & (Join-Path $PSScriptRoot 'measure-startup.ps1') -Player $Player -Video $first -CompareRelease:$compareRelease -IncludeSpaced:$compareRelease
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

    [DllImport("user32.dll", EntryPoint = "SendMessageTimeoutW")]
    private static extern IntPtr PingWindow(IntPtr hwnd, uint message, UIntPtr wp, IntPtr lp,
                                           uint flags, uint timeout, out UIntPtr result);

    public static bool ExerciseResize(IntPtr hwnd) {
        double scale = GetDpiForWindow(hwnd) / 96.0;
        if (scale <= 0) return false;
        IntPtr overlay = FindOverlay(hwnd);
        if (overlay == IntPtr.Zero) return false;
        // Asynchronous changes keep a hung UI from blocking the test process.
        const uint flags = 0x4000 | 0x0010 | 0x0004 | 0x0002;
        for (int i = 0; i < 12; ++i) {
            int width = (int)Math.Round((i % 2 == 0 ? 920 : 800) * scale);
            int height = (int)Math.Round((i % 2 == 0 ? 560 : 500) * scale);
            // Alternate a normal resize with a request below the minimum on both axes.
            int requestedWidth = i % 2 == 0 ? width : (int)Math.Round(693 * scale);
            int requestedHeight = i % 2 == 0 ? height : (int)Math.Round(320 * scale);
            if (!SetWindowPos(hwnd, IntPtr.Zero, 0, 0, requestedWidth, requestedHeight, flags)) return false;
            bool resized = false;
            for (int attempt = 0; attempt < 100; ++attempt) {
                System.Threading.Thread.Sleep(20);
                if (GetWindowRect(hwnd, out Rect bounds) &&
                    bounds.Right - bounds.Left == width && bounds.Bottom - bounds.Top == height &&
                    GetClientRect(hwnd, out Rect client) && GetWindowRect(overlay, out Rect hud) &&
                    hud.Right - hud.Left == client.Right && hud.Bottom - hud.Top == client.Bottom) {
                    resized = true;
                    break;
                }
            }
            if (!resized) {
                GetWindowRect(hwnd, out Rect actual);
                GetWindowRect(overlay, out Rect layer);
                throw new Exception($"Expected {width}x{height}, window {actual.Right-actual.Left}x{actual.Bottom-actual.Top}, HUD {layer.Right-layer.Left}x{layer.Bottom-layer.Top}, scale {scale}");
            }
            if (PingWindow(hwnd, 0, UIntPtr.Zero, IntPtr.Zero, 2, 5000, out _) == IntPtr.Zero ||
                PingWindow(overlay, 0, UIntPtr.Zero, IntPtr.Zero, 2, 5000, out _) == IntPtr.Zero)
                return false;
        }
        return true;
    }

    [DllImport("user32.dll")]
    private static extern bool IsIconic(IntPtr hwnd);
    [DllImport("user32.dll")]
    private static extern bool ShowWindowAsync(IntPtr hwnd, int command);
    [DllImport("user32.dll")]
    private static extern bool ClientToScreen(IntPtr hwnd, ref Point point);

    [StructLayout(LayoutKind.Sequential)]
    private struct Point { public int X, Y; }
    private delegate bool MonitorVisitor(IntPtr monitor, IntPtr dc, ref Rect bounds, IntPtr data);
    [DllImport("user32.dll")]
    private static extern bool EnumDisplayMonitors(IntPtr dc, IntPtr clip, MonitorVisitor callback, IntPtr data);

    private static bool WaitForWindow(Func<bool> matches) {
        for (int i = 0; i < 150; ++i) {
            if (matches()) return true;
            System.Threading.Thread.Sleep(20);
        }
        return false;
    }

    private static bool OverlayAligned(IntPtr owner, IntPtr overlay) {
        var origin = new Point();
        return GetClientRect(owner, out Rect client) && ClientToScreen(owner, ref origin) &&
            GetWindowRect(overlay, out Rect hud) && hud.Left == origin.X && hud.Top == origin.Y &&
            hud.Right == origin.X + client.Right && hud.Bottom == origin.Y + client.Bottom;
    }

    public static int ExerciseMinimize(IntPtr owner) {
        IntPtr overlay = FindOverlay(owner);
        if (overlay == IntPtr.Zero || !GetWindowRect(owner, out Rect original)) return 0;
        var monitors = new System.Collections.Generic.List<Rect>();
        MonitorVisitor visit = (IntPtr monitor, IntPtr dc, ref Rect bounds, IntPtr data) => {
            monitors.Add(bounds);
            return true;
        };
        if (!EnumDisplayMonitors(IntPtr.Zero, IntPtr.Zero, visit, IntPtr.Zero) || monitors.Count == 0)
            return 0;
        try {
            foreach (Rect monitor in monitors) {
                int x = monitor.Left + 32, y = monitor.Top + 32;
                const uint asyncMove = 0x4000 | 0x0010 | 0x0004 | 0x0001;
                if (!SetWindowPos(owner, IntPtr.Zero, x, y, 0, 0, asyncMove) ||
                    !WaitForWindow(() => GetWindowRect(owner, out Rect window) &&
                        window.Left == x && window.Top == y && OverlayAligned(owner, overlay))) return 0;
                // SW_MINIMIZE exercises a real minimize, independent of automatic PiP.
                if (!ShowWindowAsync(owner, 6) ||
                    !WaitForWindow(() => IsIconic(owner) && !IsWindowVisible(overlay))) return 0;
                if (!ShowWindowAsync(owner, 9) ||
                    !WaitForWindow(() => !IsIconic(owner) && IsWindowVisible(overlay) &&
                        OverlayAligned(owner, overlay))) return 0;
                if (PingWindow(overlay, 0, UIntPtr.Zero, IntPtr.Zero, 2, 5000, out _) == IntPtr.Zero)
                    return 0;
            }
            return monitors.Count;
        } finally {
            if (IsIconic(owner)) ShowWindowAsync(owner, 9);
            SetWindowPos(owner, IntPtr.Zero, original.Left, original.Top, 0, 0,
                         0x4000 | 0x0010 | 0x0004 | 0x0001);
        }
    }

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

    [DllImport("user32.dll")]
    private static extern IntPtr GetDlgItem(IntPtr dialog, int id);
    [DllImport("user32.dll")]
    private static extern bool CheckDlgButton(IntPtr dialog, int id, uint checkedState);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr SendMessage(IntPtr hwnd, uint message, UIntPtr wParam, string text);

    [DllImport("user32.dll")]
    private static extern bool IsWindowVisible(IntPtr hwnd);

    public static bool ClickHome(IntPtr overlay, bool url) {
        if (!IsWindowVisible(overlay) || !GetClientRect(overlay, out Rect rect)) return false;
        double scale = GetDpiForWindow(overlay) / 96.0;
        double half = Math.Min(rect.Right * .45, 576 * scale);
        int x = (int)Math.Round(rect.Right / 2.0 + (url ? half - 252 * scale : -half + 80 * scale));
        int y = (int)Math.Round((url ? 110 : 210) * scale);
        return PostMessage(overlay, 0x0201, new UIntPtr(1), new IntPtr((y << 16) | x));
    }

    [DllImport("user32.dll", EntryPoint = "GetWindowLongW")]
    private static extern int GetWindowLong(IntPtr hwnd, int index);

    public static string Bounds(IntPtr hwnd) {
        if (!GetWindowRect(hwnd, out Rect rect)) return "";
        return $"{rect.Left},{rect.Top},{rect.Right},{rect.Bottom}";
    }

    public static bool IsCompactTopmost(IntPtr hwnd) {
        if (!GetWindowRect(hwnd, out Rect rect)) return false;
        double scale = GetDpiForWindow(hwnd) / 96.0;
        return (GetWindowLong(hwnd, -20) & 8) != 0 &&
            Math.Abs((rect.Right - rect.Left) / scale - 480) < 2 &&
            Math.Abs((rect.Bottom - rect.Top) / scale - 270) < 2;
    }

    public static IntPtr FindSettingsDialog(IntPtr owner) {
        IntPtr dialog = IntPtr.Zero;
        EnumThreadWindows(GetWindowThreadProcessId(owner, out _), (hwnd, _) => {
            if (GetWindow(hwnd, 4) != owner || GetDlgItem(hwnd, 1111) == IntPtr.Zero || !IsWindowVisible(hwnd))
                return true;
            dialog = hwnd;
            return false;
        }, IntPtr.Zero);
        return dialog;
    }

    public static bool EnablePictureInPicture(IntPtr dialog) {
        return CheckDlgButton(dialog, 1111, 1) && PostMessage(dialog, 0x0111, new UIntPtr(1), IntPtr.Zero);
    }

    public static bool HasUpdateButton(IntPtr dialog) {
        return IsWindowVisible(GetDlgItem(dialog, 1112)) && GetDlgItem(dialog, 1113) != IntPtr.Zero &&
            IsWindowVisible(GetDlgItem(dialog, 1114)) &&
            GetDlgItem(dialog, 1115) != IntPtr.Zero && !IsWindowVisible(GetDlgItem(dialog, 1115)) &&
            GetDlgItem(dialog, 1116) != IntPtr.Zero && !IsWindowVisible(GetDlgItem(dialog, 1116)) &&
            GetDlgItem(dialog, 1102) == IntPtr.Zero && GetDlgItem(dialog, 1103) == IntPtr.Zero &&
            GetDlgItem(dialog, 1104) == IntPtr.Zero && GetDlgItem(dialog, 1105) == IntPtr.Zero;
    }

    public static bool CheckPortableUpdateNotice(IntPtr dialog) {
        // BM_CLICK must return without a message box and the status label must contain text.
        return PingWindow(GetDlgItem(dialog, 1112), 0x00F5, UIntPtr.Zero, IntPtr.Zero, 2, 2000, out _) != IntPtr.Zero &&
            PingWindow(GetDlgItem(dialog, 1114), 0x000E, UIntPtr.Zero, IntPtr.Zero, 2, 2000, out var length) != IntPtr.Zero &&
            length != UIntPtr.Zero && !IsWindowVisible(GetDlgItem(dialog, 1113));
    }

    public static bool SendVideoDoubleClick(IntPtr overlay) {
        if (overlay == IntPtr.Zero || !GetClientRect(overlay, out Rect rect)) return false;
        int x = rect.Right / 2, y = rect.Bottom / 2;
        var point = new IntPtr((y << 16) | (x & 0xFFFF));
        return PostMessage(overlay, 0x0201, new UIntPtr(1), point) &&
            PostMessage(overlay, 0x0202, UIntPtr.Zero, point) &&
            PostMessage(overlay, 0x0203, new UIntPtr(1), point) &&
            PostMessage(overlay, 0x0202, UIntPtr.Zero, point);
    }

    public static bool IsFullscreen(IntPtr owner) {
        return (GetWindowLong(owner, -16) & 0x00040000) == 0;
    }

    [DllImport("user32.dll")]
    private static extern bool IsZoomed(IntPtr hwnd);

    public static void ExercisePipTransitions(IntPtr owner, IntPtr overlay) {
        string normal = Bounds(owner);
        bool Key(uint key) => PostMessage(owner, 0x0100, new UIntPtr(key), IntPtr.Zero);
        bool Fullscreen() => IsFullscreen(owner) && OverlayAligned(owner, overlay);
        bool Compact() => IsCompactTopmost(owner) && (GetWindowLong(overlay, -20) & 8) != 0 &&
                          OverlayAligned(owner, overlay);

        // Enable automatic PiP, minimize from fullscreen, then disable it to restore fullscreen.
        void Check(bool ok, string step) {
            if (!ok) throw new Exception($"{step}: owner {Bounds(owner)}, HUD {Bounds(overlay)}, original {normal}");
        }
        Check(Key('F') && WaitForWindow(Fullscreen), "Enter fullscreen");
        Check(Key('T') && PostMessage(owner, 0x0112, new UIntPtr(0xF020), IntPtr.Zero) &&
              WaitForWindow(Compact), "Minimize to automatic PiP");
        Check(Key('T') && WaitForWindow(Fullscreen), "Restore fullscreen");

        // Manual PiP exits to the original window even when entered from fullscreen.
        Check(Key('I') && WaitForWindow(Compact), "Enter manual PiP");
        Check(Key(0x1B) && WaitForWindow(() => !IsFullscreen(owner) && Bounds(owner) == normal &&
              OverlayAligned(owner, overlay)), "Restore normal window");

        Check(ShowWindowAsync(owner, 3) && WaitForWindow(() => IsZoomed(owner) &&
              OverlayAligned(owner, overlay)), "Maximize before PiP");
        string maximized = Bounds(owner);
        Check(Key('F') && WaitForWindow(Fullscreen), "Fullscreen from maximized");
        Check(Key('F') && WaitForWindow(() => !IsFullscreen(owner) && Bounds(owner) == maximized &&
              OverlayAligned(owner, overlay)), "Restore maximized window");
        Check(Key('I') && WaitForWindow(Compact), "Raise both PiP windows after maximize");
        Check(Key(0x1B) && WaitForWindow(() => IsZoomed(owner) && Bounds(owner) == maximized &&
              OverlayAligned(owner, overlay)), "Restore maximized window from PiP");
        Check(ShowWindowAsync(owner, 9) && WaitForWindow(() => Bounds(owner) == normal &&
              OverlayAligned(owner, overlay)), "Restore initial bounds");
    }

    public static bool ClickFullscreenPlaylistButton(IntPtr owner, IntPtr overlay) {
        // The fullscreen style changes before SetWindowPos and HUD layout finish.
        if (PingWindow(owner, 0, UIntPtr.Zero, IntPtr.Zero, 2, 5000, out _) == IntPtr.Zero ||
            !WaitForWindow(() => OverlayAligned(owner, overlay))) return false;
        if (overlay == IntPtr.Zero || !GetClientRect(overlay, out Rect rect)) return false;
        double scale = GetDpiForWindow(overlay) / 96.0;
        if (scale <= 0) return false;
        int x = rect.Right - (int)Math.Round((11 + 5.5 * 53) * scale);
        int y = (int)Math.Round(25 * scale);
        return PostMessage(overlay, 0x0201, new UIntPtr(1), new IntPtr((y << 16) | (x & 0xFFFF)));
    }

    public static bool ClickSettingsButton(IntPtr overlay) {
        return ClickTopButton(overlay, 3.5);
    }

    public static bool ClickUrlButton(IntPtr overlay) {
        return ClickTopButton(overlay, 4.5);
    }

    public static bool ClickQualityMenu(IntPtr overlay, bool selectLower) {
        if (overlay == IntPtr.Zero || !GetClientRect(overlay, out Rect rect)) return false;
        double scale = GetDpiForWindow(overlay) / 96.0;
        if (scale <= 0) return false;
        double width = rect.Right / scale, height = rect.Bottom / scale;
        double capsule = width < 640 ? 50 : 64;
        double maxPad = Math.Clamp((width - capsule - 438) / 2, 12, 160);
        double pad = Math.Clamp((width - 960) / 2, 12, maxPad);
        double top = height - 80 + (capsule - 50) / 2 - capsule;
        double y = top + capsule / 2;
        if (selectLower) {
            // Two quality rows and no audio or subtitle tracks in the fixture.
            double bottom = top - 8;
            y = bottom - Math.Min(258, bottom - 32) + 85;
        }

        int xPx = (int)Math.Round((width - pad - 206) * scale);
        int yPx = (int)Math.Round(y * scale);
        var point = new IntPtr((yPx << 16) | (xPx & 0xFFFF));
        return PostMessage(overlay, 0x0200, UIntPtr.Zero, point) &&
            PostMessage(overlay, 0x0201, new UIntPtr(1), point) &&
            PostMessage(overlay, 0x0202, UIntPtr.Zero, point);
    }

    private static bool ClickTopButton(IntPtr overlay, double fromRight) {
        if (overlay == IntPtr.Zero || !GetClientRect(overlay, out Rect rect)) return false;
        double scale = GetDpiForWindow(overlay) / 96.0;
        if (scale <= 0) return false;
        double width = (rect.Right - rect.Left) / scale;
        double panel = Math.Max(1, width - 40);
        double panelRight = (width + panel) / 2;
        int x = (int)Math.Round((panelRight - 11 - fromRight * 53) * scale);
        int y = (int)Math.Round(41 * scale);
        return PostMessage(overlay, 0x0201, new UIntPtr(1), new IntPtr((y << 16) | (x & 0xFFFF)));
    }

    public static bool UrlFollowsHomeButton(IntPtr owner, IntPtr overlay, IntPtr dialog) {
        if (!GetWindowRect(owner, out Rect ownerBounds) || !GetWindowRect(overlay, out Rect outer) ||
            !GetClientRect(overlay, out Rect client) || !GetWindowRect(dialog, out Rect inner)) return false;
        double scale = GetDpiForWindow(overlay) / 96.0;
        double half = Math.Min(client.Right * .45, 576 * scale);
        double buttonRight = outer.Left + client.Right / 2.0 + half - 168 * scale;
        double buttonBottom = outer.Top + 132 * scale;
        // A wide dialog aligns to the player's left edge when it cannot
        // fit between that edge and the button's right edge.
        double expectedRight = Math.Max(buttonRight, ownerBounds.Left + inner.Right - inner.Left);
        return Math.Abs(inner.Right - expectedRight) <= 2 &&
            inner.Top >= buttonBottom - 1 &&
            inner.Top <= buttonBottom + Math.Max(2, 6 * GetDpiForWindow(overlay) / 96.0);
    }

    public static bool WindowContains(IntPtr owner, IntPtr child) {
        return GetWindowRect(owner, out Rect outer) && GetWindowRect(child, out Rect inner) &&
            outer.Left <= inner.Left && outer.Top <= inner.Top &&
            outer.Right >= inner.Right && outer.Bottom >= inner.Bottom;
    }

    public static int CountPlayerDialogs(IntPtr owner) {
        int count = 0;
        EnumThreadWindows(GetWindowThreadProcessId(owner, out _), (hwnd, _) => {
            if (GetWindow(hwnd, 4) == owner && IsWindowVisible(hwnd) &&
                (GetDlgItem(hwnd, 1001) != IntPtr.Zero || GetDlgItem(hwnd, 1101) != IntPtr.Zero)) count++;
            return true;
        }, IntPtr.Zero);
        return count;
    }

    public static IntPtr FindUrlDialog(IntPtr owner) {
        IntPtr dialog = IntPtr.Zero;
        EnumThreadWindows(GetWindowThreadProcessId(owner, out _), (hwnd, _) => {
            if (GetWindow(hwnd, 4) != owner || GetDlgItem(hwnd, 1001) == IntPtr.Zero) return true;
            dialog = hwnd;
            return false;
        }, IntPtr.Zero);
        return dialog;
    }

    public static bool EnterUrl(IntPtr dialog, string url) {
        IntPtr input = GetDlgItem(dialog, 1001);
        return input != IntPtr.Zero && GetDlgItem(dialog, 1002) == IntPtr.Zero &&
            SendMessage(input, 0x000c, UIntPtr.Zero, url) != IntPtr.Zero &&
            PostMessage(input, 0x0100, new UIntPtr(0x0d), IntPtr.Zero);
    }

    // Follow the HUD's DIP layout and deliver mouse messages to its window.
    public static bool DragVolume(IntPtr owner, bool pip) {
        IntPtr hud = FindOverlay(owner);
        if (!WaitForWindow(() => OverlayAligned(owner, hud)) || !GetClientRect(hud, out Rect rect)) return false;
        double scale = GetDpiForWindow(hud) / 96.0;
        if (scale <= 0) return false;
        double width = rect.Right / scale;
        double pad = Math.Clamp((width - 960) / 2, 12, 160);
        double x = width - (pip ? 67 : pad + 94);
        double button = rect.Bottom / scale - (pip ? 31 : 105);
        double bottom = button - (pip ? 27 : 40);
        double middle = bottom - (pip ? 52 : 62);
        // Cross the gap, press near the top, then drag beyond the panel horizontally.
        bool Mouse(uint message, double px, double py, bool down = false) {
            int dx = (int)Math.Round(px * scale), dy = (int)Math.Round(py * scale);
            return PostMessage(hud, message, new UIntPtr(down ? 1u : 0u), new IntPtr((dy << 16) | (dx & 0xffff)));
        }
        return Mouse(0x0200, x, button) && Mouse(0x0200, x, bottom + 4) &&
            Mouse(0x0201, x, middle - 20, true) && Mouse(0x0200, x - 40, middle, true) &&
            Mouse(0x0202, x - 40, pip ? bottom : middle);
    }

    public static bool SendTimelineMouse(IntPtr hwnd, uint message, double fraction) {
        if (hwnd == IntPtr.Zero || !GetClientRect(hwnd, out Rect rect)) return false;
        double scale = GetDpiForWindow(hwnd) / 96.0;
        if (scale <= 0) return false;
        double width = (rect.Right - rect.Left) / scale;
        double capsule = width < 640 ? 50 : 64;
        double maxPad = Math.Min(160, Math.Max(12, (width - capsule - 314 - 24 - 100) / 2));
        double pad = Math.Min(maxPad, Math.Max(12, (width - 960) / 2));
        double left = pad + capsule + 12;
        double right = width - pad - 314 - 12;
        bool showTimes = right - left >= 210;
        left += showTimes ? 72 : 20;
        right -= showTimes ? 78 : 20;
        if (right <= left) return false;
        int x = (int)Math.Round((left + (right - left) * fraction) * scale);
        int y = rect.Bottom - (int)Math.Round((80 + 25) * scale);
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

    # Exercise relative paths through folder import and reopening from the home screen.
    $process = Start-Process -FilePath $Player -WorkingDirectory $work -ArgumentList ('"' + $folder.Name + '"') -PassThru
    Wait-ForPlayback '2.mkv' 1
    # WM_KEYDOWN and VK_NEXT exercise the player's Page Down handler.
    if (![NoxSmokeWindow]::PostMessage($process.MainWindowHandle, 0x0100, [UIntPtr]0x22, [IntPtr]0)) {
        throw 'Could not post Page Down to the player.'
    }
    Wait-ForPlayback '10.mkv' 2
    if (![NoxSmokeWindow]::ExerciseResize($process.MainWindowHandle)) {
        throw 'Player failed repeated resizing or stopped responding during playback.'
    }
    $monitorsTested = [NoxSmokeWindow]::ExerciseMinimize($process.MainWindowHandle)
    if ($monitorsTested -lt 1) {
        throw 'The overlay did not hide on minimize or realign with the restored player.'
    }
    Write-Host "Verified minimize and restore on $monitorsTested monitor(s)."
    [NoxSmokeWindow]::ExercisePipTransitions($process.MainWindowHandle, [NoxSmokeWindow]::FindOverlay($process.MainWindowHandle))
    Write-Host 'Verified fullscreen restoration after automatic PiP and window restoration after manual PiP.'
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
    if (![NoxSmokeWindow]::ClickSettingsButton($overlay)) { throw 'Could not open settings for the PiP test.' }
    $settingsDialog = [IntPtr]::Zero
    for ($attempt = 0; $attempt -lt 50; $attempt++) {
        $settingsDialog = [NoxSmokeWindow]::FindSettingsDialog($process.MainWindowHandle)
        if ($settingsDialog -ne [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 100
    }
    if ($settingsDialog -eq [IntPtr]::Zero) { throw 'Settings did not show the PiP checkbox.' }
    if (![NoxSmokeWindow]::HasUpdateButton($settingsDialog)) { throw 'Settings did not show the update button.' }
    if (!(Test-Path -LiteralPath (Join-Path (Split-Path $Player) 'update-player.ps1')) -and
        ![NoxSmokeWindow]::CheckPortableUpdateNotice($settingsDialog)) {
        throw 'Portable update notice did not appear inside Settings.'
    }
    $normalBounds = [NoxSmokeWindow]::Bounds($process.MainWindowHandle)
    if (![NoxSmokeWindow]::EnablePictureInPicture($settingsDialog)) { throw 'Could not set PiP in settings.' }
    for ($attempt = 0; $attempt -lt 50; $attempt++) {
        if ([NoxSmokeWindow]::IsCompactTopmost($process.MainWindowHandle)) { break }
        Start-Sleep -Milliseconds 100
    }
    if (![NoxSmokeWindow]::IsCompactTopmost($process.MainWindowHandle)) { throw 'PiP did not create a compact topmost window.' }
    $settings = Join-Path $config 'player.ini'
    function Assert-SavedVolume([double]$expected, [double]$tolerance = 0) {
        $line = Select-String -LiteralPath $settings -Pattern '^volume=(\d+(?:\.\d+)?)$'
        if (!$line) { throw 'No saved volume in player.ini.' }
        $actual = [double]::Parse($line.Matches[0].Groups[1].Value, [Globalization.CultureInfo]::InvariantCulture)
        if ([Math]::Abs($actual - $expected) -gt $tolerance) {
            throw "Expected volume $expected, saved $actual."
        }
    }
    # Wait for the settings dialog to write a complete file over the one-line fixture.
    for ($attempt = 0; $attempt -lt 50; $attempt++) {
        if (Select-String -LiteralPath $settings -Pattern '^speed=' -Quiet) { break }
        Start-Sleep -Milliseconds 20
    }
    if ($attempt -eq 50) { throw 'Settings were not saved on PiP entry.' }
    Assert-SavedVolume 37
    if (![NoxSmokeWindow]::DragVolume($process.MainWindowHandle, $true)) {
        throw 'Could not drag the PiP volume slider.'
    }
    if (![NoxSmokeWindow]::PostMessage($process.MainWindowHandle, 0x0100, [UIntPtr]0x1b, [IntPtr]0)) {
        throw 'Could not exit PiP with Escape.'
    }
    for ($attempt = 0; $attempt -lt 50; $attempt++) {
        if ([NoxSmokeWindow]::Bounds($process.MainWindowHandle) -eq $normalBounds) { break }
        Start-Sleep -Milliseconds 100
    }
    if ([NoxSmokeWindow]::Bounds($process.MainWindowHandle) -ne $normalBounds) {
        throw 'Exiting PiP did not restore the normal window geometry.'
    }
    $ownerForFullscreen = $process.MainWindowHandle
    $beforeFullscreen = [NoxSmokeWindow]::Bounds($ownerForFullscreen)
    function Wait-FullscreenState([bool]$enabled) {
        for ($attempt = 0; $attempt -lt 50; $attempt++) {
            if ([NoxSmokeWindow]::IsFullscreen($ownerForFullscreen) -eq $enabled) { return }
            Start-Sleep -Milliseconds 100
        }
        throw "Fullscreen state did not become $enabled."
    }
    if (![NoxSmokeWindow]::SendVideoDoubleClick($overlay)) { throw 'Could not double-click the video.' }
    Wait-FullscreenState $true
    if (![NoxSmokeWindow]::ClickFullscreenPlaylistButton($ownerForFullscreen, $overlay) -or
        ![NoxSmokeWindow]::PostMessage($overlay, 0x0100, [UIntPtr]0x1b, [IntPtr]0)) {
        throw 'Could not open and close the playlist using the expanded top bar.'
    }
    # The first Escape closes the playlist. It would leave fullscreen if the button had missed.
    Start-Sleep -Milliseconds 200
    if (![NoxSmokeWindow]::IsFullscreen($ownerForFullscreen)) {
        throw 'The playlist button was not active at the expanded top bar position.'
    }
    if (![NoxSmokeWindow]::SendVideoDoubleClick($overlay)) { throw 'Could not exit fullscreen by double-clicking.' }
    Wait-FullscreenState $false
    for ($attempt = 0; $attempt -lt 50; $attempt++) {
        if ([NoxSmokeWindow]::Bounds($ownerForFullscreen) -eq $beforeFullscreen) { break }
        Start-Sleep -Milliseconds 100
    }
    if ([NoxSmokeWindow]::Bounds($ownerForFullscreen) -ne $beforeFullscreen) {
        throw 'Exiting fullscreen did not restore the window bounds.'
    }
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
    Assert-SavedVolume 0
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
    function Start-EmptyPlayer {
        $instance = Start-Process -FilePath $Player -PassThru
        for ($i = 0; $i -lt 100; $i++) {
            $instance.Refresh()
            if ($instance.HasExited) { throw 'Player exited during startup.' }
            if ($instance.MainWindowHandle -ne [IntPtr]::Zero) { return $instance }
            Start-Sleep -Milliseconds 100
        }
        $instance.Kill()
        throw 'Player did not show a window.'
    }

    function Click-Home([switch]$Url) {
        for ($attempt = 0; $attempt -lt 100; $attempt++) {
            $window = [NoxSmokeWindow]::FindOverlay($process.MainWindowHandle)
            if ([NoxSmokeWindow]::ClickHome($window, $Url.IsPresent)) { return }
            Start-Sleep -Milliseconds 100
        }
        throw 'Home screen did not become visible.'
    }

    $process = Start-EmptyPlayer
    Click-Home
    Wait-ForPlayback '10.mkv' ($restartCount + 1)
    if (![NoxSmokeWindow]::DragVolume($process.MainWindowHandle, $false)) {
        throw 'Could not drag the normal volume slider.'
    }
    # Allow libmpv to deliver the final asynchronous volume change before shutdown.
    Start-Sleep -Milliseconds 200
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
    # One physical pixel of rounding at the midpoint can shift the level by about 1%.
    Assert-SavedVolume 75 1
    if (Get-ChildItem -LiteralPath $config -Filter 'player.*.tmp') {
        throw 'Player settings were not saved or a temporary settings file remains.'
    }
    Write-Host 'Verified volume drag in PiP and normal mode, including release outside the slider.'
    if ($UrlTest) {
        function Close-UrlPlayer {
            if (!$process.CloseMainWindow() -or !$process.WaitForExit(15000) -or $process.ExitCode -ne 0) {
                throw 'Player did not close cleanly after the URL test.'
            }
        }

        Copy-Item $first (Join-Path $work 'stream')
        Copy-Item $first (Join-Path $work 'next-stream')
        $serverOut = Join-Path $work 'http-out.log'
        $serverErr = Join-Path $work 'http-err.log'
        $serverScript = Join-Path $work 'http-test.py'
        @"
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import time


class Handler(SimpleHTTPRequestHandler):
    def do_GET(self):
        if self.path.startswith("/quality-"):
            print(f"request {self.path}", flush=True)
        if self.path == "/quality-delayed":
            deadline = time.monotonic() + 25
            while not Path("release-delayed").exists() and time.monotonic() < deadline:
                time.sleep(0.05)
            try:
                self.send_error(404)
            except (BrokenPipeError, ConnectionError):
                pass
            print("delayed failure released", flush=True)
            return
        if self.path == "/quality-high" and Path("reject-high").exists():
            self.send_error(404)
            return
        super().do_GET()


with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
    print(f"port {server.server_port}", flush=True)
    server.serve_forever()
"@ | Set-Content -LiteralPath $serverScript -Encoding ascii
        Copy-Item $first (Join-Path $work 'quality-high')
        $httpServer = Start-Process -FilePath python -ArgumentList ('-u "' + $serverScript + '"') `
            -WorkingDirectory $work `
            -RedirectStandardOutput $serverOut -RedirectStandardError $serverErr -PassThru
        $port = $null
        for ($i = 0; $i -lt 100; $i++) {
            $binding = Select-String -LiteralPath $serverOut -Pattern 'port (\d+)'
            if ($binding) {
                $port = $binding[0].Matches[0].Groups[1].Value
                break
            }
            if ($httpServer.HasExited) { throw 'Local HTTP server exited before binding.' }
            Start-Sleep -Milliseconds 100
        }
        if (!$port) { throw 'Local HTTP server did not start.' }
        $origin = "http://127.0.0.1:$port"
        $process = Start-EmptyPlayer
        function Invoke-NativeStream([string]$Url, [string]$Variants) {
            $start = [Diagnostics.ProcessStartInfo]::new($Player, '--native-host')
            $start.UseShellExecute = $false
            $start.CreateNoWindow = $true
            $start.RedirectStandardInput = $true
            $start.RedirectStandardOutput = $true
            $native = [Diagnostics.Process]::Start($start)
            try {
                $request = @{ action = 'open_stream'; confirm = 'playback'; url = $Url }
                if ($Variants) { $request.variants = $Variants }
                $json = $request | ConvertTo-Json -Compress
                $payload = [Text.Encoding]::UTF8.GetBytes($json)
                $inputStream = $native.StandardInput.BaseStream
                $length = [BitConverter]::GetBytes([uint32]$payload.Length)
                $inputStream.Write($length, 0, $length.Length)
                $inputStream.Write($payload, 0, $payload.Length)
                $inputStream.Close()
                if (!$native.WaitForExit(22000) -or $native.ExitCode -ne 0) {
                    throw 'Native Messaging host did not return a response.'
                }
                $reader = [IO.BinaryReader]::new($native.StandardOutput.BaseStream)
                $length = $reader.ReadUInt32()
                if ($length -eq 0 -or $length -gt 4096) { throw 'Invalid native response length.' }
                $bytes = $reader.ReadBytes($length)
                if ($bytes.Length -ne $length) { throw 'Truncated native response.' }
                [Text.Encoding]::UTF8.GetString($bytes) | ConvertFrom-Json
            } finally {
                if (!$native.HasExited) { $native.Kill(); $native.WaitForExit() }
                $native.Dispose()
            }
        }

        $opened = Invoke-NativeStream "$origin/stream"
        if (!$opened.ok -or $opened.status -ne 'playing') {
            throw "Native Messaging did not confirm playback: $($opened.error)"
        }
        $rejected = Invoke-NativeStream "$origin/missing.mkv"
        if ($rejected.ok -or $rejected.error -ne 'playback_failed') {
            throw "Native Messaging did not report playback failure: $($rejected.error)"
        }
        Write-Host 'Verified Native Messaging playback confirmation and HTTP failure.'

        function Wait-QualityCondition([scriptblock]$Condition, [string]$Failure) {
            for ($i = 0; $i -lt 100; $i++) {
                if ($process.HasExited) { throw 'Player exited during a quality switch.' }
                if (& $Condition) { return }
                Start-Sleep -Milliseconds 100
            }
            throw $Failure
        }
        function Select-LowerQuality {
            $hud = [NoxSmokeWindow]::FindOverlay($process.MainWindowHandle)
            if (![NoxSmokeWindow]::ClickQualityMenu($hud, $false)) { throw 'Could not open quality menu.' }
            Start-Sleep -Milliseconds 400
            if (![NoxSmokeWindow]::ClickQualityMenu($hud, $true)) { throw 'Could not select lower quality.' }
        }
        function Open-QualityStream([string]$Url, [string]$Variants) {
            $result = Invoke-NativeStream $Url $Variants
            if (!$result.ok -or $result.status -ne 'playing') {
                throw "Native Messaging could not play quality test stream: $($result.error)"
            }
        }

        $high = "$origin/quality-high"
        $highRequests = '^request /quality-high$'
        $playbackError = '[error] Playback failed:'
        $errorCount = @(Select-String -LiteralPath $log -SimpleMatch $playbackError).Count
        Open-QualityStream $high "720p`t$high`n360p`t$origin/quality-delayed"
        Select-LowerQuality
        Wait-QualityCondition {
            Select-String -LiteralPath $serverOut -Pattern '^request /quality-delayed$' -Quiet
        } 'The lower variant was not requested.'
        Open-QualityStream "$origin/stream"
        New-Item -ItemType File -Path (Join-Path $work 'release-delayed') | Out-Null
        Wait-QualityCondition {
            Select-String -LiteralPath $serverOut -Pattern '^delayed failure released$' -Quiet
        } 'The delayed error was not released.'
        if (@(Select-String -LiteralPath $serverOut -Pattern $highRequests).Count -ne 1 -or
            @(Select-String -LiteralPath $log -SimpleMatch $playbackError).Count -ne $errorCount) {
            throw 'The obsolete quality switch affected the newer playback request.'
        }

        Open-QualityStream $high "720p`t$high`n360p`t$origin/quality-missing"
        $highCount = @(Select-String -LiteralPath $serverOut -Pattern $highRequests).Count
        New-Item -ItemType File -Path (Join-Path $work 'reject-high') | Out-Null
        Select-LowerQuality
        Wait-QualityCondition {
            @(Select-String -LiteralPath $log -SimpleMatch $playbackError).Count -ge $errorCount + 2
        } 'The failed variant and rollback did not report playback errors.'
        if (@(Select-String -LiteralPath $serverOut -Pattern $highRequests).Count -ne $highCount + 1) {
            throw 'The player did not attempt exactly one rollback.'
        }
        Open-QualityStream "$origin/stream"
        Close-UrlPlayer
        Write-Host 'Verified a new Bridge request supersedes a quality switch, and a failed rollback permits the next video.'
        $process = Start-EmptyPlayer
        $owner = $process.MainWindowHandle
        $overlay = [NoxSmokeWindow]::FindOverlay($owner)
        function Open-UrlTestDialog([switch]$HomeScreen) {
            if ($HomeScreen) { Click-Home -Url }
            elseif (![NoxSmokeWindow]::ClickUrlButton($overlay)) { throw 'Could not click the URL button.' }
            for ($i = 0; $i -lt 100; $i++) {
                $window = [NoxSmokeWindow]::FindUrlDialog($owner)
                if ($window -ne [IntPtr]::Zero) { return $window }
                if ($process.HasExited) { throw 'Player exited while opening the URL dialog.' }
                Start-Sleep -Milliseconds 100
            }
            throw 'Clicking URL did not open the input dialog.'
        }

        if (![NoxSmokeWindow]::MoveAndResize($owner)) { throw 'Could not move the player for the URL test.' }
        $dialog = Open-UrlTestDialog -HomeScreen
        if (![NoxSmokeWindow]::WindowContains($owner, $dialog)) {
            throw 'The URL dialog opened outside the player window.'
        }
        Start-Sleep -Milliseconds 200
        if (![NoxSmokeWindow]::UrlFollowsHomeButton($owner, $overlay, $dialog)) {
            throw 'The URL dialog did not settle below the home screen URL button.'
        }
        Click-Home -Url
        Start-Sleep -Milliseconds 250
        if ([NoxSmokeWindow]::CountPlayerDialogs($owner) -ne 1 -or
            [NoxSmokeWindow]::FindUrlDialog($owner) -ne $dialog) {
            throw 'Opening the URL dialog again created a second modal window.'
        }
        if (![NoxSmokeWindow]::EnterUrl($dialog, 'file:///local.mkv')) {
            throw 'Could not submit an unsupported URL for validation.'
        }
        Start-Sleep -Milliseconds 250
        if ([NoxSmokeWindow]::FindUrlDialog($owner) -ne $dialog) {
            throw 'The input dialog accepted an unsupported URL.'
        }

        if (![NoxSmokeWindow]::EnterUrl($dialog, "$origin/missing.mkv")) {
            throw 'Could not submit a missing HTTP video.'
        }
        $failedAsExpected = $false
        for ($i = 0; $i -lt 100; $i++) {
            if ($process.HasExited) { throw 'Player closed after an HTTP failure.' }
            if (Select-String -LiteralPath $log -Pattern '[error] Playback failed:' -SimpleMatch -Quiet) {
                $failedAsExpected = $true
                break
            }
            Start-Sleep -Milliseconds 100
        }
        if (!$failedAsExpected) { throw 'The missing HTTP video was not reported as a playback failure.' }

        # Keep the certificate untrusted and verify that playback rejects it.
        $rsa = [Security.Cryptography.RSA]::Create(2048)
        try {
            $request = [Security.Cryptography.X509Certificates.CertificateRequest]::new(
                'CN=127.0.0.1', $rsa, [Security.Cryptography.HashAlgorithmName]::SHA256,
                [Security.Cryptography.RSASignaturePadding]::Pkcs1)
            $san = [Security.Cryptography.X509Certificates.SubjectAlternativeNameBuilder]::new()
            $san.AddIpAddress([Net.IPAddress]::Loopback)
            $request.CertificateExtensions.Add($san.Build())
            $certificate = $request.CreateSelfSigned([DateTimeOffset]::UtcNow.AddMinutes(-5), [DateTimeOffset]::UtcNow.AddHours(1))
            try {
                Set-Content -LiteralPath (Join-Path $work 'cert.pem') -Value $certificate.ExportCertificatePem() -Encoding ascii
                Set-Content -LiteralPath (Join-Path $work 'key.pem') -Value $rsa.ExportPkcs8PrivateKeyPem() -Encoding ascii
            }
            finally { $certificate.Dispose() }
        }
        finally { $rsa.Dispose() }

        $tlsFixture = Join-Path $work 'https-fixture.py'
        @'
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from functools import partial
import ssl

root = Path(__file__).parent
with ThreadingHTTPServer(("127.0.0.1", 0), partial(SimpleHTTPRequestHandler, directory=str(root))) as server:
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(root / "cert.pem", root / "key.pem")
    server.socket = context.wrap_socket(server.socket, server_side=True)
    print(server.server_port, flush=True)
    server.serve_forever()
'@ | Set-Content -LiteralPath $tlsFixture -Encoding ascii
        $tlsOut = Join-Path $work 'https-out.log'
        $tlsErr = Join-Path $work 'https-err.log'
        $httpsServer = Start-Process -FilePath python -ArgumentList ('"' + $tlsFixture + '"') `
            -RedirectStandardOutput $tlsOut -RedirectStandardError $tlsErr -PassThru
        $tlsPort = $null
        for ($i = 0; $i -lt 100; $i++) {
            $tlsPort = Get-Content -LiteralPath $tlsOut -TotalCount 1
            if ($tlsPort -match '^\d+$') { break }
            if ($httpsServer.HasExited) { throw 'Local HTTPS server exited before binding.' }
            Start-Sleep -Milliseconds 100
        }
        if ($tlsPort -notmatch '^\d+$') { throw 'Local HTTPS server did not start.' }

        $failures = @(Select-String -LiteralPath $log -Pattern '[error] Playback failed:' -SimpleMatch).Count
        $beforeTls = @(Select-String -LiteralPath $log -Pattern '[info] Playback restarted' -SimpleMatch).Count
        $dialog = Open-UrlTestDialog
        if (![NoxSmokeWindow]::EnterUrl($dialog, "https://127.0.0.1:$tlsPort/stream")) {
            throw 'Could not submit the untrusted HTTPS URL.'
        }
        $rejected = $false
        for ($i = 0; $i -lt 100; $i++) {
            if ($process.HasExited) { throw 'Player closed after a TLS failure.' }
            if (@(Select-String -LiteralPath $log -Pattern '[info] Playback restarted' -SimpleMatch).Count -gt $beforeTls) {
                throw 'Playback accepted an untrusted HTTPS certificate.'
            }
            if (@(Select-String -LiteralPath $log -Pattern '[error] Playback failed:' -SimpleMatch).Count -gt $failures) {
                $rejected = $true
                break
            }
            Start-Sleep -Milliseconds 100
        }
        if (!$rejected) { throw 'Playback did not report rejection of the untrusted HTTPS certificate.' }
        Write-Host 'Verified untrusted HTTPS certificate rejection.'

        $dialog = Open-UrlTestDialog
        $restartCount = @(Select-String -LiteralPath $log -Pattern '[info] Playback restarted' -SimpleMatch).Count
        if (![NoxSmokeWindow]::EnterUrl($dialog, "$origin/stream?example=1")) {
            throw 'Could not submit the HTTP URL in the dialog.'
        }
        Wait-ForPlayback 'stream' ($restartCount + 1)
        if ($process.MainWindowTitle.Contains('?')) { throw 'A URL query was shown in the player title.' }
        $cacheDir = Join-Path $config 'stream_cache'
        # Windows directory metadata can report an old size while a file is open.
        $cacheActive = Select-String -LiteralPath $log -Pattern 'Network disk cache active \(([1-9]\d*) bytes\)' -Quiet
        if (!$cacheActive -or !(Test-Path -LiteralPath $cacheDir) -or
            !(Get-ChildItem -LiteralPath $cacheDir -Filter 'mpv-cache-*.dat' -File -Force)) {
            throw 'HTTP playback did not write the requested temporary disk cache.'
        }
        $previousCache = @(Get-ChildItem -LiteralPath $cacheDir -File -Force).FullName
        $restartCount = @(Select-String -LiteralPath $log -Pattern '[info] Playback restarted' -SimpleMatch).Count
        $dialog = Open-UrlTestDialog
        if (![NoxSmokeWindow]::EnterUrl($dialog, "$origin/next-stream")) {
            throw 'Could not submit the second HTTP URL.'
        }
        Wait-ForPlayback 'next-stream' ($restartCount + 1)
        $currentCache = @(Get-ChildItem -LiteralPath $cacheDir -File -Force)
        if (!$currentCache.Count -or ($currentCache | Where-Object { $_.FullName -in $previousCache })) {
            throw 'Switching streams did not remove the previous stream disk cache.'
        }
        Close-UrlPlayer
        Write-Host 'Verified URL dialog, HTTP failure recovery, playback, and disk cache replacement.'
    }
}
finally {
    $env:NOXPLAYER_CONFIG_DIR = $previousConfig
    if ($process -and !$process.HasExited) { $process.Kill(); $process.WaitForExit() }
    if ($httpsServer -and !$httpsServer.HasExited) { $httpsServer.Kill(); $httpsServer.WaitForExit() }
    if ($httpServer -and !$httpServer.HasExited) { $httpServer.Kill(); $httpServer.WaitForExit() }
    if (Test-Path $log) { Get-Content -LiteralPath $log -Tail 40 }
    Remove-Item -LiteralPath $work -Recurse -Force
}
