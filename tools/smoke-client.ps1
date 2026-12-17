param(
    [ValidateSet('valorant', 'lowest')]
    [string[]] $Pipelines = @('valorant', 'lowest'),
    [ValidateSet('off', 'on', 'boost')]
    [string] $Reflex = 'on',
    [switch] $Stretched,
    [switch] $Vsync,
    [switch] $Resize,
    [switch] $Drill1440p,
    [switch] $PlayHarness,
    [ValidateSet('dev', 'release')]
    [string] $Configuration = 'dev'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$guard = (Join-Path $root 'tools/game-guard.mjs')
$gameState = & node $guard
$guardExit = $LASTEXITCODE
$gameState | Write-Host
if ($guardExit -ne 0 -or ($gameState -match 'GAME RUNNING')) {
    throw 'Game guard blocked the client smoke test.'
}

$exe = Join-Path $root "build/$Configuration/apps/client/aimval-engine.exe"
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw "Missing $Configuration aimval-engine.exe."
}
if (($Drill1440p -or $PlayHarness) -and ($Stretched -or $Resize)) {
    throw 'Scripted drill checks use the full secondary display.'
}
$existing = Get-CimInstance Win32_Process -Filter "Name='aimval-engine.exe'"
if ($existing) {
    $details = $existing | ForEach-Object { "$($_.ProcessId) $($_.ExecutablePath)" }
    throw "AimVal is already running ($($details -join ', '))."
}

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class AimValSmoke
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
    public static extern bool GetClientRect(IntPtr hwnd, out Rect rect);

    [DllImport("user32.dll")]
    public static extern bool SetWindowPos(IntPtr hwnd, IntPtr after,
        int x, int y, int width, int height, uint flags);

    [DllImport("user32.dll")]
    public static extern bool PrintWindow(IntPtr hwnd, IntPtr dc, uint flags);

    [DllImport("user32.dll")]
    public static extern IntPtr MonitorFromWindow(IntPtr hwnd, uint flags);

    [DllImport("user32.dll", EntryPoint="GetMonitorInfoW")]
    public static extern bool GetMonitorInfo(IntPtr monitor, ref MonitorInfo info);

    [DllImport("user32.dll")]
    public static extern bool SetProcessDpiAwarenessContext(IntPtr context);

    [DllImport("user32.dll", EntryPoint="SendMessageTimeoutW")]
    public static extern IntPtr SendMessageTimeout(IntPtr hwnd, uint msg, IntPtr wp,
        IntPtr lp, uint flags, uint timeoutMs, out IntPtr result);

    [DllImport("kernel32.dll")]
    public static extern uint SetThreadExecutionState(uint state);
}
'@

function Assert-NoFocus([int] $target) {
    $foregroundPid = 0
    [void][AimValSmoke]::GetWindowThreadProcessId(
        [AimValSmoke]::GetForegroundWindow(), [ref]$foregroundPid)
    if ($foregroundPid -eq $target) {
        throw "AimVal took foreground focus (PID $target)."
    }
}

