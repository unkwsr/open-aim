param(
    [ValidateSet('dev', 'release')]
    [string] $Preset = 'release',
    [switch] $NoLaunch
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root

$exe = Join-Path $root "build\$Preset\apps\client\aimval.exe"
$log = Join-Path $root "build\validation\launch-$Preset.log"
New-Item -ItemType Directory -Force (Split-Path -Parent $log) | Out-Null

Write-Host "AimVal: building the $Preset preset from the current checkout..."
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
