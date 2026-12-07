; Instalacijski program za Windows (Inno Setup 6).
; Instalira VST3 plugin u standardnu VST3 mapu i samostalni program.

#define MyAppName "Otkrivanje"
#ifndef MyAppVersion
  #define MyAppVersion "0.1.0"
#endif

[Setup]
AppId={{6C1F3E2A-8B4D-4F7A-9D21-5E0B7A3C9F14}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher=Voyager Square
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
OutputDir=..\dist-installer
OutputBaseFilename=Otkrivanje-{#MyAppVersion}-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern
UninstallDisplayName={#MyAppName} (Key & BPM)
UninstallDisplayIcon={app}\Otkrivanje.exe
; ikona instalacijskog programa (logo iz Blendera; CI je kopira iz builda)
#if FileExists(AddBackslash(SourcePath) + "..\dist\Otkrivanje.ico")
SetupIconFile=..\dist\Otkrivanje.ico
#endif

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "..\dist\Otkrivanje.vst3\*"; DestDir: "{commoncf64}\VST3\Otkrivanje.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\dist\Otkrivanje.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\dist\otkrivanje-cli.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\dist\README.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\Otkrivanje.exe"; IconFilename: "{app}\Otkrivanje.exe"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\Otkrivanje.exe"; IconFilename: "{app}\Otkrivanje.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Otkrivanje.exe"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent
