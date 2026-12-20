# Extracts VALORANT map ambience into the git-ignored assets-local layer.
# Run with: powershell -NoProfile -ExecutionPolicy Bypass -File tools/audio/extract-map-ambience.ps1
param(
    [string]$Assets = $(if ($env:AIMVAL_ASSETS) { $env:AIMVAL_ASSETS } else { Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'assets-local' }),
    [string]$Cue4ParseDir = ''
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Push-Location $root
try {
    & node (Join-Path $root 'tools/game-guard.mjs')
    if ($LASTEXITCODE -ne 0) { throw 'VALORANT is running. Stop here.' }

    if (-not $Cue4ParseDir) {
        $Cue4ParseDir = @(
            (Join-Path (Split-Path -Parent $root) 'PreludeChaos-Work/tools/CUE4Parse'),
            (Join-Path $env:USERPROFILE 'cue4parse')
        ) | Where-Object { Test-Path (Join-Path $_ 'CUE4Parse/CUE4Parse.csproj') } | Select-Object -First 1
        if (-not $Cue4ParseDir) { throw 'Set CUE4PARSE_DIR to a CUE4Parse checkout.' }
    }
    dotnet build tools/skins/extract/Extract.csproj -c Release -nodeReuse:false `
        -p:UseSharedCompilation=false "-p:Cue4ParseDir=$Cue4ParseDir" -v q
    if ($LASTEXITCODE -ne 0) { throw 'Extractor build failed.' }

    $bin = Join-Path $root 'build/tmp/skin-extract/bin/Release/net10.0'
    $exe = Join-Path $bin 'Extract.exe'
    $nativeRoot = if ($env:CUE4PARSE_DIR) { $env:CUE4PARSE_DIR } else { Split-Path -Parent $Cue4ParseDir }
    foreach ($dll in 'oodle-data-shared.dll', 'CUE4Parse-Natives.dll', 'zlib-ng2.dll') {
        $found = Get-ChildItem -Path $nativeRoot -Recurse -Filter $dll -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if ($found -and -not (Test-Path (Join-Path $bin $dll))) { Copy-Item $found.FullName (Join-Path $bin $dll) }
    }
    $env:AIMVAL_FMODEL = if ($env:AIMVAL_FMODEL) { $env:AIMVAL_FMODEL } else { Join-Path $root 'FModel' }
    $vgm = Join-Path $root 'FModel/Output/.data/vgmstream-cli.exe'
    if (-not (Test-Path $vgm)) { throw "Missing vgmstream: $vgm" }
    $mapIds = [ordered]@{ infinity='Infinity'; ascent='Ascent'; duality='Duality'; rook='Rook'; triad='Triad'; port='Port'; jam='Jam'; pitt='Pitt'; juliett='Juliett'; bonsai='Bonsai'; plummet='Plummet' }
    $result = [ordered]@{}
    $work = Join-Path $env:TEMP 'aimval-map-ambience'
    if (Test-Path $work) { Remove-Item -LiteralPath $work -Recurse -Force }
    $jsonDir = Join-Path $work 'levels'
    [void](New-Item -ItemType Directory -Path $jsonDir -Force)
    $levelPattern = 'ShooterGame/Content/Maps/(' + (($mapIds.Values | ForEach-Object { [regex]::Escape($_) }) -join '|') + ')/[^/]+_Audio(_Spatial)?.umap$'
    Push-Location $bin
    try {
        & $exe json $levelPattern $jsonDir
        if ($LASTEXITCODE -ne 0) { throw 'Map audio JSON export failed.' }
        foreach ($mapId in $mapIds.Keys) {
            if (Get-Process -Name 'VALORANT-Win64-Shipping' -ErrorAction SilentlyContinue) {
                throw 'Ambience extraction stopped because VALORANT is running.'
            }
            $mapName = $mapIds[$mapId]
            $levelFiles = Get-ChildItem $jsonDir -Recurse -Filter '*.json' | Where-Object { $_.Directory.Name -eq $mapName }
            $emitters = [System.Collections.Generic.List[object]]::new()
            foreach ($file in $levelFiles) {
                $spatial = $file.BaseName.EndsWith('_Audio_Spatial')
                foreach ($export in (Get-Content -Raw -Encoding UTF8 $file.FullName | ConvertFrom-Json)) {
                    $eventRef = $export.Properties.AkAudioEvent
                    if ($export.Type -ne 'AkComponent' -or -not $eventRef) { continue }
                    $owner = $export.Outer.ObjectName -replace "^AkAmbientSound'", '' -replace "'$", ''
                    $position = $export.Properties.RelativeLocation
                    $event = $eventRef.ObjectName -replace "^AkAudioEvent'", '' -replace "'$", ''
                    $isLoop = $eventRef.ObjectPath -match '(?i)/Loops/' -or $event -match '(?i)(Loop|_LP(?:_|$))'
                    $isOneShot = $eventRef.ObjectPath -match '(?i)/OneShots?/' -or $event -match '(?i)(One[_]?Shots?|(?:^|_)OS(?:_|$)|Single)'
                    $kind = 'unknown'
                    $loop = $null
                    if ($isLoop) { $loop = $true; $kind = if ($spatial) { 'positional_loop' } else { 'global_loop' } }
                    elseif ($isOneShot) { $loop = $false; $kind = 'periodic_one_shot' }
                    $emitters.Add([pscustomobject]@{
                        event=$event; pak=$eventRef.ObjectPath; emitter=$owner
                        mode=$(if ($spatial) { '3d' } else { '2d' })
                        loop=$loop; kind=$kind
                        position=$(if ($spatial -and $position) { @{ x=$position.X; y=$position.Y; z=$position.Z } } else { $null })
                    })
                }
            }
            $outDir = Join-Path $work "maps/$mapId"
            [void](New-Item -ItemType Directory -Path $outDir -Force)
            $eventPattern = (@($emitters | ForEach-Object event | Sort-Object -Unique | ForEach-Object { [regex]::Escape($_) }) -join '|')
            if (-not $eventPattern) { throw "No ambient Wwise events found for $mapName." }
            $aliasRoot = Join-Path $env:TEMP "amb-$mapId"
            if (Test-Path $aliasRoot) { Remove-Item -LiteralPath $aliasRoot -Force }
            New-Item -ItemType Junction -Path $aliasRoot -Target $outDir | Out-Null
            $tempSounds = Join-Path $aliasRoot '_wem'
            try {
                & $exe sounds $eventPattern $tempSounds | Out-Null
                if ($LASTEXITCODE -ne 0) { throw "Sound extraction failed for $mapName." }
                $clips = [System.Collections.Generic.List[object]]::new()
                $clipIndex = 0
                foreach ($wem in Get-ChildItem $tempSounds -Recurse -Filter '*.wem') {
                    if (Get-Process -Name 'VALORANT-Win64-Shipping' -ErrorAction SilentlyContinue) {
                        throw 'Ambience extraction stopped because VALORANT is running.'
                    }
                    $clipIndex++
                    $wavRelative = '{0:D4}_{1}.wav' -f $clipIndex, $wem.BaseName
                    $wav = Join-Path $outDir $wavRelative
                    [void](New-Item -ItemType Directory -Path (Split-Path $wav) -Force)
                    & $vgm -o $wav $wem.FullName 2>&1 | Out-Null
                    if ($LASTEXITCODE -ne 0) { throw "WEM conversion failed: $($wem.FullName)" }
                    $clips.Add([pscustomobject]@{ path="media/ambience/$mapId/$($wavRelative -replace '\\','/')" })
                }
            } finally {
                [IO.Directory]::Delete($aliasRoot)
            }
            $result[$mapId] = @{ name=$mapName; emitters=@($emitters); clips=@($clips) }
            Write-Host "$mapName`: $($emitters.Count) emitters, $($clips.Count) WAV clips"
        }
    } finally { Pop-Location }
    if (Get-Process -Name 'VALORANT-Win64-Shipping' -ErrorAction SilentlyContinue) {
        throw 'Ambience extraction stopped because VALORANT is running.'
    }
    $destination = Join-Path $Assets 'media/ambience'
    [void](New-Item -ItemType Directory -Path $destination -Force)
    foreach ($mapId in $mapIds.Keys) {
        $outDir = Join-Path $destination $mapId
        if (Test-Path -LiteralPath $outDir) { Remove-Item -LiteralPath $outDir -Recurse -Force }
        Copy-Item -LiteralPath (Join-Path $work "maps/$mapId") -Destination $outDir -Recurse
    }
    $manifestPath = Join-Path $root 'data/map-ambience.json'
    $document = [ordered]@{ maps=$result }
    [IO.File]::WriteAllText($manifestPath, ($document | ConvertTo-Json -Depth 8), [Text.UTF8Encoding]::new($false))
} finally { Pop-Location }
