# signed-release-v1: stops the release when a file came back from SignPath without a usable signature.
param(
    [Parameter(Mandatory)][string]$Policy,
    [Parameter(Mandatory)][string[]]$Path
)
$ErrorActionPreference = 'Stop'
foreach ($file in $Path) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "Signed file not found: $file" }
    $signature = Get-AuthenticodeSignature -LiteralPath $file
    Write-Host "$file`: $($signature.Status), $($signature.SignerCertificate.Subject)"
    if (-not $signature.SignerCertificate) { throw "$file is not signed." }
    if ($signature.Status -eq 'HashMismatch') { throw "$file was changed after signing." }
    # The test certificate is self-signed, so only a release signature can be fully valid.
    if ($Policy -eq 'release-signing' -and $signature.Status -ne 'Valid') {
        throw "$file has no valid release signature: $($signature.StatusMessage)"
    }
}
