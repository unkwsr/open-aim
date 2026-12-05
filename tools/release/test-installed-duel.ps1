$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$run = Join-Path $repo "build/tmp/install-test/duel-$([guid]::NewGuid().ToString('N').Substring(0, 12))"
$site = Join-Path $run 'site'
$upstream = Join-Path $repo '.upstream/open-aim'
$mirror = Join-Path $run 'upstream'
$node = (Get-Command node.exe -CommandType Application).Source
$stack = $distribution = $null
$clients = @()
$environment = @{}
foreach ($name in 'AIMVAL_INSTALL_DUEL_ROLE', 'AIMVAL_LOBBY_URL', 'AIMVAL_CONTENT', 'AIMVAL_ASSETS',
        'AIMVAL_UPSTREAM', 'AIMVAL_PACK_ROOT', 'AIMVAL_AUDIO_TRACE', 'APPDATA') {
    $environment[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
}

function Read-Json($path) {
    Get-Content -LiteralPath $path -Raw | ConvertFrom-Json
}

function Invoke-Installer($exe, $install, [switch] $Play) {
    $flags = @('--install-root', ('"' + $install + '"'), '--server', $base,
        '--content-mirror', ('"' + $mirror + '"'), '--channel', 'dev', '--no-shell', '--headless')
    if ($Play) { $flags += '--play' }
    $process = Start-Process -FilePath $exe -ArgumentList $flags -WindowStyle Hidden -PassThru
    try {
        if (!$process.WaitForExit(900000) -or $process.ExitCode -ne 0) {
            throw 'Installer or Play failed. See build/tmp/install-test/last-error.txt.'
        }
    } finally {
        if (!$process.HasExited) { $process.Kill() }
        $process.Dispose()
    }
}

Push-Location -LiteralPath $repo
try {
    $commit = & git rev-parse --short=12 HEAD
    if ($LASTEXITCODE -ne 0) { throw 'Could not read the release commit.' }
    & "$PSScriptRoot/publish.ps1" -Channel dev -LocalRoot $site -LocalTestFilter (
        '^aimval_(mode_presentation|online_launch)$')
    & $node (Join-Path $repo 'tools/game-guard.mjs')
    if ($LASTEXITCODE -ne 0) { throw 'Game guard blocked the installed Duel.' }

    # Setup verifies the envelope using the local key built into the installer.
    $manifest = (Get-Content -LiteralPath (Join-Path $site 'dev/manifest.json') -Raw).Substring(129) |
        ConvertFrom-Json
    if (!$manifest.version.EndsWith("-dev.$commit")) { throw 'Signed version differs from HEAD.' }
    $null = New-Item -ItemType Directory -Path $mirror
    $archive = Join-Path $run 'upstream.tar'
    try {
        & git -C $upstream -c core.autocrlf=false -c core.eol=lf archive --format=tar (
            "--output=$archive") $manifest.content.upstreamCommit
        if ($LASTEXITCODE) { throw 'Could not export the pinned upstream tree.' }
        & tar.exe -xf $archive -C $mirror
        if ($LASTEXITCODE) { throw 'Could not extract the pinned upstream tree.' }
    } finally {
        Remove-Item -LiteralPath $archive -ErrorAction SilentlyContinue
    }
    $game = $manifest.files | Where-Object { $_.path -eq 'aimval.exe' }
    $setup = Join-Path $site 'setup/AimValSetup.exe'
    $script = Join-Path $PSScriptRoot 'install-test-server.mjs'
    $params = @('"' + $script + '"', '"' + $site + '"', '"' + $run + '"')
    $distribution = Start-Process -FilePath $node -ArgumentList $params -WindowStyle Hidden -PassThru
    $port = Join-Path $run 'port.txt'
    for ($i = 0; $i -lt 100 -and !(Test-Path -LiteralPath $port); $i++) {
        if ($distribution.HasExited) { break }
        Start-Sleep -Milliseconds 50
    }
    $base = 'http://127.0.0.1:' + (Get-Content -LiteralPath $port -Raw) + '/'
    $env:AIMVAL_CONTENT = $null
    # A nonempty empty directory prevents upward lookup from using the development asset layer.
    $env:AIMVAL_ASSETS = (New-Item -ItemType Directory -Path (Join-Path $run 'empty-assets')).FullName
    foreach ($role in 'host', 'guest') {
        $install = Join-Path $run $role
        Invoke-Installer $setup $install
        $state = Read-Json (Join-Path $install 'current.json')
        if ($state.version -ne $manifest.version) { throw "$role installed a different release." }
        $version = Join-Path $install "versions/$($state.slot)"
        $exe = Join-Path $version 'aimval.exe'
        if ((Get-FileHash -LiteralPath $exe).Hash -ne $game.sha256) {
            throw "$role executable differs from the signed manifest."
        }
        $content = Join-Path $install "content/$($state.content)"
        foreach ($variant in 'standard', 'green', 'white', 'blue') {
            foreach ($pack in "viewmodels/prelude-chaos-vandal-$variant.pack",
                    "agents/weapon-prelude-chaos-vandal-$variant.pack") {
                if (!(Test-Path -LiteralPath (Join-Path $content "packs/$pack") -PathType Leaf)) {
                    throw "Installed importer did not build $pack."
                }
            }
        }
        foreach ($variant in 'standard', 'purple', 'white', 'black-red') {
            if (!(Test-Path -LiteralPath (Join-Path $content "packs/viewmodels/kuronami-vandal-$variant.pack") -PathType Leaf)) {
                throw "Installed importer did not build Kuronami ($variant)."
            }
        }
        foreach ($model in 'classic', 'ghost', 'sheriff', 'guardian', 'operator', 'knife') {
            if (!(Test-Path -LiteralPath (Join-Path $content "packs/viewmodels/$model.pack") -PathType Leaf)) {
                throw "Installed importer did not build the $model viewmodel."
            }
        }
        $arms = (Read-Json (Join-Path $version 'data/render/viewmodel-graphs.json')).kayo_arms
        foreach ($path in 'data/overrides/ui/hud/ammo_icon.png', 'data/overrides/ui/hud/minimap_player.png',
                'data/overrides/ui/hud/frames/bottom_outline.png',
                'data/overrides/ui/hud/frames/score_backing.png',
                "content-src/packs/viewmodels/$arms.pack", 'data/overrides/content/agents/kayo.pack',
                'data/overrides/agent-effects/kayo-face.json') {
            $file = $manifest.files | Where-Object path -eq $path
            if (!$file -or (Get-FileHash -LiteralPath (Join-Path $version $path)).Hash -ne $file.sha256) {
                throw "Installed asset does not match the signed manifest ($path)."
            }
        }
        $clients += [pscustomobject]@{ Role = $role; Install = $install; Slot = $state.slot;
            Exe = $exe; Content = $content; Log = (Join-Path $version 'client-error.txt');
            Report = (Join-Path $version 'smoke-report.json'); Process = $null }
    }

    $stack = & (Join-Path $repo 'tools/server/local-duel.ps1') -Preset release
    $env:AIMVAL_LOBBY_URL = $stack.LobbyUrl
    foreach ($client in $clients) {
        & $node (Join-Path $repo 'tools/game-guard.mjs')
        if ($LASTEXITCODE -ne 0) { throw 'Game guard blocked Play.' }
        $env:APPDATA = Join-Path $client.Install 'profile'
        $settingsDir = Join-Path $env:APPDATA 'AimVal'
        $null = New-Item -ItemType Directory -Path $settingsDir -Force
        [IO.File]::WriteAllText((Join-Path $settingsDir 'settings.json'), '{"volume":0,"announcerVolume":0}')
        $env:AIMVAL_INSTALL_DUEL_ROLE = $client.Role
        Invoke-Installer (Join-Path $client.Install 'AimValLauncher.exe') $client.Install -Play
        $played = Read-Json (Join-Path $client.Install 'played.json')
        if ($played.version -ne $manifest.version -or $played.slot -ne $client.Slot) {
            throw "$($client.Role) Play selected a different release."
        }
        $process = Get-Process -Id $played.pid
        if ($process.Path -ne $client.Exe) { throw "Play started a different executable, PID $($played.pid)." }
        $null = $process.Handle
        $client.Process = $process
        Write-Host "$($client.Role) PID $($process.Id): $($process.Path)"
    }
    foreach ($client in $clients) {
        if (!$client.Process.WaitForExit(300000)) { throw "$($client.Role) timed out. See $run." }
        if ($client.Process.ExitCode -ne 0) { throw "$($client.Role) failed. See $($client.Log)." }
        $result = Read-Json $client.Report
        if (!$result.marker_order_ok -or $result.online.mode -ne 'duels' -or
            $result.online.round -lt 1 -or $result.online.snapshots -lt 1) {
            throw "Missing Duel evidence in $($client.Report)."
        }
        $image = Join-Path (Split-Path -Parent $client.Exe) 'duel-smoke.png'
        if ($result.duel_image.file -ne 'duel-smoke.png' -or $result.duel_image.phase -ne 'fight' -or
            $result.duel_image.tick -lt 1 -or
            $result.duel_image.width -lt 1 -or $result.duel_image.height -lt 1 -or
            !(Test-Path -LiteralPath $image -PathType Leaf)) {
            throw "Missing Duel fight capture for $($client.Role)."
        }
        $client | Add-Member -NotePropertyName Image -NotePropertyValue $image
        $client | Add-Member -NotePropertyName Code -NotePropertyValue $result.online.code
    }
    if ($clients[0].Code -ne $clients[1].Code -or !$clients[0].Code) {
        throw 'The installed clients reached different rooms.'
    }
    $client = $clients[0]
    $env:AIMVAL_UPSTREAM = Join-Path $client.Content 'upstream'
    $env:AIMVAL_PACK_ROOT = Join-Path $client.Content 'packs'
    $env:AIMVAL_AUDIO_TRACE = '1'
    $solo = Join-Path $run 'solo-prelude.png'
    [IO.File]::WriteAllText([IO.Path]::ChangeExtension($solo, '.ui.json'),
        '{"skins":{"vandal":"prelude-chaos-vandal-standard"}}')
    & $node (Join-Path $repo 'tools/game-guard.mjs')
    if ($LASTEXITCODE -ne 0) { throw 'Game guard blocked the installed Solo Duel.' }
    $process = Start-Process -FilePath $client.Exe -PassThru -WindowStyle Hidden -ArgumentList (
        "--lobby $($stack.LobbyUrl) --solo-duel ascent --weapon vandal --bot-rank 3 " +
        "--kayo-color 6 --monitor secondary --no-capture --view-seconds 5 --out `"$solo`"")
    try {
        $deadline = [Diagnostics.Stopwatch]::StartNew()
        while (!$process.HasExited -and !(Test-Path -LiteralPath $solo -PathType Leaf) -and
            $deadline.Elapsed.TotalSeconds -lt 120) {
            Start-Sleep -Milliseconds 100
        }
        if (!(Test-Path -LiteralPath $solo -PathType Leaf)) {
            throw "Installed Solo Duel did not capture a running match. See $($client.Log)."
        }
        if (!$process.HasExited) { $null = $process.CloseMainWindow() }
        if (!$process.WaitForExit(10000) -or $process.ExitCode -ne 0) {
            throw "Installed Solo Duel did not close cleanly. See $($client.Log)."
        }
    } finally {
        if (!$process.HasExited) { $process.Kill(); $process.WaitForExit() }
        $process.Dispose()
    }
    $soloLog = Join-Path (Split-Path -Parent $client.Exe) 'aimval.log'
    if (!(Select-String -LiteralPath $soloLog -Pattern 'ambience map=ascent voices=[1-9][0-9]*$' -Quiet)) {
        throw 'Installed Solo Duel did not start Ascent ambience.'
    }
    [pscustomobject]@{ Commit = $commit; Version = $manifest.version; Code = $clients[0].Code;
        Run = $run; Logs = $stack.Logs; Reports = @($clients.Report); Images = @($clients.Image) + $solo }
} finally {
    foreach ($client in $clients) {
        $process = $client.Process
        if ($process -and !$process.HasExited) { $process.Kill(); $process.WaitForExit() }
        if ($process) { $process.Dispose() }
    }
    if ($stack) { Stop-Process -Id $stack.LobbyPid, $stack.ServerPid -ErrorAction SilentlyContinue }
    if ($distribution -and !$distribution.HasExited) { $distribution.Kill(); $distribution.WaitForExit() }
    if ($distribution) { $distribution.Dispose() }
    foreach ($name in $environment.Keys) {
        [Environment]::SetEnvironmentVariable($name, $environment[$name], 'Process')
    }
    Pop-Location
}
