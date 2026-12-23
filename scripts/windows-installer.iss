; TransAI Windows x64 Installer Script (Inno Setup 6)
;
; Invoked by scripts/windows-installer-publish.ps1 with:
;   ISCC.exe /DAppVersion=1.0.0 /DAppTag=v1.0.0 /DSourceDir=... /DOutputDir=... /DOutputBaseName=... scripts/windows-installer.iss

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef AppTag
  #define AppTag "v1.0.0"
#endif
#ifndef SourceDir
  #error "SourceDir must be defined via /DSourceDir=..."
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif
#ifndef OutputBaseName
  #define OutputBaseName "TransAI-" + AppTag + "-win64-setup"
#endif

[Setup]
AppId={{E2F9A6A1-4B3C-4E12-8D9E-7C5A1B8F3D20}}
AppName=TransAI
AppVersion={#AppVersion}
AppVerName=TransAI {#AppTag}
AppPublisher=TransAI
AppPublisherURL=https://github.com/abelxiaoxing/TransAI
AppSupportURL=https://github.com/abelxiaoxing/TransAI/issues
AppUpdatesURL=https://github.com/abelxiaoxing/TransAI/releases
DefaultDirName={autopf}\TransAI
DefaultGroupName=TransAI
UsePreviousAppDir=yes
DisableProgramGroupPage=yes
; Always install for all users (C:\Program Files\TransAI) without showing the
; "Install for me only / Install for all users" prompt.
PrivilegesRequired=admin
UsedUserAreasWarning=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
SetupIconFile=..\res\logo\logo.ico
UninstallDisplayIcon={app}\TransAI.exe
UninstallDisplayName=TransAI
OutputDir={#OutputDir}
OutputBaseFilename={#OutputBaseName}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
CloseApplicationsFilter=*.exe,*.dll
RestartApplications=no
ShowLanguageDialog=auto
LanguageDetectionMethod=uilanguage
VersionInfoVersion={#AppVersion}.0
VersionInfoProductName=TransAI
VersionInfoProductVersion={#AppVersion}
VersionInfoDescription=TransAI Windows Installer

[Languages]
Name: "chinesesimplified"; MessagesFile: "compiler:Default.isl,ChineseSimplified.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
english.AdditionalIcons=Additional shortcuts:
english.CreateDesktopIcon=Create a &desktop shortcut
english.LaunchAtLogin=Launch at Windows sign-in (quietly in the system tray)
english.LaunchProgram=Launch %1

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "autostart"; Description: "{cm:LaunchAtLogin}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\TransAI"; Filename: "{app}\TransAI.exe"
Name: "{autodesktop}\TransAI"; Filename: "{app}\TransAI.exe"; Tasks: desktopicon

[Registry]
; Matches AutoStartManager's HKCU Run registration format ("<path>" --background)
; so the in-app Settings toggle remains in sync without needing elevation.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "TransAI"; ValueData: """{app}\TransAI.exe"" --background"; Flags: uninsdeletevalue; Tasks: autostart

[Run]
; Skipped during silent auto-update (/VERYSILENT), where the updater script relaunches TransAI
; at normal user privilege.
Filename: "{app}\TransAI.exe"; Description: "{cm:LaunchProgram,TransAI}"; Flags: nowait postinstall skipifsilent runasoriginaluser

[Code]
procedure CloseRunningTransAI();
var
  ResultCode: Integer;
begin
  // Tray-resident Qt apps often have no visible top-level window, so Restart Manager
  // alone may not terminate them quickly. Force-close any running TransAI.exe before
  // copying or removing files so upgrades/uninstalls never hit locked-file prompts.
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/F /IM TransAI.exe', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  Sleep(400);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  CloseRunningTransAI();
  Result := '';
end;

function InitializeUninstall(): Boolean;
begin
  CloseRunningTransAI();
  Result := True;
end;
