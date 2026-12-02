Unicode true
!include "MUI2.nsh"
!include "x64.nsh"

Name "Vocal Contour"
OutFile "VocalContour-Setup.exe"
RequestExecutionLevel admin
InstallDir "$COMMONFILES64\VST3\Vocal Contour.vst3"
BrandingText "Vocal Contour 1.0.0"

!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "dist\NOTICE.txt"
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TEXT "Vocal Contour is installed.$\r$\n$\r$\nIn FL Studio: Options > Manage plugins > Find installed plugins (or Start scan), then add Vocal Contour to a mixer insert."
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Section "Install"
  ${IfNot} ${RunningX64}
    MessageBox MB_OK|MB_ICONSTOP "Vocal Contour needs 64-bit Windows."
    Abort
  ${EndIf}
  SetRegView 64
  SetOutPath "$COMMONFILES64\VST3\Vocal Contour.vst3\Contents\x86_64-win"
  File "/oname=Vocal Contour.vst3" "dist\VocalContour.dll"
  SetOutPath "$COMMONFILES64\VST3\Vocal Contour.vst3"
  File "dist\NOTICE.txt"
  WriteUninstaller "$COMMONFILES64\VST3\Vocal Contour.vst3\Uninstall Vocal Contour.exe"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\VocalContour" "DisplayName" "Vocal Contour"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\VocalContour" "DisplayVersion" "1.0.0"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\VocalContour" "UninstallString" '"$COMMONFILES64\VST3\Vocal Contour.vst3\Uninstall Vocal Contour.exe"'
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\VocalContour" "NoModify" 1
SectionEnd

Section "Uninstall"
  SetRegView 64
  RMDir /r "$COMMONFILES64\VST3\Vocal Contour.vst3"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\VocalContour"
SectionEnd
