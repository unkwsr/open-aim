param(
    [ValidateSet('dev', 'release')]
    [string] $Configuration = 'dev',
    [string] $Drill = 'ascent-a-main-attack-pre-aim-easy.json',
    [int] $Frames = 900,
    [string] $Monitor = 'secondary'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$guard = (Join-Path $root 'tools/game-guard.mjs')
$gameState = & node $guard
$guardExit = $LASTEXITCODE
$gameState | Write-Host
if ($guardExit -ne 0 -or ($gameState -match 'GAME RUNNING')) {
    throw 'Game guard blocked the weapon switch capture.'
}

$exe = Join-Path $root "build/$Configuration/apps/client/aimval-engine.exe"
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw "Missing $Configuration aimval-engine.exe."
}
$existing = Get-CimInstance Win32_Process -Filter "Name='aimval-engine.exe'"
if ($existing) {
    throw "AimVal is already running."
}

Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class AimValSwitch
{
    [StructLayout(LayoutKind.Sequential)]
    public struct Rect
    {
        public int Left, Top, Right, Bottom;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct MonitorInfo
    {
        public int Size;
        public Rect Monitor, Work;
        public uint Flags;
    }

    [DllImport("user32.dll")]
    public static extern IntPtr GetForegroundWindow();

    [DllImport("user32.dll")]
    public static extern uint GetWindowThreadProcessId(IntPtr hwnd, out int pid);

    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr hwnd, out Rect rect);

    [DllImport("user32.dll")]
    public static extern bool PrintWindow(IntPtr hwnd, IntPtr dc, uint flags);

    [DllImport("user32.dll")]
    public static extern IntPtr MonitorFromWindow(IntPtr hwnd, uint flags);

    [DllImport("user32.dll", EntryPoint="GetMonitorInfoW")]
    public static extern bool GetMonitorInfo(IntPtr monitor, ref MonitorInfo info);

    [DllImport("user32.dll")]
    public static extern bool SetProcessDpiAwarenessContext(IntPtr context);

    [DllImport("kernel32.dll")]
    public static extern uint SetThreadExecutionState(uint state);
}
'@

function Assert-NoFocus([int] $target) {
    $foregroundPid = 0
    [void][AimValSwitch]::GetWindowThreadProcessId(
        [AimValSwitch]::GetForegroundWindow(), [ref]$foregroundPid)
    if ($foregroundPid -eq $target) {
        throw "AimVal took foreground focus (PID $target)."
    }
}

function Save-Window([IntPtr] $window, [string] $path) {
    $rect = New-Object AimValSwitch+Rect
    $monitor = New-Object AimValSwitch+MonitorInfo
    $monitor.Size = [Runtime.InteropServices.Marshal]::SizeOf($monitor)
    $handle = [AimValSwitch]::MonitorFromWindow($window, 0)
    if ($handle -eq [IntPtr]::Zero -or
        ![AimValSwitch]::GetMonitorInfo($handle, [ref]$monitor) -or
        (($monitor.Flags -band 1) -and $Monitor -eq 'secondary')) {
        throw 'AimVal is not on a secondary monitor.'
    }
    if (![AimValSwitch]::GetWindowRect($window, [ref]$rect)) {
        throw 'Cannot read the AimVal window rectangle.'
    }
    $bitmap = [Drawing.Bitmap]::new($rect.Right - $rect.Left, $rect.Bottom - $rect.Top)
    try {
        $graphics = [Drawing.Graphics]::FromImage($bitmap)
        try {
            $dc = $graphics.GetHdc()
            try {
                if (![AimValSwitch]::PrintWindow($window, $dc, 2)) {
                    throw 'PrintWindow failed.'
                }
            } finally {
                $graphics.ReleaseHdc($dc)
            }
        } finally {
            $graphics.Dispose()
        }
        $bitmap.Save($path, [Drawing.Imaging.ImageFormat]::Png)
        $center = $bitmap.GetPixel($bitmap.Width / 2, $bitmap.Height / 2)
        if (($center.R -bor $center.G -bor $center.B) -eq 0) {
            throw "PrintWindow captured a black client area at $path."
        }
    } finally {
        $bitmap.Dispose()
    }
}

