@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\release\publish.ps1" -Channel dev %*
exit /b %errorlevel%
