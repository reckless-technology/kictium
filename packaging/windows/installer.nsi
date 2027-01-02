; This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
;
; Copyright Reckless Technology.
;
; This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
; License as published by the Free Software Foundation, version 3 of the License.
;
; This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
; warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
; details.
;
; You should have received a copy of the GNU General Public License along with this program.  If not, see
; <https://www.gnu.org/licenses/>.
;
; SPDX-License-Identifier: GPL-3.0-only
;
; The Windows installer of Kictium (#1202).  It packs one folder, which stage.py has made complete, and lives beside an
; installed KiCad: its own folder, registry keys and program ids, never the default of a file type, no environment
; variable.  The uninstaller removes the files installed, never the folder wholesale.
;
;   makensis -DVERSION=<version> -DFILES=<installer_files.py's output> -DLICENSE=<its license page>
;       -DOUTFILE=<installer> installer.nsi
;
; Command line of the installer: /S silent, /CurrentUser (the default) or /AllUsers (needs an administrator),
; /D=<folder> (last, unquoted).  Of the uninstaller: /S, and /AllUsers.

Unicode true
ManifestDPIAware true
; Not solid: NSIS keeps the offsets in its data block in an int and holds a solid block unpacked while it builds, so a
; solid installer fails beyond 2 GB unpacked, and the stock libraries alone are more.  File by file the limit is 2 GB of
; packed data.
SetCompressor lzma
; for the user needs no rights; for everyone the installer starts itself again with them
RequestExecutionLevel user

!define PRODUCT "Kictium"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${PRODUCT}"
!define CAPABILITIES_KEY "Software\${PRODUCT}\Capabilities"

Name "${PRODUCT}"
OutFile "${OUTFILE}"

!include MUI2.nsh
!include LogicLib.nsh
!include FileFunc.nsh
!include nsDialogs.nsh
!include x64.nsh

Var Scope      ; "user" or "machine"
Var Running    ; a program of the folder which is running, or ""
Var Previous   ; the folder of an installed Kictium of this scope, or ""
Var ChosenDir  ; the folder named on the command line, or ""
Var UserButton
Var MachineButton

!macro CheckProgram path
  ${If} ${FileExists} "${path}"
    ; Windows does not let a running program be opened for writing
    ClearErrors
    FileOpen $0 "${path}" a
    ${If} ${Errors}
      StrCpy $Running "${path}"
    ${Else}
      FileClose $0
    ${EndIf}
  ${EndIf}
!macroend

!include "${FILES}"

!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${LICENSE}"
Page custom ScopePage ScopePageLeave
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"


; Whether this process has an administrator's rights: "1" or "0" in $0
!macro IsAdministrator
  UserInfo::GetAccountType
  Pop $0
  ${If} $0 == "Admin"
    StrCpy $0 1
  ${Else}
    StrCpy $0 0
  ${EndIf}
!macroend

; The registry and the Start menu of the scope, and the installed Kictium found there
!macro UseScope
  SetRegView 64
  ${If} $Scope == "machine"
    SetShellVarContext all
  ${Else}
    SetShellVarContext current
  ${EndIf}
!macroend


Function SetFolder
  !insertmacro UseScope
  ReadRegStr $Previous SHCTX "${UNINSTALL_KEY}" "InstallLocation"

  ${If} $ChosenDir != ""
    StrCpy $INSTDIR $ChosenDir
  ${ElseIf} $Previous != ""
    StrCpy $INSTDIR $Previous
  ${ElseIf} $Scope == "machine"
    StrCpy $INSTDIR "$PROGRAMFILES64\${PRODUCT}"
  ${Else}
    SetShellVarContext current
    StrCpy $INSTDIR "$LOCALAPPDATA\Programs\${PRODUCT}"
  ${EndIf}
FunctionEnd


Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "${PRODUCT} needs 64-bit Windows." /SD IDOK
    SetErrorLevel 1
    Abort
  ${EndIf}

  StrCpy $ChosenDir $INSTDIR
  StrCpy $Scope "user"
  ${GetParameters} $1
  ClearErrors
  ${GetOptions} $1 "/AllUsers" $2
  ${IfNot} ${Errors}
    StrCpy $Scope "machine"
    !insertmacro IsAdministrator
    ${If} $0 = 0
      ; 740: the operation requires elevation
      SetErrorLevel 740
      MessageBox MB_ICONSTOP "Installing for everyone needs an administrator." /SD IDOK
      Abort
    ${EndIf}
  ${EndIf}

  Call SetFolder
FunctionEnd


Function ScopePage
  !insertmacro MUI_HEADER_TEXT "Who is it for?" "Install ${PRODUCT} for you alone, or for everyone on this computer."
  nsDialogs::Create 1018
  Pop $0
  ${NSD_CreateRadioButton} 0 10u 100% 12u "For me (no administrator needed)"
  Pop $UserButton
  ${NSD_CreateRadioButton} 0 28u 100% 12u "For everyone on this computer"
  Pop $MachineButton

  ${If} $Scope == "machine"
    ${NSD_Check} $MachineButton
  ${Else}
    ${NSD_Check} $UserButton
  ${EndIf}

  nsDialogs::Show
FunctionEnd


Function ScopePageLeave
  ${NSD_GetState} $MachineButton $1

  ${If} $1 = ${BST_CHECKED}
    !insertmacro IsAdministrator
    ${If} $0 = 0
      ; the same installer again, with the rights, which Windows asks the user for
      ClearErrors
      ExecShell "runas" "$EXEPATH" "/AllUsers"
      ${If} ${Errors}
        Abort
      ${EndIf}
      Quit
    ${EndIf}
    StrCpy $Scope "machine"
  ${Else}
    StrCpy $Scope "user"
  ${EndIf}

  Call SetFolder
FunctionEnd


!macro FileType extension progid description program
  WriteRegStr SHCTX "Software\Classes\${progid}" "" "${description}"
  WriteRegStr SHCTX "Software\Classes\${progid}\DefaultIcon" "" "$INSTDIR\bin\${program},0"
  WriteRegStr SHCTX "Software\Classes\${progid}\shell\open\command" "" '"$INSTDIR\bin\${program}" "%1"'
  ; offered beside whatever opens the type; its default is never written
  WriteRegStr SHCTX "Software\Classes\${extension}\OpenWithProgids" "${progid}" ""
  WriteRegStr SHCTX "${CAPABILITIES_KEY}\FileAssociations" "${extension}" "${progid}"
!macroend

!macro RemoveFileType extension progid
  DeleteRegKey SHCTX "Software\Classes\${progid}"
  DeleteRegValue SHCTX "Software\Classes\${extension}\OpenWithProgids" "${progid}"
  DeleteRegKey /ifnosubkeys /ifnovalues SHCTX "Software\Classes\${extension}\OpenWithProgids"
  DeleteRegKey /ifnosubkeys /ifnovalues SHCTX "Software\Classes\${extension}"
!macroend

!macro FileTypes action
  !insertmacro ${action} ".kicad_pro" "Kictium.Project" "KiCad project" "kictium.exe"
  !insertmacro ${action} ".kicad_sch" "Kictium.Schematic" "KiCad schematic" "kictium-sch.exe"
  !insertmacro ${action} ".kicad_pcb" "Kictium.Board" "KiCad board" "kictium-pcb.exe"
  !insertmacro ${action} ".gbr" "Kictium.Gerber" "Gerber file" "kictium-gbr.exe"
  !insertmacro ${action} ".drl" "Kictium.Drill" "Excellon drill file" "kictium-gbr.exe"
  !insertmacro ${action} ".gbrjob" "Kictium.GerberJob" "Gerber job file" "kictium-gbr.exe"
!macroend

!macro RemoveType extension progid description program
  !insertmacro RemoveFileType "${extension}" "${progid}"
!macroend

!macro Shortcuts action
  !insertmacro ${action} "${PRODUCT}" "kictium.exe"
  !insertmacro ${action} "${PRODUCT} Schematic Editor" "kictium-sch.exe"
  !insertmacro ${action} "${PRODUCT} PCB Editor" "kictium-pcb.exe"
  !insertmacro ${action} "${PRODUCT} Gerber Viewer" "kictium-gbr.exe"
  !insertmacro ${action} "${PRODUCT} PCB Calculator" "kictium-calc.exe"
!macroend

!macro AddShortcut name program
  CreateShortcut "$SMPROGRAMS\${PRODUCT}\${name}.lnk" "$INSTDIR\bin\${program}"
!macroend

!macro RemoveShortcut name program
  Delete "$SMPROGRAMS\${PRODUCT}\${name}.lnk"
!macroend

; Tell the shell that the file types' programs changed
!macro ShellChanged
  System::Call "shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)"
!macroend


Section "-Before"
  ; a KiCad folder holds files of the same names
  ${If} ${FileExists} "$INSTDIR\bin\kicad.exe"
    MessageBox MB_ICONSTOP "$INSTDIR holds KiCad. Choose another folder for ${PRODUCT}." /SD IDOK
    SetErrorLevel 1
    Abort
  ${EndIf}

  StrCpy $Running ""
  !insertmacro CheckPrograms
  ${If} $Running != ""
    MessageBox MB_ICONSTOP "${PRODUCT} is running ($Running). Close it and start the installer again." /SD IDOK
    SetErrorLevel 2
    Abort
  ${EndIf}

  ; an older one goes first, by its own uninstaller, which knows its files
  ${If} $Previous != ""
  ${AndIf} ${FileExists} "$Previous\uninstall.exe"
    StrCpy $1 ""
    ${If} $Scope == "machine"
      StrCpy $1 "/AllUsers"
    ${EndIf}
    ; _?= has the uninstaller run in place and be waited for
    ClearErrors
    ExecWait '"$Previous\uninstall.exe" /S $1 _?=$Previous' $2
    ${If} ${Errors}
    ${OrIf} $2 <> 0
      MessageBox MB_ICONSTOP "The installed ${PRODUCT} could not be removed. Close it and try again." /SD IDOK
      SetErrorLevel 2
      Abort
    ${EndIf}
    Delete "$Previous\uninstall.exe"
    RMDir "$Previous"
  ${EndIf}
SectionEnd


Section "${PRODUCT}" SectionCore
  SectionIn RO
  !insertmacro InstallCore
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\uninstall.exe"

  !insertmacro UseScope
  CreateDirectory "$SMPROGRAMS\${PRODUCT}"
  SetOutPath "$INSTDIR\bin"
  !insertmacro Shortcuts AddShortcut

  !insertmacro FileTypes FileType
  WriteRegStr SHCTX "${CAPABILITIES_KEY}" "ApplicationName" "${PRODUCT}"
  WriteRegStr SHCTX "${CAPABILITIES_KEY}" "ApplicationDescription" "Electronic design: schematics and boards"
  WriteRegStr SHCTX "Software\RegisteredApplications" "${PRODUCT}" "${CAPABILITIES_KEY}"

  StrCpy $1 "/CurrentUser"
  ${If} $Scope == "machine"
    StrCpy $1 "/AllUsers"
  ${EndIf}
  WriteRegStr SHCTX "${UNINSTALL_KEY}" "DisplayName" "${PRODUCT}"
  WriteRegStr SHCTX "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr SHCTX "${UNINSTALL_KEY}" "Publisher" "Reckless Technology"
  WriteRegStr SHCTX "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\bin\kictium.exe"
  WriteRegStr SHCTX "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr SHCTX "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe" $1'
  WriteRegStr SHCTX "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" $1 /S'
  WriteRegDWORD SHCTX "${UNINSTALL_KEY}" "EstimatedSize" ${SIZE_CORE}
  WriteRegDWORD SHCTX "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD SHCTX "${UNINSTALL_KEY}" "NoRepair" 1
  !insertmacro ShellChanged
SectionEnd


Section "3D models" SectionModels
  !insertmacro InstallModels
SectionEnd


Section "Demonstration projects" SectionDemos
  !insertmacro InstallDemos
SectionEnd


Section "-Size"
  ; what is installed, for the list of programs
  ${If} ${SectionIsSelected} ${SectionModels}
    IntOp $2 ${SIZE_CORE} + ${SIZE_MODELS}
  ${Else}
    StrCpy $2 ${SIZE_CORE}
  ${EndIf}
  ${If} ${SectionIsSelected} ${SectionDemos}
    IntOp $2 $2 + ${SIZE_DEMOS}
  ${EndIf}
  WriteRegDWORD SHCTX "${UNINSTALL_KEY}" "EstimatedSize" $2
SectionEnd


Function un.CheckRunning
  StrCpy $Running ""
  !insertmacro CheckPrograms
FunctionEnd


Function un.onInit
  SetRegView 64
  StrCpy $Scope "user"
  ${GetParameters} $1
  ClearErrors
  ${GetOptions} $1 "/AllUsers" $2
  ${IfNot} ${Errors}
    StrCpy $Scope "machine"
    !insertmacro IsAdministrator
    ${If} $0 = 0
      ${If} ${Silent}
        SetErrorLevel 740
        Abort
      ${EndIf}
      ExecShell "runas" "$INSTDIR\uninstall.exe" "/AllUsers"
      Quit
    ${EndIf}
  ${EndIf}
  !insertmacro UseScope

  ${Do}
    Call un.CheckRunning
    ${If} $Running == ""
      ${ExitDo}
    ${EndIf}
    MessageBox MB_ICONEXCLAMATION|MB_RETRYCANCEL "${PRODUCT} is running. Close it first." /SD IDCANCEL IDRETRY +3
    SetErrorLevel 2
    Abort
  ${Loop}
FunctionEnd


Section "Uninstall"
  !insertmacro RemoveFiles
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"

  !insertmacro Shortcuts RemoveShortcut
  RMDir "$SMPROGRAMS\${PRODUCT}"

  !insertmacro FileTypes RemoveType
  DeleteRegKey SHCTX "${CAPABILITIES_KEY}"
  DeleteRegKey /ifnosubkeys /ifnovalues SHCTX "Software\${PRODUCT}"
  DeleteRegValue SHCTX "Software\RegisteredApplications" "${PRODUCT}"
  DeleteRegKey SHCTX "${UNINSTALL_KEY}"
  !insertmacro ShellChanged
SectionEnd
