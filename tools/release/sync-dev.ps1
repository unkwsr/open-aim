[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^[a-f0-9]{40}$')]
    [string] $MinimumCommit,
    [switch] $CheckOnly
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$work = Join-Path $repo 'build/github-dev'
$checkout = Join-Path $work 'source'
$lastPublished = Join-Path $work 'published.txt'
$remote = 'https://github.com/xBambooz/aimval.git'

function Invoke-Git {
    & git @args
    if ($LASTEXITCODE -ne 0) { throw "Git failed with exit code $LASTEXITCODE." }
}

New-Item -ItemType Directory -Force -Path $work | Out-Null
try {
    $lock = [IO.File]::Open((Join-Path $work 'sync.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
} catch [IO.IOException] {
    if (($_.Exception.HResult -band 65535) -eq 32) { return }
    throw
}
try {
    Start-Transcript -Path (Join-Path $work 'sync.log') | Out-Null
    try {
        $ref = Invoke-Git ls-remote --exit-code $remote refs/heads/main
        $commit = ($ref -split '\s+')[0]
        if ((Test-Path -LiteralPath $lastPublished) -and
            (Get-Content -LiteralPath $lastPublished -Encoding ASCII -Raw).Trim() -eq $commit) {
            Write-Host "Dev $commit is already published."
            return
        }
        # Compare in the source repo first when both commits are already present.
        & git -C $repo cat-file -e "$commit^{commit}" 2>$null
        if ($LASTEXITCODE -eq 0) {
            & git -C $repo merge-base --is-ancestor $MinimumCommit $commit
            if ($LASTEXITCODE -eq 1) {
                Write-Host "Waiting for GitHub main to include $MinimumCommit."
                return
            }
            if ($LASTEXITCODE -ne 0) { throw 'Could not compare GitHub main with the required commit.' }
        }
        if (-not (Test-Path -LiteralPath (Join-Path $checkout '.git'))) {
            Invoke-Git init --quiet $checkout
        }
        Invoke-Git -C $checkout fetch --quiet --no-tags $remote refs/heads/main
        $commit = Invoke-Git -C $checkout rev-parse FETCH_HEAD
        & git -C $checkout merge-base --is-ancestor $MinimumCommit $commit
        if ($LASTEXITCODE -ne 0) {
            Write-Host "Waiting for GitHub main to include $MinimumCommit."
            return
        }
        if ($CheckOnly) {
            Write-Host "Ready to publish GitHub main at $commit."
            return
        }
        & node (Join-Path $repo 'tools/game-guard.mjs')
        if ($LASTEXITCODE -eq 1) { return }
        if ($LASTEXITCODE -ne 0) { throw 'Could not check for a running game.' }
        if (Invoke-Git -C $checkout status --porcelain) { throw 'The Dev build checkout has changes.' }
        Invoke-Git -C $checkout checkout --quiet -B main $commit

        $pin = Get-Content -LiteralPath (Join-Path $checkout 'upstream.lock.json') -Encoding UTF8 -Raw |
            ConvertFrom-Json
        $upstream = Join-Path $checkout $pin.localClone
        if (-not (Test-Path -LiteralPath (Join-Path $upstream '.git'))) {
            $localUpstream = Join-Path $repo $pin.localClone
            if (Test-Path -LiteralPath (Join-Path $localUpstream '.git')) {
                Invoke-Git clone --quiet --local --no-checkout $localUpstream $upstream
            } else {
                Invoke-Git init --quiet $upstream
            }
            Invoke-Git -C $upstream config core.longpaths true
        }
        # A missing commit is expected after a pin bump. Windows PowerShell turns git's stderr
        # into a terminating error under Stop, so probe with Continue and read the exit code.
        $ErrorActionPreference = 'Continue'
        & git -C $upstream cat-file -e "$($pin.commit)^{commit}" 2>$null
        $pinned = $LASTEXITCODE -eq 0
        $ErrorActionPreference = 'Stop'
        if (-not $pinned) {
            Invoke-Git -C $upstream fetch --quiet --no-tags $pin.repo $pin.commit
        }
        Invoke-Git -C $upstream checkout --quiet --detach $pin.commit
        $env:AIMVAL_UPSTREAM = $upstream
        $env:AIMVAL_TOOLS = Join-Path $repo '.tools'
        $env:AIMVAL_RELEASE_ASSETS = Join-Path $repo 'assets-local'
        & (Join-Path $checkout 'tools/release/publish.ps1') -Channel dev -KeepSetup -GitHubRemote $remote
        Set-Content -LiteralPath $lastPublished -Value $commit -Encoding ASCII
    } finally {
        Stop-Transcript | Out-Null
    }
} finally {
    $lock.Dispose()
}
