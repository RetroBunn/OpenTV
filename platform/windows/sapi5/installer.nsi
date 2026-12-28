; OpenTV as SAPI 5 voices -- installer.
;
; Build it with:  makensis platform/windows/sapi5/installer.nsi
; from the top of the repository, after sh harness/build.sh has produced
; build/bin/tvsapi.dll, build/bin/tvsapi64.dll and build/bin/OpenTVSettings.exe.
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
;
; Each language is a section, all checked to begin with, so the components page
; has a box for each and space unchecks one.  Every language is in both DLLs
; whichever are chosen: what the sections decide is which tokens are registered.
; Their codes go in Languages under HKLM\SOFTWARE\OpenTV, in the 64-bit view,
; where both DLLs read it (chosen_languages in tvsapi.c).  Running the installer
; again with another choice registers that one instead.
;
; OpenTV Settings is a 32-bit program that has its engine from tvsapi.dll, which
; is why it is beside it.  What it keeps is each person's own, under
; HKCU\SOFTWARE\OpenTV, and uninstalling leaves it: the person who uninstalls may
; not be the one whose voices and dictionary they are.

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "x64.nsh"

!define PRODUCT    "OpenTV"
!define PUBLISHER  "OpenTV"
!define VERSION    "1.1"
!define REGKEY     "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenTV"
!define SETTINGS   "SOFTWARE\OpenTV"

; The codes of the languages checked, each after a space.
Var Languages

Name "${PRODUCT} (SAPI 5 voices)"
OutFile "..\..\..\build\bin\OpenTV-SAPI5-Setup.exe"
Unicode true
RequestExecutionLevel admin          ; the voices live in HKEY_LOCAL_MACHINE
InstallDir "$PROGRAMFILES64\OpenTV"
InstallDirRegKey HKLM "${REGKEY}" "InstallLocation"
ShowInstDetails show
ShowUnInstDetails show

!define MUI_ABORTWARNING
!define MUI_COMPONENTSPAGE_NODESC
!define MUI_COMPONENTSPAGE_TEXT_TOP "Choose the languages whose voices to install.  Space checks or unchecks the one selected."
!define MUI_COMPONENTSPAGE_TEXT_COMPLIST "Languages:"
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE LanguagesLeave
!insertmacro MUI_PAGE_COMPONENTS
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

Section "-OpenTV SAPI 5 voices" SecMain
  SetOutPath "$INSTDIR"

  ; Installing over a registered copy needs nothing taken out first: a DLL that
  ; registers clears every token naming this server before it writes its own, so
  ; there is never a time with no voices in which something could go wrong.
  ;
  ; A SAPI application that is still speaking holds the DLL open and the file
  ; cannot be replaced while it does.  Say so plainly rather than registering a
  ; new token against an old binary.  One of the two may have been replaced by
  ; then, so each is registered again as it now is, in the languages chosen
  ; last time.
  ClearErrors
  SetOverwrite try
  File "/oname=tvsapi64.dll" "..\..\..\build\bin\tvsapi64.dll"
  File "/oname=tvsapi.dll"   "..\..\..\build\bin\tvsapi.dll"
  File "/oname=OpenTVSettings.exe" "..\..\..\build\bin\OpenTVSettings.exe"
  ${If} ${Errors}
    DetailPrint "Could not replace the voice files."
    ${If} ${FileExists} "$INSTDIR\tvsapi.dll"
      Call RegisterBoth
    ${EndIf}
    MessageBox MB_OK|MB_ICONSTOP "A program is using the OpenTV voices.$\n$\nClose OpenTV Settings and anything that speaks -- a screen reader, a book reader, the Speech control panel -- and run this installer again.  Until then the voices that were there go on working." /SD IDOK
    Abort
  ${EndIf}

  SetOverwrite on
  ; Versions that spoke Japanese installed its 26 MB dictionary here.  Nothing
  ; reads it now, so an upgrade takes it out rather than leaving it behind.
  Delete "$INSTDIR\jadic.bin"
  File "/oname=LICENSE.txt" "..\..\..\LICENSE"
  File "/oname=NOTICE.txt"  "..\..\..\NOTICE"

  ; for everyone who uses the computer, as the voices are
  SetShellVarContext all
  CreateShortCut "$SMPROGRAMS\OpenTV Settings.lnk" "$INSTDIR\OpenTVSettings.exe" "" "" 0 SW_SHOWNORMAL "" "Sample rate, custom voices and dictionary of the OpenTV voices"

  WriteRegStr HKLM "${REGKEY}" "DisplayName"     "${PRODUCT}"
  WriteRegStr HKLM "${REGKEY}" "DisplayVersion"  "${VERSION}"
  WriteRegStr HKLM "${REGKEY}" "Publisher"       "${PUBLISHER}"
  WriteRegStr HKLM "${REGKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${REGKEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegDWORD HKLM "${REGKEY}" "NoModify" 1
  WriteRegDWORD HKLM "${REGKEY}" "NoRepair" 1

  WriteUninstaller "$INSTDIR\uninstall.exe"
