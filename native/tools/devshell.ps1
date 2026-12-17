$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$toolsDir = Join-Path $root '.tools'
if ($env:AIMVAL_TOOLS) {
    $toolsDir = [IO.Path]::GetFullPath($env:AIMVAL_TOOLS)
}

$cmakeBin = Join-Path $toolsDir 'cmake-3.31.10-windows-x86_64/bin'
$ninjaBin = Join-Path $toolsDir 'ninja-1.13.1'
$vcpkgDir = Join-Path $toolsDir 'vcpkg'
foreach ($path in @("$cmakeBin/cmake.exe", "$ninjaBin/ninja.exe", "$vcpkgDir/vcpkg.exe")) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        throw "Missing $path. Run tools/bootstrap.ps1 first."
    }
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vsArgs = @('-latest', '-version', '[17.0,19.0)', '-products', '*',
    '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath')
$vs = & $vswhere @vsArgs
if ($LASTEXITCODE -ne 0 -or -not $vs) { throw 'Visual Studio 2022 (17.x) or newer C++ build tools are required.' }
$vcvars = Join-Path $vs 'VC/Auxiliary/Build/vcvars64.bat'
$originalPath = $env:PATH
try {
    # VsDevCmd invokes vswhere by name even when cmd skips current-directory lookup.
    $env:PATH = "$(Split-Path -Parent $vswhere);$originalPath"
    $variables = & cmd.exe /d /c ('call "{0}" >nul && set' -f $vcvars)
    if ($LASTEXITCODE -ne 0) { throw "vcvars64 failed (exit $LASTEXITCODE)." }
} finally {
    $env:PATH = $originalPath
}
foreach ($line in $variables) {
    if ($line -match '^([^=]+)=(.*)$') {
        [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
    }
}

$env:PATH = (@($cmakeBin, $ninjaBin) + ($env:PATH -split ';' |
    Where-Object { $_ -and $_ -ne $cmakeBin -and $_ -ne $ninjaBin })) -join ';'
$env:AIMVAL_TOOLS = $toolsDir
$env:VCPKG_ROOT = $vcpkgDir
$env:VCPKG_DOWNLOADS = Join-Path $toolsDir 'downloads'
$env:VCPKG_DEFAULT_BINARY_CACHE = Join-Path $toolsDir 'binary-cache'
$env:TEMP = Join-Path $root 'build/tmp'
$env:TMP = $env:TEMP
$null = New-Item -ItemType Directory -Force -Path @(
    $env:TEMP, $env:VCPKG_DOWNLOADS, $env:VCPKG_DEFAULT_BINARY_CACHE
)
