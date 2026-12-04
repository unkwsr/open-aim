# -Fast skips bootstrap and the tests labelled slow (map terrain, traces, network).
# Workers use it; run the full check once on the merged result.
param([switch]$Fast)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $root
try {
    & "$PSScriptRoot/coexistence-guard.ps1"

    if (-not $Fast) { & "$PSScriptRoot/bootstrap.ps1" }
    & "$PSScriptRoot/devshell.ps1"

    & cmake --preset dev
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed (exit $LASTEXITCODE)." }
    & cmake --build --preset dev
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed (exit $LASTEXITCODE)." }
    $testPreset = if ($Fast) { 'dev-fast' } else { 'dev' }
    & ctest --preset $testPreset
    if ($LASTEXITCODE -ne 0) { throw "CTest failed (exit $LASTEXITCODE)." }

    $upstream = @($env:AIMVAL_UPSTREAM, (Join-Path $root '.upstream/open-aim')) |
        Where-Object { $_ -and (Test-Path -LiteralPath (Join-Path $_ '.git')) } |
        Select-Object -First 1
    if ($upstream) {
        $inventory = 'docs/parity/inventory.json'
        $before = (Get-FileHash -LiteralPath $inventory).Hash
        # PowerShell 5.1 turns native stderr into a terminating error while
        # ErrorActionPreference is Stop. Capture the output and read the exit code instead.
        $previous = $ErrorActionPreference
        $ErrorActionPreference = 'Continue'
        try {
            $inventoryOutput = & node tools/upstream/inventory.mjs --upstream $upstream 2>&1
            $inventoryExit = $LASTEXITCODE
            $regenerated = (Get-FileHash -LiteralPath $inventory).Hash
            $gitOutput = & git diff --exit-code -- $inventory 2>&1
            $gitExit = $LASTEXITCODE
        } finally {
            $ErrorActionPreference = $previous
        }
        if ($inventoryExit -ne 0) {
            $inventoryOutput | ForEach-Object { Write-Host $_ }
            throw "Inventory generation failed (exit $inventoryExit)."
        }
        if ($regenerated -ne $before) {
            throw "$inventory changed after regeneration."
        }
        if ($gitExit -ne 0) {
            $gitOutput | ForEach-Object { Write-Host $_ }
            throw "$inventory differs from the Git index (exit $gitExit)."
        }
    } else {
        Write-Host 'Skipped inventory: no upstream clone found.'
    }

    & node tools/parity/check.mjs
    if ($LASTEXITCODE -ne 0) { throw "Parity ledger check failed (exit $LASTEXITCODE)." }

    $includePattern = '^\s*#\s*include\s*[<"](?:[^>"]*[/\\])?' +
        '(?:windows\.h|d3d11\.h|dxgi[^>"]*|rmlui(?:[/\\.][^>"]*)?)[>"]'
    $forbiddenInclude = Get-ChildItem -LiteralPath 'engine/sim' -File -Recurse -Force |
        Select-String -Encoding UTF8 -Pattern $includePattern -List |
        Select-Object -First 1
    if ($forbiddenInclude) {
        throw "Platform header in engine/sim: $forbiddenInclude"
    }

    $checkedDirs = @('docs', 'engine', 'apps', 'game', 'tools', 'data') |
        Where-Object { Test-Path -LiteralPath $_ -PathType Container }
    $dashPattern = '[{0}{1}]' -f [char]0x2013, [char]0x2014
    $forbiddenDash = Get-ChildItem -LiteralPath $checkedDirs -File -Recurse -Force |
        Select-String -Encoding UTF8 -Pattern $dashPattern -List |
        Select-Object -First 1
    if ($forbiddenDash) {
        throw "Forbidden dash at $($forbiddenDash.Path):$($forbiddenDash.LineNumber)."
    }

    Write-Host 'AimVal checks passed.'
} finally {
    Pop-Location
}
