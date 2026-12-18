@echo off
setlocal EnableExtensions DisableDelayedExpansion
title openVaim - Source
set "CHECK_ONLY="
if /i "%~1"=="--check" set "CHECK_ONLY=1"
set "SOURCE=%~dp0"
pushd "%SOURCE%app" || goto :wrongfolder
set "ELECTRON_RUN_AS_NODE="
set "ELECTRON_NO_ATTACH_CONSOLE="
set "AIM_FRAME_LOG=0"
set "ELECTRON=node_modules\electron\dist\electron.exe"
if not exist "main.js" goto :incomplete
if not exist "package-lock.json" goto :incomplete
if not exist "..\scripts\build-scenarios.mjs" goto :incomplete
if not exist "..\base\aim\__self__" goto :incomplete
if not exist "site\local\native-game-bridge.mjs" goto :incomplete
where node.exe >nul 2>&1 || goto :neednode
node -e "process.exit(Number(process.versions.node.split('.')[0]) >= 20 ? 0 : 1)" || goto :neednode

rem Use app's lockfile. Do not install packages at the repository root.
if not exist "node_modules\electron\install.js" goto :install
node -e "process.exit(require('./node_modules/electron/package.json').version === require('./package-lock.json').packages['node_modules/electron'].version ? 0 : 1)" >nul 2>&1
if not errorlevel 1 goto :runtime
:install
where npm.cmd >nul 2>&1 || goto :neednode
echo Setting up the locked Electron dependencies...
if exist "node_modules\" (
    call npm.cmd install --no-save --ignore-scripts --include=dev --prefer-offline --no-audit --no-fund
) else (
    call npm.cmd ci --ignore-scripts --include=dev --prefer-offline --no-audit --no-fund
)
if errorlevel 1 goto :failed
node "node_modules\electron\install.js" || goto :failed
:runtime
if not exist "%ELECTRON%" node "node_modules\electron\install.js"
if not exist "%ELECTRON%" goto :noelectron
node "..\scripts\build-scenarios.mjs" || goto :failed

rem Select this checkout's engine. The packs can be shared across source builds.
if not defined AIM_NATIVE_EXE set "AIM_NATIVE_EXE=%SOURCE%native\build\release\apps\client\aimval-engine.exe"
if not defined AIM_NATIVE_ROOT if exist "%SOURCE%native\assets-local\content\maps\ascent.pack" set "AIM_NATIVE_ROOT=%SOURCE%native"
if not defined AIM_NATIVE_ROOT if exist "%SOURCE%..\native-push\assets-local\content\maps\ascent.pack" set "AIM_NATIVE_ROOT=%SOURCE%..\native-push"
if not defined AIM_NATIVE_ROOT if exist "%SOURCE%..\openVaim-newengine\openVaim-tester\native-push\assets-local\content\maps\ascent.pack" set "AIM_NATIVE_ROOT=%SOURCE%..\openVaim-newengine\openVaim-tester\native-push"
set "ROUNDS=ready"
if not exist "%AIM_NATIVE_EXE%" set "ROUNDS=missing native build"
if not defined AIM_NATIVE_ROOT set "ROUNDS=missing native asset packs"
if defined AIM_NATIVE_ROOT if not exist "%AIM_NATIVE_ROOT%\assets-local\content\maps\ascent.pack" set "ROUNDS=missing native map packs"
if defined AIM_NATIVE_ROOT if not exist "%AIM_NATIVE_ROOT%\assets-local\content\viewmodels\default-vandal.pack" set "ROUNDS=missing native viewmodel packs"
echo Native rounds - %ROUNDS%
if defined CHECK_ONLY goto :check
if not "%ROUNDS%"=="ready" (
    echo The menu can open, but rounds need the native build and assets.
    pause
)
start "openVaim" "%ELECTRON%" .
if errorlevel 1 goto :failed
popd
exit /b 0

:check
node --check main.js || goto :failed
node --check native-round.js || goto :failed
set "ELECTRON_RUN_AS_NODE=1"
"%ELECTRON%" -e "const p=process.versions.electron; console.log('Electron', p, 'openVaim', require('./package.json').version); if (p !== require('./package-lock.json').packages['node_modules/electron'].version) process.exit(1)" || goto :failed
echo Engine "%AIM_NATIVE_EXE%"
echo Packs  "%AIM_NATIVE_ROOT%\assets-local\content"
if not "%ROUNDS%"=="ready" goto :failed
echo Source launch checks passed.
popd
exit /b 0

:wrongfolder
echo Keep this launcher next to the app, native, base and scripts folders.
goto :error
:incomplete
echo This source checkout is missing required app or game files.
goto :failed
:neednode
echo Install Node.js 20 or newer with npm and try again.
goto :failed
:noelectron
echo Electron setup failed. Check your connection and retry.
:failed
popd
:error
echo openVaim setup failed. See the message above.
if not defined CHECK_ONLY pause
exit /b 1
