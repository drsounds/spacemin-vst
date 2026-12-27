; Installs the plugin for all users, where DAWs look for it.
;
;   makensis -DVERSION=1.0.0 -DFILES=<folder with the plugins> -DOUTPUT=<installer.exe> SpaceminWeb.nsi
Unicode true
SetCompressor /SOLID lzma
!include "MUI2.nsh"
!include "x64.nsh"
!include "FileFunc.nsh"

!define NAME "Spacemin Web"
!define UNINSTALL "Software\Microsoft\Windows\CurrentVersion\Uninstall\SpaceminWeb"
!define BUNDLE "$COMMONFILES64\VST3\SpaceminWeb.vst3"
!define PROGRAM "${BUNDLE}\Contents\Resources\WebView\SpaceminWebView.exe"

Name "${NAME}"
OutFile "${OUTPUT}"
RequestExecutionLevel admin
InstallDir "$PROGRAMFILES64\Spacemin Web"
BrandingText "${NAME} ${VERSION}"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${NAME}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileDescription" "${NAME} installer"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "Copyright 2026 drsounds"

!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_NOAUTOCLOSE
!define MUI_COMPONENTSPAGE_NODESC
; The GPL is no agreement that has to be accepted before use, so the button only goes on.
!define MUI_PAGE_HEADER_SUBTEXT "${NAME} is free software."
!define MUI_LICENSEPAGE_TEXT_BOTTOM "You may use, share and change ${NAME} under this licence. You don't have to accept it to use the plugin."
!define MUI_LICENSEPAGE_BUTTON "$(^NextBtn)"
!insertmacro MUI_PAGE_LICENSE "${FILES}\LICENSE.txt"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TITLE "${NAME} is installed"
!define MUI_FINISHPAGE_TEXT "Let your DAW look for new plugins, load ${NAME} on an instrument track, and send that track's MIDI to the instrument you want to play."
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Swedish"

; A program that runs can't be replaced.
!macro WAIT_UNTIL_CLOSED
  ${Do}
    ${IfNot} ${FileExists} "${PROGRAM}"
      ${ExitDo}
    ${EndIf}
    ClearErrors
    FileOpen $0 "${PROGRAM}" a
    ${IfNot} ${Errors}
      FileClose $0
      ${ExitDo}
    ${EndIf}
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "${NAME} is open in a DAW. Close the DAW, wait a few seconds and try again." /SD IDCANCEL IDRETRY +2
    Abort
  ${Loop}
!macroend

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "${NAME} needs 64-bit Windows 10 or 11." /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

Function un.onInit
  SetRegView 64
FunctionEnd

Section "VST3 plugin (with the web app)"
  ; The CLAP plugin uses the web app in here too.
  SectionIn RO
  !insertmacro WAIT_UNTIL_CLOSED
  RMDir /r "${BUNDLE}"
  SetOutPath "${BUNDLE}"
  File /r "${FILES}\SpaceminWeb.vst3\*.*"

  SetOutPath "$INSTDIR"
  File "${FILES}\LICENSE.txt"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKLM "${UNINSTALL}" "DisplayName" "${NAME}"
  WriteRegStr HKLM "${UNINSTALL}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINSTALL}" "Publisher" "drsounds"
  WriteRegStr HKLM "${UNINSTALL}" "DisplayIcon" "$INSTDIR\Uninstall.exe"
  WriteRegStr HKLM "${UNINSTALL}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "${UNINSTALL}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKLM "${UNINSTALL}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINSTALL}" "NoRepair" 1
  ${GetSize} "${BUNDLE}" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0
  WriteRegDWORD HKLM "${UNINSTALL}" "EstimatedSize" "$0"
SectionEnd

Section "CLAP plugin"
  SetOutPath "$COMMONFILES64\CLAP"
  File "${FILES}\SpaceminWeb.clap"
SectionEnd

Section "Uninstall"
  !insertmacro WAIT_UNTIL_CLOSED
  SetOutPath "$TEMP"
  RMDir /r "${BUNDLE}"
  Delete "$COMMONFILES64\CLAP\SpaceminWeb.clap"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "${UNINSTALL}"
SectionEnd
