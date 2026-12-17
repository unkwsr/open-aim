param(
    [ValidateSet('dev', 'release')]
    [string] $Preset = 'release',
    [switch] $NoLaunch
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root

# Fast-forward to GitHub main so the shortcut runs the newest pushed work, which can be
# ahead of the installed Dev build. Local changes or another branch are built as they are.
function Update-FromGitHub {
    $branch = git rev-parse --abbrev-ref HEAD 2>$null
    if ($LASTEXITCODE -ne 0) { Write-Warning 'Not a Git checkout. Building it as is.'; return }
    if ($branch -ne 'main') { Write-Host "On branch $branch. Building it without updating."; return }
    git diff --quiet; $dirty = $LASTEXITCODE -ne 0
    git diff --cached --quiet; $dirty = $dirty -or $LASTEXITCODE -ne 0
    if ($dirty) { Write-Host 'Local changes present. Building them without updating.'; return }
    Write-Host 'AimVal: updating from GitHub main...'
    git fetch --quiet origin main
    if ($LASTEXITCODE -ne 0) { Write-Warning 'Could not reach GitHub. Building the local checkout.'; return }
    git merge --ff-only --quiet origin/main
    if ($LASTEXITCODE -ne 0) { Write-Warning 'Local main has commits GitHub lacks. Building it without updating.' }
}

$exe = Join-Path $root "build\$Preset\apps\client\aimval-engine.exe"
$log = Join-Path $root "build\validation\launch-$Preset.log"
New-Item -ItemType Directory -Force (Split-Path -Parent $log) | Out-Null

Update-FromGitHub

Write-Host "AimVal: building the $Preset preset at $(git rev-parse --short=12 HEAD)..."
. "$root\tools\devshell.ps1" *> $log
& cmake --build --preset $Preset *>> $log
$code = $LASTEXITCODE
if ($code -ne 0) {
    Write-Warning "The $Preset build failed (exit $code). Launching the last successful build instead."
    Write-Host "See $log"
    Start-Sleep -Seconds 3
}
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw "No $Preset AimVal build at $exe. Open $log for the compiler errors."
}
if ($NoLaunch) {
    Write-Host "Build finished at $exe. Launch skipped."
    exit 0
}

$env:AIMVAL_PACK_ROOT = Join-Path $root 'assets-local\content'
$env:AIMVAL_UPSTREAM = Join-Path $root '.upstream\open-aim'
$env:AIMVAL_ASSETS = Join-Path $root 'assets-local'
Write-Host "Launching $exe"
Start-Process -FilePath $exe -WorkingDirectory (Split-Path -Parent $exe)
