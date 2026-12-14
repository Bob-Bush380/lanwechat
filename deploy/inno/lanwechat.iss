#ifndef AppVersion
  #define AppVersion "0.1.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist\LanWeChat-Client"
#endif

[Setup]
AppId={{8F0E56D2-8C0A-4A02-9A24-5B7A7A6F3E11}
AppName=LAN WECHAT Client
AppVerName=LAN WECHAT Client {#AppVersion}
AppVersion={#AppVersion}
AppPublisher=LanWeChat Contributors
DefaultDirName={autopf}\LanWeChat
DefaultGroupName=LAN WECHAT
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
SetupIconFile=..\icons\lanwechat.ico
UninstallDisplayIcon={app}\wechat-ui.exe
OutputDir=..\..\dist
OutputBaseFilename=LanWeChat-Client-Setup-{#AppVersion}-x64
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog

[Languages]
Name: "chinesesimp"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "创建桌面快捷方式"; GroupDescription: "附加任务:"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\LAN WECHAT"; Filename: "{app}\wechat-ui.exe"
Name: "{autodesktop}\LAN WECHAT"; Filename: "{app}\wechat-ui.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\wechat-ui.exe"; Description: "启动 LAN WECHAT"; Flags: nowait postinstall skipifsilent
