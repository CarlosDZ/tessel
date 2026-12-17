Unicode true
ManifestDPIAware true
RequestExecutionLevel user
SetCompressor /SOLID lzma

!include "MUI2.nsh"
!include "FileFunc.nsh"

!define UNINST "Software\Microsoft\Windows\CurrentVersion\Uninstall\Tessel"
!define CLASSES "Software\Classes"

Name "Tessel"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\Tessel"
InstallDirRegKey HKCU "${UNINST}" "InstallLocation"

VIProductVersion "${VERSION4}"
VIAddVersionKey /LANG=0 "ProductName" "Tessel"
VIAddVersionKey /LANG=0 "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=0 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=0 "FileDescription" "Tessel setup"
VIAddVersionKey /LANG=0 "CompanyName" "Tundra OS"
VIAddVersionKey /LANG=0 "LegalCopyright" "GPL-3.0-or-later"

!define MUI_ICON "tessel.ico"
!define MUI_UNICON "tessel.ico"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_BITMAP "header.bmp"
!define MUI_WELCOMEFINISHPAGE_BITMAP "side.bmp"
!define MUI_FINISHPAGE_RUN "$INSTDIR\tessel.exe"

!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Spanish"

LangString PROJECT ${LANG_ENGLISH} "Tessel project"
LangString PROJECT ${LANG_SPANISH} "Proyecto de Tessel"
LangString DRAWING ${LANG_ENGLISH} "toa drawing"
LangString DRAWING ${LANG_SPANISH} "Dibujo toa"

!macro TYPE EXT PROG DESC
	WriteRegStr HKCU "${CLASSES}\${EXT}" "" "${PROG}"
	WriteRegStr HKCU "${CLASSES}\${EXT}\OpenWithProgids" "${PROG}" ""
	WriteRegStr HKCU "${CLASSES}\${PROG}" "" "${DESC}"
	WriteRegStr HKCU "${CLASSES}\${PROG}\DefaultIcon" "" "$INSTDIR\tessel.exe,0"
	WriteRegStr HKCU "${CLASSES}\${PROG}\shell\open\command" "" '"$INSTDIR\tessel.exe" "%1"'
	WriteRegStr HKCU "${CLASSES}\Applications\tessel.exe\SupportedTypes" "${EXT}" ""
!macroend

!macro UNTYPE EXT PROG
	ReadRegStr $0 HKCU "${CLASSES}\${EXT}" ""
	StrCmp $0 "${PROG}" 0 +2
	DeleteRegValue HKCU "${CLASSES}\${EXT}" ""
	DeleteRegValue HKCU "${CLASSES}\${EXT}\OpenWithProgids" "${PROG}"
	DeleteRegKey /ifempty HKCU "${CLASSES}\${EXT}\OpenWithProgids"
	DeleteRegKey /ifempty HKCU "${CLASSES}\${EXT}"
	DeleteRegKey HKCU "${CLASSES}\${PROG}"
!macroend

Section
	SetOutPath "$INSTDIR"
	File "${STAGE}\tessel.exe"
	File "${STAGE}\LICENSE.txt"
	SetOutPath "$INSTDIR\licenses"
	File "${STAGE}\licenses\*.txt"
	SetOutPath "$INSTDIR"
	WriteUninstaller "$INSTDIR\uninstall.exe"
	CreateShortcut "$SMPROGRAMS\Tessel.lnk" "$INSTDIR\tessel.exe"

	!insertmacro TYPE ".toap" "Tessel.toap" "$(PROJECT)"
	!insertmacro TYPE ".toa" "Tessel.toa" "$(DRAWING)"

	WriteRegStr HKCU "${UNINST}" "DisplayName" "Tessel"
	WriteRegStr HKCU "${UNINST}" "DisplayVersion" "${VERSION}"
	WriteRegStr HKCU "${UNINST}" "Publisher" "Tundra OS"
	WriteRegStr HKCU "${UNINST}" "DisplayIcon" "$INSTDIR\tessel.exe"
	WriteRegStr HKCU "${UNINST}" "InstallLocation" "$INSTDIR"
	WriteRegStr HKCU "${UNINST}" "UninstallString" '"$INSTDIR\uninstall.exe"'
	WriteRegStr HKCU "${UNINST}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
	WriteRegDWORD HKCU "${UNINST}" "NoModify" 1
	WriteRegDWORD HKCU "${UNINST}" "NoRepair" 1
	${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
	WriteRegDWORD HKCU "${UNINST}" "EstimatedSize" $0

	System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd

Section "Uninstall"
	Delete "$INSTDIR\tessel.exe"
	Delete "$INSTDIR\LICENSE.txt"
	Delete "$INSTDIR\licenses\*.txt"
	RMDir "$INSTDIR\licenses"
	Delete "$INSTDIR\uninstall.exe"
	RMDir "$INSTDIR"
	Delete "$SMPROGRAMS\Tessel.lnk"

	!insertmacro UNTYPE ".toap" "Tessel.toap"
	!insertmacro UNTYPE ".toa" "Tessel.toa"
	DeleteRegKey HKCU "${CLASSES}\Applications\tessel.exe"
	DeleteRegKey HKCU "${UNINST}"

	System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd

