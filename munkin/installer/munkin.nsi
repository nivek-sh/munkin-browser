; Copyright 2026 The Munkin Authors
; You can use, redistribute, and/or modify this source code under
; the terms of the GPL-3.0 license that can be found in the LICENSE file.
;
; Munkin's installer: a single window with a single button. It carries setup.exe
; and the packed browser, which do the work, and only shows how they are doing.
; "munkin package" compiles it with these defines:
;   VERSION, SIZE_MB, SETUP_EXE, ARCHIVE, ICON_FILE, OUTPUT_FILE
;
; With /S it shows nothing, doesn't open the browser and returns the result of
; setup.exe. /NODESKTOP leaves out the shortcut on the desktop.

; The only section is for /S.
!pragma warning disable 8000

Unicode true
ManifestDPIAware true
ManifestSupportedOS all
XPStyle on
RequestExecutionLevel user
SetCompressor zlib

!include "FileFunc.nsh"
!include "LogicLib.nsh"
!include "nsDialogs.nsh"
!include "WinMessages.nsh"
!include "WinVer.nsh"
!include "x64.nsh"

Name "Munkin"
Caption "Instalar Munkin"
BrandingText " "
OutFile "${OUTPUT_FILE}"
Icon "${ICON_FILE}"
SetFont "Segoe UI" 9

VIProductVersion "${VERSION}"
VIAddVersionKey "ProductName" "Munkin"
VIAddVersionKey "CompanyName" "The Munkin Authors"
VIAddVersionKey "FileDescription" "Instalador de Munkin"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "The Munkin, Helium and Chromium Authors"

!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Munkin"
!define BROWSER "$LOCALAPPDATA\Munkin\Application\chrome.exe"

; Controls of the window that NSIS makes: next, cancel, back, the branding text,
; two lines and the area where the pages go.
!define ID_NEXT 1
!define ID_CANCEL 2
!define ID_BACK 3
!define ID_NOTE 1028
!define ID_LINE_TOP 1036
!define ID_LINE 1035
!define ID_LINE_NOTE 1256
!define ID_PAGE 1018

; In units of 1/96 inch
!define WIDTH 470
!define HEIGHT 214
!define FOOTER 54

!ifndef PBS_MARQUEE
!define PBS_MARQUEE 0x08
!endif
!ifndef PBM_SETMARQUEE
!define PBM_SETMARQUEE 0x040A
!endif
!ifndef PBS_SMOOTH
!define PBS_SMOOTH 0x01
!endif
!ifndef PBM_SETBARCOLOR
!define PBM_SETBARCOLOR 0x0409
!endif
!ifndef PBM_SETBKCOLOR
!define PBM_SETBKCOLOR 0x2001
!endif
!define WM_NOTIFY_OUTER_NEXT 0x408

; What the window is showing
!define OFFERING 0
!define INSTALLING 1
!define DONE 2

Var Dpi
Var State
Var Shortcut
Var Installed
Var Process
Var ExitCode
Var Problem

Var Next
Var Note
Var Title
Var Text
Var Check
Var Progress
Var TitleFont

Page custom ShowPage LeavePage

; Puts a control in its place, from units of 1/96 inch. It uses $R0 to $R3, which
; nothing else does.
!macro Place HANDLE X Y W H
  IntOp $R0 ${X} * $Dpi
  IntOp $R0 $R0 / 96
  IntOp $R1 ${Y} * $Dpi
  IntOp $R1 $R1 / 96
  IntOp $R2 ${W} * $Dpi
  IntOp $R2 $R2 / 96
  IntOp $R3 ${H} * $Dpi
  IntOp $R3 $R3 / 96
  System::Call 'user32::MoveWindow(p ${HANDLE}, i R0, i R1, i R2, i R3, i 1)'
!macroend
!define Place '!insertmacro Place'

Function .onInit
  ${IfNot} ${AtLeastWin10}
    MessageBox MB_OK|MB_ICONSTOP "Munkin necesita Windows 10 o posterior." /SD IDOK
    SetErrorLevel 9
    Quit
  ${EndIf}
  ${IfNot} ${IsNativeAMD64}
    MessageBox MB_OK|MB_ICONSTOP "Este instalador es para equipos x64." /SD IDOK
    SetErrorLevel 54
    Quit
  ${EndIf}

  StrCpy $State ${OFFERING}
  StrCpy $Shortcut ${BST_CHECKED}
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/NODESKTOP" $1
  ${IfNot} ${Errors}
    StrCpy $Shortcut ${BST_UNCHECKED}
  ${EndIf}
  ReadRegStr $Installed HKCU "${UNINSTALL_KEY}" "DisplayVersion"
