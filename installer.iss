#define MyAppName "NoxPlayer"
#define MyAppExeName "NoxPlayer.exe"
#define PlayerExe AddBackslash(SourcePath) + "dist\" + MyAppExeName
#if !FileExists(PlayerExe)
  #error dist\NoxPlayer.exe is missing. Run build_release.bat first.
#endif
; The version comes from the built player: 1.2.3.0 without the last part.
#define MyAppVersion RemoveFileExt(GetVersionNumbersString(PlayerExe))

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
#ifdef ChromeWebStoreId
Name: "browserext"; Description: "Добавить NoxPlayer Bridge из Chrome Web Store"; GroupDescription: "Дополнительно:"; Flags: unchecked
#else
Name: "browserext"; Description: "Настроить NoxPlayer Bridge для Chrome или Яндекс Браузера"; GroupDescription: "Дополнительно:"; Flags: unchecked
#endif

[Files]
Source: "dist\NoxPlayer.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "scripts\update-player.ps1"; DestDir: "{app}"; Flags: ignoreversion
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
; The same list as media::video_extensions in src/media_inputs.hpp.
#dim VideoExtensions[14] {".mp4", ".mkv", ".avi", ".mov", ".webm", ".ts", ".m4v", ".mpg", ".mpeg", ".m2ts", ".wmv", ".flv", ".ogv", ".vob"}
#define Index
#sub RegisterVideoExtension
Root: HKLM; Subkey: "Software\Classes\{#VideoExtensions[Index]}\OpenWithProgids"; ValueType: string; ValueName: "NoxPlayer.Video"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\NoxPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: "{#VideoExtensions[Index]}"; ValueData: "NoxPlayer.Video"
#endsub
#for {Index = 0; Index < DimOf(VideoExtensions); Index++} RegisterVideoExtension

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
#ifdef ChromeWebStoreId
Name: "{group}\Добавить NoxPlayer Bridge в Chrome"; Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\browser_extension\install-chrome.ps1"" -ExtensionId {#ChromeWebStoreId}"
#else
Name: "{group}\Установить расширение для браузера"; Filename: "{app}\browser_extension\install.bat"
#endif
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent runasoriginaluser
#ifdef ChromeWebStoreId
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\browser_extension\install-chrome.ps1"" -ExtensionId {#ChromeWebStoreId}"; StatusMsg: "Настройка NoxPlayer Bridge для Chrome…"; Flags: nowait skipifsilent runasoriginaluser; Tasks: browserext
#else
Filename: "{app}\browser_extension\install.bat"; Description: "Настроить NoxPlayer Bridge для Chrome или Яндекс Браузера"; WorkingDir: "{app}\browser_extension"; Flags: nowait postinstall skipifsilent runasoriginaluser; Tasks: browserext
#endif
