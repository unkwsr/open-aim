# Rebuilds the VALORANT asset index after a game patch: builds the extractor, walks every skin
# (about 70 seconds on 13.09), then writes assets-local/index/valorant.sqlite.
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools/asset_index/refresh.ps1 [-Skins <regex>]
# Reads the game files only. Refuses to run while VALORANT is running.
param(
    [string]$Assets = $(if ($env:AIMVAL_ASSETS) { $env:AIMVAL_ASSETS } else { '' }),
    [string]$Skins = ''
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (-not $Assets) { $Assets = Join-Path $root 'assets-local' }
$out = Join-Path $Assets 'index'
Push-Location -LiteralPath $root
try {
    # Extract.exe also stops on its own when VALORANT starts mid-run.
    if (Get-Process -Name 'VALORANT-Win64-Shipping' -ErrorAction SilentlyContinue) {
        throw 'VALORANT is running. Stop here.'
    }
    dotnet build tools/skins/extract/Extract.csproj -c Release -nodeReuse:false -p:UseSharedCompilation=false -v q
    if ($LASTEXITCODE -ne 0) { throw 'Extractor build failed.' }
    $exe = Join-Path $root 'build/tmp/skin-extract/bin/Release/net10.0/Extract.exe'
    New-Item -ItemType Directory -Force -Path $out | Out-Null
    $out = (Resolve-Path -LiteralPath $out).Path  # the extractor runs from its own folder
    $arguments = @('index', $out)
    if ($Skins) { $arguments += $Skins }
    $log = Join-Path $out 'index.log'
    # CUE4Parse writes zlib-ng2.dll to the working directory, so run from the build folder.
    $process = Start-Process -FilePath $exe -ArgumentList $arguments -NoNewWindow -PassThru `
        -WorkingDirectory (Split-Path -Parent $exe) `
        -RedirectStandardError $log -RedirectStandardOutput (Join-Path $out 'index.out')
    $null = $process.Handle  # keeps ExitCode readable after WaitForExit with redirected streams
    $process.PriorityClass = 'BelowNormal'
    $process.WaitForExit()
    $last = Get-Content -LiteralPath (Join-Path $out 'index.ndjson') -Tail 1
    if ($process.ExitCode -ne 0 -or $last -notlike '*"t":"done"*') {
        throw "Index run did not finish. See $log"
    }
    & python (Join-Path $root 'tools/asset_index/assetdb.py') --db (Join-Path $out 'valorant.sqlite') `
        build (Join-Path $out 'index.ndjson')
    if ($LASTEXITCODE -ne 0) { throw 'SQLite build failed.' }
}
finally {
    Pop-Location
}
