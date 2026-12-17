param(
    [Parameter(Mandatory = $true)]
    [string] $Script,
    [string] $Drill = 'ascent-a-main-attack-pre-aim-easy.json',
    [ValidateSet('dev', 'release')]
    [string] $Configuration = 'release',
    [string] $Out = ''
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

$existing = Get-Process -Name 'aimval-engine' -ErrorAction SilentlyContinue
if ($existing) {
    throw 'AimVal is already running.'
}

$exe = Join-Path $root "build/$Configuration/apps/client/aimval-engine.exe"
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw "Missing $Configuration aimval-engine.exe at $exe."
}

$scriptPath = if ([System.IO.Path]::IsPathRooted($Script)) { $Script } else { Join-Path $root $Script }
if (!(Test-Path -LiteralPath $scriptPath -PathType Leaf)) {
    throw "Scene script not found: $scriptPath"
}
$scriptPath = (Resolve-Path -LiteralPath $scriptPath).Path

if ([string]::IsNullOrWhiteSpace($Out)) {
    $stem = [System.IO.Path]::GetFileNameWithoutExtension($scriptPath)
    $outDir = Join-Path $root "build/validation/scene-script/$stem"
} else {
    $outDir = if ([System.IO.Path]::IsPathRooted($Out)) { $Out } else { Join-Path $root $Out }
}
New-Item -ItemType Directory -Path $outDir -Force | Out-Null
$reportPath = if ($outDir.EndsWith('.json', [System.StringComparison]::OrdinalIgnoreCase)) {
    $outDir
} else {
    Join-Path $outDir 'report.json'
}
$reportDir = Split-Path -Parent $reportPath
if (Test-Path -LiteralPath $reportPath -PathType Leaf) {
    Remove-Item -LiteralPath $reportPath -Force
}

$tmpAppData = Join-Path $root 'build/tmp-appdata'
New-Item -ItemType Directory -Path $tmpAppData -Force | Out-Null

$errorPath = Join-Path (Split-Path -Parent $exe) 'client-error.txt'
if (Test-Path -LiteralPath $errorPath -PathType Leaf) {
    Remove-Item -LiteralPath $errorPath -Force
}

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class SceneScriptWin32
{
    public delegate bool EnumWindowsProc(IntPtr hwnd, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern IntPtr GetForegroundWindow();

    [DllImport("user32.dll")]
    public static extern uint GetWindowThreadProcessId(IntPtr hwnd, out int pid);

    [DllImport("user32.dll")]
    public static extern bool IsWindowVisible(IntPtr hwnd);

    [DllImport("user32.dll")]
    public static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);
}
'@

$arguments = "--play-test `"$Drill`" --script `"$scriptPath`" --pipeline valorant --no-capture --out `"$outDir`""
$start = [Diagnostics.ProcessStartInfo]::new($exe, $arguments)
$start.UseShellExecute = $false
$start.WorkingDirectory = Split-Path -Parent $exe
$start.EnvironmentVariables['APPDATA'] = $tmpAppData
$start.EnvironmentVariables['AIMVAL_PACK_ROOT'] = Join-Path $root 'assets-local/content'
$start.EnvironmentVariables['AIMVAL_UPSTREAM'] = if ($env:AIMVAL_UPSTREAM) { $env:AIMVAL_UPSTREAM } else { Join-Path $root '.upstream/open-aim' }
$start.EnvironmentVariables['AIMVAL_ASSETS'] = Join-Path $root 'assets-local'

$process = [Diagnostics.Process]::Start($start)
try {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $visibleWindowSeen = $false
    $focusTaken = $false
    while (!$process.HasExited -and $timer.ElapsedMilliseconds -lt 180000) {
        $fgPid = 0
        [void][SceneScriptWin32]::GetWindowThreadProcessId(
            [SceneScriptWin32]::GetForegroundWindow(), [ref]$fgPid)
        if ($fgPid -eq $process.Id) {
            $focusTaken = $true
        }
        $targetPid = $process.Id
        [void][SceneScriptWin32]::EnumWindows({
            param($hwnd, $lparam)
            $winPid = 0
            [void][SceneScriptWin32]::GetWindowThreadProcessId($hwnd, [ref]$winPid)
            if ($winPid -eq $targetPid -and [SceneScriptWin32]::IsWindowVisible($hwnd)) {
                $script:visibleWindowSeen = $true
                return $false
            }
            return $true
        }, [IntPtr]::Zero)
        if ($focusTaken) {
            throw "AimVal took foreground focus (PID $($process.Id))."
        }
        if ($visibleWindowSeen) {
            throw "AimVal showed a visible window (PID $($process.Id))."
        }
        Start-Sleep -Milliseconds 25
    }
    if (!$process.HasExited) {
        throw 'Timed out waiting for scene script run.'
    }
    if ($process.ExitCode -ne 0) {
        if (Test-Path -LiteralPath $errorPath -PathType Leaf) {
            Get-Content -LiteralPath $errorPath -Encoding UTF8 | Write-Host
        }
        throw "aimval exited $($process.ExitCode)."
    }
    if (!(Test-Path -LiteralPath $reportPath -PathType Leaf)) {
        throw "Missing report at $reportPath"
    }
    $report = Get-Content -LiteralPath $reportPath -Raw -Encoding UTF8 | ConvertFrom-Json
    Write-Host ("Scene script completed in {0:N2}s ({1} frames, {2}x{3})" -f
        $report.drill.time, $report.frames, $report.present.buffer_width, $report.present.buffer_height)
    foreach ($shot in $report.shots) {
        $pngPath = Join-Path $reportDir $shot.file
        $exists = Test-Path -LiteralPath $pngPath -PathType Leaf
        Write-Host ("  shot {0}: t={1:N3}s slot={2} weapon={3} viewmodel={4} skin={5} shots={6} hits={7} bots={8} file={9}" -f
            $shot.name, $shot.time, $shot.slot, $shot.active_weapon, $shot.viewmodel_weapon,
            $shot.skin, $shot.shots_fired, $shot.hits, $shot.visible_bots,
            $(if ($exists) { $pngPath } else { 'MISSING' }))
        if (-not $exists) {
            throw "Missing shot PNG: $pngPath"
        }
    }
    $loadErrors = @($report.load_errors)
    Write-Host ("Load errors: {0}" -f $loadErrors.Count)
    foreach ($err in $loadErrors) {
        Write-Host "  $err"
    }
    Write-Host "Report: $reportPath"
} finally {
    if ($process -and !$process.HasExited) {
        $process.Kill()
        $process.WaitForExit()
    }
    if ($process) {
        $process.Dispose()
    }
}
