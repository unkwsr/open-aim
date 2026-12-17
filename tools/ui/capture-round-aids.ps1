param(
    [string] $Drill = 'ascent-a-main-attack-pre-aim-easy.json',
    [string] $Upstream = $env:AIMVAL_UPSTREAM,
    [string] $PackRoot = $env:AIMVAL_PACK_ROOT,
    [string] $OutputDir = '',
    [string[]] $Stages = @('impact', 'hit', 'kill'),
    [int] $Spawners = 5
)

# Captures in-round frames of the three S14a features (commits c3141ab, db249ec,
# d3f11ce): a custom magenta player tracer with a slow fade, the shooting error
# graph with numbers, and all angle aids (kill order pips, height tick, head
# height wall lines). The drill runs through --play-test on the secondary monitor
# without activation. Player settings come from AIMVAL_PLAYER_SETTINGS because
# play-test otherwise starts from defaults; see apps/client/main.cpp. APPDATA is a
# throwaway folder so Ryan's real profile is never touched.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$exe = Join-Path $root 'build/dev/apps/client/aimval-engine.exe'
if (!$OutputDir) {
    $OutputDir = 'build/validation/s14a'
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
    throw "Game guard blocked the round aids capture. $guard"
}
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw 'Build the Debug client first.'
}
$running = Get-Process aimval -ErrorAction SilentlyContinue | Where-Object Path -EQ $exe
if ($running) {
    throw "This AimVal build is already running (PID $($running.Id))."
}
[void](New-Item -ItemType Directory -Force -Path $output)
$appdata = Join-Path $output 'appdata'
if (Test-Path -LiteralPath $appdata) {
    Remove-Item -LiteralPath $appdata -Recurse -Force
}
[void](New-Item -ItemType Directory -Force -Path (Join-Path $appdata 'AimVal/creator'))

# Kill order pips only draw for 2 to 12 targets, and the stock Ascent pre-aim drill
# has fourteen. Play-test resolves drills from %APPDATA%/AimVal/creator, so the
# capture derives a five target copy of the drill there instead of touching the
# read only upstream checkout.
$scenarioPath = Join-Path $Upstream "scenarios/$Drill"
$creatorDrill = Join-Path $appdata 'AimVal/creator/s14a-aids-easy.json'
$slicerPath = Join-Path $output 'slice-drill.cjs'
$slicer = @'
const fs = require('fs');
const doc = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
doc.scene.doc.spawners = doc.scene.doc.spawners.slice(0, Number(process.argv[3]));
doc.scene.doc.rules.duration = 30;
const code = '5a4b3c2d1e0f9a8b';
doc.item.shareCode = code;
doc.item.sceneKey = 'set-' + code;
doc.item.name = 'S14a five target pre-aim';
doc.scene.shareCode = code;
doc.scene.sceneKey = 'set-' + code;
fs.writeFileSync(process.argv[4], JSON.stringify(doc, null, 1) + '\n');
'@
Set-Content -LiteralPath $slicerPath -Value $slicer -Encoding ascii
& node $slicerPath $scenarioPath $Spawners $creatorDrill
if ($LASTEXITCODE -ne 0) {
    throw 'Could not write the five target capture drill.'
}
$Drill = 's14a-aids-easy.json'
$settingsPath = Join-Path $output 'player-settings.json'
$settings = @'
{
  "bulletTracers": {
    "enabled": true,
    "mode": "custom",
    "player": {
      "enabled": true,
      "color": "#ff00ff",
      "brightness": 3.0,
      "width": 0.05,
      "length": 30.0,
      "lifetime": 0.5,
      "frequency": 1,
      "random": false
    },
    "enemy": {
      "enabled": false,
      "color": "#ff8066",
      "brightness": 2.0,
      "width": 0.03,
      "length": 8.0,
      "lifetime": 0.5,
      "frequency": 1,
      "random": false
    },
    "skins": {}
  },
  "shootingErrorGraph": "numbers",
  "angleAids": {
    "easy": { "killOrder": true, "aimLine": true, "headLines": true },
    "other": { "killOrder": true, "aimLine": true, "headLines": true }
  }
}
'@
Set-Content -LiteralPath $settingsPath -Value $settings -Encoding ascii
$report = Join-Path $output "$([IO.Path]::GetFileNameWithoutExtension($Drill)).json"
$signals = @{}
foreach ($stage in $Stages) {
    $signal = [IO.Path]::ChangeExtension($report, $stage)
    if (Test-Path -LiteralPath $signal) {
        Remove-Item -LiteralPath $signal
    }
    $signals[$stage] = $signal
}

Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class RoundAidsCapture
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

