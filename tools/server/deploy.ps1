param(
    [int]$ServerId,
    [guid]$Uuid = [guid]::Empty,
    [ValidateRange(7000, 7999)][int]$Port = 7000,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$binary = Join-Path $root 'build/linux-arm64/aimval_server'
$hash = (Get-FileHash -LiteralPath $binary -Algorithm SHA256).Hash.ToLowerInvariant()
$record = (Get-Content -LiteralPath "$binary.sha256" -Raw -Encoding UTF8).Trim()
if ($record -cne "$hash  aimval_server") { throw 'Local binary failed SHA-256 verification.' }
Write-Host "Verified $hash  aimval_server"

if ($DryRun) {
    $idLabel = if ($ServerId) { $ServerId } else { '<AimVal panel ID>' }
    $uuidLabel = if ($Uuid -ne [guid]::Empty) { $Uuid } else { '<AimVal UUID>' }
    @(
        "Confirm AimVal ID $idLabel, UUID $uuidLabel, node 5, port $Port and installed status.",
        'Stage the candidate, deploy-volume.sh and server rulesets on noodleserver.',
        "Request stop through Pelican for ID $idLabel and wait for the container to stop.",
        "Inspect the owner, group and executable mode in /var/lib/pterodactyl/volumes/$uuidLabel/.",
        'Verify the staged hash, retain aimval_server.prev and replace aimval_server atomically.',
        "Request start through Pelican and wait for AimVal server ready on UDP port $Port.",
        'Remove the deploy staging files from noodleserver.'
    ) | ForEach-Object { Write-Host "[DryRun] $_" }
    return
}

if ($ServerId -lt 1 -or $Uuid -eq [guid]::Empty) {
    throw 'Specify the AimVal ServerId and Uuid printed by create-server.php.'
}

$ssh = (Get-Command ssh.exe -ErrorAction SilentlyContinue).Source
$scp = (Get-Command scp.exe -ErrorAction SilentlyContinue).Source
if (-not $ssh) { $ssh = 'C:/Program Files/Git/usr/bin/ssh.exe' }
if (-not $scp) { $scp = 'C:/Program Files/Git/usr/bin/scp.exe' }

function Invoke-Remote([string]$ServerAlias, [string]$Command) {
    & $ssh -n -o BatchMode=yes $ServerAlias $Command
    if ($LASTEXITCODE -ne 0) { throw "SSH command failed on $ServerAlias (exit $LASTEXITCODE)." }
}

function Copy-Remote([string[]]$Sources, [string]$Destination) {
    & $scp -r -o BatchMode=yes @Sources $Destination
    if ($LASTEXITCODE -ne 0) { throw 'SCP failed.' }
}

$inspection = "/home/ubuntu/aimval/inspect-$([guid]::NewGuid().ToString('N'))"
Invoke-Remote minecraft-server "mkdir -p /home/ubuntu/aimval && mkdir -m 0750 $inspection"
try {
    Copy-Remote @("$PSScriptRoot/pelican/inspect.php") "minecraft-server:$inspection/"
    $tinker = 'sudo -n runuser -u www-data -g ubuntu -- env HOME=/tmp TERM=dumb'
    $tinker += ' AIMVAL_DEPLOY_PREFLIGHT=1 php artisan tinker'
    $json = Invoke-Remote minecraft-server (
        "cd /var/www/pelican && $tinker $inspection/inspect.php --no-interaction")
    $panel = ($json -join [Environment]::NewLine) | ConvertFrom-Json
} finally {
    Invoke-Remote minecraft-server "rm -f $inspection/inspect.php && rmdir $inspection"
}
$server = @($panel.aimval | Where-Object {
    $_.id -eq $ServerId -and $_.uuid -eq $Uuid.ToString() -and $_.node_id -eq 5 -and
    $_.allocation.port -eq $Port -and $null -eq $_.status
})
if ($server.Count -ne 1) { throw 'Could not verify the installed AimVal server and allocation.' }

$power = 'cd /var/www/pelican && sudo -n -u www-data HOME=/tmp php artisan p:server:bulk-power'
$stage = "/home/ubuntu/aimval/deploy-$Uuid"
Invoke-Remote noodleserver "mkdir -p /home/ubuntu/aimval && mkdir -m 700 $stage"
try {
    Copy-Remote @($binary, "$PSScriptRoot/pelican/deploy-volume.sh", "$root/data/rulesets") (
        "noodleserver:$stage/")
    Invoke-Remote minecraft-server "$power stop --servers=$ServerId --no-interaction"

    $running = 'sudo -n docker container ls --format {{.ID}}'
    $running += " --filter 'name=^/$Uuid" + '$' + "'"
    $limit = (Get-Date).AddSeconds(45)
    while (Invoke-Remote noodleserver $running) {
        if ((Get-Date) -ge $limit) { throw 'AimVal did not stop within 45 seconds.' }
        Start-Sleep -Seconds 1
    }

    Invoke-Remote noodleserver "sudo -n bash $stage/deploy-volume.sh $Uuid $hash"
    $since = Invoke-Remote noodleserver 'date -u +%Y-%m-%dT%H:%M:%S.%NZ'
    Invoke-Remote minecraft-server "$power start --servers=$ServerId --no-interaction"

    $ready = "AimVal server ready on UDP port $Port"
    $limit = (Get-Date).AddSeconds(60)
    do {
        $lines = Invoke-Remote noodleserver (
            "if $running | grep -q .; then sudo -n docker logs --since $since $Uuid; fi")
        if ($lines -contains $ready) {
            Write-Host $ready
            return
        }
        Start-Sleep -Seconds 2
    } while ((Get-Date) -lt $limit)

    throw 'AimVal did not print the ready line within 60 seconds. Check the Pelican console.'
} finally {
    Invoke-Remote noodleserver (
        "rm -f $stage/aimval_server $stage/deploy-volume.sh $stage/rulesets/*.json && " +
        "if test -d $stage/rulesets; then rmdir $stage/rulesets; fi && rmdir $stage")
}
