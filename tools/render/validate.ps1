param(
    [Parameter(Mandatory)]
    [ValidateSet('shots', 'pvs', 'bench')]
    [string] $Mode,
    [string[]] $Maps,
    [ValidateSet('dev', 'release')]
    [string] $Preset = 'dev',
    [switch] $DebugLayer
)

$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path -Parent $PSScriptRoot) -Parent
$app = Join-Path $root "build/$Preset/apps/client"
$exe = Join-Path $app 'aimval-engine.exe'
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw "Build aimval using the $Preset preset first."
}
if (!$Maps) {
    $manifest = Get-Content -LiteralPath "$root/data/maps.json" -Raw | ConvertFrom-Json
    $Maps = $manifest.maps.PSObject.Properties.Name
}
$validation = Join-Path $root 'build/validation'
$output = Join-Path $validation "m2-$Mode"
$null = New-Item -Path $output -ItemType Directory -Force

function Read-Load {
    $gpu = if (Get-Command nvidia-smi -ErrorAction SilentlyContinue) {
        & nvidia-smi --query-gpu=utilization.gpu,temperature.gpu --format=csv,noheader
    }
    return [ordered] @{
        utc = [DateTime]::UtcNow.ToString('o')
        cpu_percent = @(Get-CimInstance Win32_Processor).LoadPercentage
        gpu_utilization_and_temperature = $gpu
        build_processes = @(Get-Process cmake,ninja,cl,link -ErrorAction SilentlyContinue |
            Group-Object ProcessName | ForEach-Object { "$($_.Name)=$($_.Count)" })
    }
}

$results = [ordered] @{}
$errors = [ordered] @{}
$start = if ($Mode -eq 'bench') { Read-Load }
foreach ($map in $Maps) {
    if ($map -cnotmatch '^[a-z0-9_-]+$') {
        throw "Invalid map id $map"
    }
    $arguments = switch ($Mode) {
        'shots' { '--shot {0} 0 --out "{1}/{0}.png"' -f $map, $output }
        'pvs' { '--verify-pvs {0} --out "{1}/{0}.json"' -f $map, $output }
        'bench' { '--bench {0} --out "{1}/{0}.json"' -f $map, $output }
    }
    if ($DebugLayer) {
        $arguments += ' --d3d-debug'
    }
    $launch = @{
        FilePath = $exe
        ArgumentList = $arguments
        WorkingDirectory = $root
        WindowStyle = 'Hidden'
        PassThru = $true
    }
    $process = Start-Process @launch
    try {
        if (!$process.WaitForExit(120000)) {
            $process.Kill()
            $process.WaitForExit()
            $errors[$map] = 'Timed out after 120 seconds'
        } elseif ($process.ExitCode -ne 0) {
            $detail = Get-Content -LiteralPath "$app/client-error.txt" -Raw -ErrorAction SilentlyContinue
            $errors[$map] = "Exit $($process.ExitCode) $detail".Trim()
        }
    } finally {
        $process.Dispose()
    }
    if ($errors.Contains($map)) {
        Write-Host "$map failed. $($errors[$map])"
    } elseif ($Mode -eq 'shots') {
        $results[$map] = Get-Item -LiteralPath "$output/$map.png" |
            Select-Object FullName, Length
        Write-Host "$map captured"
    } else {
        $data = Get-Content -LiteralPath "$output/$map.json" -Raw | ConvertFrom-Json
        if ($Mode -eq 'bench') {
            $results[$map] = $data
            Write-Host "$map $([Math]::Round($data.median_fps)) FPS"
        } else {
            $probes = @($data.probes)
            $hidden = ($probes | ForEach-Object { $_.counts.pvs_hidden } | Measure-Object -Sum).Sum
            $changed = ($probes | ForEach-Object { $_.changed_pixels } | Measure-Object -Sum).Sum
            $results[$map] = [ordered] @{
                probes = $probes.Count
                pvs_batch_names = $data.pvs_batch_names
                unmatched_names = $data.unmatched_names
                pvs_hidden_batches_total = $hidden
                changed_pixels_total = $changed
                detail = "m2-pvs/$map.json"
            }
            Write-Host ("$map $($probes.Count) probes, $hidden batches hidden, " +
                "$changed pixels changed, $($data.unmatched_names) of $($data.pvs_batch_names) names unmatched")
        }
    }
}

$report = [ordered] @{
    preset = $Preset
    debug_layer = $DebugLayer.IsPresent
    maps = $results
    errors = $errors
}
if ($Mode -eq 'bench') {
    $report.load_before = $start
    $report.load_after = Read-Load
}
$report | ConvertTo-Json -Depth 20 | Set-Content -LiteralPath "$validation/m2-$Mode.json" -Encoding utf8
if ($errors.Count) {
    exit 1
}
