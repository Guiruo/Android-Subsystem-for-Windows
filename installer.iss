; Windows 工作区设置 3.1.75 安装程序脚本（Inno Setup 6）
; 由 build-installer.bat 调用 ISCC 编译，安装内容为 publish 目录全部文件。
; 中文向导语言文件随包内嵌在 installer\ChineseSimplified.isl，不联网下载。
; 中英双语并列，简体中文排第一（默认）。

#define MyAppName "Windows 工作区设置"
#define MyAppVersion "3.1.75"
#define MyAppPublisher "归若"
#define MyAppExeName "WindowsWorkspace.exe"

[Setup]
AppId={{9520BC8F-C417-460A-BB83-CB4C112DB2D0}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\WindowsWorkspaceSettings
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
OutputDir=output
OutputBaseFilename=WindowsWorkspaceSettings-Setup-{#MyAppVersion}
SetupIconFile=SurfaceTabletMode\app.ico
UninstallDisplayName={#MyAppName}
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2/ultra
SolidCompression=yes
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0.17763
PrivilegesRequired=admin
WizardStyle=modern
CloseApplications=yes
RestartApplications=no
VersionInfoVersion=3.1.75.0
VersionInfoCompany={#MyAppPublisher}
VersionInfoDescription={#MyAppName} 安装程序
VersionInfoProductName={#MyAppName}
VersionInfoProductVersion={#MyAppVersion}

[Languages]
Name: "chinesesimplified"; MessagesFile: "installer\ChineseSimplified.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "创建桌面快捷方式"; GroupDescription: "附加快捷方式："; Flags: unchecked

[Files]
Source: "publish\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; IconFilename: "{app}\{#MyAppExeName}"
Name: "{group}\卸载 {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; IconFilename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "立即启动 {#MyAppName}"; Flags: nowait postinstall skipifsilent

; 卸载只删除安装目录与快捷方式，不删除 AppData 中的用户配置，
; 也不触碰 Explorer Patcher 的任何设置（本脚本不写注册表）。
