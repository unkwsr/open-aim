!include "nsDialogs.nsh"
!include "LogicLib.nsh"

!ifndef BUILD_UNINSTALLER
  ; keep-content-v1 (22 Dec 2026): the old uninstaller deletes the whole install folder, with every map and skin the
  ; player downloaded. Put those folders next to the install folder first and back afterwards; the game only downloads
  ; what is missing or changed. If setup is cut off in between, the next setup puts them back.
  Var /GLOBAL aimOldDir
  Var /GLOBAL aimKept

  !macro aimKeep FOLDER
    ${If} ${FileExists} "$aimOldDir\resources\${FOLDER}\*.*"
    ${AndIfNot} ${FileExists} "$aimKept\${FOLDER}\*.*"
      Rename "$aimOldDir\resources\${FOLDER}" "$aimKept\${FOLDER}"
    ${EndIf}
  !macroend
  !macro aimPutBack FOLDER
    ${If} ${FileExists} "$aimKept\${FOLDER}\*.*"
      ClearErrors
      ${IfNot} ${FileExists} "$INSTDIR\resources\${FOLDER}\*.*"
        Rename "$aimKept\${FOLDER}" "$INSTDIR\resources\${FOLDER}"
      ${EndIf}
      ; Another drive, or the folder exists: robocopy merges and keeps what setup just installed.
      ${If} ${FileExists} "$aimKept\${FOLDER}\*.*"
        nsExec::Exec '"$SYSDIR\robocopy.exe" "$aimKept\${FOLDER}" "$INSTDIR\resources\${FOLDER}" /E /MOVE /XC /XN /XO /R:2 /W:1'
        Pop $0
      ${EndIf}
    ${EndIf}
  !macroend
  !macro aimContentFolders DO
    !insertmacro ${DO} "native\assets-local"
    !insertmacro ${DO} "site\aim-maps"
    !insertmacro ${DO} "site\aim-viewmodel"
    !insertmacro ${DO} "site\media"
    !insertmacro ${DO} "base\aim-maps"
  !macroend
  ; electron-builder defines INSTALL_REGISTRY_KEY after this file is read, so the functions wait for customHeader.
  !macro customHeader
  Function aimKeepContent
    ReadRegStr $aimOldDir SHELL_CONTEXT "${INSTALL_REGISTRY_KEY}" InstallLocation
    ${If} $aimOldDir == ""
      StrCpy $aimOldDir $INSTDIR
    ${EndIf}
    StrCpy $aimKept "$aimOldDir-kept"
    ${If} ${FileExists} "$aimOldDir\resources\app.asar"
      nsExec::Exec '"$SYSDIR\taskkill.exe" /F /IM aimval-engine.exe'
      Pop $0
      CreateDirectory "$aimKept\native"
      CreateDirectory "$aimKept\site"
      CreateDirectory "$aimKept\base"
      !insertmacro aimContentFolders aimKeep
    ${EndIf}
    ClearErrors
  FunctionEnd
  Function aimRestoreContent
    CreateDirectory "$INSTDIR\resources\native"
    CreateDirectory "$INSTDIR\resources\site"
    CreateDirectory "$INSTDIR\resources\base"
    !insertmacro aimContentFolders aimPutBack
    ; Only empty folders go; anything that could not be moved stays for the next setup.
    RMDir "$aimKept\native"
    RMDir "$aimKept\site"
    RMDir "$aimKept\base"
    RMDir "$aimKept"
    ClearErrors
  FunctionEnd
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
    ; Silent setups have no pages; with pages this waits until the player pressed Install (AimInstFilesPre).
    ${If} ${Silent}
      Call aimKeepContent
    ${EndIf}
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
    Call aimRestoreContent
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
        Call aimKeepContent
      ${EndIf}
    FunctionEnd
  !macroend
!endif

; Replaces the uninstall welcome page, before any files are removed.
; Silent upgrades never visit this page and always keep the profile.
!ifdef BUILD_UNINSTALLER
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
      ; Electron profiles belong to the current user, even for all-users installs.
      SetShellVarContext current
      RMDir /r "$APPDATA\AimTrainer"
      RMDir /r "$APPDATA\aim-trainer"
      RMDir /r "$APPDATA\AimTrainer-Backups"
      ; coach-switch-v1: the downloaded AI coach. Its replays and statistics stay.
      RMDir /r "$APPDATA\VaimCoach\app"
      ${If} $installMode == "all"
        SetShellVarContext all
      ${EndIf}
    ${EndIf}
  !macroend
!endif
