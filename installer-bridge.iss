#ifndef BridgeVersion
  #error Pass /DBridgeVersion with the version from browser_extension\manifest.json.
#endif

[Setup]
AppId={{13B2FD0D-26C2-4BEA-A711-F719DD4C6C79}
AppName=NoxPlayer Bridge
AppVersion={#BridgeVersion}
DefaultDirName={localappdata}\NoxPlayer\browser_extension
DefaultGroupName=NoxPlayer Bridge
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
OutputDir=out_installer
OutputBaseFilename=NoxPlayer_Bridge_Setup
WizardStyle=modern
SetupIconFile=resources\app.ico

[Languages]
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[Files]
Source: "browser_extension\*"; DestDir: "{app}"; Excludes: "desktop.ini"; Flags: ignoreversion

[Icons]
Name: "{group}\Настроить NoxPlayer Bridge"; Filename: "{app}\install.bat"; WorkingDir: "{app}"

[Run]
Filename: "{sys}\WindowsPowerShell\v1.0\powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\install.ps1"""; Description: "Настроить NoxPlayer Bridge для Chrome или Яндекс Браузера"; WorkingDir: "{app}"; Flags: nowait postinstall skipifsilent
