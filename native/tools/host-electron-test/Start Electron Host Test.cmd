@echo off
rem Bridge step 3 check: a small Electron window that drives aimval-engine.exe (round-only mode).
"%~dp0..\..\..\original\app\node_modules\electron\dist\electron.exe" "%~dp0main.cjs"
