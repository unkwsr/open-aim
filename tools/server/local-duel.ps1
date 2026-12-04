param(
    [ValidateSet('dev', 'release')]
    [string] $Preset = 'dev'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$serverExe = Join-Path $root "build/$Preset/apps/server/aimval_server.exe"
$upstream = Join-Path $root '.upstream/open-aim'
if (!(Test-Path -LiteralPath $serverExe -PathType Leaf)) {
    throw "Missing $serverExe. Build the $Preset preset first."
}
if (!(Test-Path -LiteralPath $upstream -PathType Container)) {
    throw "Missing local map data at $upstream."
}
$node = (Get-Command node -CommandType Application).Source
& $node (Join-Path $root 'tools/game-guard.mjs') | Write-Host
if ($LASTEXITCODE -ne 0) { throw 'Game guard blocked the local Duel stack.' }

function Wait-Port($process, [string] $log, [string] $name) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while (!$process.HasExited -and $timer.Elapsed.TotalSeconds -lt 10) {
        $match = Select-String -LiteralPath $log -Pattern "^$name (\d+)$"
        if ($match) { return [int]$match.Matches[0].Groups[1].Value }
        Start-Sleep -Milliseconds 50
    }
    throw "$name was not announced by PID $($process.Id). See logs in $runDir."
}

$runDir = Join-Path $root "build/validation/local-duel/$([Guid]::NewGuid())"
$null = New-Item -ItemType Directory -Path (Join-Path $runDir 'data') -Force
Copy-Item -LiteralPath (Join-Path $root 'data/rulesets'), (Join-Path $root 'data/duels') `
    -Destination (Join-Path $runDir 'data') -Recurse
$environment = @{
    AIMVAL_LOBBY_SECRET = [Guid]::NewGuid().ToString('N') + [Guid]::NewGuid().ToString('N')
    AIMVAL_UPSTREAM = $upstream
    AIMVAL_ADMIN_BIND = '127.0.0.1'
    AIMVAL_ADMIN_PORT = '0'
    AIMVAL_GAME_ADDRESS = '127.0.0.1'
    AIMVAL_ADMIN_HOST = '127.0.0.1'
    AIMVAL_GAME_PORT = '0'
    PORT = '0'
}
$previous = @{}
foreach ($name in $environment.Keys) {
    $previous[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
}
$server = $lobby = $null
try {
    foreach ($name in $environment.Keys) {
        [Environment]::SetEnvironmentVariable($name, $environment[$name], 'Process')
    }
    $serverLog = Join-Path $runDir 'server.log'
    $server = Start-Process -FilePath $serverExe -WorkingDirectory $runDir -PassThru `
        -WindowStyle Hidden -ArgumentList '--loopback', '--port', '0', '--dev-duel-drafts' `
        -RedirectStandardOutput $serverLog -RedirectStandardError (Join-Path $runDir 'server.err')
    $env:AIMVAL_GAME_PORT = Wait-Port $server $serverLog 'AimVal server ready on UDP port'
    $env:AIMVAL_ADMIN_PORT = Wait-Port $server $serverLog 'AimVal room admin ready on UDP port'
    $lobbyLog = Join-Path $runDir 'lobby.log'
    $lobby = Start-Process -FilePath $node -WorkingDirectory $root -PassThru `
        -WindowStyle Hidden -ArgumentList 'services/lobby/main.mjs' `
        -RedirectStandardOutput $lobbyLog -RedirectStandardError (Join-Path $runDir 'lobby.err')
    $port = Wait-Port $lobby $lobbyLog 'AimVal lobby ready on HTTP port'
    $url = "http://127.0.0.1:$port/aimval/lobby"
    Write-Host "Lobby $url (PID $($lobby.Id)), game UDP $env:AIMVAL_GAME_PORT (PID $($server.Id))"
    Write-Host "Stop-Process -Id $($lobby.Id),$($server.Id)"
    [pscustomobject]@{ LobbyUrl = $url; LobbyPid = $lobby.Id; ServerPid = $server.Id; Logs = $runDir }
} catch {
    foreach ($process in $lobby, $server) {
        if ($process -and !$process.HasExited) {
            $process.Kill()
            $process.WaitForExit()
        }
    }
    throw
} finally {
    foreach ($name in $previous.Keys) {
        [Environment]::SetEnvironmentVariable($name, $previous[$name], 'Process')
    }
}
