$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$toolsDir = Join-Path $root '.tools'
if ($env:AIMVAL_TOOLS) {
    $toolsDir = [IO.Path]::GetFullPath($env:AIMVAL_TOOLS)
}

$cmakeVersion = '3.31.10'
$cmakeArchive = "cmake-$cmakeVersion-windows-x86_64"
$ninjaVersion = '1.13.1'
$vcpkgTag = '2025.12.12'
$vcpkgCommit = '84bab45d415d22042bd0b9081aea57f362da3f35'
$vcpkgDir = Join-Path $toolsDir 'vcpkg'

$env:TEMP = Join-Path $root 'build/tmp'
$env:TMP = $env:TEMP
$env:VCPKG_DOWNLOADS = Join-Path $toolsDir 'downloads'
$env:VCPKG_DEFAULT_BINARY_CACHE = Join-Path $toolsDir 'binary-cache'
$null = New-Item -ItemType Directory -Force -Path @(
    $toolsDir, $env:TEMP, $env:VCPKG_DOWNLOADS, $env:VCPKG_DEFAULT_BINARY_CACHE
)

function Get-ReleaseFile($Url, $Path) {
    & curl.exe --fail --location --retry 2 --silent --show-error --output $Path $Url
    if ($LASTEXITCODE -ne 0) { throw "Download failed: $Url (exit $LASTEXITCODE)" }
}

if (-not (Test-Path (Join-Path $toolsDir "$cmakeArchive/bin/cmake.exe") -PathType Leaf)) {
    $release = "https://github.com/Kitware/CMake/releases/download/v$cmakeVersion"
    $zip = Join-Path $toolsDir "$cmakeArchive.zip"
    $hashFile = Join-Path $toolsDir "cmake-$cmakeVersion-SHA-256.txt"
    Get-ReleaseFile "$release/cmake-$cmakeVersion-SHA-256.txt" $hashFile
    $pattern = '^([0-9a-f]{64})\s+\*?' + [regex]::Escape("$cmakeArchive.zip") + '$'
    $hashLines = @(Select-String -LiteralPath $hashFile -Encoding UTF8 -Pattern $pattern)
    Get-ReleaseFile "$release/$cmakeArchive.zip" $zip
    if ($hashLines.Count -ne 1 -or
        (Get-FileHash -LiteralPath $zip).Hash -ne $hashLines[0].Matches[0].Groups[1].Value) {
        throw "CMake $cmakeVersion failed SHA-256 verification."
    }
    Expand-Archive -LiteralPath $zip -DestinationPath $toolsDir -Force
    Remove-Item -LiteralPath $zip, $hashFile
}

$ninjaDir = Join-Path $toolsDir "ninja-$ninjaVersion"
if (-not (Test-Path (Join-Path $ninjaDir 'ninja.exe') -PathType Leaf)) {
    $zip = Join-Path $toolsDir "ninja-$ninjaVersion.zip"
    $release = "https://github.com/ninja-build/ninja/releases/download/v$ninjaVersion"
    Get-ReleaseFile "$release/ninja-win.zip" $zip
    Expand-Archive -LiteralPath $zip -DestinationPath $ninjaDir -Force
    Remove-Item -LiteralPath $zip
}

if (-not (Test-Path (Join-Path $vcpkgDir '.git'))) {
    $cloneArgs = @('-c', 'core.longpaths=true', 'clone', '--depth', '1', '--branch', $vcpkgTag)
    & git @cloneArgs https://github.com/microsoft/vcpkg.git $vcpkgDir
    if ($LASTEXITCODE -ne 0) { throw "vcpkg clone failed (exit $LASTEXITCODE)." }
}
$head = & git -C $vcpkgDir rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or $head -ne $vcpkgCommit) {
    throw "Expected vcpkg at $vcpkgCommit in $vcpkgDir. Found $head."
}
if (-not (Test-Path (Join-Path $vcpkgDir 'vcpkg.exe') -PathType Leaf)) {
    & (Join-Path $vcpkgDir 'bootstrap-vcpkg.bat') -disableMetrics
    if ($LASTEXITCODE -ne 0) { throw "vcpkg bootstrap failed (exit $LASTEXITCODE)." }
}

Write-Host "Tools ready: CMake $cmakeVersion, Ninja $ninjaVersion, vcpkg $vcpkgCommit."
