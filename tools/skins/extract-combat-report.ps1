# Exports VALORANT combat report HUD textures into assets-local/ui/hud/combat_report/.
# Run only while VALORANT is closed:
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools/skins/extract-combat-report.ps1
param(
    [string]$Assets = $(if ($env:AIMVAL_ASSETS) { $env:AIMVAL_ASSETS } else { (Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'assets-local') }),
    [string]$GameGuard = '',
    [string]$Cue4ParseDir = $(if ($env:CUE4PARSE_DIR) { $env:CUE4PARSE_DIR } else { '' })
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
            (Join-Path (Split-Path -Parent $root) 'PreludeChaos-Work/tools/CUE4Parse'),
            (Join-Path (Split-Path -Parent (Split-Path -Parent $root)) 'PreludeChaos-Work/tools/CUE4Parse')
        ) | Where-Object { Test-Path (Join-Path $_ 'CUE4Parse/CUE4Parse.csproj') } | Select-Object -First 1
        if (-not $Cue4ParseDir) { throw 'Set CUE4PARSE_DIR to a CUE4Parse checkout.' }
    }
    dotnet build tools/skins/extract/Extract.csproj -c Release -nodeReuse:false `
        -p:UseSharedCompilation=false "-p:Cue4ParseDir=$Cue4ParseDir" -v q
    if ($LASTEXITCODE -ne 0) { throw 'Extractor build failed.' }

    $bin = Join-Path $root 'build/tmp/skin-extract/bin/Release/net10.0'
    $exe = Join-Path $bin 'Extract.exe'
    $cue = if ($env:CUE4PARSE_DIR) { $env:CUE4PARSE_DIR } else { Split-Path -Parent (Split-Path -Parent $Cue4ParseDir) }
    foreach ($dll in 'oodle-data-shared.dll', 'CUE4Parse-Natives.dll', 'zlib-ng2.dll') {
        $found = Get-ChildItem -Path $cue -Recurse -Filter $dll -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if ($found -and -not (Test-Path (Join-Path $bin $dll))) { Copy-Item $found.FullName $bin }
    }

    $work = Join-Path $root 'build/tmp/combat-report-export'
    if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
    if (-not $env:AIMVAL_FMODEL) { $env:AIMVAL_FMODEL = Join-Path $root 'FModel' }
    $pattern = 'UI/InGame/CombatReport/(Textures/TX_UI_CombatReport_PaperDoll_|Assets/TX_Icon_broken_shield|Assets/TX_CombatReport_hover_arrow)|' +
        'UI/InGame/HUD/Shared/Textures/TX_CombatReport_DecalCorner|' +
        'UI/InGame/HUD/KillCallout/Assets/TX_HUD_CombatReport_BarGradiant|' +
        'UI/Shared/Icons/Character/Thumbnails/TX_Character_Thumb_Grenadier|' +
        'UI/Screens/Shared/Icons/Weapons/Icons/TX_Hud_Rifle'
    Push-Location -LiteralPath $bin
    try {
        & $exe export $pattern $work actorx
        if ($LASTEXITCODE -ne 0) { throw 'Combat report export failed.' }
    } finally {
        Pop-Location
    }

    $src = Join-Path $work 'ShooterGame/Content'
    $dst = Join-Path $Assets 'ui/hud/combat_report'
    [void](New-Item -ItemType Directory -Path $dst -Force)

    $copy = {
        param($from, $to)
        $full = Join-Path $src $from
        if (!(Test-Path -LiteralPath $full -PathType Leaf)) {
            throw "Missing exported combat report texture: $full"
        }
        Copy-Item -LiteralPath $full -Destination $to -Force
        Write-Host "  $to"
    }

    & $copy 'UI/InGame/HUD/Shared/Textures/TX_CombatReport_DecalCorner.png' (Join-Path $dst 'decal_corner.png')
    & $copy 'UI/InGame/CombatReport/Textures/TX_UI_CombatReport_PaperDoll_Head.png' (Join-Path $dst 'paperdoll_head.png')
    & $copy 'UI/InGame/CombatReport/Textures/TX_UI_CombatReport_PaperDoll_Body.png' (Join-Path $dst 'paperdoll_body.png')
    & $copy 'UI/InGame/CombatReport/Textures/TX_UI_CombatReport_PaperDoll_Legs.png' (Join-Path $dst 'paperdoll_legs.png')
    & $copy 'UI/InGame/HUD/KillCallout/Assets/TX_HUD_CombatReport_BarGradiant.png' (Join-Path $dst 'bar_gradient.png')
    & $copy 'UI/InGame/CombatReport/Assets/TX_Icon_broken_shield.png' (Join-Path $dst 'broken_shield.png')
    & $copy 'UI/Shared/Icons/Character/Thumbnails/TX_Character_Thumb_Grenadier.png' (Join-Path $dst 'agent_kayo.png')
    & $copy 'UI/Screens/Shared/Icons/Weapons/Icons/TX_Hud_Rifles_Volcano.png' (Join-Path $dst 'weapon_vandal.png')
    & $copy 'UI/Screens/Shared/Icons/Weapons/Icons/TX_Hud_Rifle_BattleRifle.png' (Join-Path $dst 'weapon_phantom.png')
    & $copy 'UI/InGame/CombatReport/Assets/TX_CombatReport_hover_arrow.png' (Join-Path $dst 'hover_arrow.png')
} finally {
    Pop-Location
}
