!include "nsDialogs.nsh"
!include "LogicLib.nsh"

; Setup texts in the language Windows shows setup in: Spanish (3082 is the Spanish electron-builder bundles, and NSIS
; also picks it for es-CO, es-MX and the rest) or English for everyone else.
!macro aimText VAR SPANISH ENGLISH
  ${If} $LANGUAGE == 3082
    StrCpy ${VAR} "${SPANISH}"
  ${Else}
    StrCpy ${VAR} "${ENGLISH}"
  ${EndIf}
!macroend

!ifndef BUILD_UNINSTALLER
  ; update-banner-v1 (17 Dec 2026): an in-app update runs this setup silently (/S --updated), so for about a minute
  ; the game was gone with nothing on screen, and players clicking the shortcut got "Problem with Shortcut".
  ; Show a small window for the whole install; it closes when the files are in (customInstall) or setup ends.
  !macro customInit
    ${If} ${Silent}
    ${AndIf} ${isUpdated}
      !insertmacro aimText $0 "Actualizando openVaim a la versión ${VERSION}..." "Updating openVaim to ${VERSION}..."
      !insertmacro aimText $1 "openVaim se abrirá solo en un minuto aproximadamente. Espera, por favor." "openVaim reopens by itself in about a minute. Please wait."
      Banner::show /set 76 "$0" "$1"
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
          !insertmacro aimText $R9 "$R9 y aimval-engine.exe" "$R9 and aimval-engine.exe"
        ${EndIf}
      ${EndIf}
      ${If} $R9 != ""
        !insertmacro aimText $R9 "La instalación no pudo terminar. Falta $R9 en$\r$\n$INSTDIR$\r$\n$\r$\nEjecuta de nuevo este instalador. Si vuelve a pasar, avísanos en Discord o GitHub (issues de open-aim)." "Setup could not finish: $R9 is missing from$\r$\n$INSTDIR$\r$\n$\r$\nPlease run this setup again. If it happens again, tell us on Discord or GitHub (open-aim issues)."
        MessageBox MB_OK|MB_ICONEXCLAMATION "$R9"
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
    !insertmacro aimText $0 "Desinstalar openVaim" "Uninstall openVaim"
    !insertmacro aimText $1 "Elige qué hacer con tu configuración guardada." "Choose what to do with your saved settings."
    !insertmacro MUI_HEADER_TEXT "$0" "$1"
    nsDialogs::Create 1018
    Pop $0
    ${If} $0 == error
      Abort
    ${EndIf}
    !insertmacro aimText $1 "openVaim se quitará de este computador. Puedes conservar tu configuración para la próxima vez que lo instales o quitar también tus datos locales." "openVaim will be removed from this computer. You can keep your settings for the next time you install it, or remove your local data too."
    ${NSD_CreateLabel} 0 0 100% 35u "$1"
    Pop $0
    !insertmacro aimText $1 "Conservar mi configuración y mis datos de entrenamiento (recomendado)" "Keep my settings and training data (recommended)"
    ${NSD_CreateRadioButton} 0 48u 100% 18u "$1"
    Pop $aimKeepRadio
    !insertmacro aimText $1 "Eliminar mi configuración y todos los datos locales de openVaim" "Delete my settings and all local openVaim data"
    ${NSD_CreateRadioButton} 0 75u 100% 18u "$1"
    Pop $aimDeleteRadio
    ${If} $aimRemoveData == ${BST_CHECKED}
      ${NSD_Check} $aimDeleteRadio
    ${Else}
      ${NSD_Check} $aimKeepRadio
    ${EndIf}
    !insertmacro aimText $1 "Se eliminan la configuración, los puntajes, los ejercicios personalizados y las copias de seguridad locales. Las copias exportadas y tus archivos de VALORANT no se tocan." "Deleting includes saved settings, scores, custom drills and local backups. Exported backups and your VALORANT files are not affected."
    ${NSD_CreateLabel} 12u 101u 95% 36u "$1"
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
      ${If} $installMode == "all"
        SetShellVarContext all
      ${EndIf}
    ${EndIf}
  !macroend
!endif
