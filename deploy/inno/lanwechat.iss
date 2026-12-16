#ifndef AppVersion
  #define AppVersion "0.1.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist\LanWeChat-Client"
#endif
#ifndef AppArch
  #define AppArch "x64"
#endif

[Setup]
AppId={{8F0E56D2-8C0A-4A02-9A24-5B7A7A6F3E11}
AppName=邻犀
AppVerName=邻犀 {#AppVersion}
AppVersion={#AppVersion}
AppPublisher=邻犀 (LinXi) Contributors
DefaultDirName={autopf}\LinXi
DefaultGroupName=邻犀
DisableProgramGroupPage=yes
#if AppArch == "arm64"
ArchitecturesAllowed=arm64compatible
ArchitecturesInstallIn64BitMode=arm64compatible
#else
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#endif
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
SetupIconFile=..\icons\lanwechat.ico
UninstallDisplayIcon={app}\wechat-ui.exe
OutputDir=..\..\dist
OutputBaseFilename=LinXi-Setup-{#AppVersion}-{#AppArch}
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog

[Languages]
Name: "chinesesimp"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "创建桌面快捷方式"; GroupDescription: "附加任务:"; Flags: checkedonce

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\邻犀"; Filename: "{app}\wechat-ui.exe"
Name: "{autodesktop}\邻犀"; Filename: "{app}\wechat-ui.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\wechat-ui.exe"; Description: "立即启动 邻犀"; Flags: nowait postinstall skipifsilent
