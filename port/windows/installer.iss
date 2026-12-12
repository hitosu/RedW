; SPDX-FileCopyrightText: 2026 RedW contributors
; SPDX-License-Identifier: GPL-3.0-or-later
;
; RedW per-user installer (Inno Setup 6): installs the portable package into
; %LOCALAPPDATA%\Programs\RedW without admin rights, adds a Start menu shortcut (and
; optionally a desktop one) and an entry in Settings > Apps for uninstalling.
; The install keeps the portable layout: settings and data live in data\ next to red.exe,
; so "Update components..." works in place. Uninstalling asks whether to delete data\.
;
; Built by "build.cmd installer":
;   ISCC /DAppVersion=<ver> /DSourceDir=<portable\RedW> /DOutputDir=<root> installer.iss
;   ISCC ... /DSourceDir=<portable-minimal\RedW> /DFlavor=-minimal installer.iss
; The minimal flavour has no data\ (no download tools; the app fetches them on first launch).
; Both share the AppId, so either installs over the other; installing the minimal one over an
; existing install updates the app and keeps data\ (settings, sign-in, tools) as it is.

#ifndef AppVersion
  #error AppVersion is required (/DAppVersion=...)
#endif
#ifndef SourceDir
  #error SourceDir is required (/DSourceDir=...)
#endif
#ifndef Flavor
  #define Flavor ""
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif

[Setup]
AppId={{C7827FD9-8BE7-40F8-A788-29360A84EEF1}
AppName=RedW
AppVersion={#AppVersion}
AppVerName=RedW {#AppVersion}
AppPublisher=RedW
AppPublisherURL=https://github.com/hitosu/RedW
AppSupportURL=https://github.com/hitosu/RedW/issues
AppUpdatesURL=https://github.com/hitosu/RedW/releases
DefaultDirName={localappdata}\Programs\RedW
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#OutputDir}
OutputBaseFilename=RedW-{#AppVersion}{#Flavor}-setup-x64
SetupIconFile=red.ico
UninstallDisplayIcon={app}\red.exe
UninstallDisplayName=RedW
Compression=lzma2/max
SolidCompression=yes
LZMAUseSeparateProcess=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Registry]
; Windows shows toasts from an unpackaged app only under an AppUserModelID it knows; RedW
; registers this key itself on start (port/platform/windows/toast_notifier.h). The installer
; owns it too, so uninstalling removes it.
Root: HKCU; Subkey: "Software\Classes\AppUserModelId\RedW"; ValueType: string; ValueName: "DisplayName"; ValueData: "RedW"; Flags: uninsdeletekey

[Icons]
Name: "{autoprograms}\RedW"; Filename: "{app}\red.exe"; Comment: "YouTube desktop client"
Name: "{autodesktop}\RedW"; Filename: "{app}\red.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\red.exe"; Description: "{cm:LaunchProgram,RedW}"; Flags: nowait postinstall skipifsilent

[Code]
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Data: String;
begin
  if CurUninstallStep <> usPostUninstall then
    exit;
  Data := ExpandConstant('{app}\data');
  if not DirExists(Data) then
    exit;
  if SuppressibleMsgBox('Also delete your RedW settings and data (sign-in, watch settings, downloaded components)?' + #13#10#13#10 +
      'Choose No to keep them for a later reinstall. Downloaded videos are not affected.',
      mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES then
  begin
    DelTree(Data, True, True, True);
    RemoveDir(ExpandConstant('{app}'));
  end;
end;
