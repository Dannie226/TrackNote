[Setup]
AppId={{B6E3F2A1-5C7D-4E8A-9F10-3D2C4B6A7E58}
AppName=TrackNote
AppVersion=1.0.0
AppPublisher=Your Team Name
DefaultDirName={autopf}\TrackNote
DefaultGroupName=TrackNote
OutputBaseFilename=TrackNote-Setup-1.0.0
OutputDir=..\..\release\installer
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog

[Files]
Source: "..\..\release\TrackNote\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{group}\TrackNote"; Filename: "{app}\TrackNote.exe"
Name: "{autodesktop}\TrackNote"; Filename: "{app}\TrackNote.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"

[Run]
Filename: "{app}\TrackNote.exe"; Description: "Launch TrackNote"; Flags: nowait postinstall skipifsilent