FunctionEnd

Function .onGUIInit
  System::Call 'user32::GetDpiForWindow(p $HWNDPARENT) i .s'
  Pop $Dpi
  ${If} $Dpi = 0
    StrCpy $Dpi 96
  ${EndIf}

  ; The size is that of the content, so the title bar is added to it.
  IntOp $0 ${WIDTH} * $Dpi
  IntOp $0 $0 / 96
  IntOp $1 ${HEIGHT} * $Dpi
  IntOp $1 $1 / 96
  System::Call '*(i 0, i 0, i r0, i r1) p .r2'
  System::Call 'user32::GetWindowLong(p $HWNDPARENT, i -16) i .r3'
  System::Call 'user32::GetWindowLong(p $HWNDPARENT, i -20) i .r4'
  System::Call 'user32::AdjustWindowRectExForDpi(p r2, i r3, i 0, i r4, i $Dpi)'
  System::Call '*$2(i .r5, i .r6, i .r7, i .r8)'
  System::Free $2
  IntOp $7 $7 - $5
  IntOp $8 $8 - $6
  System::Call 'user32::GetSystemMetricsForDpi(i 0, i $Dpi) i .r3'
  System::Call 'user32::GetSystemMetricsForDpi(i 1, i $Dpi) i .r4'
  IntOp $3 $3 - $7
  IntOp $3 $3 / 2
  IntOp $4 $4 - $8
  IntOp $4 $4 / 2
  System::Call 'user32::SetWindowPos(p $HWNDPARENT, p 0, i r3, i r4, i r7, i r8, i 0x4)'

  IntOp $1 ${HEIGHT} - ${FOOTER}
  GetDlgItem $0 $HWNDPARENT ${ID_PAGE}
  ${Place} $0 0 0 ${WIDTH} $1

  !macro HideOuter ID
    GetDlgItem $0 $HWNDPARENT ${ID}
    ShowWindow $0 ${SW_HIDE}
  !macroend
  !insertmacro HideOuter ${ID_BACK}
  !insertmacro HideOuter ${ID_CANCEL}
  !insertmacro HideOuter ${ID_LINE}
  !insertmacro HideOuter ${ID_LINE_TOP}
  !insertmacro HideOuter ${ID_LINE_NOTE}
  !insertmacro HideOuter ${ID_NOTE}

  ; The footer: a strip under everything else in it, and its text
  !macro CreateOuter VAR STYLE
    System::Call 'user32::CreateWindowEx(i 0, t "STATIC", t "", i ${STYLE}, \
        i 0, i 0, i 0, i 0, p $HWNDPARENT, p 0, p 0, p 0) p .s'
    Pop ${VAR}
  !macroend
  !insertmacro CreateOuter $0 0x54000000 ; WS_CHILD, WS_VISIBLE, WS_CLIPSIBLINGS
  SetCtlColors $0 "" 0xF3F3F3
  ${Place} $0 0 $1 ${WIDTH} ${FOOTER}
  !insertmacro CreateOuter $Note 0x54000000
  SetCtlColors $Note 0x666666 0xF3F3F3
  SendMessage $HWNDPARENT ${WM_GETFONT} 0 0 $2
  SendMessage $Note ${WM_SETFONT} $2 1
  IntOp $2 $1 + 18
  ${Place} $Note 26 $2 290 20
  ; HWND_BOTTOM, without moving it or changing its size
  System::Call 'user32::SetWindowPos(p $0, p 1, i 0, i 0, i 0, i 0, i 0x13)'

  IntOp $2 $1 + 12
  GetDlgItem $Next $HWNDPARENT ${ID_NEXT}
  ${Place} $Next 336 $2 116 30
FunctionEnd

