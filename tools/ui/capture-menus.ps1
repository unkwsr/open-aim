param(
    [string] $PackRoot = $env:AIMVAL_PACK_ROOT,
    [string] $ValidationDir = '',
    [switch] $ImGui,
    [switch] $SkipFlow,
    [switch] $Screens2,
    [string[]] $Only = @()
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$exe = Join-Path $root 'build/dev/apps/client/aimval.exe'
if (!$ValidationDir) {
    $ValidationDir = if ($Screens2) { 'build/validation/m6b2' } else { 'build/validation/m6b' }
}
$output = Join-Path $root $ValidationDir
$guard = & node (Join-Path $root 'tools/game-guard.mjs')
if ($LASTEXITCODE -ne 0 -or $guard -match 'GAME RUNNING') {
    throw "Game guard blocked menu capture. $guard"
}
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw 'Build the Debug client with tools/check.ps1 first.'
}
if (Get-Process aimval -ErrorAction SilentlyContinue | Where-Object Path -EQ $exe) {
    throw 'This AimVal build is already running.'
}
if (!$PackRoot) {
    $localContent = Join-Path $root 'content'
    $sharedContent = [IO.Path]::GetFullPath((Join-Path $root '../../AimVal/content'))
    $PackRoot = if (Test-Path -LiteralPath (Join-Path $localContent 'maps/infinity.pack')) {
        $localContent
    } else {
        $sharedContent
    }
}
if (!$SkipFlow -and !(Test-Path -LiteralPath (Join-Path $PackRoot 'maps/infinity.pack'))) {
    throw 'The menu flow needs the Abyss pack. Supply -PackRoot for a shared content directory.'
}

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class MenuCapture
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
    [DllImport("kernel32.dll")]
    public static extern uint SetThreadExecutionState(uint state);
    [DllImport("user32.dll", EntryPoint="SendMessageTimeoutW")]
    public static extern IntPtr SendMessageTimeout(IntPtr hwnd, uint message,
        IntPtr wp, IntPtr lp, uint flags, uint timeout, out IntPtr result);
}
'@

[void][MenuCapture]::SetProcessDpiAwarenessContext([IntPtr](-4))
$secondary = @([Windows.Forms.Screen]::AllScreens | Where-Object { !$_.Primary })
if (!$secondary) { throw 'No secondary monitor found.' }
[void](New-Item -ItemType Directory -Force -Path $output)
$wakeResult = [IntPtr]::Zero
[void][MenuCapture]::SendMessageTimeout([IntPtr]65535, 0x112, [IntPtr]0xF170,
    [IntPtr](-1), 2, 250, [ref]$wakeResult)
