# Extracts the Prelude to Chaos Vandal (DemonStone, AK) from VALORANT's paks into the git-ignored
# assets layer, then the importer builds the viewmodel files from it:
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools/skins/extract-demonstone.ps1
#   node tools/skins/import-demonstone-vandal.cjs
# Reads the game files only. Refuses to run while VALORANT is running.
param(
    [string]$Assets = $(if ($env:AIMVAL_ASSETS) { $env:AIMVAL_ASSETS } else { (Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'assets-local') }),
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
    # CUE4Parse natives: Oodle and the native helpers. FModel's copy of Oodle works too.
    $cue = if ($env:CUE4PARSE_DIR) { $env:CUE4PARSE_DIR } else { (Join-Path $env:USERPROFILE 'cue4parse/tools') }
    foreach ($dll in 'oodle-data-shared.dll', 'CUE4Parse-Natives.dll', 'zlib-ng2.dll') {
        $found = Get-ChildItem -Path $cue -Recurse -Filter $dll -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($found -and -not (Test-Path (Join-Path $bin $dll))) { Copy-Item $found.FullName $bin }
    }

    $work = Join-Path $Assets '_work/demonstone'
    $files = 'Equippables/Guns/Rifles/AK/(DemonStone|S0)/|Guns/_Core/Models/GN_Core_(DemonStone_)?Skeleton' +
        '|SpecialMaterials/(Demonstone|Iridescence)/|Boltsniper/DemonStone/VFX/|Vector/DemonStone/' +
        '|Attachments/RedDot/DemonStone/' +
        '|Content/VFX/Meshes/(GeoSprite|CircleCard_SM).|Content/VFX/Textures/(Mask/(ElecBeamHardEdgeA_TEX|Wraith_Dissolve_Strip|00_White_DIFF|T_Mask_Circle_01)|AlphaGradient/(Gradient5_VFX|00_Gradient_4x2|00_Grad2x2_Grayscale|T_Mask_Ramp_Bar_Horizontal_Wiggly_Center)|NoiseDissolve/Z_FireShapeTile_TFX|Old/XClouds_TEX)'
    # CUE4Parse drops zlib-ng2.dll into the working directory, so run from the build folder.
    $cards = '/Content/UI/Screens/OutOfGame/MainMenu/Collection/Assets/Large/' +
        'Vandal_DemonStone_(Level1-2|v[123])_SideView_DisplayIcon\.uasset$'
    Push-Location -LiteralPath $bin
    try {
        & $exe export $files (Join-Path $work 'actorx') actorx
        if ($LASTEXITCODE -ne 0) { throw 'ActorX export stopped.' }
        & $exe export $cards (Join-Path $work 'actorx') actorx
        if ($LASTEXITCODE -ne 0) { throw 'Collection art export failed.' }
        & $exe export $files (Join-Path $work 'gltf') gltf
        if ($LASTEXITCODE -ne 0) { throw 'glTF export stopped.' }
        # Fire and the UI kill banners, plus the equip, reload and charging handle events under the
        # Wp_Mvt_AK47_DStone package folder. The importer copies the action layers into media/.
        & $exe sounds 'Play_Wp_AK47_DStone_Fire|Play_UI_KillBanner_DStone_[1-5]|Play_Wp_Mvt_AK47_DStone' (Join-Path $work 'sounds')
        if ($LASTEXITCODE -ne 0) { throw 'Sound export stopped.' }
    } finally {
        Pop-Location
    }
} finally {
    Pop-Location
}
