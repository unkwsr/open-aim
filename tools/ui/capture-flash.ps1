param(
    [string] $Drill = 'ascent-dock-hold-vs-flashes-hard.json',
    [string] $Upstream = $env:AIMVAL_UPSTREAM,
    [string] $PackRoot = $env:AIMVAL_PACK_ROOT,
    [string] $OutputDir = ''
)

# Captures one frame of a flash drill at the moment the whiteout starts. The drill runs
# through --play-test on the secondary monitor without activation, writes a `flash`
# stage file at the pop, and the window is read back with PrintWindow.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$exe = Join-Path $root 'build/dev/apps/client/aimval-engine.exe'
if (!$OutputDir) {
    $OutputDir = 'build/validation/m5.6'
}
$output = Join-Path $root $OutputDir
if (!$Upstream) {
    $local = Join-Path $root '.upstream/open-aim'
    if (!(Test-Path -LiteralPath $local)) {
        throw 'Set -Upstream to an open-aim checkout with scenarios/.'
    }
    $Upstream = $local
}
if (!(Test-Path -LiteralPath (Join-Path $Upstream "scenarios/$Drill"))) {
    throw "Missing scenario $Drill under $Upstream."
}
if (!$PackRoot) {
    $localContent = Join-Path $root 'content'
    $sharedContent = [IO.Path]::GetFullPath((Join-Path $root '../../AimVal/content'))
    $PackRoot = if (Test-Path -LiteralPath (Join-Path $localContent 'maps/ascent.pack')) {
        $localContent
    } else {
        $sharedContent
    }
}
$guard = & node 'C:/Users/Ryan/Documents/ai-brain/tools/game-guard.mjs'
if ($LASTEXITCODE -ne 0 -or $guard -match 'GAME RUNNING') {
    throw "Game guard blocked the flash capture. $guard"
}
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw 'Build the Debug client first.'
}
if (Get-Process aimval -ErrorAction SilentlyContinue | Where-Object Path -EQ $exe) {
    throw 'This AimVal build is already running.'
}
[void](New-Item -ItemType Directory -Force -Path $output)
$report = Join-Path $output "$([IO.Path]::GetFileNameWithoutExtension($Drill)).json"
$signal = [IO.Path]::ChangeExtension($report, '.flash')
if (Test-Path -LiteralPath $signal) {
    Remove-Item -LiteralPath $signal
}

Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class FlashCapture
{
    [StructLayout(LayoutKind.Sequential)]
    public struct Rect { public int Left, Top, Right, Bottom; }

    [DllImport("user32.dll")]
    public static extern bool SetProcessDpiAwarenessContext(IntPtr context);
    [DllImport("user32.dll")]
    public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr hwnd, out Rect rect);
    [DllImport("user32.dll")]
    public static extern bool PrintWindow(IntPtr hwnd, IntPtr dc, uint flags);
}
'@

[void][FlashCapture]::SetProcessDpiAwarenessContext([IntPtr](-4))
$start = [Diagnostics.ProcessStartInfo]::new(
    $exe, "--play-test $([IO.Path]::GetFileName($Drill)) --out `"$report`" --monitor 2 --no-capture")
$start.UseShellExecute = $false
$start.EnvironmentVariables['AIMVAL_UPSTREAM'] = $Upstream
$start.EnvironmentVariables['AIMVAL_PACK_ROOT'] = $PackRoot
$process = [Diagnostics.Process]::Start($start)
try {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $window = [IntPtr]::Zero
    while (!$process.HasExited -and $timer.ElapsedMilliseconds -lt 10000) {
        $process.Refresh()
        $window = $process.MainWindowHandle
        if ($window -ne [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 50
    }
    if ($window -eq [IntPtr]::Zero) {
        $errorFile = Join-Path (Split-Path -Parent $exe) 'client-error.txt'
        if (Test-Path -LiteralPath $errorFile) { Get-Content -LiteralPath $errorFile }
        throw 'No client window for the flash drill.'
    }
    if ([FlashCapture]::GetForegroundWindow() -eq $window) {
        throw 'The flash drill took foreground focus.'
    }
    $timer.Restart()
    while (!$process.HasExited -and $timer.ElapsedMilliseconds -lt 120000) {
        if (Test-Path -LiteralPath $signal) { break }
        Start-Sleep -Milliseconds 20
    }
    if (!(Test-Path -LiteralPath $signal)) {
        throw "No flash stage before the timeout (PID $($process.Id))."
    }
    Start-Sleep -Milliseconds 80
    $rect = [FlashCapture+Rect]::new()
    if (![FlashCapture]::GetWindowRect($window, [ref]$rect)) {
        throw 'No window rectangle.'
    }
    $bitmap = [Drawing.Bitmap]::new($rect.Right - $rect.Left, $rect.Bottom - $rect.Top)
    try {
        $graphics = [Drawing.Graphics]::FromImage($bitmap)
        try {
            $dc = $graphics.GetHdc()
            try {
                if (![FlashCapture]::PrintWindow($window, $dc, 2)) {
                    throw 'PrintWindow failed.'
                }
            } finally { $graphics.ReleaseHdc($dc) }
        } finally { $graphics.Dispose() }
        $path = Join-Path $output 'flash-drill.png'
        $bitmap.Save($path, [Drawing.Imaging.ImageFormat]::Png)
        $pixel = $bitmap.GetPixel([int](($rect.Right - $rect.Left) / 2),
            [int](($rect.Bottom - $rect.Top) / 4))
        Write-Host "flash drill PID $($process.Id) $path center pixel $($pixel.R),$($pixel.G),$($pixel.B)"
        if (($pixel.R + $pixel.G + $pixel.B) -lt 400) {
            throw 'The captured frame is not lit; the flash may not have rendered.'
        }
    } finally { $bitmap.Dispose() }
    if (!$process.WaitForExit(120000) -or $process.ExitCode -ne 0) {
        throw "The flash play test failed (PID $($process.Id))."
    }
    $result = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
    if ($result.drill.complete -ne $true) {
        throw 'The flash play test report is incomplete.'
    }
    Write-Host "flash drill report $report"
} finally {
    if (!$process.HasExited) {
        $process.Kill()
        $process.WaitForExit()
    }
    $process.Dispose()
}
