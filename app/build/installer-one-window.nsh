; one-window-setup-v1: installer.nsh for the version without Electron (scripts/build-one-window.mjs).
!include "nsDialogs.nsh"
!include "LogicLib.nsh"

!ifndef BUILD_UNINSTALLER
  ; keep-content-v1 (22 Dec 2026): every full setup deleted the ~14 GB of downloaded maps, agents and skins together
  ; with the old version. Before the old uninstaller runs they are renamed out of the folder (same drive: instant) and
  ; customInstall puts them back. The game checks them once against this version (game-files.js, KEPT_MARK).
  ; Anything that cannot be moved is simply downloaded again.
  !macro aimKeep FROM NAME
    ${If} ${FileExists} "${FROM}\${NAME}\*.*"
    ${AndIfNot} ${FileExists} "$R7\${NAME}\*.*"
      CreateDirectory "$R7"
      Rename "${FROM}\${NAME}" "$R7\${NAME}"
    ${EndIf}
    ClearErrors
  !macroend
  !macro aimPutBack TO NAME
    ${If} ${FileExists} "$R7\${NAME}\*.*"
    ${AndIfNot} ${FileExists} "${TO}\${NAME}\*.*"
      CreateDirectory "${TO}"
      Rename "$R7\${NAME}" "${TO}\${NAME}"
    ${EndIf}
    ${If} ${FileExists} "${TO}\${NAME}\*.*"
      StrCpy $R8 "1"
    ${EndIf}
    ClearErrors
  !macroend
  ; What allowOnlyOneInstallerInstance.nsh leaves out when customCheckAppRunning exists:
  !include "getProcessInfo.nsh"
  Var pid
  !macro customCheckAppRunning
    !insertmacro IS_POWERSHELL_AVAILABLE
    !insertmacro _CHECK_APP_RUNNING
    nsExec::Exec '"$SYSDIR\taskkill.exe" /F /IM aimval-engine.exe'
    Pop $0
    ReadRegStr $R6 SHELL_CONTEXT "${INSTALL_REGISTRY_KEY}" InstallLocation
    ${If} $R6 == ""
      StrCpy $R6 "$INSTDIR"
    ${EndIf}
    StrCpy $R7 "$INSTDIR.kept-files"
    !insertmacro aimKeep "$R6\resources\site" "aim-maps"
    !insertmacro aimKeep "$R6\resources\site" "aim-viewmodel"
    !insertmacro aimKeep "$R6\resources\native" "assets-local"
  !macroend

  ; update-banner-v1 (17 Dec 2026): an in-app update runs this setup silently (/S --updated), so for about a minute
  ; the game was gone with nothing on screen, and players clicking the shortcut got "Problem with Shortcut".
  ; Show a small window for the whole install; it closes when the files are in (customInstall) or setup ends.
  !macro customInit
    ${If} ${Silent}
    ${AndIf} ${isUpdated}
      Banner::show /set 76 "Updating openVaim to ${VERSION}..." "openVaim reopens by itself in about a minute. Please wait."
    ${EndIf}
    ; update-locked-files-v1 (18 Dec 2026): electron-builder only closes openVaim.exe; a game engine left running
    ; keeps resources\native locked and the old uninstaller fails ("Failed to uninstall old application files: 2").
    nsExec::Exec '"$SYSDIR\taskkill.exe" /F /IM aimval-engine.exe'
    Pop $0
  !macroend

  ; update-locked-files-v1: a player's update to 1.6.0 stopped with "Error launching installer" then "Failed to
  ; uninstall old application files ...: 2" (old uninstaller failed 5 times). Instead of quitting, close what is
  ; left of the old game and install over the old files; NSIS overwrites them.
  !macro aimOldUninstallFailed
    ${If} $R0 != 0
      DetailPrint "Old uninstaller failed (code $R0); installing over the old files."
      nsExec::Exec '"$SYSDIR\taskkill.exe" /F /IM aimval-engine.exe'
      Pop $0
      nsExec::Exec '"$SYSDIR\taskkill.exe" /F /T /IM "${APP_EXECUTABLE_FILENAME}"'
      Pop $0
      Sleep 1500
    ${EndIf}
    ClearErrors
  !macroend
  !macro customUnInstallCheck
    !insertmacro aimOldUninstallFailed
  !macroend
  !macro customUnInstallCheckCurrentUser
    !insertmacro aimOldUninstallFailed
  !macroend

  ; install-check-v1 (17 Dec 2026): some installs ended without the game exe and players only saw Windows'
  ; "Missing Shortcut" box (issues #40, #66; cause unknown, not antivirus). Check once the files are in and say
  ; so plainly. Silent in-app updates skip the box.
  !macro customInstall
    StrCpy $R7 "$INSTDIR.kept-files"
    StrCpy $R8 ""
    !insertmacro aimPutBack "$INSTDIR\resources\site" "aim-maps"
    !insertmacro aimPutBack "$INSTDIR\resources\site" "aim-viewmodel"
    !insertmacro aimPutBack "$INSTDIR\resources\native" "assets-local"
    RMDir "$R7"
    ${If} $R8 == "1"
      FileOpen $0 "$INSTDIR\resources\game-files-kept.txt" w
      FileWrite $0 "Checked once at the next start."
      FileClose $0
    ${EndIf}
    ClearErrors
    ${If} ${Silent}
    ${AndIf} ${isUpdated}
      Banner::destroy
    ${EndIf}
    ${IfNot} ${Silent}
      Sleep 2000
      StrCpy $R9 ""
      ${IfNot} ${FileExists} "$INSTDIR\${APP_EXECUTABLE_FILENAME}"
        StrCpy $R9 "${APP_EXECUTABLE_FILENAME}"
      ${EndIf}
      ${IfNot} ${FileExists} "$INSTDIR\resources\native\aimval-engine.exe"
        ${If} $R9 == ""
          StrCpy $R9 "aimval-engine.exe"
        ${Else}
          StrCpy $R9 "$R9 and aimval-engine.exe"
        ${EndIf}
      ${EndIf}
      ${If} $R9 != ""
        MessageBox MB_OK|MB_ICONEXCLAMATION "Setup could not finish: $R9 is missing from$\r$\n$INSTDIR$\r$\n$\r$\nPlease run this setup again. If it happens again, tell us on Discord or GitHub (open-aim issues)."
      ${EndIf}
    ${EndIf}
  !macroend

  !macro customPageAfterChangeDir
    ; electron-builder's directory-page hook adds the app subfolder. Silent
    ; updates already received an exact, validated /D path from the running app.
    !undef MUI_PAGE_CUSTOMFUNCTION_PRE
    !define MUI_PAGE_CUSTOMFUNCTION_PRE AimInstFilesPre
    Function AimInstFilesPre
      ${IfNot} ${Silent}
        Call instFilesPre
      ${EndIf}
    FunctionEnd
  !macroend
!endif

; Replaces the uninstall welcome page, before any files are removed.
; Silent upgrades never visit this page and always keep the profile.
!ifdef BUILD_UNINSTALLER
  !macro customUnInit
    ; The start file openVaim.exe is not running any more; the engine it started may be.
    nsExec::Exec '"$SYSDIR\taskkill.exe" /F /IM aimval-engine.exe'
    Pop $0
  !macroend

  Var aimRemoveData
  Var aimKeepRadio
  Var aimDeleteRadio

  !macro customUnWelcomePage
    UninstPage custom un.AimDataPage un.AimDataPageLeave

  Function un.AimDataPage
    ${If} ${isUpdated}
      Abort
    ${EndIf}
    ${If} ${Silent}
      Abort
    ${EndIf}
    !insertmacro MUI_HEADER_TEXT "Uninstall openVaim" "Choose what to do with your saved settings."
    nsDialogs::Create 1018
    Pop $0
    ${If} $0 == error
      Abort
    ${EndIf}
    ${NSD_CreateLabel} 0 0 100% 35u "openVaim will be removed from this computer. You can keep your settings for the next time you install it, or remove your local data too."
    Pop $0
    ${NSD_CreateRadioButton} 0 48u 100% 18u "Keep my settings and training data (recommended)"
    Pop $aimKeepRadio
    ${NSD_CreateRadioButton} 0 75u 100% 18u "Delete my settings and all local openVaim data"
    Pop $aimDeleteRadio
    ${If} $aimRemoveData == ${BST_CHECKED}
      ${NSD_Check} $aimDeleteRadio
    ${Else}
      ${NSD_Check} $aimKeepRadio
    ${EndIf}
    ${NSD_CreateLabel} 12u 101u 95% 36u "Deleting includes saved settings, scores, custom drills and local backups. Exported backups and your VALORANT files are not affected."
    Pop $0
    nsDialogs::Show
  FunctionEnd

  Function un.AimDataPageLeave
    ${NSD_GetState} $aimDeleteRadio $aimRemoveData
  FunctionEnd
  !macroend

  !macro customUnInstall
    ${IfNot} ${isUpdated}
    ${AndIfNot} ${Silent}
    ${AndIf} $aimRemoveData == ${BST_CHECKED}
      ; Player profiles belong to the current user, even for all-users installs.
      SetShellVarContext current
      RMDir /r "$APPDATA\AimTrainer"
      RMDir /r "$APPDATA\aim-trainer"
      RMDir /r "$APPDATA\AimTrainer-Backups"
      ${If} $installMode == "all"
        SetShellVarContext all
      ${EndIf}
    ${EndIf}
  !macroend
!endif