Function ShowPage
  nsDialogs::Create ${ID_PAGE}
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  SetCtlColors $0 "" 0xFFFFFF

  CreateFont $TitleFont "Segoe UI Semibold" 14 400

  ; The icon that this file already carries, brought down from a bigger one
  ${NSD_CreateIcon} 0 0 0 0 ""
  Pop $1
  SetCtlColors $1 "" 0xFFFFFF
  IntOp $2 56 * $Dpi
  IntOp $2 $2 / 96
  System::Call 'kernel32::GetModuleHandle(p 0) p .r3'
  System::Call 'comctl32::LoadIconWithScaleDown(p r3, p 103, i r2, i r2, *p .r4)'
  SendMessage $1 ${STM_SETIMAGE} ${IMAGE_ICON} $4
  ${Place} $1 26 26 56 56

  ${NSD_CreateLabel} 0 0 0 0 ""
  Pop $Title
  SetCtlColors $Title 0x1B1B1B 0xFFFFFF
  SendMessage $Title ${WM_SETFONT} $TitleFont 1
  ${Place} $Title 100 22 344 28

  ${NSD_CreateLabel} 0 0 0 0 ""
  Pop $Text
  SetCtlColors $Text 0x555555 0xFFFFFF
  ${Place} $Text 100 52 344 52

  ${NSD_CreateCheckbox} 0 0 0 0 "Acceso directo en el escritorio"
  Pop $Check
  SetCtlColors $Check 0x1B1B1B 0xFFFFFF
  ${NSD_SetState} $Check $Shortcut
  ${Place} $Check 100 100 344 22

  nsDialogs::CreateControl "msctls_progress32" ${WS_CHILD}|${PBS_MARQUEE}|${PBS_SMOOTH} 0 0 0 0 0 ""
  Pop $Progress
  ; Without the theme of Windows, which only draws it green, it takes a color.
  System::Call 'uxtheme::SetWindowTheme(p $Progress, w " ", w " ")'
  System::Call 'user32::SetWindowLong(p $Progress, i -20, i 0)'
  SendMessage $Progress ${PBM_SETBARCOLOR} 0 0xB54B5B ; BGR
  SendMessage $Progress ${PBM_SETBKCOLOR} 0 0xE4E4E4
  ${Place} $Progress 100 106 344 4

  Call Offer
  ${NSD_SetFocus} $Next
  nsDialogs::Show
FunctionEnd

Function Offer
  StrCpy $State ${OFFERING}
  ShowWindow $Progress ${SW_HIDE}
  ShowWindow $Next ${SW_SHOW}
  EnableWindow $Next 1
  ${NSD_SetText} $Note "Ocupa unos ${SIZE_MB} MB"
  ${If} $Installed == ""
    ${NSD_SetText} $Title "Munkin"
    ${NSD_SetText} $Text "Se instala solo para ti. No pide permiso de administrador."
    ${NSD_SetText} $Next "Instalar"
    ShowWindow $Check ${SW_SHOW}
  ${Else}
    ; The shortcuts stay as they were left.
    ShowWindow $Check ${SW_HIDE}
    ${NSD_SetText} $Title "Ya tienes Munkin"
    ${If} $Installed == "${VERSION}"
      ${NSD_SetText} $Text "Puedes instalarlo de nuevo si algo falla. Tus datos se quedan como están."
      ${NSD_SetText} $Next "Reinstalar"
    ${Else}
      ${NSD_SetText} $Text "Se cambiará la versión $Installed por la ${VERSION}. Tus datos se quedan como están."
      ${NSD_SetText} $Next "Actualizar"
    ${EndIf}
  ${EndIf}
FunctionEnd

Function LeavePage
  ${If} $State = ${OFFERING}
    ${NSD_GetState} $Check $Shortcut
    StrCpy $State ${INSTALLING}
    StrCpy $Process 0
    EnableWindow $Next 0
    ShowWindow $Next ${SW_HIDE}
    ShowWindow $Check ${SW_HIDE}
    ${NSD_SetText} $Title "Instalando Munkin"
    ${NSD_SetText} $Text "Copiando archivos…"
    ${NSD_SetText} $Note "Se abrirá al terminar"
    ShowWindow $Progress ${SW_SHOW}
    SendMessage $Progress ${PBM_SETMARQUEE} 1 0
    ${NSD_CreateTimer} Watch 200
  ${EndIf}
  ${If} $State <> ${DONE}
    Abort
  ${EndIf}
FunctionEnd

; Closing the window halfway would leave setup.exe working on its own.
Function .onUserAbort
  ${If} $State = ${INSTALLING}
    Abort
  ${EndIf}
FunctionEnd

; Leaves the files in a folder of their own, which NSIS removes at the end, and
; the command that uses them in $0
Function Extract
  InitPluginsDir
  SetOutPath "$PLUGINSDIR"
  SetCompress off
  File "/oname=$PLUGINSDIR\setup.exe" "${SETUP_EXE}"
  File "/oname=$PLUGINSDIR\munkin.7z" "${ARCHIVE}"
  SetCompress auto
  ; The working folder can't be removed while it is in use.
  SetOutPath "$TEMP"

  StrCpy $1 "false"
  ${If} $Shortcut <> ${BST_CHECKED}
    StrCpy $1 "true"
  ${EndIf}
  FileOpen $0 "$PLUGINSDIR\options.json" w
  FileWrite $0 '{"distribution":{"do_not_create_desktop_shortcut":$1,\
      "do_not_create_quick_launch_shortcut":true,\
      "do_not_create_taskbar_shortcut":true}}'
  FileClose $0

  StrCpy $0 '"$PLUGINSDIR\setup.exe" --install-archive="$PLUGINSDIR\munkin.7z" \
--installerdata="$PLUGINSDIR\options.json" --do-not-launch-chrome'
FunctionEnd

