#define MyAppName "NoxPlayer"
#define MyAppVersion "1.6.6"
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
ChangesAssociations=yes
UninstallDisplayIcon={app}\{#MyAppExeName}
SetupIconFile=resources\app.ico

[Languages]
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "browserext"; Description: "Установить расширение для браузера (NoxPlayer Bridge для Chrome/Edge)"; GroupDescription: "Дополнительно:"; Flags: unchecked

[Files]
Source: "dist\NoxPlayer.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\libmpv-2.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\THIRD_PARTY.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\LICENSE.LGPL"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\MPV-COPYRIGHT"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\mpv.conf"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\vulkan-1.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "dist\VULKAN-LOADER-LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "dist\shaders\*"; DestDir: "{app}\shaders"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
Source: "browser_extension\*"; DestDir: "{app}\browser_extension"; Flags: ignoreversion recursesubdirs createallsubdirs

[Registry]
Root: HKLM; Subkey: "Software\Classes\NoxPlayer.Video"; ValueType: string; ValueData: "Видеофайл NoxPlayer"; Flags: uninsdeletekey
Root: HKLM; Subkey: "Software\Classes\NoxPlayer.Video\DefaultIcon"; ValueType: string; ValueData: """{app}\{#MyAppExeName}"",0"
Root: HKLM; Subkey: "Software\Classes\NoxPlayer.Video\shell\open\command"; ValueType: string; ValueData: """{app}\{#MyAppExeName}"" ""%1"""
Root: HKLM; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "{#MyAppName}"; ValueData: "Software\NoxPlayer\Capabilities"; Flags: uninsdeletevalue
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "{#MyAppName}"; Flags: uninsdeletekey
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "Воспроизведение видеофайлов в NoxPlayer"
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities"; ValueType: string; ValueName: "ApplicationIcon"; ValueData: """{app}\{#MyAppExeName}"",0"
Root: HKLM; Subkey: "Software\Classes\.mp4\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mp4"; ValueData: "NoxPlayer.Video"
Root: HKLM; Subkey: "Software\Classes\.mkv\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mkv"; ValueData: "NoxPlayer.Video"
Root: HKLM; Subkey: "Software\Classes\.avi\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".avi"; ValueData: "NoxPlayer.Video"
Root: HKLM; Subkey: "Software\Classes\.mov\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mov"; ValueData: "NoxPlayer.Video"
Root: HKLM; Subkey: "Software\Classes\.webm\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".webm"; ValueData: "NoxPlayer.Video"
Root: HKLM; Subkey: "Software\Classes\.ts\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ts"; ValueData: "NoxPlayer.Video"
Root: HKLM; Subkey: "Software\Classes\.m4v\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".m4v"; ValueData: "NoxPlayer.Video"
Root: HKLM; Subkey: "Software\Classes\.mpg\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mpg"; ValueData: "NoxPlayer.Video"
Root: HKLM; Subkey: "Software\Classes\.mpeg\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mpeg"; ValueData: "NoxPlayer.Video"
Root: HKLM; Subkey: "Software\Classes\.m2ts\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".m2ts"; ValueData: "NoxPlayer.Video"
Root: HKLM; Subkey: "Software\Classes\.wmv\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".wmv"; ValueData: "NoxPlayer.Video"
Root: HKLM; Subkey: "Software\Classes\.flv\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".flv"; ValueData: "NoxPlayer.Video"
Root: HKLM; Subkey: "Software\Classes\.ogv\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ogv"; ValueData: "NoxPlayer.Video"
Root: HKLM; Subkey: "Software\Classes\.vob\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".vob"; ValueData: "NoxPlayer.Video"

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Установить расширение для браузера"; Filename: "{app}\browser_extension\install.bat"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent runasoriginaluser
Filename: "{app}\browser_extension\install.bat"; Description: "Установить расширение NoxPlayer Bridge в браузер"; WorkingDir: "{app}\browser_extension"; Flags: nowait postinstall skipifsilent runasoriginaluser; Tasks: browserext
