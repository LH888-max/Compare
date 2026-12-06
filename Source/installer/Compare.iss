#ifndef MyAppVersion
  #define MyAppVersion "5.5"
#endif
#ifndef MyAppVersionLabel
  #define MyAppVersionLabel "V5.5"
#endif
#ifndef MyAppBuild
  #define MyAppBuild "20261205_194500"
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
  #define MyOutputBaseFilename "Compare_V5.5_Setup_x64"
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
AppMutex=CompareAppMutex_7E8E6F2B
CloseApplications=yes
RestartApplications=yes
VersionInfoVersion={#MyAppVersion}.0.0
VersionInfoProductName=Compare
VersionInfoProductVersion={#MyAppVersion}.0.0
VersionInfoProductTextVersion={#MyAppVersionLabel}
VersionInfoDescription=Compare {#MyAppVersionLabel} ({#MyAppBuild}) Windows x64 安装程序
VersionInfoCopyright=Copyright (C) 李昊

[Languages]
Name: "chinesesimplified"; MessagesFile: "ChineseSimplified.isl"

[Messages]
SetupAppTitle=安装 - Compare {#MyAppVersionLabel}
SetupWindowTitle=安装 - Compare {#MyAppVersionLabel}
UninstallAppTitle=卸载 - Compare
UninstallAppFullTitle=卸载 Compare {#MyAppVersionLabel}
WelcomeLabel1=欢迎使用 Compare {#MyAppVersionLabel} 安装向导
WelcomeLabel2=本向导将在您的计算机上安装 [name/ver]（Windows x64 本地文件、文件夹、文本与二进制比较工具）。%n%n支持现代浅色/深色双主题、剪贴板直接比较、多算法文本对齐、不重要差异过滤与上百 GB 级流式二进制比较。建议在继续前关闭正在运行的 Compare。
SelectDirDesc=您想将 Compare 安装在何处？
FinishedHeadingLabel=Compare {#MyAppVersionLabel} 安装完成

[CustomMessages]
AdditionalIconsGroup=快捷方式：
CreateDesktopIcon=创建桌面快捷方式(&D)
IntegrationGroup=系统集成（推荐）：
AddExplorerMenu=注册 Windows 资源管理器右键菜单（选择为左侧 / 与已选左侧比较）
AssociateSession=关联 .bfcsession 会话文件与 .bfcworkspace 工作区文件（双击直接打开）
LaunchProgram=安装完成后立即启动 Compare

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIconsGroup}"
Name: "explorermenu"; Description: "{cm:AddExplorerMenu}"; GroupDescription: "{cm:IntegrationGroup}"
Name: "associate"; Description: "{cm:AssociateSession}"; GroupDescription: "{cm:IntegrationGroup}"

[InstallDelete]
Type: filesandordirs; Name: "{app}\qml"
Type: filesandordirs; Name: "{app}\plugins"
Type: filesandordirs; Name: "{app}\translations"
Type: files; Name: "{app}\*.dll"
Type: files; Name: "{app}\Compare.exe"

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

; .bfcworkspace 工作区文件关联
Root: HKA; Subkey: "Software\Classes\.bfcworkspace"; ValueType: string; ValueName: ""; ValueData: "Compare.WorkspaceFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Compare.WorkspaceFile"; ValueType: string; ValueName: ""; ValueData: "Compare 工作区文件"; Flags: uninsdeletekey; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Compare.WorkspaceFile\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\Compare.exe"",0"; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Compare.WorkspaceFile\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\Compare.exe"" ""%1"""; Tasks: associate

[Run]
Filename: "{app}\Compare.exe"; Description: "{cm:LaunchProgram}"; Flags: nowait postinstall skipifsilent

[Code]
function GetUninstallStringForRoot(RootKey: Integer): String;
var
  KeyPath: String;
  UninstStr: String;
begin
  Result := '';
  KeyPath := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{7E8E6F2B-3F5D-4F10-A8C4-6B3E5E9F1D52}_is1';
  if RegQueryStringValue(RootKey, KeyPath, 'UninstallString', UninstStr) then
    Result := UninstStr;
end;

procedure RunSilentUninstall(UninstStr: String);
var
  ExePath: String;
  ResultCode: Integer;
begin
  ExePath := RemoveQuotes(UninstStr);
  if (ExePath <> '') and FileExists(ExePath) then
  begin
    Exec(ExePath, '/VERYSILENT /NORESTART /SUPPRESSMSGBOXES', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  UninstHKCU: String;
  UninstHKLM: String;
begin
  if CurStep = ssInstall then
  begin
    UninstHKCU := GetUninstallStringForRoot(HKCU);
    if UninstHKCU <> '' then
      RunSilentUninstall(UninstHKCU);
    if IsAdminInstallMode then
    begin
      UninstHKLM := GetUninstallStringForRoot(HKLM);
      if (UninstHKLM <> '') and (UninstHKLM <> UninstHKCU) then
        RunSilentUninstall(UninstHKLM);
    end;
  end;
end;
