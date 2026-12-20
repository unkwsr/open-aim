param(
    [string] $OutputDir = '',
    [string] $PackRoot = '',
    [string] $SharedContent = ''
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (!$OutputDir) {
    $OutputDir = Join-Path $root 'build/validation/vp-mapfx'
}
if (!$PackRoot) {
    $PackRoot = Join-Path $root 'build/vp-mapfx-content'
}
if (!$SharedContent) {
    $SharedContent = Join-Path $root 'assets-local/content'
}
$exe = Join-Path $root 'build/dev/apps/client/aimval-engine.exe'
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw 'Build the Debug client first.'
}
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null

$env:AIMVAL_UPSTREAM = Join-Path $root '.upstream/open-aim'
$env:AIMVAL_ASSETS = Join-Path $root 'assets-local'

function Invoke-Capture {
    param(
        [string] $Name,
        [string] $Map,
        [string[]] $Eye,
        [string] $Yaw,
        [string] $Pitch,
        [string] $Seconds,
        [switch] $NoEffects,
        [string] $Content
    )
    $guard = & node (Join-Path $root 'tools/game-guard.mjs')
    if ($LASTEXITCODE -ne 0 -or $guard -match 'GAME RUNNING') {
        throw "Game guard blocked capture $Name. $guard"
    }
    $env:AIMVAL_CONTENT = $Content
    $output = Join-Path $OutputDir $Name
    $arguments = @('--shot', $Map, '0', '--eye') + $Eye + @(
        '--yaw', $Yaw, '--pitch', $Pitch, '--map-seconds', $Seconds,
        '--shot-size', '1920x1080', '--out', $output
    )
    if ($NoEffects) {
        $arguments += '--no-map-vfx'
    }
    $process = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru -Wait
    if ($process.ExitCode -ne 0) {
        throw "Capture $Name exited with $($process.ExitCode)."
    }
    Write-Output $output
}

$bSite = @('-57.3', '5.2', '-113.5')
$bLong = @('-65.13', '3.4', '-76')
$vent = @('-60', '4.7', '-121')
$crate = @('91', '3.5', '-70')

Invoke-Capture 'bind-bsite-on-0.png' 'duality' $bSite '0' '0' '0' -Content $PackRoot
Invoke-Capture 'bind-bsite-on-15.png' 'duality' $bSite '0' '0' '1.5' -Content $PackRoot
Invoke-Capture 'bind-bsite-off.png' 'duality' $bSite '0' '0' '0' -NoEffects -Content $PackRoot
Invoke-Capture 'bind-blong-on-0.png' 'duality' $bLong '0' '0' '0' -Content $PackRoot
Invoke-Capture 'bind-blong-on-15.png' 'duality' $bLong '0' '0' '1.5' -Content $PackRoot
Invoke-Capture 'bind-blong-off.png' 'duality' $bLong '0' '0' '0' -NoEffects -Content $PackRoot
Invoke-Capture 'bind-vent-on-0.png' 'duality' $vent '0' '0' '0' -Content $PackRoot
Invoke-Capture 'bind-vent-on-15.png' 'duality' $vent '0' '0' '1.5' -Content $PackRoot
Invoke-Capture 'bind-vent-off.png' 'duality' $vent '0' '0' '0' -NoEffects -Content $PackRoot
Invoke-Capture 'plummet-crate-on.png' 'plummet' $crate '326.5' '-3' '0' -Content $PackRoot
Invoke-Capture 'plummet-crate-off.png' 'plummet' $crate '326.5' '-3' '0' -Content $SharedContent
