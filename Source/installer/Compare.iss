#ifndef MyAppVersion
  #define MyAppVersion "5.2"
#endif
#ifndef MyAppVersionLabel
  #define MyAppVersionLabel "V5.2"
#endif
#ifndef MyAppBuild
  #define MyAppBuild "20261201_171500"
#endif
#ifndef MyRuntimeDir
  #error "MyRuntimeDir must be defined"
#endif
#ifndef MyIconFile
  #error "MyIconFile must be defined"
#endif
#ifndef MyOutputDir
  #error "MyOutputDir must be defined"
#endif
#ifndef MyOutputBaseFilename
  #define MyOutputBaseFilename "Compare_V5.2_Setup_x64"
#endif

[Setup]
AppId={{7E8E6F2B-3F5D-4F10-A8C4-6B3E5E9F1D52}
AppName=Compare
AppVersion={#MyAppVersionLabel}
AppVerName=Compare {#MyAppVersionLabel}
AppPublisher=李昊
DefaultDirName={autopf}\Compare
DefaultGroupName=Compare
AllowNoIcons=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#MyOutputDir}
OutputBaseFilename={#MyOutputBaseFilename}
SetupIconFile={#MyIconFile}
UninstallDisplayIcon={app}\Compare.exe
UninstallDisplayName=Compare {#MyAppVersionLabel}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern dynamic
DisableProgramGroupPage=yes
ChangesAssociations=yes
VersionInfoVersion={#MyAppVersion}.0.0
VersionInfoProductName=Compare
VersionInfoProductVersion={#MyAppVersion}.0.0
VersionInfoProductTextVersion={#MyAppVersionLabel}
VersionInfoDescription=Compare {#MyAppVersionLabel} ({#MyAppBuild}) Windows x64 安装程序
VersionInfoCopyright=Copyright (C) 李昊

[Languages]
Name: "chinesesimplified"; MessagesFile: "compiler:Default.isl"

[Messages]
SetupAppTitle=安装 - Compare {#MyAppVersionLabel}
SetupWindowTitle=安装 - Compare {#MyAppVersionLabel}
UninstallAppTitle=卸载 - Compare
UninstallAppFullTitle=卸载 Compare {#MyAppVersionLabel}
ButtonBack=< 上一步(&B)
ButtonNext=下一步(&N) >
ButtonInstall=立即安装(&I)
ButtonOK=确定
ButtonCancel=取消
ButtonYes=是(&Y)
ButtonYesToAll=全部为是(&A)
ButtonNo=否(&N)
ButtonNoToAll=全部为否(&O)
ButtonFinish=完成(&F)
ButtonBrowse=浏览(&R)...
ButtonWizardBrowse=浏览(&R)...
ButtonNewFolder=新建文件夹(&M)
WelcomeLabel1=欢迎使用 Compare {#MyAppVersionLabel} 安装向导
WelcomeLabel2=本向导将在您的计算机上安装 [name/ver]（Windows x64 本地文件、文件夹、文本与二进制比较工具）。%n%n支持现代浅色/深色双主题与上百 GB 级流式二进制比较。建议在继续前关闭正在运行的 Compare。
ClickNext=点击“下一步”继续，或点击“取消”退出安装。
WizardSelectDir=选择目标位置
SelectDirDesc=您想将 Compare 安装在何处？
SelectDirLabel3=安装程序将把 [name] 安装到下列文件夹。
SelectDirBrowseLabel=要继续，请点击“下一步”。如果要选择其他文件夹，请点击“浏览”。
DiskSpaceGBLabel=至少需要 [gb] GB 可用磁盘空间。
DiskSpaceMBLabel=至少需要 [mb] MB 可用磁盘空间。
WizardSelectTasks=选择附加任务
SelectTasksDesc=您想要安装程序执行哪些附加任务？
SelectTasksLabel2=选择安装 [name] 时希望执行的附加任务，然后点击“下一步”。
WizardReady=准备安装
ReadyLabel1=安装程序现已准备就绪，即将开始安装 [name]。
ReadyLabel2a=点击“立即安装”继续，或点击“上一步”复核或修改设置。
WizardInstalling=正在安装
InstallingLabel=正在将 [name] 安装到您的计算机，请稍候...
FinishedHeadingLabel=Compare {#MyAppVersionLabel} 安装完成
FinishedLabelNoIcons=安装程序已完成在您的计算机上安装 [name]。
FinishedLabel=安装程序已完成在您的计算机上安装 [name]。您可以通过快捷方式或资源管理器右键菜单启动程序。
ClickFinish=点击“完成”退出安装向导。
ExitSetupTitle=退出安装
ExitSetupMessage=安装尚未完成。如果现在退出，程序将不会被安装。%n%n您确定要退出安装吗？
SelectInstallModeTitle=选择安装模式
SelectInstallModeLabel=请选择 Compare 的安装范围：
InstallModeAllUsers=为所有用户安装（需要管理员权限）(&A)
InstallModeCurrentUser=仅为我安装（推荐，无需管理员权限）(&M)
ConfirmUninstall=确定要彻底卸载 %1 及其所有组件吗？
UninstalledAll=已从您的计算机上成功卸载 %1。
StatusUninstalling=正在卸载 %1...

[CustomMessages]
AdditionalIconsGroup=快捷方式：
CreateDesktopIcon=创建桌面快捷方式(&D)
IntegrationGroup=系统集成（推荐）：
AddExplorerMenu=注册 Windows 资源管理器右键菜单（选择为左侧 / 与已选左侧比较）
AssociateSession=关联 .bfcsession 会话文件（双击直接打开）
LaunchProgram=安装完成后立即启动 Compare

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIconsGroup}"
Name: "explorermenu"; Description: "{cm:AddExplorerMenu}"; GroupDescription: "{cm:IntegrationGroup}"
Name: "associate"; Description: "{cm:AssociateSession}"; GroupDescription: "{cm:IntegrationGroup}"

[Files]
Source: "{#MyRuntimeDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Compare"; Filename: "{app}\Compare.exe"
Name: "{group}\卸载 Compare"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Compare"; Filename: "{app}\Compare.exe"; Tasks: desktopicon

[Registry]
; Windows 资源管理器文件右键菜单（与 manage_explorer_integration.ps1 保持一致）
Root: HKA; Subkey: "Software\Classes\*\shell\Compare.SelectLeft"; ValueType: string; ValueName: ""; ValueData: "Compare：选择为左侧"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\*\shell\Compare.SelectLeft"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\Compare.exe"",0"; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\*\shell\Compare.SelectLeft"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Single"; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\*\shell\Compare.SelectLeft\command"; ValueType: string; ValueName: ""; ValueData: """{app}\Compare.exe"" --shell-select-left ""%1"""; Tasks: explorermenu

Root: HKA; Subkey: "Software\Classes\*\shell\Compare.CompareToLeft"; ValueType: string; ValueName: ""; ValueData: "Compare：与已选左侧比较"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\*\shell\Compare.CompareToLeft"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\Compare.exe"",0"; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\*\shell\Compare.CompareToLeft"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Single"; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\*\shell\Compare.CompareToLeft\command"; ValueType: string; ValueName: ""; ValueData: """{app}\Compare.exe"" --shell-compare-to ""%1"""; Tasks: explorermenu

; Windows 资源管理器文件夹右键菜单
Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.SelectLeft"; ValueType: string; ValueName: ""; ValueData: "Compare：选择为左侧"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.SelectLeft"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\Compare.exe"",0"; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.SelectLeft"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Single"; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.SelectLeft\command"; ValueType: string; ValueName: ""; ValueData: """{app}\Compare.exe"" --shell-select-left ""%1"""; Tasks: explorermenu

Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.CompareToLeft"; ValueType: string; ValueName: ""; ValueData: "Compare：与已选左侧比较"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.CompareToLeft"; ValueType: string; ValueName: "Icon"; ValueData: """{app}\Compare.exe"",0"; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.CompareToLeft"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Single"; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.CompareToLeft\command"; ValueType: string; ValueName: ""; ValueData: """{app}\Compare.exe"" --shell-compare-to ""%1"""; Tasks: explorermenu

; .bfcsession 会话文件关联
Root: HKA; Subkey: "Software\Classes\.bfcsession"; ValueType: string; ValueName: ""; ValueData: "Compare.SessionFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Compare.SessionFile"; ValueType: string; ValueName: ""; ValueData: "Compare 会话文件"; Flags: uninsdeletekey; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Compare.SessionFile\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\Compare.exe"",0"; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Compare.SessionFile\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\Compare.exe"" ""%1"""; Tasks: associate

[Run]
Filename: "{app}\Compare.exe"; Description: "{cm:LaunchProgram}"; Flags: nowait postinstall skipifsilent
