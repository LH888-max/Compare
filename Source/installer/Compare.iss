#ifndef MyAppVersion
  #define MyAppVersion "8.0.1"
#endif
#ifndef MyAppVersionLabel
  #define MyAppVersionLabel "v8.0.1"
#endif
#ifndef MyAppBuild
  #define MyAppBuild "20261228_224800"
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
  #define MyOutputBaseFilename "Compare_v8.0.1_Setup_x64"
#endif

[Setup]
AppId={{7E8E6F2B-3F5D-4F10-A8C4-6B3E5E9F1D52}
AppName=Compare 对比大师
AppVersion={#MyAppVersionLabel}
AppVerName=Compare 对比大师 {#MyAppVersionLabel}
AppPublisher=李昊
DefaultDirName={autopf}\Compare
DefaultGroupName=Compare 对比大师
AllowNoIcons=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#MyOutputDir}
OutputBaseFilename={#MyOutputBaseFilename}
SetupIconFile={#MyIconFile}
UninstallDisplayIcon={app}\Compare.exe
UninstallDisplayName=Compare 对比大师 {#MyAppVersionLabel}
Compression=lzma2/ultra64
SolidCompression=yes
LZMANumBlockThreads=8
WizardStyle=modern dynamic
DisableProgramGroupPage=yes
ChangesAssociations=yes
ChangesEnvironment=yes
AppMutex=CompareAppMutex_7E8E6F2B
CloseApplications=yes
RestartApplications=yes
VersionInfoVersion={#MyAppVersion}.0
VersionInfoProductName=Compare
VersionInfoProductVersion={#MyAppVersion}.0
VersionInfoProductTextVersion={#MyAppVersionLabel}
VersionInfoDescription=Compare {#MyAppVersionLabel} ({#MyAppBuild}) Windows x64 安装程序
VersionInfoCopyright=Copyright (C) 李昊

[Languages]
Name: "chinesesimplified"; MessagesFile: "ChineseSimplified.isl"

[Messages]
SetupAppTitle=安装 - Compare 对比大师 {#MyAppVersionLabel}
SetupWindowTitle=安装 - Compare 对比大师 {#MyAppVersionLabel}
UninstallAppTitle=卸载 - Compare 对比大师
UninstallAppFullTitle=卸载 Compare 对比大师 {#MyAppVersionLabel}
WelcomeLabel1=欢迎使用 Compare 对比大师 {#MyAppVersionLabel} 安装向导
SelectDirDesc=您想将 Compare 对比大师安装在何处？
FinishedHeadingLabel=Compare 对比大师 {#MyAppVersionLabel} 安装完成

[CustomMessages]
AdditionalIconsGroup=快捷方式：
CreateDesktopIcon=创建桌面快捷方式(&D)
IntegrationGroup=系统集成：
AddExplorerMenu=添加到资源管理器右键菜单
AssociateSession=关联 Compare 对比大师会话和工作区文件
AddToPath=添加到用户环境变量 PATH（支持在终端直接运行 Compare 命令）
LaunchProgram=安装完成后立即启动 Compare 对比大师

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIconsGroup}"
Name: "explorermenu"; Description: "{cm:AddExplorerMenu}"; GroupDescription: "{cm:IntegrationGroup}"
Name: "associate"; Description: "{cm:AssociateSession}"; GroupDescription: "{cm:IntegrationGroup}"
Name: "addtopath"; Description: "{cm:AddToPath}"; GroupDescription: "{cm:IntegrationGroup}"

[InstallDelete]
Type: filesandordirs; Name: "{app}\qml"
Type: filesandordirs; Name: "{app}\plugins"
Type: filesandordirs; Name: "{app}\translations"
Type: files; Name: "{app}\*.dll"
Type: files; Name: "{app}\Compare.exe"
Type: files; Name: "{app}\Compare.com"

[Files]
Source: "{#MyRuntimeDir}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#MyRuntimeDir}\CompareShellExt.dll"; DestDir: "{app}"; Flags: ignoreversion restartreplace uninsrestartdelete
Source: "{#MyRuntimeDir}\*"; DestDir: "{app}"; Excludes: "CompareShellExt.dll,LICENSE,portable.flag"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Compare"; Filename: "{app}\Compare.exe"
Name: "{group}\卸载 Compare"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Compare"; Filename: "{app}\Compare.exe"; Tasks: desktopicon

[Registry]
; 写入与主程序/右键扩展共享的界面语言配置键（不覆盖用户已有选择）
Root: HKCU; Subkey: "Software\LiHao\Compare\app"; ValueType: string; ValueName: "language"; ValueData: "zh_CN"; Flags: createvalueifdoesntexist

; 清理旧版静态右键菜单，避免升级后重复显示
Root: HKA; Subkey: "Software\Classes\*\shell\Compare.SelectLeft"; Flags: deletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\*\shell\Compare.CompareToLeft"; Flags: deletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\*\shell\Compare.CompareSelected"; Flags: deletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.SelectLeft"; Flags: deletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.CompareToLeft"; Flags: deletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.CompareSelected"; Flags: deletekey; Tasks: explorermenu

; Windows 10/11 原生 IExplorerCommand COM 右键扩展（与 manage_explorer_integration.ps1 保持一致）
Root: HKA; Subkey: "Software\Classes\CLSID\{{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}}"; ValueType: string; ValueName: ""; ValueData: "Compare 对比大师 现代右键扩展"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\CLSID\{{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}}\InprocServer32"; ValueType: string; ValueName: ""; ValueData: "{app}\CompareShellExt.dll"; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\CLSID\{{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}}\InprocServer32"; ValueType: string; ValueName: "ThreadingModel"; ValueData: "Apartment"; Tasks: explorermenu

Root: HKA; Subkey: "Software\Classes\*\shell\Compare.ModernMenu"; ValueType: string; ValueName: "ExplorerCommandHandler"; ValueData: "{{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}}"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\*\shell\Compare.ModernMenu"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Player"; Tasks: explorermenu

Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.ModernMenu"; ValueType: string; ValueName: "ExplorerCommandHandler"; ValueData: "{{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}}"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.ModernMenu"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Player"; Tasks: explorermenu

Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\Compare.ModernMenu"; ValueType: string; ValueName: "ExplorerCommandHandler"; ValueData: "{{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}}"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\Compare.ModernMenu"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Player"; Tasks: explorermenu

; Windows App Paths（支持 Win+R 直接输入 Compare 启动）
Root: HKA; Subkey: "Software\Microsoft\Windows\CurrentVersion\App Paths\Compare.exe"; ValueType: string; ValueName: ""; ValueData: "{app}\Compare.exe"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Microsoft\Windows\CurrentVersion\App Paths\Compare.exe"; ValueType: string; ValueName: "Path"; ValueData: "{app}"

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
var
  UpgradePage: TInputOptionWizardPage;
  ExistingVer: String;
  ExistingDir: String;
  ExistingUninstHKCU: String;
  ExistingUninstHKLM: String;
  DetectedExisting: Boolean;
  UpgradeMode: Integer;

function GetUninstallValue(RootKey: Integer; const ValueName: String): String;
var
  KeyPath: String;
  Val: String;
begin
  Result := '';
  KeyPath := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{7E8E6F2B-3F5D-4F10-A8C4-6B3E5E9F1D52}_is1';
  if RegQueryStringValue(RootKey, KeyPath, ValueName, Val) then
    Result := Val;
end;

procedure DetectExistingInstall;
begin
  ExistingUninstHKCU := GetUninstallValue(HKCU, 'UninstallString');
  ExistingUninstHKLM := GetUninstallValue(HKLM, 'UninstallString');
  DetectedExisting := (ExistingUninstHKCU <> '') or (ExistingUninstHKLM <> '');
  if ExistingUninstHKCU <> '' then
  begin
    ExistingVer := GetUninstallValue(HKCU, 'DisplayVersion');
    ExistingDir := RemoveBackslashUnlessRoot(GetUninstallValue(HKCU, 'InstallLocation'));
  end
  else if ExistingUninstHKLM <> '' then
  begin
    ExistingVer := GetUninstallValue(HKLM, 'DisplayVersion');
    ExistingDir := RemoveBackslashUnlessRoot(GetUninstallValue(HKLM, 'InstallLocation'));
  end;
  if ExistingVer = '' then
    ExistingVer := '未知版本';
  if ExistingDir = '' then
    ExistingDir := '（目录未记录）';
end;

function RunSilentUninstall(UninstStr: String): Boolean;
var
  ExePath: String;
  ResultCode: Integer;
begin
  Result := False;
  ExePath := RemoveQuotes(UninstStr);
  if (ExePath <> '') and FileExists(ExePath) then
  begin
    if Exec(ExePath, '/VERYSILENT /NORESTART /SUPPRESSMSGBOXES', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
      Result := (ResultCode = 0);
  end
  else if (ExistingDir = '') or (not FileExists(AddBackslash(ExistingDir) + 'Compare.exe')) then
  begin
    // 旧安装目录已手动删除仅剩孤立卸载注册表项，不阻断全新安装
    Result := True;
  end;
end;

function UninstallAllExisting: Boolean;
begin
  Result := True;
  if ExistingUninstHKCU <> '' then
  begin
    if not RunSilentUninstall(ExistingUninstHKCU) then
      Result := False;
  end;
  if (ExistingUninstHKLM <> '') and (ExistingUninstHKLM <> ExistingUninstHKCU) then
  begin
    if IsAdminInstallMode then
    begin
      if not RunSilentUninstall(ExistingUninstHKLM) then
        Result := False;
    end
    else
    begin
      if not WizardSilent then
        MsgBox('检测到系统级（所有用户）旧版本安装，当前非管理员模式无法卸载。请右键以管理员身份运行安装程序后再试。',
               mbError, MB_OK);
      Result := False;
    end;
  end;
end;

procedure InitializeWizard;
begin
  DetectExistingInstall;
  UpgradeMode := 0;
  UpgradePage := CreateInputOptionPage(
    wpWelcome,
    '检测到已安装的 Compare',
    '系统中已安装 Compare ' + ExistingVer + '，请选择安装方式',
    '已安装版本：Compare ' + ExistingVer + #13#10 +
    '已安装目录：' + ExistingDir + #13#10 +
    '待安装版本：Compare {#MyAppVersionLabel}' + #13#10#13#10 +
    '为避免新旧版本文件混杂，建议先卸载旧版本再安装新版（不会删除您的个人会话与工作区文件）。',
    True,
    False
  );
  UpgradePage.Add('先自动卸载旧版，再升级安装 Compare {#MyAppVersionLabel}（推荐）');
  UpgradePage.Add('仅卸载已安装的旧版本并退出向导（稍后手动重新安装）');
  UpgradePage.SelectedValueIndex := 0;
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := False;
  if PageID = UpgradePage.ID then
    Result := (not DetectedExisting) or WizardSilent;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  TargetExe: String;
  Choice: Integer;
begin
  Result := True;
  if CurPageID = UpgradePage.ID then
  begin
    UpgradeMode := UpgradePage.SelectedValueIndex;
    if UpgradeMode = 1 then
    begin
      if MsgBox('确认立即卸载已安装的 Compare ' + ExistingVer + ' 并退出本次安装向导吗？',
                mbConfirmation, MB_YESNO) = IDYES then
      begin
        if UninstallAllExisting then
        begin
          MsgBox('旧版本 Compare ' + ExistingVer + ' 已卸载完成。请重新运行安装包安装 Compare 对比大师 {#MyAppVersionLabel}。',
                 mbInformation, MB_OK);
          WizardForm.Close;
        end
        else
        begin
          MsgBox('未能完整卸载旧版本 Compare ' + ExistingVer + '，请检查权限或关闭正在运行的程序后重试。',
                 mbError, MB_OK);
        end;
      end;
      Result := False;
    end;
    Exit;
  end;

  if (CurPageID = wpSelectDir) and (not DetectedExisting) and (not WizardSilent) then
  begin
    TargetExe := AddBackslash(WizardDirValue) + 'Compare.exe';
    if FileExists(TargetExe) then
    begin
      Choice := MsgBox(
        '目标目录中已存在 Compare 程序文件：' + #13#10 +
        WizardDirValue + #13#10#13#10 +
        '继续安装将清理该目录中的旧版程序与运行时文件，并升级替换为 Compare {#MyAppVersionLabel}（不会删除您保存到其他位置的会话/工作区文件）。' + #13#10#13#10 +
        '是否继续升级安装到此目录？选择“否”可返回重新选择安装目录。',
        mbConfirmation, MB_YESNO);
      if Choice <> IDYES then
        Result := False;
    end;
  end;
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo,
  MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
var
  S: String;
begin
  S := '';
  if DetectedExisting then
  begin
    S := S + '升级与旧版处理：' + NewLine +
         Space + '已检测到 Compare ' + ExistingVer + '（' + ExistingDir + '）' + NewLine +
         Space + '安装前将先自动卸载旧版并清理旧运行时文件，再全新写入 Compare {#MyAppVersionLabel}' + NewLine + NewLine;
  end;
  if MemoDirInfo <> '' then S := S + MemoDirInfo + NewLine + NewLine;
  if MemoGroupInfo <> '' then S := S + MemoGroupInfo + NewLine + NewLine;
  if MemoTasksInfo <> '' then S := S + MemoTasksInfo + NewLine + NewLine;
  Result := S;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if DetectedExisting then
  begin
    if not WizardSilent then
      WizardForm.StatusLabel.Caption := '正在卸载旧版本 Compare ' + ExistingVer + '，请稍候...';
    if not UninstallAllExisting then
    begin
      Result := '未能完成旧版本 Compare ' + ExistingVer + ' 的卸载。为避免新旧版本双副本共存，本次安装已安全中止。请以管理员身份重试，或先手动卸载旧版本后再安装。';
    end;
  end;
end;

procedure CleanupExplorerIntegrationOnUninstall;
var
  ResultCode: Integer;
begin
  // 卸载当前用户 Windows 11 顶层右键包（如有）
  Exec(ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'),
       '-NoProfile -NonInteractive -WindowStyle Hidden -Command "Get-AppxPackage -Name ''LiHao.Compare.ShellExtension'' -ErrorAction SilentlyContinue | Remove-AppxPackage -ErrorAction SilentlyContinue"',
       '', SW_HIDE, ewWaitUntilTerminated, ResultCode);

  // 同步清理当前用户（HKCU）右键菜单注册表，避免管理员模式卸载后残留用户态菜单
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\*\shell\Compare.ModernMenu');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\Directory\shell\Compare.ModernMenu');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\Directory\Background\shell\Compare.ModernMenu');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\CLSID\{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\*\shell\Compare.SelectLeft');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\*\shell\Compare.CompareToLeft');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\*\shell\Compare.CompareSelected');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\Directory\shell\Compare.SelectLeft');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\Directory\shell\Compare.CompareToLeft');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\Directory\shell\Compare.CompareSelected');

  // 清理右键“选择左侧”暂存路径，避免残留孤立注册表值
  RegDeleteValue(HKCU, 'Software\LiHao\Compare\explorer', 'selectedLeftPath');
  RegDeleteValue(HKCU, 'Software\LiHao\Compare', 'explorer\selectedLeftPath');
end;

function NormalizePathEntry(const Value: String): String;
begin
  Result := RemoveBackslashUnlessRoot(Trim(Value));
end;

procedure AddDirToUserPath(const DirPath: String);
var
  OrigPath, Rest, Entry, NormTarget, CleanPath: String;
  SemiPos: Integer;
  Found: Boolean;
begin
  NormTarget := NormalizePathEntry(DirPath);
  if NormTarget = '' then
    Exit;
  OrigPath := '';
  RegQueryStringValue(HKCU, 'Environment', 'Path', OrigPath);
  Rest := OrigPath;
  CleanPath := '';
  Found := False;
  while Rest <> '' do
  begin
    SemiPos := Pos(';', Rest);
    if SemiPos > 0 then
    begin
      Entry := Copy(Rest, 1, SemiPos - 1);
      Delete(Rest, 1, SemiPos);
    end
    else
    begin
      Entry := Rest;
      Rest := '';
    end;
    Entry := Trim(Entry);
    if Entry = '' then
      Continue;
    if CompareText(NormalizePathEntry(Entry), NormTarget) = 0 then
      Found := True;
    if CleanPath <> '' then
      CleanPath := CleanPath + ';';
    CleanPath := CleanPath + Entry;
  end;
  if not Found then
  begin
    if CleanPath <> '' then
      CleanPath := CleanPath + ';';
    CleanPath := CleanPath + NormTarget;
    RegWriteExpandStringValue(HKCU, 'Environment', 'Path', CleanPath);
  end;
end;

procedure RemoveDirFromUserPath(const DirPath: String);
var
  OrigPath, Rest, Entry, NormTarget, NewPath: String;
  SemiPos: Integer;
  Removed: Boolean;
begin
  NormTarget := NormalizePathEntry(DirPath);
  if NormTarget = '' then
    Exit;
  if not RegQueryStringValue(HKCU, 'Environment', 'Path', OrigPath) then
    Exit;
  Rest := OrigPath;
  NewPath := '';
  Removed := False;
  while Rest <> '' do
  begin
    SemiPos := Pos(';', Rest);
    if SemiPos > 0 then
    begin
      Entry := Copy(Rest, 1, SemiPos - 1);
      Delete(Rest, 1, SemiPos);
    end
    else
    begin
      Entry := Rest;
      Rest := '';
    end;
    Entry := Trim(Entry);
    if Entry = '' then
      Continue;
    if CompareText(NormalizePathEntry(Entry), NormTarget) = 0 then
    begin
      Removed := True;
      Continue;
    end;
    if NewPath <> '' then
      NewPath := NewPath + ';';
    NewPath := NewPath + Entry;
  end;
  if Removed then
    RegWriteExpandStringValue(HKCU, 'Environment', 'Path', NewPath);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and WizardIsTaskSelected('addtopath') then
  begin
    AddDirToUserPath(ExpandConstant('{app}'));
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
  begin
    CleanupExplorerIntegrationOnUninstall;
    RemoveDirFromUserPath(ExpandConstant('{app}'));
  end;
end;