SectionEnd

; In the library's order.  A section runs only if it is checked.
Section "American English" SecEn
  StrCpy $Languages "$Languages en"
SectionEnd

Section "German" SecDe
  StrCpy $Languages "$Languages de"
SectionEnd

Section "French" SecFr
  StrCpy $Languages "$Languages fr"
SectionEnd

Section "Latin American Spanish" SecEs
  StrCpy $Languages "$Languages es"
SectionEnd

Section "Italian" SecIt
  StrCpy $Languages "$Languages it"
SectionEnd

Section "British English" SecEnGB
  StrCpy $Languages "$Languages en-GB"
SectionEnd

Section "Mandarin Chinese" SecZh
  StrCpy $Languages "$Languages zh"
SectionEnd

Section "-Register"
  StrCpy $Languages $Languages "" 1    ; the space before the first
  ${If} ${RunningX64}
    SetRegView 64
  ${EndIf}
  WriteRegStr HKLM "${SETTINGS}" "Languages" $Languages
  SetRegView default
  DetailPrint "Languages: $Languages"

  Call RegisterBoth
  DetailPrint "regsvr32: 64-bit voices $0, 32-bit voices $1"

  ; regsvr32 is run silently, so nobody else is going to say so.
  ${If} $0 <> 0
    MessageBox MB_OK|MB_ICONEXCLAMATION "The 64-bit voices could not be registered (regsvr32 said $0), so 64-bit programs will not list them." /SD IDOK
  ${EndIf}
  ${If} $1 <> 0
    MessageBox MB_OK|MB_ICONEXCLAMATION "The 32-bit voices could not be registered (regsvr32 said $1), so 32-bit programs will not list them." /SD IDOK
  ${EndIf}
SectionEnd

; With nothing checked there would be no voices, so the page is not left.
Function LanguagesLeave
  ${IfNot} ${SectionIsSelected} ${SecEn}
  ${AndIfNot} ${SectionIsSelected} ${SecDe}
  ${AndIfNot} ${SectionIsSelected} ${SecFr}
  ${AndIfNot} ${SectionIsSelected} ${SecEs}
  ${AndIfNot} ${SectionIsSelected} ${SecIt}
  ${AndIfNot} ${SectionIsSelected} ${SecEnGB}
  ${AndIfNot} ${SectionIsSelected} ${SecZh}
    MessageBox MB_OK|MB_ICONEXCLAMATION "Choose at least one language."
    Abort
  ${EndIf}
FunctionEnd

Section "Uninstall"
  Call un.UnregisterBoth

  Delete /REBOOTOK "$INSTDIR\tvsapi64.dll"
  Delete /REBOOTOK "$INSTDIR\tvsapi.dll"
  Delete /REBOOTOK "$INSTDIR\OpenTVSettings.exe"
  SetShellVarContext all
  Delete "$SMPROGRAMS\OpenTV Settings.lnk"
  ; left by a version that spoke Japanese, if this one was installed over it
  Delete "$INSTDIR\jadic.bin"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\NOTICE.txt"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"

  DeleteRegKey HKLM "${REGKEY}"
  ${If} ${RunningX64}
    SetRegView 64
  ${EndIf}
  DeleteRegKey HKLM "${SETTINGS}"
  SetRegView default
SectionEnd
