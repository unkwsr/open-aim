# Playlist captures

From the worktree root, with the dev build complete, use PowerShell with
`-NoProfile -ExecutionPolicy Bypass`:

```powershell
$env:AIMVAL_TOOLS = 'C:\Users\Ryan\source\repos\AimVal\.tools'
$env:AIMVAL_UPSTREAM = 'C:\Users\Ryan\.t3\upstream-150\open-aim'
$env:AIMVAL_PACK_ROOT = (Resolve-Path 'content').Path
. .\tools\devshell.ps1
ctest --test-dir build\dev -R '^aimval_playlist_fixture$' --output-on-failure --timeout 600
if ($LASTEXITCODE -ne 0) { throw 'Playlist fixture failed' }
$env:APPDATA = (Resolve-Path 'build\tmp\aimval-tests-Debug\playlist-capture').Path
New-Item -ItemType Directory -Force 'build\validation\s12' | Out-Null
foreach ($view in @('playlists', 'playlist-edit')) {
    node C:/Users/Ryan/Documents/ai-brain/tools/game-guard.mjs
    if ($LASTEXITCODE -ne 0) { throw 'Game guard blocked capture' }
    $p = Start-Process -FilePath (Resolve-Path 'build\dev\apps\client\aimval.exe') -ArgumentList @('--menu-screen', $view, '--menu-size', '1920x1080', '--rml-ui', '--out', "build\validation\s12\$view.png") -WindowStyle Hidden -PassThru
    if (!$p.WaitForExit(600000)) { Stop-Process -Id $p.Id; throw "Capture timed out: $view" }
    if ($p.ExitCode -ne 0) { throw "Capture failed: $view" }
}
```

Inspect both images. The fixture creates two playlists in the throwaway APPDATA directory.

For the between round card at half progress, after the setup above:

```powershell
node C:/Users/Ryan/Documents/ai-brain/tools/game-guard.mjs
if ($LASTEXITCODE -ne 0) { throw 'Game guard blocked capture' }
$p = Start-Process -FilePath (Resolve-Path 'build\dev\apps\client\aimval.exe') -ArgumentList @('--menu-screen', 'playlist-result', '--menu-size', '1920x1080', '--rml-ui', '--out', 'build\validation\s12\playlist-result.png') -WindowStyle Hidden -PassThru
if (!$p.WaitForExit(600000)) { Stop-Process -Id $p.Id; throw 'Capture timed out' }
if ($p.ExitCode -ne 0) { throw 'Capture failed' }
```
