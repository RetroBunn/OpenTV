; OpenTV as SAPI 5 voices -- installer.
;
; Build it with:  makensis sapi5/installer.nsi
; from the top of the repository, after sh harness/build.sh has produced
; build/bin/tvsapi.dll and build/bin/tvsapi64.dll.
;
; Both word widths are installed, because SAPI voices are not shared between
; them: a 32-bit application can only load a 32-bit voice and a 64-bit one only
; a 64-bit voice, and each registers under its own view of the registry.  A
; machine with only the 64-bit voice installed shows nothing to the 32-bit
; readers, which is the usual way this goes wrong.
;
; Registration is the DLL's own: regsvr32 calls DllRegisterServer, which writes
; the class and one token per voice.  Uninstalling calls DllUnregisterServer,
; which takes out every token naming this server -- including one an older
; version wrote for a voice this one no longer has.

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "x64.nsh"

!define PRODUCT    "OpenTV"
!define PUBLISHER  "OpenTV"
!define VERSION    "1.1"
!define REGKEY     "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenTV"

Name "${PRODUCT} (SAPI 5 voices)"
OutFile "..\build\bin\OpenTV-SAPI5-Setup.exe"
Unicode true
RequestExecutionLevel admin          ; the voices live in HKEY_LOCAL_MACHINE
InstallDir "$PROGRAMFILES64\OpenTV"
InstallDirRegKey HKLM "${REGKEY}" "InstallLocation"
ShowInstDetails show
ShowUnInstDetails show

!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

; --- calling regsvr32, at both word widths -----------------------------------
;
; A 32-bit process reaching $SYSDIR is redirected to SysWOW64, so the 64-bit
; regsvr32 has to be run with redirection turned off, and the 32-bit one is
; named outright.  Getting this backwards registers one DLL twice and the other
; not at all -- which reports success and leaves half the voices missing.
;
; The same body serves registering and unregistering, and the installer and the
; uninstaller; only the /u and NSIS's required "un." prefix differ.  $0 and $1 come
; back as what regsvr32 said of the 64-bit voices and of the 32-bit ones, where
; anything but 0 is a failure.

!macro RegFunc NAME PREFIX FLAG
Function ${PREFIX}${NAME}
  StrCpy $0 0
  StrCpy $1 0
  ${If} ${RunningX64}
    ${DisableX64FSRedirection}
    ExecWait '"$SYSDIR\regsvr32.exe" /s ${FLAG}"$INSTDIR\tvsapi64.dll"' $0
    ${EnableX64FSRedirection}
    ExecWait '"$WINDIR\SysWOW64\regsvr32.exe" /s ${FLAG}"$INSTDIR\tvsapi.dll"' $1
  ${Else}
    ExecWait '"$SYSDIR\regsvr32.exe" /s ${FLAG}"$INSTDIR\tvsapi.dll"' $1
  ${EndIf}
FunctionEnd
!macroend

!insertmacro RegFunc RegisterBoth   ""    ""
!insertmacro RegFunc UnregisterBoth "un." "/u "

Section "OpenTV SAPI 5 voices" SecMain
  SectionIn RO
  SetOutPath "$INSTDIR"

  ; Installing over a registered copy needs nothing taken out first: a DLL that
  ; registers clears every token naming this server before it writes its own, so
  ; there is never a time with no voices in which something could go wrong.
  ;
  ; A SAPI application that is still speaking holds the DLL open and the file
  ; cannot be replaced while it does.  Say so plainly rather than registering a
  ; new token against an old binary.  One of the two may have been replaced by
  ; then, so each is registered again as it now is.
  ClearErrors
  SetOverwrite try
  File "/oname=tvsapi64.dll" "..\build\bin\tvsapi64.dll"
  File "/oname=tvsapi.dll"   "..\build\bin\tvsapi.dll"
  ${If} ${Errors}
    DetailPrint "Could not replace the voice files."
    ${If} ${FileExists} "$INSTDIR\tvsapi.dll"
      Call RegisterBoth
    ${EndIf}
    MessageBox MB_OK|MB_ICONSTOP "A program is using the OpenTV voices.$\n$\nClose anything that speaks -- a screen reader, a book reader, the Speech control panel -- and run this installer again.  Until then the voices that were there go on working." /SD IDOK
    Abort
  ${EndIf}

  SetOverwrite on
  ; Versions that spoke Japanese installed its 26 MB dictionary here.  Nothing
  ; reads it now, so an upgrade takes it out rather than leaving it behind.
  Delete "$INSTDIR\jadic.bin"
  File "/oname=LICENSE.txt" "..\LICENSE"
  File "/oname=NOTICE.txt"  "..\NOTICE"

  Call RegisterBoth
  DetailPrint "regsvr32: 64-bit voices $0, 32-bit voices $1"

  WriteRegStr HKLM "${REGKEY}" "DisplayName"     "${PRODUCT}"
  WriteRegStr HKLM "${REGKEY}" "DisplayVersion"  "${VERSION}"
  WriteRegStr HKLM "${REGKEY}" "Publisher"       "${PUBLISHER}"
  WriteRegStr HKLM "${REGKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${REGKEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegDWORD HKLM "${REGKEY}" "NoModify" 1
  WriteRegDWORD HKLM "${REGKEY}" "NoRepair" 1

  WriteUninstaller "$INSTDIR\uninstall.exe"

  ; regsvr32 is run silently, so nobody else is going to say so.
  ${If} $0 <> 0
    MessageBox MB_OK|MB_ICONEXCLAMATION "The 64-bit voices could not be registered (regsvr32 said $0), so 64-bit programs will not list them." /SD IDOK
  ${EndIf}
  ${If} $1 <> 0
    MessageBox MB_OK|MB_ICONEXCLAMATION "The 32-bit voices could not be registered (regsvr32 said $1), so 32-bit programs will not list them." /SD IDOK
  ${EndIf}
SectionEnd

Section "Uninstall"
  Call un.UnregisterBoth

  Delete /REBOOTOK "$INSTDIR\tvsapi64.dll"
  Delete /REBOOTOK "$INSTDIR\tvsapi.dll"
  ; left by a version that spoke Japanese, if this one was installed over it
  Delete "$INSTDIR\jadic.bin"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\NOTICE.txt"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"

  DeleteRegKey HKLM "${REGKEY}"
SectionEnd