function Save-Window([IntPtr] $window, [string] $path) {
    $rect = New-Object AimValSmoke+Rect
    $monitor = New-Object AimValSmoke+MonitorInfo
    $monitor.Size = [Runtime.InteropServices.Marshal]::SizeOf($monitor)
    $handle = [AimValSmoke]::MonitorFromWindow($window, 0)
    if ($handle -eq [IntPtr]::Zero -or
        ![AimValSmoke]::GetMonitorInfo($handle, [ref]$monitor) -or
        ($monitor.Flags -band 1)) {
        throw 'AimVal is not on a secondary monitor.'
    }
    if (![AimValSmoke]::GetWindowRect($window, [ref]$rect)) {
        throw 'Cannot read the AimVal window rectangle.'
    }
    if ($rect.Left -lt $monitor.Monitor.Left -or $rect.Top -lt $monitor.Monitor.Top -or
        $rect.Right -gt $monitor.Monitor.Right -or $rect.Bottom -gt $monitor.Monitor.Bottom) {
        throw 'AimVal extends beyond its monitor.'
    }

    $bitmap = [Drawing.Bitmap]::new($rect.Right - $rect.Left, $rect.Bottom - $rect.Top)
    try {
        $graphics = [Drawing.Graphics]::FromImage($bitmap)
        try {
            $dc = $graphics.GetHdc()
            try {
                if (![AimValSmoke]::PrintWindow($window, $dc, 2)) {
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

[void][AimValSmoke]::SetProcessDpiAwarenessContext([IntPtr](-4))
$secondary = [Windows.Forms.Screen]::AllScreens |
    Where-Object { !$_.Primary } |
    Select-Object -First 1
if (!$secondary) {
    throw 'No secondary monitor found.'
}
Write-Host "Secondary monitor $($secondary.DeviceName) $($secondary.Bounds)"

$validation = Join-Path $root $(if ($PlayHarness -or $Drill1440p) {
    'build/validation/m6a-play'
} else {
    'build/validation/m1'
})
[void](New-Item -ItemType Directory -Path $validation -Force)
$exeDir = Split-Path -Parent $exe
$reportPath = Join-Path $exeDir 'smoke-report.json'
$errorPath = Join-Path $exeDir 'client-error.txt'
$wakeResult = [IntPtr]::Zero
[void][AimValSmoke]::SendMessageTimeout([IntPtr]65535, 0x112, [IntPtr]0xF170,
    [IntPtr](-1), 2, 250, [ref]$wakeResult)
[void][AimValSmoke]::SetThreadExecutionState([uint32]2147483650)
try {
    if ($PlayHarness) {
        $testDatabase = Join-Path $validation 'history/drills.sqlite3'
        if (Test-Path -LiteralPath $testDatabase) {
            Remove-Item -LiteralPath $testDatabase
        }
        $cases = @(
            @{ Name = 'ascent'; File = 'ascent-a-main-attack-pre-aim-easy.json';
               Map = 'ascent'; Pipeline = 'valorant' },
            @{ Name = 'arena'; File = 'arena.json'; Map = ''; Pipeline = 'lowest' }
        )
        foreach ($case in $cases) {
            $name = $case.Name
            $reportPath = Join-Path $validation "$name.json"
            $stages = @{ playing = $false; hit = $false; kill = $false; results = $false }
            foreach ($stage in @('playing', 'hit', 'kill', 'results', 'json')) {
                $old = Join-Path $validation "$name.$stage"
                if (Test-Path -LiteralPath $old) {
                    Remove-Item -LiteralPath $old
                }
            }
            if (Test-Path -LiteralPath $errorPath) {
                Remove-Item -LiteralPath $errorPath
            }
            $arguments = "--play-test $($case.File) --pipeline $($case.Pipeline) " +
                "--monitor secondary --no-capture --reflex $Reflex --fps-cap 120 " +
                "--out `"$reportPath`""
            $start = [Diagnostics.ProcessStartInfo]::new($exe, $arguments)
            $start.UseShellExecute = $false
            $process = [Diagnostics.Process]::Start($start)
            try {
                Write-Host "$name PID $($process.Id)"
                $timer = [Diagnostics.Stopwatch]::StartNew()
                while (!$process.HasExited -and $timer.ElapsedMilliseconds -lt 90000) {
                    Assert-NoFocus $process.Id
                    $process.Refresh()
                    foreach ($stage in @('playing', 'hit', 'kill', 'results')) {
                        if (!$stages[$stage] -and $process.MainWindowHandle -ne [IntPtr]::Zero -and
                            (Test-Path -LiteralPath (Join-Path $validation "$name.$stage"))) {
                            Save-Window $process.MainWindowHandle (
                                Join-Path $validation "$name-$stage.png")
                            $stages[$stage] = $true
                        }
                    }
                    Start-Sleep -Milliseconds 25
                }
                if (!$process.HasExited -or $process.ExitCode -ne 0) {
                    if (Test-Path -LiteralPath $errorPath) {
                        Get-Content -LiteralPath $errorPath -Encoding UTF8
                    }
                    throw "$name play test failed. See $reportPath."
                }
                $report = Get-Content -LiteralPath $reportPath -Raw -Encoding UTF8 |
                    ConvertFrom-Json
                $drill = $report.drill
                if (!$stages.playing -or !$stages.hit -or !$stages.results -or
                    !$report.marker_order_ok -or
                    $report.pipeline -ne $case.Pipeline -or $drill.map -ne $case.Map -or
                    $drill.rank -ne 'bronze' -or $drill.time -le 0 -or $drill.score -le 0 -or
                    $drill.hits -le 0 -or $drill.volume -ne 0 -or !$drill.record_saved -or
                    ($drill.kills -gt 0 -and !$stages.kill)) {
                    throw "$name play evidence failed its checks. See $reportPath."
                }
                Write-Host ("$name $($drill.rank) score $($drill.score), $($drill.hits) hits, " +
                    "record saved, gameplay, hit and results captured.")
            } finally {
                if (!$process.HasExited) {
                    $process.Kill()
                    $process.WaitForExit()
                }
                $process.Dispose()
            }
        }
        return
    }
    foreach ($pipeline in $Pipelines) {
        $name = if ($Reflex -eq 'on' -and !$Stretched -and !$Vsync -and !$Resize) {
            $pipeline
        } else {
            "$pipeline-$Reflex-stretch$([int]$Stretched.IsPresent)-vsync$([int]$Vsync.IsPresent)" +
                "-resize$([int]$Resize.IsPresent)"
        }
        if ($Drill1440p) {
            $name = "ascent-1440p-$name"
            $reportPath = Join-Path $validation "$name.json"
        }
        foreach ($path in $reportPath, $errorPath) {
            if (Test-Path -LiteralPath $path) {
                Remove-Item -LiteralPath $path
            }
        }

        $start = New-Object Diagnostics.ProcessStartInfo
        $start.FileName = $exe
        $start.WorkingDirectory = $validation
        $start.UseShellExecute = $false
        $start.Arguments = "--smoke --frames 600 --monitor secondary --no-capture " +
            "--pipeline $pipeline --reflex $Reflex"
        if ($Drill1440p) {
            $start.Arguments += " --play-test ascent-a-main-attack-pre-aim-easy.json " +
                "--out `"$reportPath`""
        }
        if ($Stretched) { $start.Arguments += ' --stretched' }
        if ($Vsync) { $start.Arguments += ' --vsync' }
        $process = [Diagnostics.Process]::Start($start)
        try {
            Write-Host "$pipeline PID $($process.Id)"
            $timer = [Diagnostics.Stopwatch]::StartNew()
            $window = [IntPtr]::Zero
            $seenWindowMs = -1
            $captured = $false
            $resizeRequested = $false
            $initialClient = New-Object AimValSmoke+Rect
            $finalClient = New-Object AimValSmoke+Rect
            $timeout = if ($Drill1440p) { 90000 } else { 20000 }
            while (!$process.HasExited -and $timer.ElapsedMilliseconds -lt $timeout) {
                $process.Refresh()
                Assert-NoFocus $process.Id
                if ($window -eq [IntPtr]::Zero) {
                    $window = $process.MainWindowHandle
                    if ($window -ne [IntPtr]::Zero) {
                        $seenWindowMs = $timer.ElapsedMilliseconds
                    }
                }
                if ($Resize -and !$resizeRequested -and $seenWindowMs -ge 0 -and
                    $timer.ElapsedMilliseconds -ge ($seenWindowMs + 650)) {
                    $rect = New-Object AimValSmoke+Rect
                    # SWP_ASYNCWINDOWPOS | SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOMOVE
                    if (![AimValSmoke]::GetWindowRect($window, [ref]$rect) -or
                        ![AimValSmoke]::GetClientRect($window, [ref]$initialClient) -or
                        ![AimValSmoke]::SetWindowPos($window, [IntPtr]::Zero, 0, 0,
                            $rect.Right - $rect.Left - 160, $rect.Bottom - $rect.Top - 100,
                            0x4016)) {
                        throw 'Cannot resize the AimVal window.'
                    }
                    $resizeRequested = $true
                }
                if (!$Drill1440p -and !$captured -and $seenWindowMs -ge 0 -and
                    $timer.ElapsedMilliseconds -ge ($seenWindowMs + 1000)) {
                    Save-Window $window (Join-Path $validation "$name.png")
                    if ($Resize -and
                        ![AimValSmoke]::GetClientRect($window, [ref]$finalClient)) {
                        throw 'Cannot read the resized client area.'
                    }
                    $captured = $true
                }
                Start-Sleep -Milliseconds 25
            }
            if (!$process.HasExited) {
                throw "Timed out waiting for $pipeline PID $($process.Id)."
            }
            if ($process.ExitCode -ne 0) {
                $detail = if (Test-Path -LiteralPath $errorPath) {
                    Get-Content -LiteralPath $errorPath -Encoding UTF8 -Raw
                } else {
                    'See the smoke report.'
                }
                throw "$pipeline exited $($process.ExitCode). $detail"
            }
            if (!$Drill1440p -and !$captured) {
                throw "$pipeline exited before PrintWindow could capture it."
            }

            if (!$Drill1440p) {
                Copy-Item -LiteralPath $reportPath -Destination (Join-Path $validation "$name.json")
            }
            $report = Get-Content -LiteralPath $reportPath -Encoding UTF8 -Raw | ConvertFrom-Json
            if ($report.pipeline -ne $pipeline -or $report.frames -ne 600 -or
                !$report.marker_order_ok -or $report.reflex.marker_errors -ne 0 -or
                $report.reflex.sleep_errors -ne 0) {
                throw "$pipeline failed the frame or marker checks. See $validation."
            }
            if ($report.reflex.effective -ne $Reflex -or
                ($Reflex -ne 'off' -and $report.reflex.driver_reports -le 0)) {
                throw "$pipeline has no Reflex latency frames. See $validation."
            }
            if ($Stretched -and $report.present.buffer_width -ne
                [Math]::Floor($report.present.buffer_height * 4 / 3)) {
                throw "$pipeline did not render a 4:3 buffer."
            }
            if ($Vsync -and ($report.present.sync_interval -ne 1 -or $report.present.tearing)) {
                throw "$pipeline did not present with VSync."
            }
            if ($Resize -and ($initialClient.Bottom -eq $finalClient.Bottom -or
                $finalClient.Bottom -ne $report.present.buffer_height)) {
                throw "$pipeline did not resize the swapchain to the new client height."
            }
            if ($Drill1440p -and ($report.drill.map -ne 'ascent' -or $report.drill.complete -or
                $report.drill.time -le 0 -or $report.drill.hits -le 0 -or
                $report.present.buffer_width -ne 2560 -or $report.present.buffer_height -ne 1440 -or
                ($report.drill.scene_size -join 'x') -ne '2560x1440')) {
                throw "$pipeline did not measure 2560x1440 Ascent gameplay. See $reportPath."
            }
            $ms = $report.frame_time_ms
            $format = "{0}: {1} frames, p50/p99/p99.9 {2:N3}/{3:N3}/{4:N3} ms, " +
                "Reflex {5}, {6} reports, PC latency {7:N3} ms, app sleep {8}, marker order OK"
            Write-Host ($format -f
                $pipeline, $report.frames, $ms.p50, $ms.p99, $ms.p99_9,
                $report.reflex.effective, $report.reflex.driver_reports,
                $report.reflex.pc_latency_ms, $report.reflex.app_called_sleep)
        } finally {
            if (!$process.HasExited) {
                $process.Kill()
                $process.WaitForExit()
            }
            $process.Dispose()
        }
    }
} finally {
    [void][AimValSmoke]::SetThreadExecutionState([uint32]2147483648)
}
