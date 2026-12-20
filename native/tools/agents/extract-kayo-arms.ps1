# Extracts KAY/O (Grenadier) 1P arms, textures, team mask and Vulcan materials from VALORANT's
# paks into a local work folder, then import-kayo-arms.cjs builds the viewmodel files from it:
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools/agents/extract-kayo-arms.ps1
#   node tools/agents/import-kayo-arms.cjs
# Reads the game files only. Refuses to run while VALORANT is running.
param(
    [string]$Work = $(Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'build/tmp/kayo-arms'),
    [string]$GameGuard = (Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'tools/game-guard.mjs')
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Push-Location -LiteralPath $root
try {
    & node $GameGuard
    if ($LASTEXITCODE -ne 0) { throw 'VALORANT is running. Stop here.' }

    dotnet build tools/skins/extract/Extract.csproj -c Release -nodeReuse:false -p:UseSharedCompilation=false -v q
    if ($LASTEXITCODE -ne 0) { throw 'Extractor build failed.' }
    $bin = Join-Path $root 'build/tmp/skin-extract/bin/Release/net10.0'
    $exe = Join-Path $bin 'Extract.exe'
    $cue = if ($env:CUE4PARSE_DIR) { $env:CUE4PARSE_DIR } else { (Join-Path $env:USERPROFILE 'cue4parse/tools') }
    foreach ($dll in 'oodle-data-shared.dll', 'CUE4Parse-Natives.dll', 'zlib-ng2.dll') {
        $found = Get-ChildItem -Path $cue -Recurse -Filter $dll -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($found -and -not (Test-Path (Join-Path $bin $dll))) { Copy-Item $found.FullName $bin }
    }

    Push-Location -LiteralPath $bin
    try {
        & $exe export 'Grenadier/S0/1P' (Join-Path $Work 'actorx') actorx
        if ($LASTEXITCODE -ne 0) { throw 'ActorX export stopped.' }
        & $exe export 'Grenadier/S0/1P/Models/FP_Grenadier_S0_Skelmesh\.' (Join-Path $Work 'gltf') gltf
        if ($LASTEXITCODE -ne 0) { throw 'glTF export stopped.' }
        & $exe json 'Grenadier/S0/1P/Materials/TeamColors/FP_Grenadier_S0_Vulcan_T[1-8]_P[12]_MI' (Join-Path $Work 'json')
        if ($LASTEXITCODE -ne 0) { throw 'Material JSON export stopped.' }
    } finally {
        Pop-Location
    }
} finally {
    Pop-Location
}
