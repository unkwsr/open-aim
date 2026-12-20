param(
    [string] $Map = 'ascent',
    [ValidateSet('dev', 'release')]
    [string] $Preset = 'release',
    [int] $Msaa = 1,
    [double] $RenderScale = 1
)

# Runs the windowed free camera session on the secondary monitor without taking focus, captures
# the window with PrintWindow and checks that map batches were drawn.
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path -Parent $PSScriptRoot) -Parent
$guard = (Join-Path $root 'tools/game-guard.mjs')
$gameState = & node $guard
$guardExit = $LASTEXITCODE
$gameState | Write-Host
if ($guardExit -ne 0 -or ($gameState -match 'GAME RUNNING')) {
    throw 'Game guard blocked the free camera smoke test.'
}
if ($Map -cnotmatch '^[a-z0-9_-]+$') {
    throw "Invalid map id $Map"
}
$exe = Join-Path $root "build/$Preset/apps/client/aimval-engine.exe"
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw "Build aimval with the $Preset preset first."
}
$existing = Get-CimInstance Win32_Process -Filter "Name='aimval-engine.exe'"
if ($existing) {
    throw 'AimVal is already running.'
}

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class AimValFree
{
    [StructLayout(LayoutKind.Sequential)]
    public struct Rect { public int Left, Top, Right, Bottom; }

    [StructLayout(LayoutKind.Sequential)]
    public struct MonitorInfo
    {
        public int Size;
        public Rect Monitor, Work;
        public uint Flags;
    }

    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out int pid);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out Rect r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern IntPtr MonitorFromWindow(IntPtr h, uint flags);
    [DllImport("user32.dll", EntryPoint="GetMonitorInfoW")]
    public static extern bool GetMonitorInfo(IntPtr m, ref MonitorInfo info);
    [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr c);
    [DllImport("user32.dll", EntryPoint="SendMessageTimeoutW")]
    public static extern IntPtr SendMessageTimeout(IntPtr h, uint msg, IntPtr wp, IntPtr lp,
        uint flags, uint timeoutMs, out IntPtr result);
    [DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint state);
}
'@

[void][AimValFree]::SetProcessDpiAwarenessContext([IntPtr](-4))
$validation = Join-Path $root 'build/validation/m2-free-camera'
[void](New-Item -ItemType Directory -Path $validation -Force)
$reportPath = Join-Path (Split-Path -Parent $exe) 'smoke-report.json'
foreach ($path in $reportPath, (Join-Path (Split-Path -Parent $exe) 'client-error.txt')) {
    if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path }
}
$wake = [IntPtr]::Zero
[void][AimValFree]::SendMessageTimeout([IntPtr]65535, 0x112, [IntPtr]0xF170, [IntPtr](-1), 2, 250,
    [ref]$wake)
[void][AimValFree]::SetThreadExecutionState([uint32]2147483650)

$start = New-Object Diagnostics.ProcessStartInfo
$start.FileName = $exe
$start.WorkingDirectory = $validation
$start.UseShellExecute = $false
$start.Arguments = "--free-camera $Map --smoke --frames 600 --monitor secondary --no-capture " +
    "--pipeline lowest --msaa $Msaa --render-scale $RenderScale"
$process = [Diagnostics.Process]::Start($start)
try {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $window = [IntPtr]::Zero
    $seen = -1
    $captured = $false
    while (!$process.HasExited -and $timer.ElapsedMilliseconds -lt 60000) {
        $process.Refresh()
        $foreground = 0
        [void][AimValFree]::GetWindowThreadProcessId([AimValFree]::GetForegroundWindow(),
            [ref]$foreground)
        if ($foreground -eq $process.Id) {
            throw "AimVal took foreground focus (PID $($process.Id))."
        }
        if ($window -eq [IntPtr]::Zero -and $process.MainWindowHandle -ne [IntPtr]::Zero) {
            $window = $process.MainWindowHandle
            $seen = $timer.ElapsedMilliseconds
        }
        if (!$captured -and $seen -ge 0 -and $timer.ElapsedMilliseconds -ge ($seen + 1500)) {
            $rect = New-Object AimValFree+Rect
            $monitor = New-Object AimValFree+MonitorInfo
            $monitor.Size = [Runtime.InteropServices.Marshal]::SizeOf($monitor)
            $handle = [AimValFree]::MonitorFromWindow($window, 0)
            if (![AimValFree]::GetMonitorInfo($handle, [ref]$monitor) -or
                ($monitor.Flags -band 1)) {
                throw 'AimVal is not on a secondary monitor.'
            }
            [void][AimValFree]::GetWindowRect($window, [ref]$rect)
            $bitmap = [Drawing.Bitmap]::new($rect.Right - $rect.Left, $rect.Bottom - $rect.Top)
            $graphics = [Drawing.Graphics]::FromImage($bitmap)
            $dc = $graphics.GetHdc()
            [void][AimValFree]::PrintWindow($window, $dc, 2)
            $graphics.ReleaseHdc($dc)
            $graphics.Dispose()
            $bitmap.Save((Join-Path $validation "$Map.png"), [Drawing.Imaging.ImageFormat]::Png)
            $center = $bitmap.GetPixel($bitmap.Width / 2, $bitmap.Height / 2)
            $bitmap.Dispose()
            if (($center.R -bor $center.G -bor $center.B) -eq 0) {
                throw 'PrintWindow captured a black client area.'
            }
            $captured = $true
        }
        Start-Sleep -Milliseconds 25
    }
    if (!$process.HasExited) { throw "Timed out waiting for PID $($process.Id)." }
    if ($process.ExitCode -ne 0) { throw "aimval exited $($process.ExitCode)." }
    if (!$captured) { throw 'aimval exited before the window could be captured.' }
    Copy-Item -LiteralPath $reportPath -Destination (Join-Path $validation "$Map.json") -Force
    $report = Get-Content -LiteralPath $reportPath -Raw | ConvertFrom-Json
    if ($report.frames -ne 600 -or !$report.marker_order_ok -or $report.map_batches.drawn -le 0) {
        throw 'The free camera report failed the frame or batch checks.'
    }
    Write-Host ("$Map free camera: 600 frames, {0} batches drawn, {1} PVS hidden, {2} frustum hidden" -f
        $report.map_batches.drawn, $report.map_batches.pvs_hidden,
        $report.map_batches.frustum_hidden)
} finally {
    if (!$process.HasExited) { $process.Kill() }
    $process.Dispose()
}
