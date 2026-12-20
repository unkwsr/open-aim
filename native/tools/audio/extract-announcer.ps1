# Stages the official VALORANT announcer lines named in data/audio/announcer.json into the
# git-ignored local assets layer. The repo never commits or ships this audio. Run it while
# VALORANT is closed, then run `aimval_import --audio` to copy the staged WAVs into the
# player's local audio pack.
#
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File tools/audio/extract-announcer.ps1
#        powershell ... -File tools/audio/extract-announcer.ps1 -ListOnly
param(
    [string]$Assets = $(if ($env:AIMVAL_ASSETS) { $env:AIMVAL_ASSETS } else { Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'assets-local' }),
    [string]$Cue4ParseDir = '',
    [string]$Language = 'en-US',
    [switch]$ListOnly
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Push-Location $root
try {
    & node (Join-Path $root 'tools/game-guard.mjs')
    if ($LASTEXITCODE -ne 0) { throw 'VALORANT is running. Stop here.' }

    if (-not $Cue4ParseDir) { $Cue4ParseDir = $env:CUE4PARSE_DIR }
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
    $missingNative = @('oodle-data-shared.dll', 'CUE4Parse-Natives.dll', 'zlib-ng2.dll') |
        Where-Object { -not (Test-Path (Join-Path $bin $_)) }
    if ($missingNative) {
        $fallback = Join-Path $root 'FModel/Output/.data'
        foreach ($dll in $missingNative) {
            if (Test-Path (Join-Path $fallback $dll)) { Copy-Item (Join-Path $fallback $dll) (Join-Path $bin $dll) }
        }
    }

    if ($ListOnly) {
        $reportPath = Join-Path $root 'build/validation/announcer-events.txt'
        [void](New-Item -ItemType Directory -Path (Split-Path -Parent $reportPath) -Force)
        $command = '"' + $exe + '" list WwiseAudio/Events/VO/Announcer 2>nul'
        Push-Location $bin
        try { $lines = & cmd.exe /d /c $command; $code = $LASTEXITCODE } finally { Pop-Location }
        if ($code -ne 0) { throw 'Announcer event listing failed.' }
        [IO.File]::WriteAllLines($reportPath, $lines, [Text.UTF8Encoding]::new($false))
        Write-Host "Announcer event packages: $reportPath"
        return
    }

    $manifest = Get-Content -Raw -Encoding UTF8 (Join-Path $root 'data/audio/announcer.json') |
        ConvertFrom-Json
    $mapped = @($manifest.events.PSObject.Properties |
        Where-Object { $_.Value.line -and $_.Value.line.Trim() })
    if (-not $mapped) { throw 'No announcer lines are mapped in data/audio/announcer.json.' }

    $vgm = if ($env:AIMVAL_VGMSTREAM) { $env:AIMVAL_VGMSTREAM } else {
        Join-Path $root 'FModel/Output/.data/vgmstream-cli.exe'
    }
    if (-not (Test-Path $vgm)) { throw "Missing vgmstream: $vgm" }

    $outDir = Join-Path $Assets 'media/announcer'
    $workRoot = Join-Path $Assets ('_work/announcer-' + [guid]::NewGuid().ToString('N'))
    [void](New-Item -ItemType Directory -Path $outDir -Force)
    $staged = [System.Collections.Generic.List[object]]::new()
    foreach ($entry in $mapped) {
        if (Get-Process -Name 'VALORANT-Win64-Shipping' -ErrorAction SilentlyContinue) {
            throw 'Announcer extraction stopped because VALORANT is running.'
        }
        $work = Join-Path $workRoot $entry.Name
        $pattern = [regex]::Escape($entry.Value.line.Trim())
        $command = '"' + $exe + '" sounds "' + $pattern + '" "' + $work + '" >nul 2>nul'
        Push-Location $bin
        try { & cmd.exe /d /c $command; $code = $LASTEXITCODE } finally { Pop-Location }
        if ($code -ne 0) { throw "Announcer sound extraction failed for $($entry.Name)." }
        $wem = Get-ChildItem $work -Recurse -Filter '*.wem' -ErrorAction SilentlyContinue |
            Where-Object { $_.BaseName -like "*($Language)" } | Sort-Object FullName |
            Select-Object -First 1
        if (-not $wem) {
            throw "No $Language media found for $($entry.Value.line). Check the language and the installed paks."
        }
        $wav = Join-Path $outDir ($entry.Name + '.wav')
        $shortWem = Join-Path $workRoot ($entry.Name + '.wem')
        Copy-Item -LiteralPath $wem.FullName -Destination $shortWem
        $command = '"' + $vgm + '" -o "' + $wav + '" "' + $shortWem + '" >nul 2>nul'
        & cmd.exe /d /c $command
        if ($LASTEXITCODE -ne 0) { throw "WEM conversion failed: $($wem.FullName)" }
        $staged.Add([pscustomobject]@{
            event = $entry.Name
            line = $entry.Value.line
            media = $wem.BaseName
            language = $Language
            bytes = (Get-Item $wav).Length
        })
        Write-Host "$($entry.Name): $($wem.BaseName)"
    }

    if (Get-Process -Name 'VALORANT-Win64-Shipping' -ErrorAction SilentlyContinue) {
        throw 'Announcer extraction stopped because VALORANT is running.'
    }
    $report = [ordered]@{
        status = 'staged locally; run aimval_import --audio to copy into the local audio pack'
        assets = $outDir
        events = @($staged)
    }
    $reportPath = Join-Path $root 'build/validation/announcer-import.json'
    [void](New-Item -ItemType Directory -Path (Split-Path -Parent $reportPath) -Force)
    [IO.File]::WriteAllText($reportPath, ($report | ConvertTo-Json -Depth 5),
        [Text.UTF8Encoding]::new($false))
    Write-Host "Staged $($staged.Count) announcer lines in $outDir"
    Write-Host "Report: $reportPath"
} finally {
    Pop-Location
}
