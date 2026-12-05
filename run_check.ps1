$env:AIMVAL_TOOLS = 'C:\Users\Ryan\source\repos\AimVal\.tools'
$cmakePath = Join-Path $env:AIMVAL_TOOLS 'cmake-3.31.10-windows-x86_64\bin'
$ninjaPath = Join-Path $env:AIMVAL_TOOLS 'ninja-1.13.1'
$env:PATH = "$cmakePath;$ninjaPath;$env:PATH"

cmd.exe /d /c "call `"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat`" >nul 2>&1 && cmake --build build\dev --target aimval_import"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

.\build\dev\apps\import\aimval_import.exe --all
exit $LASTEXITCODE