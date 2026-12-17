param([switch] $FullContent)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$mirror = $env:AIMVAL_UPSTREAM
if (-not $mirror) { $mirror = Join-Path $repo '.upstream/open-aim' }
$mirror = (Resolve-Path -LiteralPath $mirror).Path
$upstream = $mirror

Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class InstallCapture {
    [StructLayout(LayoutKind.Sequential)]
    public struct Rect { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr hwnd, out Rect rect);
    [DllImport("user32.dll")]
    public static extern bool GetClientRect(IntPtr hwnd, out Rect rect);
    [DllImport("user32.dll")]
    public static extern bool PrintWindow(IntPtr hwnd, IntPtr hdc, uint flags);
    [DllImport("user32.dll")]
    public static extern IntPtr GetDlgItem(IntPtr hwnd, int id);
    [DllImport("user32.dll")]
    public static extern bool IsWindowEnabled(IntPtr hwnd);
    [DllImport("user32.dll")]
    public static extern bool PostMessage(IntPtr hwnd, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")]
    public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")]
    public static extern IntPtr MonitorFromWindow(IntPtr hwnd, uint flags);
    [DllImport("user32.dll")]
    public static extern bool GetMonitorInfo(IntPtr monitor, ref MonitorInfo info);
    [StructLayout(LayoutKind.Sequential)]
    public struct MonitorInfo { public int Size; public Rect Bounds, Work; public uint Flags; }
    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    public static extern IntPtr SendMessageTimeout(IntPtr hwnd, uint msg, IntPtr wp,
        StringBuilder text, uint flags, uint timeout, out IntPtr result);
    [DllImport("user32.dll", EntryPoint="SendMessageTimeoutW")]
    public static extern IntPtr SendMessageTimeout(IntPtr hwnd, uint msg, IntPtr wp,
        IntPtr lp, uint flags, uint timeout, out IntPtr result);
    [DllImport("kernel32.dll")]
    public static extern uint SetThreadExecutionState(uint state);
    public static string Text(IntPtr hwnd) {
        var text = new StringBuilder(512);
        IntPtr result;
        SendMessageTimeout(hwnd, 0x000D, new IntPtr(text.Capacity), text, 2, 200, out result);
        return text.ToString();
    }
}
'@

function Require($condition, [string] $failure) {
    if (-not $condition) { throw $failure }
}
function Json([string] $path) {
    Get-Content -LiteralPath $path -Raw | ConvertFrom-Json
}
function Current {
    (Json (Join-Path $install 'current.json')).version
}
function Manifest([string] $channel) {
    (Get-Content -LiteralPath (Join-Path $site "$channel/manifest.json") -Raw).Substring(129) |
        ConvertFrom-Json
}
function Guard {
    & node (Join-Path $repo 'tools/game-guard.mjs')
    Require ($LASTEXITCODE -eq 0) 'Game guard stopped window verification.'
}
function Arguments($root, $channel) {
    @('--install-root', ('"' + $root + '"'), '--server', $base,
        '--content-mirror', ('"' + $mirror + '"'), '--no-shell', '--channel', $channel)
}
function Stop-Owned($process) {
    if (-not $process.HasExited) {
        & taskkill.exe /pid $process.Id /t /f | Out-Null
    }
    $process.Dispose()
}
function Capture-Drill($clientRoot, $content) {
    Guard
    Require (-not (Get-Process aimval -ErrorAction SilentlyContinue)) 'AimVal is already running.'
    Require (@([Windows.Forms.Screen]::AllScreens | Where-Object { -not $_.Primary }).Count -gt 0) (
        'No secondary monitor found.')
    $output = Join-Path $screens 'installed-drill.json'
    $image = Join-Path $screens 'installed-drill.png'
    $start = [Diagnostics.ProcessStartInfo]::new((Join-Path $clientRoot 'aimval-engine.exe'))
    $start.UseShellExecute = $false
    $start.Arguments = '--play-test ascent-a-main-attack-pre-aim-easy.json ' +
        "--rml-ui --pipeline valorant --monitor secondary --no-capture --reflex off --fps-cap 120 --out `"$output`""
    $start.EnvironmentVariables['AIMVAL_UPSTREAM'] = Join-Path $content 'upstream'
    $start.EnvironmentVariables['AIMVAL_PACK_ROOT'] = Join-Path $content 'packs'
    $start.EnvironmentVariables.Remove('AIMVAL_ASSETS')
    $marker = [IO.Path]::ChangeExtension($output, '.playing')
    foreach ($path in @($output, $image, $marker)) {
        if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path }
    }
    $wake = [IntPtr]::Zero
    [void][InstallCapture]::SendMessageTimeout([IntPtr]65535, 0x112, [IntPtr]0xF170,
        [IntPtr](-1), 2, 250, [ref]$wake)
    [void][InstallCapture]::SetThreadExecutionState([uint32]2147483650)
    $process = [Diagnostics.Process]::Start($start)
    try {
        $timer = [Diagnostics.Stopwatch]::StartNew()
        while (-not $process.HasExited -and $timer.Elapsed.TotalSeconds -lt 90) {
            $process.Refresh()
            $window = $process.MainWindowHandle
            Require ($window -eq [IntPtr]::Zero -or $window -ne [InstallCapture]::GetForegroundWindow()) (
                'Installed drill took foreground focus.')
            if ($window -ne [IntPtr]::Zero -and (Test-Path -LiteralPath $marker) -and
                -not (Test-Path -LiteralPath $image)) {
                $monitor = New-Object 'InstallCapture+MonitorInfo'
                $monitor.Size = [Runtime.InteropServices.Marshal]::SizeOf($monitor)
                $handle = [InstallCapture]::MonitorFromWindow($window, 0)
                Require ($handle -ne [IntPtr]::Zero -and
                    [InstallCapture]::GetMonitorInfo($handle, [ref]$monitor) -and
                    -not ($monitor.Flags -band 1)) 'Installed drill is outside the secondary monitor.'
                $size = Size $window
                $bitmap = [Drawing.Bitmap]::new($size[0], $size[1])
                $graphics = [Drawing.Graphics]::FromImage($bitmap)
                try {
                    $dc = $graphics.GetHdc()
                    try {
                        Require ([InstallCapture]::PrintWindow($window, $dc, 2)) 'Drill capture failed.'
                    } finally { $graphics.ReleaseHdc($dc) }
                    $center = $bitmap.GetPixel($bitmap.Width / 2, $bitmap.Height / 2)
                    Require (($center.R -bor $center.G -bor $center.B) -ne 0) 'Drill capture is black.'
                    $bitmap.Save($image, [Drawing.Imaging.ImageFormat]::Png)
                } finally {
                    $graphics.Dispose()
                    $bitmap.Dispose()
                }
            }
            Start-Sleep -Milliseconds 25
        }
        Require ($process.HasExited -and $process.ExitCode -eq 0) 'Installed drill failed.'
        Require (Test-Path -LiteralPath $image) 'Installed drill capture is missing.'
        $result = Json $output
        Require ($result.marker_order_ok -and $result.drill.map -eq 'ascent' -and
            $result.drill.hits -gt 0 -and $result.drill.volume -eq 0 -and
            $result.drill.peak_visible_bots -gt 0) 'Installed drill evidence is invalid.'
        $report.drill = @{ stats = 'md/installed-drill.json'; image = 'md/installed-drill.png';
            hits = $result.drill.hits; volume = $result.drill.volume;
            peakVisibleBots = $result.drill.peak_visible_bots }
    } finally {
        Stop-Owned $process
        [void][InstallCapture]::SetThreadExecutionState([uint32]2147483648)
    }
}
function Run-Installer($exe, $channel, [string[]] $flags, $expected = 0) {
    $params = @(Arguments $install $channel) + $flags
    $process = Start-Process -FilePath $exe -ArgumentList $params -WindowStyle Hidden -PassThru
    try {
        $timeout = if ($FullContent) { 900000 } else { 180000 }
        Require ($process.WaitForExit($timeout)) "Timed out waiting for $exe."
        $detail = Get-Content -LiteralPath $errorLog -Raw -ErrorAction SilentlyContinue
        Require ($process.ExitCode -eq $expected) "$exe exited $($process.ExitCode): $detail"
    } finally { Stop-Owned $process }
}
function Size([IntPtr] $hwnd, [switch] $client) {
    $rect = New-Object 'InstallCapture+Rect'
    $measured = if ($client) {
        [InstallCapture]::GetClientRect($hwnd, [ref]$rect)
    } else {
        [InstallCapture]::GetWindowRect($hwnd, [ref]$rect)
    }
    Require $measured 'Cannot measure window.'
    return @(($rect.Right - $rect.Left), ($rect.Bottom - $rect.Top))
}
function Capture($exe, $kind, $state, [scriptblock] $exercise) {
    Guard
    $root = if ($kind -eq 'launcher') { $install } else { Join-Path $run "$kind-$state" }
    $params = @(Arguments $root dev) + @('--capture-state', $state)
    $process = Start-Process -FilePath $exe -ArgumentList $params -PassThru
    $handle = [IntPtr]::Zero
    try {
        $ready = $false
        for ($i = 0; $i -lt 80; $i++) {
            Start-Sleep -Milliseconds 50
            $process.Refresh()
            Require (-not $process.HasExited) "$kind $state exited before capture."
            $handle = $process.MainWindowHandle
            $button = [InstallCapture]::GetDlgItem($handle, 102)
            $statusText = [InstallCapture]::Text([InstallCapture]::GetDlgItem($handle, 109))
            $statusReady = switch ($state) {
                'idle' { -not $statusText }
                'working' { $statusText -eq 'Checking for updates' }
                'error' { $statusText -match 'signature rejected' }
            }
            if ($button -ne [IntPtr]::Zero -and
                $statusReady -and
                [InstallCapture]::IsWindowEnabled($button) -eq ($state -ne 'working')) {
                $ready = $true
                break
            }
        }
        Require $ready "$kind $state did not become ready."
        Start-Sleep -Milliseconds 250
        $size = Size $handle -Client
        $bitmap = New-Object System.Drawing.Bitmap($size[0], $size[1])
        $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
        $name = "$kind-$state.png"
        try {
            $dc = $graphics.GetHdc()
            try {
                Require ([InstallCapture]::PrintWindow($handle, $dc, 1)) 'PrintWindow failed.'
            } finally { $graphics.ReleaseHdc($dc) }
            $bitmap.Save((Join-Path $screens $name), [System.Drawing.Imaging.ImageFormat]::Png)
        } finally {
            $graphics.Dispose()
            $bitmap.Dispose()
        }
        $measure = @{ window = (Size $handle); client = $size; image = "md/$name"; status = $statusText }
        $controls = if ($kind -eq 'setup') {
            @{ channel = 101; install = 102; folder = 104; accessKey = 105; shortcut = 106 }
        } else {
            @{ channel = 101; play = 102; repair = 103; patchNotes = 107 }
        }
        foreach ($entry in $controls.GetEnumerator()) {
            $measure[$entry.Key] = Size ([InstallCapture]::GetDlgItem($handle, $entry.Value))
        }
        $report.captures[$name] = $measure
        if ($exercise) { & $exercise $handle }
    } finally {
        if ($handle -ne [IntPtr]::Zero -and -not $process.HasExited) {
            $null = [InstallCapture]::PostMessage($handle, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
            $null = $process.WaitForExit(1000)
        }
        Stop-Owned $process
    }
}

Push-Location -LiteralPath $repo
$server = $null
$report = @{ passed = $false; fullContent = $FullContent.IsPresent; captures = @{} }
$publishOptions = @{ SkipContent = -not $FullContent }
try {
    Guard
    $sandbox = Join-Path $repo 'build/tmp/install-test'
    $run = Join-Path $sandbox ([guid]::NewGuid().ToString('N'))
    $site = Join-Path $run 'site'
    $install = Join-Path $run 'installed'
    $screens = Join-Path $repo 'build/validation/md'
    $errorLog = Join-Path $sandbox 'last-error.txt'
    $null = New-Item -ItemType Directory -Force -Path $run, $screens
    $report.run = $run

    & "$PSScriptRoot/publish.ps1" -Channel dev -LocalRoot $site -LocalRevision 1 @publishOptions
    if ($FullContent) {
        & node "$PSScriptRoot/legacy-test-manifest.mjs" $site
        Require ($LASTEXITCODE -eq 0) 'Could not create the signed legacy content list.'
    }
    $first = Manifest dev
    $mirror = Join-Path $run 'upstream'
    if ($FullContent) {
        $null = New-Item -ItemType Directory -Path $mirror
        $archive = Join-Path $run 'upstream.tar'
        # Use Git blob bytes, bypassing CRLF conversion in the Windows checkout.
        $gitArgs = @('-C', $upstream, '-c', 'core.autocrlf=false', '-c', 'core.eol=lf',
            'archive', '--format=tar', "--output=$archive", $first.content.upstreamCommit)
        & git @gitArgs
        Require ($LASTEXITCODE -eq 0) 'Could not export the pinned upstream tree.'
        try {
            & tar.exe -xf $archive -C $mirror
            Require ($LASTEXITCODE -eq 0) 'Could not extract the local content mirror.'
        } finally { Remove-Item -LiteralPath $archive }
    }
    & "$PSScriptRoot/publish.ps1" -Promote $first.version -LocalRoot $site
    $params = @('"' + (Join-Path $PSScriptRoot 'install-test-server.mjs') + '"',
        '"' + $site + '"', '"' + $run + '"')
    $server = Start-Process -FilePath (Get-Command node.exe).Source -ArgumentList $params -WindowStyle Hidden -PassThru
    $port = Join-Path $run 'port.txt'
    for ($i = 0; $i -lt 80 -and -not (Test-Path -LiteralPath $port); $i++) {
        Start-Sleep -Milliseconds 50
    }
    $base = 'http://127.0.0.1:' + (Get-Content -LiteralPath $port -Raw) + '/'
    $setup = Join-Path $site 'setup/AimValSetup.exe'
    $launcher = Join-Path $install 'AimValLauncher.exe'
    $timer = [Diagnostics.Stopwatch]::StartNew()
    Run-Installer $setup dev @('--headless')
    $timer.Stop()
    Require ((Current) -eq $first.version) 'Setup did not select the first version.'
    $report.initial = $first.version
    $report.installSeconds = $timer.Elapsed.TotalSeconds
    $report.installBytes = (Get-ChildItem -LiteralPath $install -File -Recurse -Force |
        Measure-Object -Property Length -Sum).Sum
    $state = Json (Join-Path $install 'current.json')
    $content = Join-Path $install ('content/' + $state.content)
    $version = Join-Path $install ('versions/' + $state.slot)
    Require (Test-Path -LiteralPath (Join-Path $version 'aimval_import.exe')) 'Importer missing.'
    if ($FullContent) {
        $contentFiles = @(Get-ChildItem -LiteralPath (Join-Path $content 'upstream') -File -Recurse)
        $packs = Join-Path $content 'packs'
        $mapPacks = @(Get-ChildItem -LiteralPath (Join-Path $packs 'maps') -Filter '*.pack' -File)
        $modelPacks = @(Get-ChildItem -LiteralPath (Join-Path $packs 'viewmodels') -Filter '*.pack' -File)
        $mapData = Json (Join-Path $version 'data/maps.json')
        $modelData = Json (Join-Path $version 'data/viewmodels.json')
        Require ($contentFiles.Count -eq $first.content.files.Count) 'Installed content count differs from manifest.'
        Require ($mapPacks.Count -eq @($mapData.maps.PSObject.Properties).Count) 'Imported map count differs from catalog.'
        Require ($modelPacks.Count -eq $modelData.Count) 'Imported viewmodel count differs from catalog.'
        Require (-not (Test-Path -LiteralPath (Join-Path $version 'content'))) 'Packs were written into the version.'
        ConvertTo-Json $state.content -Compress | Set-Content -Encoding ASCII (Join-Path $content 'ready.json')
        $audio = @(Get-ChildItem -LiteralPath (Join-Path $packs 'audio') -Recurse -File)
        Require ($audio.Count -gt 0) 'Baseline audio is missing.'
        Require (-not (Test-Path -LiteralPath (Join-Path $packs 'agents'))) 'Baseline has agent packs.'
        $cached = @{}
        foreach ($file in ($mapPacks + $modelPacks + $audio)) {
            $cached[$file.FullName] = $file.LastWriteTimeUtc
        }
        $report.mapPacks = $mapPacks.Count
        $report.viewmodelPacks = $modelPacks.Count
        $report.packBytes = (($mapPacks + $modelPacks) | Measure-Object -Property Length -Sum).Sum
    }
    Capture $setup setup idle
    Capture $launcher launcher idle

    $slow = Join-Path $run 'slow.txt'
    New-Item -ItemType File -Path $slow | Out-Null
    try {
        Capture $setup setup working
        Capture $launcher launcher working
    } finally { Remove-Item -LiteralPath $slow }

    & "$PSScriptRoot/publish.ps1" -Channel dev -LocalRoot $site -LocalRevision 2 @publishOptions
    $second = Manifest dev
    $blob = 'blobs/' + $second.launcher.sha256
    Require ($first.launcher.sha256 -ne $second.launcher.sha256) 'Launcher did not change.'
    Set-Content -LiteralPath (Join-Path $run 'interrupt.txt') -Value $blob -Encoding ASCII
    Run-Installer $launcher dev @('--headless') 1
    Require ((Current) -eq $first.version) 'Failed update changed the active game.'
    if ($FullContent) {
        Require ($first.content.upstreamCommit -eq $second.content.upstreamCommit) 'Upstream pin changed.'
        $imports = Get-Content -LiteralPath (Join-Path $install 'logs/content-import.log')
        Require (-not ($imports -match '^Audio source unavailable:')) 'An installed audio source is missing.'
        Require (@($imports -match '^Cached .*\.pack$').Count -eq ($mapPacks.Count + $modelPacks.Count)) (
            'The update did not reuse every existing geometry pack.')
        foreach ($path in $cached.Keys) {
            Require ((Get-Item -LiteralPath $path).LastWriteTimeUtc -eq $cached[$path]) (
                "The update rewrote existing content at $path.")
        }
        $agentPacks = @(Get-ChildItem -LiteralPath (Join-Path $packs 'agents') -Filter '*.pack' -File)
        foreach ($id in @('default', 'rig', 'bot', 'weapon-vandal')) {
            Require ($agentPacks.Name -contains "$id.pack") "Missing installed agent pack $id."
        }
        $audioFiles = @(Get-ChildItem -LiteralPath (Join-Path $packs 'audio') -Recurse -File)
        Require ($audioFiles.Count -gt $audio.Count) 'The update added no audio.'
        $contentFiles = @(Get-ChildItem -LiteralPath (Join-Path $content 'upstream') -File -Recurse)
        Require ($contentFiles.Count -eq $second.content.files.Count) 'Full content differs from manifest.'
        $report.contentFiles = $contentFiles.Count
        $report.contentBytes = ($contentFiles | Measure-Object -Property Length -Sum).Sum
        $report.agentPacks = $agentPacks.Count
        $report.audioFiles = $audioFiles.Count
        $report.newAudioFiles = $audioFiles.Count - $audio.Count
        $report.cachedGeometryPacks = $mapPacks.Count + $modelPacks.Count
    }
    $partial = Join-Path $install ('downloads/' + $second.launcher.sha256 + '.partial')
    $resume = (Get-Item -LiteralPath $partial).Length
    Require ($resume -gt 0 -and $resume -lt $second.launcher.size) 'No resumable partial.'
    Guard
    Run-Installer $launcher dev @('--headless', '--play')
    $played = Json (Join-Path $install 'played.json')
    Require ($played.version -eq $second.version) 'Play failed.'
    $clientRoot = Join-Path $install ("versions/" + $played.slot)
    $documents = Join-Path $repo 'game/screens/documents'
    foreach ($document in Get-ChildItem -LiteralPath $documents -File) {
        $installed = Join-Path $clientRoot ('data/ui/screens/' + $document.Name)
        Require (Test-Path -LiteralPath $installed -PathType Leaf) "Missing installed UI file $($document.Name)."
    }
    if ($FullContent) { Capture-Drill $clientRoot $content }
    $smoke = Join-Path $clientRoot 'smoke-report.json'
    Require ((Json $smoke).frames -eq 30) 'The client did not finish its smoke run.'
    Copy-Item -LiteralPath $smoke -Destination (Join-Path $screens 'client-smoke.json')
    Require ((Json (Join-Path $clientRoot 'data/local-revision.json')).revision -eq '2') (
        'The played version did not include the updated game data.')
    $requests = Get-Content -LiteralPath (Join-Path $run 'requests.log')
    Require ($requests -contains "$blob bytes=$resume-") 'Missing HTTP Range request.'
    $game = $second.files | Where-Object { $_.path -eq 'aimval-engine.exe' }
    $gameRequests = @($requests | Where-Object { $_ -match "^blobs/$($game.sha256) " })
    Require ($gameRequests.Count -eq 1) 'The update downloaded the unchanged game executable.'
    Require ((Get-FileHash -LiteralPath $launcher).Hash -eq $second.launcher.sha256) 'Self-update failed.'
    $report.updated = $second.version
    $report.resumeBytes = $resume

    Run-Installer $launcher live @('--headless')
    Require ((Current) -eq $first.version) 'Switch to Live failed.'
    Run-Installer $launcher dev @('--headless')
    Require ((Current) -eq $second.version) 'Switch back to Dev failed.'
    $report.channelSwitch = $true

    $state = Json (Join-Path $install 'current.json')
    $gameData = Join-Path $install ("versions/" + $state.slot + '/data/latency.json')
    $wanted = (Get-FileHash -LiteralPath $gameData).Hash
    Set-Content -LiteralPath $gameData -Value 'damaged' -Encoding ASCII
    Run-Installer $launcher dev @('--headless', '--repair')
    $repaired = Json (Join-Path $install 'current.json')
    $newData = Join-Path $install ("versions/" + $repaired.slot + '/data/latency.json')
    Require ((Get-FileHash -LiteralPath $newData).Hash -eq $wanted) 'Repair did not restore data.'
    $report.repaired = $true

    $manifestPath = Join-Path $site 'dev/manifest.json'
    $original = [IO.File]::ReadAllBytes($manifestPath)
    try {
        $tampered = [byte[]]$original.Clone()
        $tampered[130] = $tampered[130] -bxor 1
        [IO.File]::WriteAllBytes($manifestPath, $tampered)
        Run-Installer $launcher dev @('--headless') 1
        Require ((Get-Content -LiteralPath $errorLog -Raw) -match 'signature rejected') 'Wrong rejection.'
        Require ((Current) -eq $second.version) 'Tampering changed the active game.'
        Capture $setup setup error
        Capture $launcher launcher error
    } finally { [IO.File]::WriteAllBytes($manifestPath, $original) }
    $report.tamperRejected = $true
    $setupHash = (Get-FileHash -LiteralPath $setup).Hash
    & "$PSScriptRoot/publish.ps1" -Channel dev -LocalRoot $site -LocalRevision 3 -KeepLauncher @publishOptions
    $third = Manifest dev
    Require ($third.launcher.sha256 -eq $second.launcher.sha256) 'Game update changed the launcher.'
    Require ((Get-FileHash -LiteralPath $setup).Hash -eq $setupHash) 'Game update replaced setup.'
    $skipCheck = Join-Path $install '.skip-dev-play-check'
    $active = Json (Join-Path $install 'current.json')
    $smoke = Join-Path $install ("versions/" + $active.slot + '/smoke-report.json')
    $thirdSmoke = Join-Path $install ("versions/" + $third.version + '/smoke-report.json')
    Capture $launcher launcher idle {
        param($window)
        $check = [InstallCapture]::GetDlgItem($window, 110)
        Require ($check -ne [IntPtr]::Zero) 'Dev checkbox is missing.'
        $null = [InstallCapture]::PostMessage($check, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
        for ($i = 0; $i -lt 100 -and !(Test-Path -LiteralPath $skipCheck); $i++) {
            Start-Sleep -Milliseconds 25
        }
        Require (Test-Path -LiteralPath $skipCheck) 'Dev checkbox did not save the opt-out.'
        if (Test-Path -LiteralPath $smoke) { Remove-Item -LiteralPath $smoke }
        $null = [InstallCapture]::PostMessage($window, 0x0111, [IntPtr]102, [IntPtr]::Zero)
        for ($i = 0; $i -lt 300 -and !(Test-Path -LiteralPath $smoke); $i++) {
            Start-Sleep -Milliseconds 50
        }
        Require ((Json $smoke).frames -eq 30 -and (Current) -eq $second.version) (
            'Unchecked Play did not start the installed Dev build.')
    }
    Capture $launcher launcher idle {
        param($window)
        $check = [InstallCapture]::GetDlgItem($window, 110)
        $null = [InstallCapture]::PostMessage($check, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
        for ($i = 0; $i -lt 100 -and (Test-Path -LiteralPath $skipCheck); $i++) {
            Start-Sleep -Milliseconds 25
        }
        Require (!(Test-Path -LiteralPath $skipCheck)) 'Dev checkbox did not retain the opt-out or save the opt-in.'
        $null = [InstallCapture]::PostMessage($window, 0x0111, [IntPtr]102, [IntPtr]::Zero)
        for ($i = 0; $i -lt 600 -and !(Test-Path -LiteralPath $thirdSmoke); $i++) {
            Start-Sleep -Milliseconds 50
        }
        Require ((Json $thirdSmoke).frames -eq 30 -and (Current) -eq $third.version) (
            'Checked Play did not install and start the new Dev build.')
    }
    Require ((Get-FileHash -LiteralPath $launcher).Hash -eq $second.launcher.sha256) (
        'Checked Play replaced the launcher during a game-only update.')
    $report.playUpdated = $third.version
    $keep = Join-Path $install 'player-data-sentinel.txt'
    Set-Content -LiteralPath $keep -Value 'keep'
    Run-Installer $setup dev @('--uninstall')
    Require ((Test-Path -LiteralPath $keep) -and
        -not (Test-Path -LiteralPath $launcher) -and
        -not (Test-Path -LiteralPath (Join-Path $install 'versions')) -and
        -not (Test-Path -LiteralPath (Join-Path $install 'content')) -and
        -not (Test-Path -LiteralPath (Join-Path $install 'downloads'))) 'Isolated uninstall failed.'
    $report.uninstalled = $true
    if ($FullContent) {
        $install = Join-Path $run 'clean-full'
        $timer.Restart()
        Run-Installer $setup dev @('--headless')
        $timer.Stop()
        Require ((Current) -eq $third.version) 'Clean setup did not select the full release.'
        $cleanPacks = Join-Path $install ('content/' + $second.content.upstreamCommit + '/packs')
        foreach ($check in @(
            @{ Name = 'maps'; Count = $mapPacks.Count },
            @{ Name = 'viewmodels'; Count = $modelPacks.Count },
            @{ Name = 'agents'; Count = $agentPacks.Count },
            @{ Name = 'audio'; Count = $audioFiles.Count }
        )) {
            $files = @(Get-ChildItem -LiteralPath (Join-Path $cleanPacks $check.Name) -File -Recurse)
            Require ($files.Count -eq $check.Count) "Clean setup pack count differs for $($check.Name)."
        }
        $report.cleanFullInstallSeconds = $timer.Elapsed.TotalSeconds
        Run-Installer $setup dev @('--uninstall')
    }
    $report.passed = $true
} catch {
    $report.error = $_.ToString()
    throw
} finally {
    if ($server) { Stop-Owned $server }
    if ($screens) {
        $reportPath = if ($FullContent) { 'md-install-full.json' } else { 'md-install.json' }
        $report | ConvertTo-Json -Depth 6 |
            Set-Content -Encoding UTF8 (Join-Path $repo "build/validation/$reportPath")
    }
    Pop-Location
}
