; The Windows installer. Build the plugin and install it into a folder first, then:
;   makensis /DVERSION=0.1.0 /DSTAGE=<that folder> /DOUTPUT=<file.exe> spacemin.nsi

Unicode true
!include "MUI2.nsh"
!include "x64.nsh"

!define NAME "Spacemin"
!define UNINSTALL "Software\Microsoft\Windows\CurrentVersion\Uninstall\${NAME}"

Name "${NAME} ${VERSION}"
OutFile "${OUTPUT}"
InstallDir "$PROGRAMFILES64\${NAME}"
InstallDirRegKey HKLM "Software\${NAME}" "Folder"
RequestExecutionLevel admin
SetCompressor /SOLID lzma

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${NAME}"
VIAddVersionKey "FileDescription" "${NAME} installer"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "Copyright 2026 drsounds"

!define MUI_ICON "..\resources\Spacemin.ico"
!define MUI_UNICON "..\resources\Spacemin.ico"
!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
; The GPL is no agreement that has to be accepted before use, so the button only goes on.
!define MUI_PAGE_HEADER_SUBTEXT "${NAME} is free software."
!define MUI_LICENSEPAGE_TEXT_BOTTOM "You may use, share and change ${NAME} under this licence. You don't have to accept it to use the plugin."
!define MUI_LICENSEPAGE_BUTTON "$(^NextBtn)"
!insertmacro MUI_PAGE_LICENSE "${STAGE}\LICENSE.txt"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Section "VST 3 plugin" SecVst3
  ; An older version may have had other files.
  RMDir /r "$COMMONFILES64\VST3\Spacemin.vst3"
  SetOutPath "$COMMONFILES64\VST3\Spacemin.vst3"
  File /r "${STAGE}\Spacemin.vst3\*"
SectionEnd

Section "CLAP plugin" SecClap
  SetOutPath "$COMMONFILES64\CLAP"
  File "${STAGE}\Spacemin.clap"
SectionEnd

Section "App" SecApp
  SetOutPath "$INSTDIR"
  File "${STAGE}\Spacemin.exe"
  CreateShortCut "$SMPROGRAMS\Spacemin.lnk" "$INSTDIR\Spacemin.exe"
SectionEnd

Section "-Uninstaller"
  SetOutPath "$INSTDIR"
  File "${STAGE}\README.txt"
  File "${STAGE}\LICENSE.txt"
  SetOutPath "$INSTDIR\licenses"
  File "${STAGE}\licenses\*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKLM "Software\${NAME}" "Folder" "$INSTDIR"
  WriteRegStr HKLM "${UNINSTALL}" "DisplayName" "${NAME}"
  WriteRegStr HKLM "${UNINSTALL}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINSTALL}" "Publisher" "drsounds"
  WriteRegStr HKLM "${UNINSTALL}" "DisplayIcon" "$INSTDIR\Uninstall.exe"
  WriteRegStr HKLM "${UNINSTALL}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "${UNINSTALL}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKLM "${UNINSTALL}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINSTALL}" "NoRepair" 1
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecVst3} "For Ableton Live, Cubase, FL Studio, Reaper, Studio One and other hosts."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecClap} "For Bitwig Studio, FL Studio, Reaper and other hosts."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecApp} "Plays without a DAW, or into one through a virtual MIDI port."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "Spacemin needs 64-bit Windows." /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
  SetShellVarContext all
FunctionEnd

Function un.onInit
  SetRegView 64
  SetShellVarContext all
FunctionEnd

Section "Uninstall"
  RMDir /r "$COMMONFILES64\VST3\Spacemin.vst3"
  Delete "$COMMONFILES64\CLAP\Spacemin.clap"
  Delete "$SMPROGRAMS\Spacemin.lnk"
  Delete "$INSTDIR\Spacemin.exe"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\licenses\*.txt"
  RMDir "$INSTDIR\licenses"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "${UNINSTALL}"
  DeleteRegKey HKLM "Software\${NAME}"
SectionEnd
