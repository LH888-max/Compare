#ifndef MyAppVersion
  #define MyAppVersion "9.2.0"
#endif
#ifndef MyAppVersionLabel
  #define MyAppVersionLabel "v9.2.0"
#endif
#ifndef MyAppBuild
  #define MyAppBuild "20270102_100500"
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
  #define MyOutputBaseFilename "Compare_v9.2.0_Setup_x64"
#endif
#ifndef MyAppId
  #define MyAppId "{{7E8E6F2B-3F5D-4F10-A8C4-6B3E5E9F1D52}"
#endif
#ifndef MyAppIdRaw
  #define MyAppIdRaw "{7E8E6F2B-3F5D-4F10-A8C4-6B3E5E9F1D52}"
#endif
#ifndef MyE2ESandbox
  #define MyE2ESandbox "0"
#endif

[Setup]
AppId={#MyAppId}
#ifdef MySignTool
SignTool={#MySignTool}
SignedUninstaller=yes
#endif
AppName={cm:AppDisplayName}
AppVersion={#MyAppVersionLabel}
AppVerName={cm:AppDisplayName} {#MyAppVersionLabel}
AppPublisher={cm:AppPublisherName}
DefaultDirName={autopf}\Compare
DefaultGroupName={cm:AppDisplayName}
AllowNoIcons=yes
ShowLanguageDialog=no
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=commandline
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#MyOutputDir}
OutputBaseFilename={#MyOutputBaseFilename}
SetupIconFile={#MyIconFile}
UninstallDisplayIcon={app}\Compare.exe
UninstallDisplayName={cm:AppDisplayName} {#MyAppVersionLabel}
Compression=lzma2/ultra64
SolidCompression=yes
LZMANumBlockThreads=8
WizardStyle=modern dynamic
WizardImageFile=assets\wizard_side_light_100.bmp,assets\wizard_side_light_150.bmp,assets\wizard_side_light_200.bmp
WizardImageFileDynamicDark=assets\wizard_side_dark_100.bmp,assets\wizard_side_dark_150.bmp,assets\wizard_side_dark_200.bmp
WizardSmallImageFile=assets\wizard_small_light_100.bmp,assets\wizard_small_light_150.bmp,assets\wizard_small_light_200.bmp
WizardSmallImageFileDynamicDark=assets\wizard_small_dark_100.bmp,assets\wizard_small_dark_150.bmp,assets\wizard_small_dark_200.bmp
WizardImageStretch=no
DisableProgramGroupPage=yes
DisableReadyPage=yes
DisableReadyMemo=yes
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
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
chinesesimplified.SetupAppTitle=安装 - Compare 对比大师 {#MyAppVersionLabel}
chinesesimplified.SetupWindowTitle=安装 - Compare 对比大师 {#MyAppVersionLabel}
chinesesimplified.UninstallAppTitle=卸载 - Compare 对比大师
chinesesimplified.UninstallAppFullTitle=卸载 Compare 对比大师 {#MyAppVersionLabel}
chinesesimplified.WelcomeLabel1=欢迎使用 Compare 对比大师 {#MyAppVersionLabel} 安装向导
chinesesimplified.WelcomeLabel2=即将为您安装纯本地文件与文件夹对比、合并与同步工具 Compare 对比大师 {#MyAppVersionLabel}。%n%n全程离线运行，无广告、无后台驻留。点击“下一步”选择安装位置即可快速完成。
chinesesimplified.SelectDirDesc=您想将 Compare 对比大师安装在何处？
chinesesimplified.FinishedHeadingLabel=Compare 对比大师 {#MyAppVersionLabel} 安装完成
english.SetupAppTitle=Setup - Compare {#MyAppVersionLabel}
english.SetupWindowTitle=Setup - Compare {#MyAppVersionLabel}
english.UninstallAppTitle=Uninstall - Compare
english.UninstallAppFullTitle=Uninstall Compare {#MyAppVersionLabel}
english.WelcomeLabel1=Welcome to the Compare {#MyAppVersionLabel} Setup Wizard
english.WelcomeLabel2=This will install Compare {#MyAppVersionLabel}, a pure local file and folder comparison, merge, and sync tool, on your computer.%n%nClick Next to choose the installation folder and optional system integrations.
english.SelectDirDesc=Where should Compare be installed?
english.FinishedHeadingLabel=Completing the Compare {#MyAppVersionLabel} Setup Wizard

[CustomMessages]
chinesesimplified.AppDisplayName=Compare 对比大师
chinesesimplified.AppPublisherName=李昊
chinesesimplified.AdditionalIconsGroup=快捷方式：
chinesesimplified.CreateDesktopIcon=创建桌面快捷方式(&D)
chinesesimplified.IntegrationGroup=系统集成：
chinesesimplified.AddExplorerMenu=添加到资源管理器右键菜单
chinesesimplified.AssociateSession=关联 Compare 对比大师会话和工作区文件
chinesesimplified.AddToPath=添加到用户环境变量 PATH（支持在终端直接运行 Compare 命令）
chinesesimplified.LaunchProgram=安装完成后立即启动 Compare 对比大师
chinesesimplified.UninstallShortcutName=卸载 Compare
chinesesimplified.ShellExtDesc=Compare 对比大师 现代右键扩展
chinesesimplified.SessionFileDesc=Compare 会话文件
chinesesimplified.WorkspaceFileDesc=Compare 工作区文件
chinesesimplified.UnknownVersion=未知版本
chinesesimplified.UnknownDir=（目录未记录）
chinesesimplified.AdminRequiredUninstall=检测到系统级（所有用户）旧版本安装，当前非管理员模式无法卸载。请右键以管理员身份运行安装程序后再试。
chinesesimplified.UpgradeTitle=检测到已安装的 Compare
chinesesimplified.UpgradeSubTitle=系统中已安装 Compare %1，请选择安装方式
chinesesimplified.UpgradeDesc=已安装版本：Compare %1%n已安装目录：%2%n待安装版本：Compare {#MyAppVersionLabel}%n%n为避免新旧版本文件混杂，建议先卸载旧版本再安装新版（不会删除您的个人会话与工作区文件）。
chinesesimplified.UpgradeOptUpgrade=先自动卸载旧版，再升级安装 Compare {#MyAppVersionLabel}（推荐）
chinesesimplified.UpgradeOptUninstallOnly=仅卸载已安装的旧版本并退出向导（稍后手动重新安装）
chinesesimplified.ConfirmUninstallOnly=确认立即卸载已安装的 Compare %1 并退出本次安装向导吗？
chinesesimplified.UninstallDoneExit=旧版本 Compare %1 已卸载完成。请重新运行安装包安装 Compare 对比大师 {#MyAppVersionLabel}。
chinesesimplified.UninstallFailedRetry=未能完整卸载旧版本 Compare %1，请检查权限或关闭正在运行的程序后重试。
chinesesimplified.DirExistsConfirm=目标目录中已存在 Compare 程序文件：%n%1%n%n继续安装将清理该目录中的旧版程序与运行时文件，并升级替换为 Compare {#MyAppVersionLabel}（不会删除您保存到其他位置的会话/工作区文件）。%n%n是否继续升级安装到此目录？选择“否”可返回重新选择安装目录。
chinesesimplified.StatusUninstallingOld=正在卸载旧版本 Compare %1，请稍候...
chinesesimplified.AbortUninstallFailed=未能完成旧版本 Compare %1 的卸载。为避免新旧版本双副本共存，本次安装已安全中止。请以管理员身份重试，或先手动卸载旧版本后再安装。
chinesesimplified.UninstallCleanupTitle=保留或清除个人数据
chinesesimplified.UninstallCleanupDesc=Compare 对比大师程序已卸载。您可以选择是否同时清除个人设置与已保存的会话数据：
chinesesimplified.UninstallCleanupCheck=同时清除我的个人设置、快捷键与已保存会话（不勾选则保留，方便日后重装直接恢复）
chinesesimplified.UninstallCleanupOk=完成

english.AppDisplayName=Compare
english.AppPublisherName=Li Hao
english.AdditionalIconsGroup=Additional shortcuts:
english.CreateDesktopIcon=Create a &desktop shortcut
english.IntegrationGroup=System integration:
english.AddExplorerMenu=Add to Windows Explorer context menu
english.AssociateSession=Associate Compare session and workspace files
english.AddToPath=Add to user PATH environment variable (run Compare directly in terminal)
english.LaunchProgram=Launch Compare after installation
english.UninstallShortcutName=Uninstall Compare
english.ShellExtDesc=Compare Modern Context Menu Extension
english.SessionFileDesc=Compare Session File
english.WorkspaceFileDesc=Compare Workspace File
english.UnknownVersion=Unknown version
english.UnknownDir=(directory not recorded)
english.AdminRequiredUninstall=A system-wide (all users) previous installation was detected, which cannot be removed without administrator privileges. Please right-click the installer and run as administrator.
english.UpgradeTitle=Existing Compare Installation Detected
english.UpgradeSubTitle=Compare %1 is already installed. Choose how to proceed
english.UpgradeDesc=Installed version: Compare %1%nInstalled folder: %2%nNew version: Compare {#MyAppVersionLabel}%n%nTo avoid mixing old and new runtime files, uninstalling the previous version first is recommended (your personal sessions and workspaces will be preserved).
english.UpgradeOptUpgrade=Automatically uninstall previous version and upgrade to Compare {#MyAppVersionLabel} (Recommended)
english.UpgradeOptUninstallOnly=Uninstall previous version only and exit Setup
english.ConfirmUninstallOnly=Uninstall the existing Compare %1 now and exit this Setup Wizard?
english.UninstallDoneExit=Previous version Compare %1 has been uninstalled. Run Setup again to install Compare {#MyAppVersionLabel}.
english.UninstallFailedRetry=Failed to completely uninstall Compare %1. Please check permissions or close running instances and try again.
english.DirExistsConfirm=Compare program files already exist in the destination folder:%n%1%n%nContinuing will replace old program and runtime files with Compare {#MyAppVersionLabel} (your session/workspace files elsewhere will not be affected).%n%nContinue installing to this folder? Choose No to select another folder.
english.StatusUninstallingOld=Uninstalling previous version Compare %1, please wait...
english.AbortUninstallFailed=Failed to uninstall previous version Compare %1. Setup has been safely aborted to prevent duplicate installations. Please retry as administrator or uninstall the old version manually first.
english.UninstallCleanupTitle=Keep or Remove Personal Data
english.UninstallCleanupDesc=Compare has been uninstalled. Choose whether to also remove your personal settings and saved sessions:
english.UninstallCleanupCheck=Also remove my personal settings, shortcuts, and saved session data (leave unchecked to keep them for future reinstalls)
english.UninstallCleanupOk=Finish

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
Name: "{group}\{cm:UninstallShortcutName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Compare"; Filename: "{app}\Compare.exe"; Tasks: desktopicon

[Registry]
#if MyE2ESandbox != "1"
; 写入与主程序/右键扩展共享的界面语言配置键（不覆盖用户已有选择）
Root: HKCU; Subkey: "Software\LiHao\Compare\app"; ValueType: string; ValueName: "language"; ValueData: "zh_CN"; Flags: createvalueifdoesntexist; Languages: chinesesimplified
Root: HKCU; Subkey: "Software\LiHao\Compare\app"; ValueType: string; ValueName: "language"; ValueData: "en_US"; Flags: createvalueifdoesntexist; Languages: english
#endif

; Windows 10/11 原生 IExplorerCommand COM 右键扩展（与 manage_explorer_integration.ps1 保持一致）
Root: HKA; Subkey: "Software\Classes\CLSID\{{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}}"; ValueType: string; ValueName: ""; ValueData: "{cm:ShellExtDesc}"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\CLSID\{{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}}\InprocServer32"; ValueType: string; ValueName: ""; ValueData: "{app}\CompareShellExt.dll"; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\CLSID\{{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}}\InprocServer32"; ValueType: string; ValueName: "ThreadingModel"; ValueData: "Apartment"; Tasks: explorermenu

Root: HKA; Subkey: "Software\Classes\*\shell\Compare.ModernMenu"; ValueType: string; ValueName: "ExplorerCommandHandler"; ValueData: "{{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}}"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\*\shell\Compare.ModernMenu"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Player"; Tasks: explorermenu

Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.ModernMenu"; ValueType: string; ValueName: "ExplorerCommandHandler"; ValueData: "{{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}}"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\Compare.ModernMenu"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Player"; Tasks: explorermenu

Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\Compare.ModernMenu"; ValueType: string; ValueName: "ExplorerCommandHandler"; ValueData: "{{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}}"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\Compare.ModernMenu"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Player"; Tasks: explorermenu

#if MyE2ESandbox != "1"
; Windows App Paths（支持 Win+R 直接输入 Compare 启动）
Root: HKA; Subkey: "Software\Microsoft\Windows\CurrentVersion\App Paths\Compare.exe"; ValueType: string; ValueName: ""; ValueData: "{app}\Compare.exe"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Microsoft\Windows\CurrentVersion\App Paths\Compare.exe"; ValueType: string; ValueName: "Path"; ValueData: "{app}"
#endif

; .bfcsession 会话文件关联
Root: HKA; Subkey: "Software\Classes\.bfcsession"; ValueType: string; ValueName: ""; ValueData: "Compare.SessionFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Compare.SessionFile"; ValueType: string; ValueName: ""; ValueData: "{cm:SessionFileDesc}"; Flags: uninsdeletekey; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Compare.SessionFile\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: """{app}\Compare.exe"",0"; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Compare.SessionFile\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\Compare.exe"" ""%1"""; Tasks: associate

; .bfcworkspace 工作区文件关联
Root: HKA; Subkey: "Software\Classes\.bfcworkspace"; ValueType: string; ValueName: ""; ValueData: "Compare.WorkspaceFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Compare.WorkspaceFile"; ValueType: string; ValueName: ""; ValueData: "{cm:WorkspaceFileDesc}"; Flags: uninsdeletekey; Tasks: associate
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
  KeyPath := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#MyAppIdRaw}_is1';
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
    ExistingVer := CustomMessage('UnknownVersion');
  if ExistingDir = '' then
    ExistingDir := CustomMessage('UnknownDir');
end;

function RunSilentUninstall(UninstStr: String): Boolean;
var
  ExePath: String;
  ResultCode: Integer;
  WaitLoops: Integer;
begin
  Result := False;
  ExePath := RemoveQuotes(UninstStr);
  if (ExePath <> '') and FileExists(ExePath) then
  begin
    if Exec(ExePath, '/VERYSILENT /NORESTART /SUPPRESSMSGBOXES', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
    begin
      Result := (ResultCode = 0);
      if Result then
      begin
        // Inno unins000.exe spawns a temp self-deleter after exiting; wait briefly so upgrade reuses unins000 cleanly
        WaitLoops := 0;
        while FileExists(ExePath) and (WaitLoops < 50) do
        begin
          Sleep(100);
          WaitLoops := WaitLoops + 1;
        end;
      end;
    end;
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
        MsgBox(CustomMessage('AdminRequiredUninstall'),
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
    CustomMessage('UpgradeTitle'),
    FmtMessage(CustomMessage('UpgradeSubTitle'), [ExistingVer]),
    FmtMessage(CustomMessage('UpgradeDesc'), [ExistingVer, ExistingDir]),
    True,
    False
  );
  UpgradePage.Add(CustomMessage('UpgradeOptUpgrade'));
  UpgradePage.Add(CustomMessage('UpgradeOptUninstallOnly'));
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
      if MsgBox(FmtMessage(CustomMessage('ConfirmUninstallOnly'), [ExistingVer]),
                mbConfirmation, MB_YESNO) = IDYES then
      begin
        if UninstallAllExisting then
        begin
          MsgBox(FmtMessage(CustomMessage('UninstallDoneExit'), [ExistingVer]),
                 mbInformation, MB_OK);
          WizardForm.Close;
        end
        else
        begin
          MsgBox(FmtMessage(CustomMessage('UninstallFailedRetry'), [ExistingVer]),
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
        FmtMessage(CustomMessage('DirExistsConfirm'), [WizardDirValue]),
        mbConfirmation, MB_YESNO);
      if Choice <> IDYES then
        Result := False;
    end;
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if DetectedExisting then
  begin
    if not WizardSilent then
      WizardForm.StatusLabel.Caption := FmtMessage(CustomMessage('StatusUninstallingOld'), [ExistingVer]);
    if not UninstallAllExisting then
    begin
      Result := FmtMessage(CustomMessage('AbortUninstallFailed'), [ExistingVer]);
    end;
  end;
end;

procedure CleanupExplorerIntegrationOnUninstall;
var
  ResultCode: Integer;
begin
#if MyE2ESandbox == "1"
  ResultCode := 0;
  Exit;
#endif
  // 卸载当前用户 Windows 11 顶层右键包（如有）
  Exec(ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'),
       '-NoProfile -NonInteractive -WindowStyle Hidden -Command "Get-AppxPackage -Name ''LiHao.Compare.ShellExtension'' -ErrorAction SilentlyContinue | Remove-AppxPackage -ErrorAction SilentlyContinue"',
       '', SW_HIDE, ewWaitUntilTerminated, ResultCode);

  // 同步清理当前用户（HKCU）右键菜单注册表，避免管理员模式卸载后残留用户态菜单
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\*\shell\Compare.ModernMenu');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\Directory\shell\Compare.ModernMenu');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\Directory\Background\shell\Compare.ModernMenu');
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\Classes\CLSID\{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}');

  // 清理右键“选择左侧”暂存路径，避免残留孤立注册表值
  RegDeleteValue(HKCU, 'Software\LiHao\Compare\explorer', 'selectedLeftPath');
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

procedure PromptRemoveUserDataOnUninstall;
var
  Form: TSetupForm;
  DescLabel: TNewStaticText;
  RemoveCheck: TNewCheckBox;
  OkButton: TNewButton;
begin
#if MyE2ESandbox == "1"
  Exit;
#endif
  if UninstallSilent then
    Exit;

  Form := CreateCustomForm(ScaleX(440), ScaleY(176), False, True);
  try
    Form.Caption := CustomMessage('UninstallCleanupTitle');
    Form.Position := poScreenCenter;

    DescLabel := TNewStaticText.Create(Form);
    DescLabel.Parent := Form;
    DescLabel.Left := ScaleX(18);
    DescLabel.Top := ScaleY(16);
    DescLabel.Width := Form.ClientWidth - ScaleX(36);
    DescLabel.Height := ScaleY(44);
    DescLabel.WordWrap := True;
    DescLabel.Caption := CustomMessage('UninstallCleanupDesc');

    RemoveCheck := TNewCheckBox.Create(Form);
    RemoveCheck.Parent := Form;
    RemoveCheck.Left := ScaleX(18);
    RemoveCheck.Top := ScaleY(68);
    RemoveCheck.Width := Form.ClientWidth - ScaleX(36);
    RemoveCheck.Height := ScaleY(44);
    RemoveCheck.WordWrap := True;
    RemoveCheck.Checked := False;
    RemoveCheck.Caption := CustomMessage('UninstallCleanupCheck');

    OkButton := TNewButton.Create(Form);
    OkButton.Parent := Form;
    OkButton.Width := ScaleX(92);
    OkButton.Height := ScaleY(28);
    OkButton.Left := Form.ClientWidth - OkButton.Width - ScaleX(18);
    OkButton.Top := Form.ClientHeight - OkButton.Height - ScaleY(16);
    OkButton.Caption := CustomMessage('UninstallCleanupOk');
    OkButton.ModalResult := mrOk;
    OkButton.Default := True;
    OkButton.Cancel := True;

    Form.ShowModal;
    if RemoveCheck.Checked then
    begin
      RegDeleteKeyIncludingSubkeys(HKCU, 'Software\LiHao\Compare');
      DelTree(ExpandConstant('{localappdata}\LiHao\Compare'), True, True, True);
      DelTree(ExpandConstant('{userappdata}\LiHao\Compare'), True, True, True);
    end;
  finally
    Form.Free;
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
  begin
    CleanupExplorerIntegrationOnUninstall;
    RemoveDirFromUserPath(ExpandConstant('{app}'));
    PromptRemoveUserDataOnUninstall;
  end;
end;