[void][RoundAidsCapture]::SetProcessDpiAwarenessContext([IntPtr](-4))
$start = [Diagnostics.ProcessStartInfo]::new(
    $exe, "--play-test $([IO.Path]::GetFileName($Drill)) --out `"$report`" " +
          "--pipeline valorant --monitor secondary --no-capture --reflex on --fps-cap 120")
Write-Host "round aids run $exe $($start.Arguments)"
$start.UseShellExecute = $false
$start.EnvironmentVariables['AIMVAL_UPSTREAM'] = $Upstream
$start.EnvironmentVariables['AIMVAL_PACK_ROOT'] = $PackRoot
$start.EnvironmentVariables['AIMVAL_PLAYER_SETTINGS'] = $settingsPath
$start.EnvironmentVariables['APPDATA'] = $appdata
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
        throw 'No client window for the round aids drill.'
    }
    if ([RoundAidsCapture]::GetForegroundWindow() -eq $window) {
        throw 'The round aids drill took foreground focus.'
    }
    $captured = @{}
    foreach ($stage in $Stages) {
        $signal = $signals[$stage]
        $timer.Restart()
        # Cold start on the port map can spend over three minutes in pack and shader
        # setup before the drill clock starts, so wait well past the drill duration.
        while (!$process.HasExited -and $timer.ElapsedMilliseconds -lt 300000) {
            if (Test-Path -LiteralPath $signal) { break }
            Start-Sleep -Milliseconds 20
        }
        if (!(Test-Path -LiteralPath $signal)) {
            if ($stage -eq 'impact') {
                throw "No impact stage before the timeout (PID $($process.Id))."
            }
            break
        }
        # The client holds the signaled frame for 250 ms, so read it inside that hold.
        $rect = [RoundAidsCapture+Rect]::new()
        if (![RoundAidsCapture]::GetWindowRect($window, [ref]$rect)) {
            throw 'No window rectangle.'
        }
        $bitmap = [Drawing.Bitmap]::new($rect.Right - $rect.Left, $rect.Bottom - $rect.Top)
        try {
            $graphics = [Drawing.Graphics]::FromImage($bitmap)
            try {
                $dc = $graphics.GetHdc()
                try {
                    if (![RoundAidsCapture]::PrintWindow($window, $dc, 2)) {
                        throw 'PrintWindow failed.'
                    }
                } finally { $graphics.ReleaseHdc($dc) }
            } finally { $graphics.Dispose() }
            $path = Join-Path $output "round-aids-$([IO.Path]::GetFileNameWithoutExtension($Drill))-$stage.png"
            $bitmap.Save($path, [Drawing.Imaging.ImageFormat]::Png)
            $captured[$stage] = $path
            $pixel = $bitmap.GetPixel([int](($rect.Right - $rect.Left) / 2),
                [int](($rect.Bottom - $rect.Top) / 2))
            Write-Host "round aids $stage PID $($process.Id) $path center pixel $($pixel.R),$($pixel.G),$($pixel.B)"
            if (($pixel.R + $pixel.G + $pixel.B) -lt 12) {
                throw "The $stage frame is black; the drill may not have rendered."
            }
        } finally { $bitmap.Dispose() }
    }
    if ($captured.Count -eq 0) {
        throw 'No round aids frames were captured.'
    }
    if (!$process.WaitForExit(120000) -or $process.ExitCode -ne 0) {
        throw "The round aids play test failed (PID $($process.Id))."
    }
    $result = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
    if ($result.drill.complete -ne $true) {
        throw 'The round aids play test report is incomplete.'
    }
    Write-Host "round aids report $report"
    foreach ($stage in $Stages) {
        if ($captured.ContainsKey($stage)) { Write-Host "round aids $stage $($captured[$stage])" }
    }
} finally {
    if (!$process.HasExited) {
        $process.Kill()
        $process.WaitForExit()
    }
    $process.Dispose()
}
