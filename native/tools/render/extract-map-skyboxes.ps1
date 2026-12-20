# Exports each map's VALORANT skybox texture into the git-ignored assets layer:
#   assets-local/local/skies/maps/<mapId>.png
# Run only while VALORANT is closed:
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools/render/extract-map-skyboxes.ps1
param(
    [string]$Assets = $(if ($env:AIMVAL_ASSETS) { $env:AIMVAL_ASSETS } else { 'C:/Users/Ryan/source/repos/AimVal/assets-local' }),
    [string]$GameGuard = '',
    [string]$Cue4ParseDir = ''
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (-not $GameGuard) { $GameGuard = Join-Path $root 'tools/game-guard.mjs' }
Push-Location -LiteralPath $root
try {
    & node $GameGuard
    if ($LASTEXITCODE -ne 0) { throw 'VALORANT is running. Stop here.' }

    if (-not $Cue4ParseDir) {
        $Cue4ParseDir = @(
            'C:/Users/Ryan/source/repos/PreludeChaos-Work/tools/CUE4Parse',
            (Join-Path (Split-Path -Parent $root) 'PreludeChaos-Work/tools/CUE4Parse')
        ) | Where-Object { Test-Path (Join-Path $_ 'CUE4Parse/CUE4Parse.csproj') } | Select-Object -First 1
        if (-not $Cue4ParseDir) { throw 'Set CUE4PARSE_DIR to a CUE4Parse checkout.' }
    }
    dotnet build tools/skins/extract/Extract.csproj -c Release -nodeReuse:false `
        -p:UseSharedCompilation=false "-p:Cue4ParseDir=$Cue4ParseDir" -v q
    if ($LASTEXITCODE -ne 0) { throw 'Extractor build failed.' }

    $bin = Join-Path $root 'build/tmp/skin-extract/bin/Release/net10.0'
    $exe = Join-Path $bin 'Extract.exe'
    $cue = if ($env:CUE4PARSE_DIR) { $env:CUE4PARSE_DIR } else { Split-Path -Parent $Cue4ParseDir }
    foreach ($dll in 'oodle-data-shared.dll', 'CUE4Parse-Natives.dll', 'zlib-ng2.dll') {
        $found = Get-ChildItem -Path $cue -Recurse -Filter $dll -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if ($found -and -not (Test-Path (Join-Path $bin $dll))) { Copy-Item $found.FullName $bin }
    }

    $work = Join-Path $root 'build/tmp/skybox-export'
    if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
    if (-not $env:AIMVAL_FMODEL) {
        $fmodel = @(
            (Join-Path $root 'FModel'),
            'C:/Users/Ryan/source/repos/AimVal/FModel'
        ) | Where-Object { Test-Path $_ } | Select-Object -First 1
        if (-not $fmodel) { throw 'Set AIMVAL_FMODEL to an FModel folder.' }
        $env:AIMVAL_FMODEL = $fmodel
    }

    $mapTextures = [ordered]@{
        ascent   = 'Environment/Asset/WorldMaterials/Skybox/M0/Skybox_M0_VeniceSky_DF'
        bonsai   = 'Environment/Bonsai/Asset/Props/Skybox/0/M0/Skybox_0_M0_DF'
        duality  = 'Environment/Duality/Asset/Props/Skybox/1/M0/Skybox_1_M0_DF'
        infinity = 'Environment/Infinity/Asset/Props/Skybox/0/M0/Skybox_0_M0_Infinity_DF'
        jam      = 'Environment/Jam/Asset/Props/Skybox/0/M0/Skybox_0_M0_JamSkybox_DF'
        juliett  = 'Environment/Juliett/Asset/Props/Skybox/0/M0/Skybox_0_M0_Juliett_Stormy_DF'
        pitt     = 'Environment/Pitt/VFX/Dome/T_Pitt_Water_SkyPanorama'
        plummet  = 'Environment/Plummet/Asset/Props/Skybox/0/M0/Skybox_0_M0_PlumSky_DF'
        port     = 'Environment/Port/WorldMaterials/Skydome/M1/Skydome_M1_DF'
        rook     = 'Environment/Rook/Asset/Props/Skybox/0/M0/Skybox_0_M0_Rook_DF'
        triad    = 'Environment/Asset/WorldMaterials/Skybox/M3/Skybox_M3_DF'
    }

    $pattern = ($mapTextures.Values | ForEach-Object {
        '^ShooterGame/Content/' + [regex]::Escape($_) + '\.uasset$'
    }) -join '|'

    Push-Location -LiteralPath $bin
    try {
        & $exe export $pattern $work ue
        if ($LASTEXITCODE -ne 0) { throw 'Skybox texture export failed.' }
    } finally {
        Pop-Location
    }

    $src = Join-Path $work 'ShooterGame/Content'
    $dst = Join-Path $Assets 'local/skies/maps'
    [void](New-Item -ItemType Directory -Path $dst -Force)

    foreach ($entry in $mapTextures.GetEnumerator()) {
        if (Get-Process -Name 'VALORANT-Win64-Shipping' -ErrorAction SilentlyContinue) {
            throw 'Skybox extraction stopped because VALORANT is running.'
        }
        $from = Join-Path $src ($entry.Value + '.png')
        if (!(Test-Path -LiteralPath $from -PathType Leaf)) {
            throw "Missing exported skybox texture: $from"
        }
        $to = Join-Path $dst ($entry.Key + '.png')
        Copy-Item -LiteralPath $from -Destination $to -Force
        Write-Host "  $to"
    }

    Remove-Item -LiteralPath $work -Recurse -Force
} finally {
    Pop-Location
}