[void][AimValSwitch]::SetProcessDpiAwarenessContext([IntPtr](-4))
$validation = Join-Path $root 'build/validation/weapon-switch'
[void](New-Item -ItemType Directory -Path $validation -Force)
$reportPath = Join-Path $validation 'report.json'
$errorPath = Join-Path (Split-Path -Parent $exe) 'client-error.txt'
$stages = @(
    @{ Name = 'classic'; Signal = 'secondary' },
    @{ Name = 'knife'; Signal = 'melee' },
    @{ Name = 'vandal'; Signal = 'primary' }
)
foreach ($stage in $stages) {
    foreach ($path in (Join-Path $validation "report.$($stage.Signal)"),
                      (Join-Path $validation "$($stage.Name).png")) {
        if (Test-Path -LiteralPath $path) {
            Remove-Item -LiteralPath $path
        }
    }
}
foreach ($path in $reportPath, $errorPath) {
    if (Test-Path -LiteralPath $path) {
        Remove-Item -LiteralPath $path
    }
}

$arguments = "--play-test $Drill --switch-test --pipeline valorant --monitor $Monitor " +
    "--no-capture --fps-cap 120 --frames $Frames --out `"$reportPath`""
$start = [Diagnostics.ProcessStartInfo]::new($exe, $arguments)
$start.UseShellExecute = $false
[void][AimValSwitch]::SetThreadExecutionState([uint32]2147483650)
$process = [Diagnostics.Process]::Start($start)
try {
    Write-Host "aimval PID $($process.Id)"
    $captured = @{}
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while (!$process.HasExited -and $timer.ElapsedMilliseconds -lt 120000) {
        Assert-NoFocus $process.Id
        $process.Refresh()
        $window = $process.MainWindowHandle
        foreach ($stage in $stages) {
            $signal = Join-Path $validation "report.$($stage.Signal)"
            if (!$captured[$stage.Name] -and $window -ne [IntPtr]::Zero -and
                (Test-Path -LiteralPath $signal)) {
                Save-Window $window (Join-Path $validation "$($stage.Name).png")
                $captured[$stage.Name] = $true
                Write-Host "captured $($stage.Name)"
            }
        }
        Start-Sleep -Milliseconds 25
    }
    if (!$process.HasExited) {
        throw 'Timed out waiting for the weapon switch capture.'
    }
    if ($process.ExitCode -ne 0) {
        if (Test-Path -LiteralPath $errorPath) {
            Get-Content -LiteralPath $errorPath -Encoding UTF8
        }
        throw "aimval exited $($process.ExitCode)."
    }
    foreach ($stage in $stages) {
        if (!$captured[$stage.Name]) {
            throw "Missing $($stage.Name) capture."
        }
    }
    $report = Get-Content -LiteralPath $reportPath -Raw -Encoding UTF8 | ConvertFrom-Json
    $switches = $report.switch_test
    if ($switches.Count -ne 3 -or !$report.marker_order_ok) {
        throw 'Weapon switch stages failed their checks.'
    }
    if ($switches[0].weapon -ne 'classic' -or $switches[1].weapon -ne 'melee' -or
        $switches[2].weapon -ne 'vandal') {
        throw 'Weapon switch stages did not hold Classic, melee and Vandal.'
    }
    if ($report.drill.loadout.equip_cues -ne 3) {
        throw 'Expected one equip cue per switch.'
    }
    if ($report.switch_timings.Count -ne 3 -or
        ($report.switch_timings.slot -join ',') -ne '1,2,0') {
        throw 'Missing switch latency measurements.'
    }
    $report.switch_timings | ForEach-Object {
        Write-Host ("slot {0}: {1:N3} ms simulation and slot selection" -f $_.slot, $_.milliseconds)
    }
    foreach ($stage in $stages) {
        $image = Join-Path $validation "$($stage.Name).png"
        $bitmap = [Drawing.Bitmap]::new($image)
        try {
            $colors = New-Object 'System.Collections.Generic.HashSet[int]'
            for ($y = [int]($bitmap.Height * 0.55); $y -lt $bitmap.Height; $y += 8) {
                for ($x = 0; $x -lt $bitmap.Width; $x += 8) {
                    [void]$colors.Add($bitmap.GetPixel($x, $y).ToArgb())
                }
            }
            if ($colors.Count -lt 64) {
                throw "$($stage.Name).png has no viewmodel detail."
            }
        } finally {
            $bitmap.Dispose()
        }
    }
    $switches | ForEach-Object {
        Write-Host ("{0}: slot {1}, weapon {2}, skin {3}, equip {4:N2}s, ready {5:N2}s" -f
            $_.action, $_.slot, $_.weapon, $_.skin, $_.equip_seconds, $_.ready_seconds)
    }
    Write-Host "Captures in $validation"
} finally {
    [void][AimValSwitch]::SetThreadExecutionState([uint32]2147483648)
    if (!$process.HasExited) {
        $process.Kill()
        $process.WaitForExit()
    }
    $process.Dispose()
}
