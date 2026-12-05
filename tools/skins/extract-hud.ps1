# Exports VALORANT in-game HUD textures (ability icons, ammo glyph, minimap player arrow)
# into the git-ignored assets layer: assets-local/ui/hud/.
# Run only while VALORANT is closed:
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools/skins/extract-hud.ps1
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

    $work = Join-Path $root 'build/tmp/hud-export'
    if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
    $env:AIMVAL_FMODEL = Join-Path $root 'FModel'
    $pattern = 'UI/InGame/HUD/Abilities/assets/ShippingIcons/Wushu/TX_Wushu_|' +
        'Characters/Sprinter/AbilityIcons/TX_.*Neon_|' +
        'Characters/Deadeye/UI/TX_Chamber_[1234]|' +
        'UI/InGame/HUD/assets/(TX_icon_ammo|TX_MainHud_AbilityBar_)|' +
        'UI/InGame/HUD/Minimap/TX_Hud_Icons_Minimap_Player_New|' +
        'UI/Screens/InGame/HUD/Minimap/Assets/TX_Minimap_backing3|' +
        'UI/Screens/Shared/Icons/Armor/TX_Armor_Icons_ArmorLight|' +
        'UI/Screens/Shared/Icons/Armor/TX_UI_HUD_Shield_ChannelPack|' +
        'UI/Screens/Shared/Icons/Weapons/Icons/TX_Hud_|' +
        'UI/InGame/HUD/Shared/Textures/(AbilityCharges/TX_UI_|TX_bottomhud_|TX_hud_bottom_|TX_character_container_(endpoint_top|socrebg)|TX_ammo_health_container|TX_top_ornamate_TRGA|TX_Healthbar|TX_UI_WeaponWheelOrnament)|' +
        'UI/Shared/Icons/Character/Thumbnails/TX_Character_Thumb_(Wushu|Neon|Chamber|Grenadier|Bot)'
    Push-Location -LiteralPath $bin
    try {
        & $exe export $pattern $work ue
        if ($LASTEXITCODE -ne 0) { throw 'HUD icon export failed.' }
    } finally {
        Pop-Location
    }

    $src = Join-Path $work 'ShooterGame/Content'
    $dst = Join-Path $Assets 'ui/hud'
    $abilities = Join-Path $dst 'abilities'
    [void](New-Item -ItemType Directory -Path $abilities -Force)

    $copy = {
        param($from, $to)
        $full = Join-Path $src $from
        if (!(Test-Path -LiteralPath $full -PathType Leaf)) {
            throw "Missing exported HUD texture: $full"
        }
        Copy-Item -LiteralPath $full -Destination $to -Force
        Write-Host "  $to"
    }

    & $copy 'UI/InGame/HUD/Abilities/Assets/ShippingIcons/Wushu/TX_Wushu_Smoke.png'   (Join-Path $abilities 'jett_c.png')
    & $copy 'UI/InGame/HUD/Abilities/Assets/ShippingIcons/Wushu/TX_Wushu_Boost.png'   (Join-Path $abilities 'jett_q.png')
    & $copy 'UI/InGame/HUD/Abilities/Assets/ShippingIcons/Wushu/TX_Wushu_Dash.png'    (Join-Path $abilities 'jett_e.png')
    & $copy 'UI/InGame/HUD/Abilities/Assets/ShippingIcons/Wushu/TX_Wushu_Daggers.png' (Join-Path $abilities 'jett_x.png')

    & $copy 'Characters/Sprinter/AbilityIcons/TX_Neon_Wall.png'   (Join-Path $abilities 'neon_c.png')
    & $copy 'Characters/Sprinter/AbilityIcons/TX_Neon_Bomb.png'   (Join-Path $abilities 'neon_q.png')
    & $copy 'Characters/Sprinter/AbilityIcons/TX__Neon_Sprint.png' (Join-Path $abilities 'neon_e.png')
    & $copy 'Characters/Sprinter/AbilityIcons/TX_Neon_Ult.png'    (Join-Path $abilities 'neon_x.png')

    & $copy 'Characters/Deadeye/UI/TX_Chamber_3.png'   (Join-Path $abilities 'chamber_c.png')
    & $copy 'Characters/Deadeye/UI/TX_Chamber_1.png'   (Join-Path $abilities 'chamber_q.png')
    & $copy 'Characters/Deadeye/UI/TX_Chamber_2.png'   (Join-Path $abilities 'chamber_e.png')
    & $copy 'Characters/Deadeye/UI/TX_Chamber_4_2.png' (Join-Path $abilities 'chamber_x.png')

    & $copy 'UI/InGame/HUD/assets/TX_icon_ammo.png' (Join-Path $dst 'ammo_icon.png')
    & $copy 'UI/InGame/HUD/Minimap/TX_Hud_Icons_Minimap_Player_New.png' (Join-Path $dst 'minimap_player.png')
    & $copy 'UI/Screens/InGame/HUD/Minimap/Assets/TX_Minimap_backing3.png' (Join-Path $dst 'minimap_backing.png')

    $frames = Join-Path $dst 'frames'
    [void](New-Item -ItemType Directory -Path $frames -Force)
    & $copy 'UI/InGame/HUD/Shared/Textures/TX_bottomhud_outline.png' (Join-Path $frames 'bottom_outline.png')
    & $copy 'UI/InGame/HUD/Shared/Textures/TX_bottomhud_seperator.png' (Join-Path $frames 'bottom_separator.png')
    & $copy 'UI/InGame/HUD/Shared/Textures/TX_hud_bottom_backing.png' (Join-Path $frames 'bottom_backing.png')
    & $copy 'UI/InGame/HUD/Shared/Textures/TX_top_ornamate_TRGA.png' (Join-Path $frames 'top_ornament.png')
    & $copy 'UI/InGame/HUD/Shared/Textures/TX_Healthbar.png' (Join-Path $frames 'healthbar.png')
    & $copy 'UI/InGame/HUD/Shared/Textures/TX_character_container_endpoint_top.png' (Join-Path $frames 'top_endpoint.png')
    & $copy 'UI/InGame/HUD/Shared/Textures/TX_character_container_socrebg.png' (Join-Path $frames 'score_backing.png')
    & $copy 'UI/InGame/HUD/Shared/Textures/TX_ammo_health_container.png' (Join-Path $frames 'timer_side.png')
    & $copy 'UI/InGame/HUD/Shared/Textures/TX_ammo_health_containerfull.png' (Join-Path $frames 'timer_center.png')
    & $copy 'UI/InGame/HUD/Shared/Textures/TX_UI_WeaponWheelOrnament.png' (Join-Path $frames 'weapon_ornament.png')
    $weaponsDir = Join-Path $dst 'weapons'
    [void](New-Item -ItemType Directory -Path $weaponsDir -Force)
    $weaponIcons = @{
        'vandal'    = 'TX_Hud_Rifles_Volcano.png'
        'phantom'   = 'TX_Hud_Rifles_Ghost.png'
        'bulldog'   = 'TX_Hud_Rifles_Burst.png'
        'guardian'  = 'TX_Hud_Rifles_DMR.png'
        'classic'   = 'TX_Hud_Pistol_Classic.png'
        'shorty'    = 'TX_Hud_Pistol_Compact.png'
        'frenzy'    = 'TX_Hud_Pistol_AutoPistol.png'
        'ghost'     = 'TX_Hud_Pistol_Luger.png'
        'sheriff'   = 'TX_Hud_Pistol_Sheriff.png'
        'stinger'   = 'TX_Hud_SMGs_Vector.png'
        'spectre'   = 'TX_Hud_SMGs_Ninja.png'
        'bucky'     = 'TX_Hud_Shotguns_Pump.png'
        'judge'     = 'TX_Hud_Shotguns_Persuader.png'
        'marshal'   = 'TX_Hud_Sniper_Bolt.png'
        'outlaw'    = 'TX_Hud_Sniper_DoubleSniper.png'
        'operator'  = 'TX_Hud_Sniper_Operater.png'
        'ares'      = 'TX_Hud_LMG.png'
        'odin'      = 'TX_Hud_HMG.png'
        'melee'     = 'TX_Hud_Knife_Standard.png'
    }
    foreach ($kv in $weaponIcons.GetEnumerator()) {
        & $copy "UI/Screens/Shared/Icons/Weapons/Icons/$($kv.Value)" (Join-Path $weaponsDir "$($kv.Key).png")
    }
    & $copy 'UI/InGame/HUD/assets/TX_MainHud_AbilityBar_Frame.png' (Join-Path $frames 'ability_frame.png')
    & $copy 'UI/InGame/HUD/assets/TX_MainHud_AbilityBar_DarkBG.png' (Join-Path $frames 'ability_backing.png')
    & $copy 'UI/Screens/Shared/Icons/Armor/TX_Armor_Icons_ArmorLight.png' (Join-Path $frames 'armor_icon.png')
    $shieldPack = Join-Path $src 'UI/Screens/Shared/Icons/Armor/TX_UI_HUD_Shield_ChannelPack.png'
    if (!(Test-Path -LiteralPath $shieldPack -PathType Leaf)) {
        throw "Missing exported HUD texture: $shieldPack"
    }
    Add-Type -AssemblyName System.Drawing
    $srcBmp = [System.Drawing.Bitmap]::new($shieldPack)
    try {
        $outlineBmp = [System.Drawing.Bitmap]::new($srcBmp.Width, $srcBmp.Height, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        $fillBmp = [System.Drawing.Bitmap]::new($srcBmp.Width, $srcBmp.Height, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        try {
            for ($y = 0; $y -lt $srcBmp.Height; $y++) {
                for ($x = 0; $x -lt $srcBmp.Width; $x++) {
                    $p = $srcBmp.GetPixel($x, $y)
                    $outlineBmp.SetPixel($x, $y, [System.Drawing.Color]::FromArgb($p.R, 255, 255, 255))
                    $fillBmp.SetPixel($x, $y, [System.Drawing.Color]::FromArgb($p.B, 255, 255, 255))
                }
            }
            $outlinePath = Join-Path $frames 'armor_shield_outline.png'
            $fillPath = Join-Path $frames 'armor_shield_fill.png'
            $outlineBmp.Save($outlinePath, [System.Drawing.Imaging.ImageFormat]::Png)
            $fillBmp.Save($fillPath, [System.Drawing.Imaging.ImageFormat]::Png)
            Write-Host "  $outlinePath"
            Write-Host "  $fillPath"
        } finally {
            $outlineBmp.Dispose()
            $fillBmp.Dispose()
        }
    } finally {
        $srcBmp.Dispose()
    }
    & $copy 'UI/InGame/HUD/Shared/Textures/AbilityCharges/TX_UI_ChargeBaseOrnament.png' (Join-Path $frames 'charge_ornament.png')
    foreach ($n in 1..4) {
        foreach ($k in 1..$n) {
            & $copy "UI/InGame/HUD/Shared/Textures/AbilityCharges/TX_UI_AbilityCharge${n}_${k}.png" (Join-Path $frames "charge_${n}_${k}.png")
        }
    }

    $portraits = Join-Path $dst 'portraits'
    [void](New-Item -ItemType Directory -Path $portraits -Force)
    & $copy 'UI/Shared/Icons/Character/Thumbnails/TX_Character_Thumb_Wushu.png'     (Join-Path $portraits 'jett.png')
    & $copy 'UI/Shared/Icons/Character/Thumbnails/TX_Character_Thumb_Neon.png'      (Join-Path $portraits 'neon.png')
    & $copy 'UI/Shared/Icons/Character/Thumbnails/TX_Character_Thumb_Chamber.png'   (Join-Path $portraits 'chamber.png')
    & $copy 'UI/Shared/Icons/Character/Thumbnails/TX_Character_Thumb_Grenadier.png' (Join-Path $portraits 'kayo.png')
    & $copy 'UI/Shared/Icons/Character/Thumbnails/TX_Character_Thumb_Bot.png'       (Join-Path $portraits 'bot.png')

    Remove-Item -LiteralPath $work -Recurse -Force
} finally {
    Pop-Location
}
