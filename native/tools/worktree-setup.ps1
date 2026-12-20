# Prepares a git worktree of AimVal for a parallel worker: links the ignored folders from the
# main checkout, loads the dev shell and configures the dev preset.
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\worktree-setup.ps1
# Remove a junction with `cmd /c rmdir <name>` only; a recursive delete removes the target.
param(
    [string]$Main
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not $Main) {
    # A worktree's git dir points into the main checkout's .git/worktrees entry; its common dir
    # is the main checkout's .git, so the parent is the main checkout.
    $common = (& git -C $root rev-parse --git-common-dir).Trim()
    if ($LASTEXITCODE -ne 0) { throw 'git rev-parse failed.' }
    if (-not [System.IO.Path]::IsPathRooted($common)) {
        $common = Join-Path $root $common
    }
    $Main = Split-Path -Parent (Resolve-Path -LiteralPath $common).Path
}
if ((Resolve-Path -LiteralPath $root).Path -eq (Resolve-Path -LiteralPath $Main).Path) {
    throw 'Run this inside a worktree, not the main checkout.'
}
Push-Location -LiteralPath $root
try {
    foreach ($name in '.tools', '.upstream', 'assets-local', 'content') {
        $target = Join-Path $Main $name
        if ((Test-Path -LiteralPath $target) -and -not (Test-Path -LiteralPath $name)) {
            cmd /c mklink /J $name $target | Out-Null
            if ($LASTEXITCODE -ne 0) { throw "Junction failed: $name" }
        }
    }
    $mainRustTarget = Join-Path $Main 'rust\target'
    $worktreeRustTarget = Join-Path $root 'rust\target'
    if (-not (Test-Path -LiteralPath $worktreeRustTarget)) {
        if (-not (Test-Path -LiteralPath $mainRustTarget)) {
            New-Item -ItemType Directory -Force -Path $mainRustTarget | Out-Null
        }
        cmd /c mklink /J $worktreeRustTarget $mainRustTarget | Out-Null
        if ($LASTEXITCODE -ne 0) { throw 'Junction failed: rust\target' }
    }
    . "$PSScriptRoot/devshell.ps1"
    & cmake --preset dev
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed (exit $LASTEXITCODE)." }
} finally {
    Pop-Location
}