[void][MenuCapture]::SetThreadExecutionState([uint32]2147483650)
$backendFlag = if ($ImGui) { '--imgui-ui' } else { '--rml-ui' }
$captureSpecs = if ($ImGui) {
    @('drills', 'online', 'settings', 'keybinds', 'video', 'audio', 'import', 'pause', 'results') |
        ForEach-Object { @{ Name = $_; Args = "--menu-screen $_" } }
} elseif ($Screens2) {
    @(
        @{ Name = 'settings-sens'; Args = '--menu-screen sens' },
        @{ Name = 'settings-crosshair'; Args = '--menu-screen crosshair' },
        @{ Name = 'settings-keybinds'; Args = '--menu-screen keybinds' },
        @{ Name = 'settings-video'; Args = '--menu-screen video' },
        @{ Name = 'settings-audio'; Args = '--menu-screen audio' },
        @{ Name = 'settings-language'; Args = '--menu-screen language' },
        @{ Name = 'settings-import'; Args = '--menu-screen import' },
        @{ Name = 'collection'; Args = '--menu-screen collection' },
        @{ Name = 'agent-picker'; Args = '--menu-screen agent-picker' },
        @{ Name = 'creator'; Args = '--menu-screen creator' },
        @{ Name = 'lobby-ko'; Args = '--menu-screen lobby --lang ko' }
    )
} else {
    (@('lobby', 'online', 'duel-setups', 'loading', 'connecting', 'pause', 'results', 'settings', 'video') |
        ForEach-Object { @{ Name = $_; Args = "--menu-screen $_" } }) + @(
        @{ Name = 'match-overlay'; Args = '--menu-screen match-overlay --menu-size 1920x1080' }
    )
}
if ($Only.Count -gt 0) {
    $captureSpecs = $captureSpecs | Where-Object { $Only -contains $_.Name }
}
try {
    foreach ($spec in $captureSpecs) {
        $screen = $spec.Name
        $start = [Diagnostics.ProcessStartInfo]::new(
            $exe, "$($spec.Args) $backendFlag --monitor 2 --no-capture")
        $start.UseShellExecute = $false
        $start.EnvironmentVariables['AIMVAL_UPSTREAM'] = $env:AIMVAL_UPSTREAM
        $start.EnvironmentVariables['AIMVAL_PACK_ROOT'] = $PackRoot
        $process = [Diagnostics.Process]::Start($start)
        try {
            $timer = [Diagnostics.Stopwatch]::StartNew()
            $window = [IntPtr]::Zero
            while (!$process.HasExited -and $timer.ElapsedMilliseconds -lt 5000) {
                $process.Refresh()
                $window = $process.MainWindowHandle
                if ($window -ne [IntPtr]::Zero) { break }
                Start-Sleep -Milliseconds 25
            }
            if ($window -eq [IntPtr]::Zero) {
                $errorFile = Join-Path (Split-Path -Parent $exe) 'client-error.txt'
                if (Test-Path -LiteralPath $errorFile) {
                    Get-Content -LiteralPath $errorFile
                }
                throw "No window for $screen."
            }
            Start-Sleep -Milliseconds 500
            if ([MenuCapture]::GetForegroundWindow() -eq $window) {
                throw "Menu $screen took foreground focus."
            }
            $rect = [MenuCapture+Rect]::new()
            if (![MenuCapture]::GetWindowRect($window, [ref]$rect)) {
                throw "No window rectangle for $screen."
            }
            $bounds = [Drawing.Rectangle]::FromLTRB(
                $rect.Left, $rect.Top, $rect.Right, $rect.Bottom)
            if (!($secondary | Where-Object { $_.Bounds.Contains($bounds) })) {
                throw "Menu $screen extends outside the secondary monitor."
            }
            $bitmap = [Drawing.Bitmap]::new($bounds.Width, $bounds.Height)
            try {
                $graphics = [Drawing.Graphics]::FromImage($bitmap)
                try {
                    $dc = $graphics.GetHdc()
                    try {
                        if (![MenuCapture]::PrintWindow($window, $dc, 2)) {
                            throw "PrintWindow failed for $screen."
                        }
                    } finally { $graphics.ReleaseHdc($dc) }
                } finally { $graphics.Dispose() }
                $pixel = $bitmap.GetPixel([int]($bounds.Width / 2), [int]($bounds.Height / 2))
                if (($pixel.R -bor $pixel.G -bor $pixel.B) -eq 0) {
                    throw "Black client area in $screen."
                }
                $path = Join-Path $output "$screen.png"
                $bitmap.Save($path, [Drawing.Imaging.ImageFormat]::Png)
                Write-Host "$screen $($bounds.Width)x$($bounds.Height) PID $($process.Id) $path"
            } finally { $bitmap.Dispose() }
            if (!$process.WaitForExit(8000) -or $process.ExitCode -ne 0) {
                throw "Menu capture process failed for $screen."
            }
        } finally {
            if (!$process.HasExited) {
                $process.Kill()
                $process.WaitForExit()
            }
            $process.Dispose()
        }
    }
    if (!$SkipFlow) {
        foreach ($pipeline in 'valorant', 'lowest') {
            $start = [Diagnostics.ProcessStartInfo]::new(
                $exe, "--menu-flow $backendFlag --pipeline $pipeline --monitor 2 --no-capture")
            $start.UseShellExecute = $false
            $start.EnvironmentVariables['AIMVAL_PACK_ROOT'] = $PackRoot
            $process = [Diagnostics.Process]::Start($start)
            try {
                # Debug Play loads the real map collision before rendering the first round frame.
                if (!$process.WaitForExit(90000) -or $process.ExitCode -ne 0) {
                    throw "The $pipeline flow failed (PID $($process.Id))."
                }
                $report = Join-Path (Split-Path -Parent $exe) 'smoke-report.json'
                Copy-Item -LiteralPath $report -Destination (Join-Path $output "flow-$pipeline.json")
                Write-Host "$pipeline play, pause, resume, results and exit passed."
            } finally {
                if (!$process.HasExited) {
                    $process.Kill()
                    $process.WaitForExit()
                }
                $process.Dispose()
            }
        }
    }
} finally { [void][MenuCapture]::SetThreadExecutionState([uint32]2147483648) }
