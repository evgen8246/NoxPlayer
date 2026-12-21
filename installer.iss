#define MyAppName "NoxPlayer"
#define MyAppVersion "1.1.0"
#define MyAppExeName "NoxPlayer.exe"

[Setup]
AppId={{8F6A2C9D-4A9E-4B1E-9B0A-45D1C8E7A201}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
OutputDir=out_installer
OutputBaseFilename=NoxPlayer_Setup_{#MyAppVersion}
Compression=lzma2/ultra64
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
SetupIconFile=resources\app.ico

[Languages]
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "dist\NoxPlayer.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\libmpv-2.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\THIRD_PARTY.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\LICENSE.LGPL"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\MPV-COPYRIGHT"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\mpv.conf"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\vulkan-1.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "dist\VULKAN-LOADER-LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "dist\ffmpeg.exe"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent
