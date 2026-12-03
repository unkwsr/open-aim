# Exports VALORANT kill banner icon textures into the git-ignored assets layer:
#   assets-local/ui/killbanner/default/    kill1.png, headshot.png (skull), headshot_x.png,
#                                         frame.png, ring.png, pip.png
#   assets-local/ui/killbanner/demonstone/ kill1..4.png, frame.png, pip.png
# The default set comes from UI/InGame/KillBanner/Base, the Prelude to Chaos set from the
# DemonStone family, and the skull from the mature kill counter icons. Run it only while
# VALORANT is closed:
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools/skins/extract-killbanners.ps1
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

    $work = Join-Path $root 'build/tmp/killbanner-export'
    if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
    # Base/DemonStone art plus the skull kill-confirmation icon. The banner uses the skull as its
    # mature headshot badge; Base_headshot is the crossed-out (mature content off) variant.
    $pattern = 'UI/InGame/KillBanner/(Base|DemonStone)/' +
        '(.*(Emblem|FrameBG|FrameDissolve|KillPip|RingBG|headshot))|' +
        'UI/InGame/HUD/KillCallout/Kill_Counter_Icons/Icon_HUD_one_kill'
    # CUE4Parse drops zlib-ng2.dll into the working directory, so run from the build folder.
    Push-Location -LiteralPath $bin
    try {
        & $exe export $pattern $work ue
        if ($LASTEXITCODE -ne 0) { throw 'Kill banner export failed.' }
    } finally {
        Pop-Location
    }

    $export = Join-Path $work 'ShooterGame/Content/UI/InGame/KillBanner'
    $icons = Join-Path $work 'ShooterGame/Content/L10N/Mature/UI/InGame/HUD/KillCallout/Kill_Counter_Icons'
    $default = Join-Path $Assets 'ui/killbanner/default'
    $demonstone = Join-Path $Assets 'ui/killbanner/demonstone'
    $copy = {
        param($source, $target)
        if (!(Test-Path -LiteralPath $source -PathType Leaf)) {
            Write-Warning "Missing $source"
            return $false
        }
        [void](New-Item -ItemType Directory -Path (Split-Path $target) -Force)
        Copy-Item -LiteralPath $source -Destination $target -Force
        Write-Host "  $target"
        return $true
    }
    $ok = $true
    $ok = (& $copy (Join-Path $export 'Base/Assets/Base_Emblem.png') `
        (Join-Path $default 'kill1.png')) -and $ok
    # Keep the mature-content-off X variant and use the skull for the headshot badge.
    [void](& $copy (Join-Path $export 'Base/Assets/Base_headshot.png') `
        (Join-Path $default 'headshot_x.png'))
    $ok = (& $copy (Join-Path $icons 'Icon_HUD_one_kill.png') `
        (Join-Path $default 'headshot.png')) -and $ok
    [void](& $copy (Join-Path $export 'Base/Assets/Base_FrameBG.png') (Join-Path $default 'frame.png'))
    [void](& $copy (Join-Path $export 'Base/Assets/Base_RingBG.png') (Join-Path $default 'ring.png'))
    [void](& $copy (Join-Path $export 'Base/Assets/Base_KillPip_Up.png') (Join-Path $default 'pip.png'))
    $ok = (& $copy (Join-Path $export 'DemonStone/Demonstone_Emblem.png') `
        (Join-Path $demonstone 'kill1.png')) -and $ok
    foreach ($tier in 1..3) {
        [void](& $copy (Join-Path $export "DemonStone/Demonstone_Emblem_v$tier.png") `
            (Join-Path $demonstone "kill$($tier + 1).png"))
    }
    [void](& $copy (Join-Path $export 'DemonStone/Demonstone_FrameBG.png') `
        (Join-Path $demonstone 'frame.png'))
    [void](& $copy (Join-Path $export 'DemonStone/Demonstone_KillPip_Up.png') `
        (Join-Path $demonstone 'pip.png'))
    if (!$ok) { throw 'The default kill banner icons were not exported.' }
    Write-Host 'DemonStone has four emblem tiers for the five kill sounds; the app reuses the last.'
} finally {
    Pop-Location
}
