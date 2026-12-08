Unicode true
RequestExecutionLevel user
SetCompressor /SOLID lzma
SetCompressorDictSize 32

!include "MUI2.nsh"
!include "x64.nsh"

!ifndef APP_DIR
  !error "Pass /DAPP_DIR=<compiled app directory>."
!endif
!ifndef CRT_DIR
  !error "Pass /DCRT_DIR=<x64 Microsoft.VC145.CRT directory>."
!endif
!ifndef OUTPUT_FILE
  !error "Pass /DOUTPUT_FILE=<installer output path>."
!endif
!ifndef NOTICES_FILE
  !error "Pass /DNOTICES_FILE=<third-party notices path>."
!endif

!define PRODUCT_NAME "Torrent"
!define PRODUCT_VERSION "0.1.0"
!define PRODUCT_PUBLISHER "Torrent"
!define PRODUCT_EXE "TorrentClient.exe"

Name "${PRODUCT_NAME} ${PRODUCT_VERSION}"
Caption "${PRODUCT_NAME} ${PRODUCT_VERSION} Setup"
OutFile "${OUTPUT_FILE}"
InstallDir "$LOCALAPPDATA\Programs\Torrent"
ShowInstDetails show
ShowUninstDetails show

!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
!define MUI_PAGE_HEADER_TEXT "Third-party notices"
!define MUI_PAGE_HEADER_SUBTEXT "Open-source components included with Torrent"
!define MUI_LICENSEPAGE_TEXT_TOP "Notices and license terms for bundled third-party components:"
!define MUI_LICENSEPAGE_TEXT_BOTTOM "Click Next to continue."
!insertmacro MUI_PAGE_LICENSE "${NOTICES_FILE}"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\${PRODUCT_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "Launch Torrent"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "Torrent requires 64-bit Windows."
    Abort
  ${EndIf}
  IfFileExists "$WINDIR\Sysnative\icuuc.dll" icu_runtime_found
  MessageBox MB_ICONSTOP "This version requires the Windows ICU runtime (icuuc.dll), which is not present on this system."
  Abort
icu_runtime_found:
FunctionEnd

Section "Torrent" SEC_MAIN
  SetShellVarContext current
  SetOutPath "$INSTDIR"
  File "${APP_DIR}\TorrentClient.exe"
  File "${APP_DIR}\double-conversion.dll"
  File "${APP_DIR}\libcrypto-3-x64.dll"
  File "${APP_DIR}\libssl-3-x64.dll"
  File "${APP_DIR}\libz.dll"
  File "${APP_DIR}\md4c.dll"
  File "${APP_DIR}\pcre2-16.dll"
  File "${APP_DIR}\Qt6Core.dll"
  File "${APP_DIR}\Qt6Gui.dll"
  File "${APP_DIR}\Qt6Widgets.dll"
  File "${APP_DIR}\torrent-rasterbar.dll"
  File "${CRT_DIR}\concrt140.dll"
  File "${CRT_DIR}\msvcp140.dll"
  File "${CRT_DIR}\msvcp140_1.dll"
  File "${CRT_DIR}\msvcp140_2.dll"
  File "${CRT_DIR}\msvcp140_atomic_wait.dll"
  File "${CRT_DIR}\msvcp140_codecvt_ids.dll"
  File "${CRT_DIR}\vccorlib140.dll"
  File "${CRT_DIR}\vcruntime140.dll"
  File "${CRT_DIR}\vcruntime140_1.dll"
  File "${CRT_DIR}\vcruntime140_threads.dll"

  SetOutPath "$INSTDIR\platforms"
  File "${APP_DIR}\platforms\qwindows.dll"
  SetOutPath "$INSTDIR\licenses"
  File "${NOTICES_FILE}"

  CreateDirectory "$SMPROGRAMS\Torrent"
  CreateShortcut "$SMPROGRAMS\Torrent\Torrent.lnk" "$INSTDIR\${PRODUCT_EXE}"
  CreateShortcut "$SMPROGRAMS\Torrent\Uninstall Torrent.lnk" "$INSTDIR\Uninstall.exe"

  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TorrentClient" "DisplayName" "${PRODUCT_NAME}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TorrentClient" "DisplayVersion" "${PRODUCT_VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TorrentClient" "Publisher" "${PRODUCT_PUBLISHER}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TorrentClient" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TorrentClient" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TorrentClient" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TorrentClient" "NoRepair" 1
SectionEnd

Section "Uninstall"
  SetShellVarContext current
  Delete "$SMPROGRAMS\Torrent\Torrent.lnk"
  Delete "$SMPROGRAMS\Torrent\Uninstall Torrent.lnk"
  RMDir "$SMPROGRAMS\Torrent"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\TorrentClient"

  Delete "$INSTDIR\TorrentClient.exe"
  Delete "$INSTDIR\double-conversion.dll"
  Delete "$INSTDIR\libcrypto-3-x64.dll"
  Delete "$INSTDIR\libssl-3-x64.dll"
  Delete "$INSTDIR\libz.dll"
  Delete "$INSTDIR\md4c.dll"
  Delete "$INSTDIR\pcre2-16.dll"
  Delete "$INSTDIR\Qt6Core.dll"
  Delete "$INSTDIR\Qt6Gui.dll"
  Delete "$INSTDIR\Qt6Widgets.dll"
  Delete "$INSTDIR\torrent-rasterbar.dll"
  Delete "$INSTDIR\concrt140.dll"
  Delete "$INSTDIR\msvcp140.dll"
  Delete "$INSTDIR\msvcp140_1.dll"
  Delete "$INSTDIR\msvcp140_2.dll"
  Delete "$INSTDIR\msvcp140_atomic_wait.dll"
  Delete "$INSTDIR\msvcp140_codecvt_ids.dll"
  Delete "$INSTDIR\vccorlib140.dll"
  Delete "$INSTDIR\vcruntime140.dll"
  Delete "$INSTDIR\vcruntime140_1.dll"
  Delete "$INSTDIR\vcruntime140_threads.dll"
  Delete "$INSTDIR\platforms\qwindows.dll"
  Delete "$INSTDIR\licenses\THIRD_PARTY_NOTICES.txt"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR\platforms"
  RMDir "$INSTDIR\licenses"
  RMDir "$INSTDIR"
SectionEnd
