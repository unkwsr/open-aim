$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$ssh = (Get-Command ssh.exe -ErrorAction SilentlyContinue).Source
$scp = (Get-Command scp.exe -ErrorAction SilentlyContinue).Source
if (-not $ssh) { $ssh = 'C:/Program Files/Git/usr/bin/ssh.exe' }
if (-not $scp) { $scp = 'C:/Program Files/Git/usr/bin/scp.exe' }

Push-Location $root
try {
    $commit = & git rev-parse HEAD
    if ($LASTEXITCODE -ne 0 -or $commit -cnotmatch '^[0-9a-f]{40}$') {
        throw 'Could not resolve HEAD for the source archive.'
    }
    $dirty = & git status --porcelain
    if ($LASTEXITCODE -ne 0 -or $dirty) { throw 'Commit the source before building HEAD.' }

    $stage = "/home/ubuntu/aimval/src-$($commit.Substring(0, 12))"
    $scratch = Join-Path $root 'build/tmp'
    $output = Join-Path $root 'build/linux-arm64'
    $null = New-Item -ItemType Directory -Force -Path $scratch, $output
    $archive = Join-Path $scratch 'aimval-source.tar'
    & git archive --format=tar "--output=$archive" $commit
    if ($LASTEXITCODE -ne 0) { throw 'git archive failed.' }

    try {
        & $ssh -o BatchMode=yes noodleserver "mkdir -p $stage"
        if ($LASTEXITCODE -ne 0) { throw "Could not create $stage." }
        & $scp -o BatchMode=yes $archive "noodleserver:$stage/source.tar"
        if ($LASTEXITCODE -ne 0) { throw 'Could not upload source archive.' }
        & $scp -o BatchMode=yes tools/server/Dockerfile.build tools/server/build-remote.sh "noodleserver:$stage/"
        if ($LASTEXITCODE -ne 0) { throw 'Could not upload build scripts.' }

        & $ssh -o BatchMode=yes noodleserver "bash $stage/build-remote.sh $commit"
        if ($LASTEXITCODE -ne 0) { throw "ARM64 build failed (exit $LASTEXITCODE)." }

        $binary = Join-Path $scratch 'aimval_server'
        $checksum = "$binary.sha256"
        & $scp -o BatchMode=yes "noodleserver:$stage/aimval_server" "noodleserver:$stage/aimval_server.sha256" $scratch
        if ($LASTEXITCODE -ne 0) { throw 'Could not download the ARM64 artifact.' }
        $hash = (Get-FileHash -LiteralPath $binary -Algorithm SHA256).Hash.ToLowerInvariant()
        $record = (Get-Content -LiteralPath $checksum -Raw -Encoding UTF8).Trim()
        if ($record -cne "$hash  aimval_server") {
            throw 'Downloaded server failed SHA-256 verification.'
        }
        Move-Item -LiteralPath $binary, $checksum -Destination $output -Force
        Write-Host "$hash  aimval_server ($((Get-Item "$output/aimval_server").Length) bytes)"
    } finally {
        Remove-Item -LiteralPath $archive -ErrorAction SilentlyContinue
    }
} finally {
    Pop-Location
}