Function Watch
  ${If} $Process = 0
    Call Extract
    System::Call '*(i 68, p 0, p 0, p 0, i 0, i 0, i 0, i 0, i 0, i 0, i 0, i 0, \
        &i2 0, &i2 0, p 0, p 0, p 0, p 0) p .r1'
    System::Call '*(p 0, p 0, i 0, i 0) p .r2'
    System::Call 'kernel32::CreateProcess(p 0, t r0, p 0, p 0, i 0, i 0x08000000, \
        p 0, p 0, p r1, p r2) i .r3'
    System::Call '*$2(p .r4, p .r5)'
    System::Free $1
    System::Free $2
    ${If} $3 = 0
      StrCpy $ExitCode 12 ; UNCOMPRESSION_FAILED
      Call Finish
      Return
    ${EndIf}
    System::Call 'kernel32::CloseHandle(p r5)'
    StrCpy $Process $4
    Return
  ${EndIf}

  System::Call 'kernel32::WaitForSingleObject(p $Process, i 0) i .r0'
  ${If} $0 = 0
    System::Call 'kernel32::GetExitCodeProcess(p $Process, *i .s) i .r0'
    Pop $ExitCode
    System::Call 'kernel32::CloseHandle(p $Process)'
    Call Finish
  ${EndIf}
FunctionEnd

; Turns the result of setup.exe, InstallStatus in util_constants.h, into what to
; tell. $Problem is empty if it went well.
Function Explain
  StrCpy $Problem ""
  ${Switch} $ExitCode
    ${Case} 0
    ${Case} 1
    ${Case} 2
    ${Case} 3
    ${Case} 30
      ${Break}
    ${Case} 4
      StrCpy $Problem "Ya tienes una versión más nueva."
      ${Break}
    ${Case} 9
      StrCpy $Problem "Munkin necesita Windows 10 o posterior."
      ${Break}
    ${Case} 11
    ${Case} 12
    ${Case} 57
      StrCpy $Problem "No se pudieron abrir los archivos. Mira que quede sitio en el disco."
      ${Break}
    ${Case} 31
      StrCpy $Problem "Munkin está abierto. Ciérralo y prueba de nuevo."
      ${Break}
    ${Case} 60
      StrCpy $Problem "Ya hay otra instalación de Munkin en marcha. Espera a que termine."
      ${Break}
    ${Default}
      StrCpy $Problem "Algo ha fallado (código $ExitCode). Puedes probar de nuevo."
  ${EndSwitch}
FunctionEnd

; The browser takes it the first time that it opens, instead of the language of
; Windows, so that it speaks as this window. It can be changed in its settings.
!macro SpeakSpanish
  WriteRegStr HKCU "Software\Munkin" "lang" "es"
!macroend

Function Finish
  ${NSD_KillTimer} Watch
  Call Explain
  ShowWindow $Progress ${SW_HIDE}
  ${If} $Problem == ""
    StrCpy $State ${DONE}
    !insertmacro SpeakSpanish
    ${If} $ExitCode = 30
      ; It was open, so it takes the new version the next time.
      MessageBox MB_OK|MB_ICONINFORMATION "Munkin ya está actualizado. Ciérralo y ábrelo para usar la versión nueva."
    ${Else}
      Exec '"${BROWSER}"'
    ${EndIf}
    SendMessage $HWNDPARENT ${WM_NOTIFY_OUTER_NEXT} 1 0
    Return
  ${EndIf}

  StrCpy $State ${OFFERING}
  ${NSD_SetText} $Title "No se ha podido instalar"
  ${NSD_SetText} $Text $Problem
  ${NSD_SetText} $Note ""
  ${NSD_SetText} $Next "Probar de nuevo"
  ShowWindow $Next ${SW_SHOW}
  EnableWindow $Next 1
  ${NSD_SetFocus} $Next
FunctionEnd

; Only with /S, since the window doesn't have a page for it
Section
  ${If} ${Silent}
    Call Extract
    ClearErrors
    ExecWait $0 $ExitCode
    ${If} ${Errors}
      StrCpy $ExitCode 12 ; UNCOMPRESSION_FAILED
    ${EndIf}
    Call Explain
    ${If} $Problem == ""
      StrCpy $ExitCode 0
      !insertmacro SpeakSpanish
    ${EndIf}
    SetErrorLevel $ExitCode
  ${EndIf}
SectionEnd
