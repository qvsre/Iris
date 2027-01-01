Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
Name "Iris"
OutFile "IrisSetup.exe"
RequestExecutionLevel user
InstallDir "$LOCALAPPDATA\Programs\Dolores\Iris"
SetCompressor /SOLID lzma
!define MUI_ICON "Iris.ico"
!define MUI_UNICON "Iris.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\Iris.exe"
!define MUI_FINISHPAGE_TEXT "Iris is installed. Open it from the Start menu. This build is unsigned."
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Dolores.Iris"
Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "Iris requires 64-bit Windows."
    Abort
  ${EndIf}
  MessageBox MB_OKCANCEL|MB_ICONINFORMATION "Install Iris 0.3 for your Windows account? Close any running copy of Iris first." /SD IDOK IDOK +2
  Abort
FunctionEnd
Section
  SetShellVarContext current
  SetOutPath "$INSTDIR"
  File "Iris.exe"
  File "LICENSE"
  File "THIRD_PARTY_NOTICES.md"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\Iris.lnk" "$INSTDIR\Iris.exe"
  WriteRegStr HKCU "${KEY}" "DisplayName" "Iris"
  WriteRegStr HKCU "${KEY}" "DisplayVersion" "0.3.0"
  WriteRegStr HKCU "${KEY}" "Publisher" "Dolores"
  WriteRegStr HKCU "${KEY}" "DisplayIcon" "$INSTDIR\Iris.exe"
  WriteRegStr HKCU "${KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${KEY}" "NoRepair" 1
SectionEnd
Section "Uninstall"
  SetShellVarContext current
  Delete "$INSTDIR\Iris.exe"
  IfFileExists "$INSTDIR\Iris.exe" 0 +3
  MessageBox MB_ICONSTOP "Close Iris and retry uninstall."
  Abort
  Delete "$SMPROGRAMS\Iris.lnk"
  DeleteRegKey HKCU "${KEY}"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\THIRD_PARTY_NOTICES.md"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
