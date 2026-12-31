#include "windowmenuactionbinder.h"
#include "workflowux.h"

#include "apptheme.h"
#include "workflowux.h"
#include "cmdpalette.h"
#include "workflowux.h"
#include "formatregistry.h"
#include "workflowux.h"
#include "helpdialog.h"
#include "workflowux.h"
#include "iworkflowpage.h"
#include "workflowux.h"
#include "sessiondefaults.h"
#include "workflowux.h"
#include "titlebar.h"
#include "workflowux.h"
#include "workflowfactory.h"
#include "workflowux.h"
#include "i18n.h"
#include "workflowux.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QShortcut>
#include <QTabBar>
#include <QToolButton>

namespace {


void describeAction(QAction* action, const QString& objectName, const QString& description)
{
    action->setObjectName(objectName);
    action->setToolTip(description);
    action->setStatusTip(description);
    action->setWhatsThis(description);
}

} // namespace

WindowMenuActionBinder::WindowMenuActionBinder(QMainWindow* owner,
                                               TabSessionStore* store,
                                               Callbacks callbacks)
    : QObject(owner), owner_(owner), store_(store), callbacks_(std::move(callbacks))
{
}

bool WindowMenuActionBinder::hasVisibleAction(const QMenu* menu)
{
    if (!menu) return false;
    for (QAction* act : menu->actions()) {
        if (!act || act->isSeparator() || !act->isVisible()) continue;
        if (QMenu* sub = act->menu()) {
            if (hasVisibleAction(sub)) return true;
        } else {
            return true;
        }
    }
    return false;
}

void WindowMenuActionBinder::registerMenuShortcuts(QMenu* menu)
{
    if (!menu || !owner_) return;
    for (QAction* act : menu->actions()) {
        if (!act) continue;
        if (QMenu* sub = act->menu()) {
            registerMenuShortcuts(sub);
        } else if (!act->shortcut().isEmpty() && !owner_->actions().contains(act)) {
            owner_->addAction(act);
        }
    }
}

void WindowMenuActionBinder::buildMenusAndShortcuts()
{
    if (!owner_) return;

    saveSessionAction_ = new QAction(i18n::tr("保存会话"), owner_);
    saveSessionAsAction_ = new QAction(i18n::tr("会话另存为"), owner_);
    exportScriptAction_ = new QAction(i18n::tr("导出为自动化脚本 (@script.txt)..."), owner_);
    loadSessionAction_ = new QAction(i18n::tr("载入会话"), owner_);
    lockSessionAction_ = new QAction(i18n::tr("锁定会话"), owner_);
    saveWorkspaceAction_ = new QAction(i18n::tr("保存完整工作区"), owner_);
    loadWorkspaceAction_ = new QAction(i18n::tr("载入完整工作区"), owner_);
    binaryCompareAction_ = new QAction(i18n::tr("二进制比较"), owner_);
    folderCompareAction_ = new QAction(i18n::tr("比较文件夹"), owner_);
    textCompareAction_ = new QAction(i18n::tr("比较文本"), owner_);
    clipboardCompareAction_ = new QAction(i18n::tr("剪贴板比较"), owner_);
    textMergeAction_ = new QAction(i18n::tr("三方合并文本"), owner_);
    folderMergeAction_ = new QAction(i18n::tr("三方合并文件夹"), owner_);
    imageCompareAction_ = new QAction(i18n::tr("比较图像"), owner_);
    archiveCompareAction_ = new QAction(i18n::tr("比较压缩包 (ZIP/TAR/GZ/7z/RAR)"), owner_);
    tableCompareAction_ = new QAction(i18n::tr("比较 CSV / TSV / HTML / XLSX 表格"), owner_);
    executableCompareAction_ = new QAction(i18n::tr("比较 EXE/DLL 版本信息"), owner_);
    mediaCompareAction_ = new QAction(i18n::tr("比较音频媒体标签"), owner_);
    registryCompareAction_ = new QAction(i18n::tr("比较 .reg 注册表导出"), owner_);
    workbenchAction_ = new QAction(i18n::tr("主页"), owner_);
    viewRecompareAction_ = new QAction(i18n::tr("重新比较"), owner_);
    nextFileAction_ = new QAction(i18n::tr("下一差异文件"), owner_);
    prevFileAction_ = new QAction(i18n::tr("上一差异文件"), owner_);
    parentDirAction_ = new QAction(i18n::tr("返回父文件夹"), owner_);
    copyRightNextAction_ = new QAction(i18n::tr("复制到右侧并打开下一差异文件"), owner_);
    copyLeftNextAction_ = new QAction(i18n::tr("复制到左侧并打开下一差异文件"), owner_);

    QAction* helpAction = new QAction(i18n::tr("使用帮助"), owner_);
    QAction* aboutAction = new QAction(i18n::tr("关于 Compare"), owner_);
    QAction* settingsAction = new QAction(i18n::tr("设置"), owner_);
    helpAction_ = helpAction;
    aboutAction_ = aboutAction;
    settingsAction_ = settingsAction;
    describeAction(viewRecompareAction_, QStringLiteral("viewRecompareAction"),
                   i18n::tr("按当前视图的输入和规则重新比较；三方合并/同步保留各自确认流程。"));
    viewRecompareAction_->setProperty("viewActionModel", true);
    viewRecompareAction_->setProperty("commandId", QStringLiteral("recompare"));
    viewRecompareAction_->setVisible(false);
    helpAction->setObjectName(QStringLiteral("helpAction"));
    aboutAction->setObjectName(QStringLiteral("aboutAction"));
    settingsAction->setObjectName(QStringLiteral("settingsAction"));

    QAction* cmdPaletteAction = new QAction(i18n::tr("命令面板"), owner_);
    cmdPaletteAction->setObjectName(QStringLiteral("cmdPaletteAction"));
    workflowux::bindCustomShortcut(cmdPaletteAction, QStringLiteral("cmdPalette"),
                                   QKeySequence(QStringLiteral("Ctrl+K")));
    cmdPaletteAction->setShortcutContext(Qt::WindowShortcut);
    owner_->addAction(cmdPaletteAction);
    connect(cmdPaletteAction, &QAction::triggered, owner_, [this]() {
        if (callbacks_.showCmdPalette) callbacks_.showCmdPalette();
    });
    workflowux::bindCustomShortcut(helpAction, QStringLiteral("showHelp"), QKeySequence::HelpContents);

    auto makeShortcut = [this](const QKeySequence& seq, const QString& id, const std::function<void()>& fn) {
        auto* sc = new QShortcut(seq, owner_);
        if (!id.isEmpty()) workflowux::bindCustomShortcut(sc, id, seq);
        sc->setContext(Qt::WindowShortcut);
        connect(sc, &QShortcut::activated, owner_, fn);
    };
    makeShortcut(QKeySequence::Save, QStringLiteral("saveActive"), [this]() { if (callbacks_.saveActiveOrSession) callbacks_.saveActiveOrSession(); });
    makeShortcut(QKeySequence(QStringLiteral("Ctrl+T")), QStringLiteral("newTab"), [this]() { if (callbacks_.newTab) callbacks_.newTab(); });
    makeShortcut(QKeySequence::Print, QStringLiteral("printPreview"), [this]() { if (callbacks_.printActivePage) callbacks_.printActivePage(false); });
    makeShortcut(QKeySequence(QStringLiteral("Ctrl+W")), QStringLiteral("closeTab"), [this]() { if (callbacks_.closeActiveTab) callbacks_.closeActiveTab(); });
    makeShortcut(QKeySequence(QStringLiteral("Ctrl+Tab")), QStringLiteral("nextTab"), [this]() { if (callbacks_.cycleTab) callbacks_.cycleTab(1); });
    makeShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Tab")), QStringLiteral("prevTab"), [this]() { if (callbacks_.cycleTab) callbacks_.cycleTab(-1); });
    makeShortcut(QKeySequence(QStringLiteral("Ctrl+R")), QStringLiteral("recompareAlt"), [this]() { if (callbacks_.recompareActive) callbacks_.recompareActive(); });
    makeShortcut(QKeySequence(QStringLiteral("Ctrl+L")), QStringLiteral("focusInput"), [this]() { if (callbacks_.focusPrimaryInput) callbacks_.focusPrimaryInput(); });
    makeShortcut(QKeySequence(QStringLiteral("Ctrl+N")), QStringLiteral("newWindow"), [this]() { if (callbacks_.openNewWindow) callbacks_.openNewWindow(); });
    makeShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+P")), {}, [this]() { if (callbacks_.showCmdPalette) callbacks_.showCmdPalette(); });

    workflowux::bindCustomShortcut(loadSessionAction_, QStringLiteral("loadSession"), QKeySequence(i18n::tr("Ctrl+O")));
    workflowux::bindCustomShortcut(saveWorkspaceAction_, QStringLiteral("saveWorkspace"), QKeySequence(i18n::tr("Ctrl+Alt+S")));
    workflowux::bindCustomShortcut(loadWorkspaceAction_, QStringLiteral("loadWorkspace"), QKeySequence(i18n::tr("Ctrl+Alt+O")));
    describeAction(saveWorkspaceAction_, QStringLiteral("saveWorkspaceAction"), i18n::tr("保存当前全部会话和窗口状态为完整工作区。"));
    describeAction(loadWorkspaceAction_, QStringLiteral("loadWorkspaceAction"), i18n::tr("载入完整工作区并恢复其中的会话。"));
    describeAction(saveSessionAction_, QStringLiteral("saveSessionAction"), i18n::tr("保存当前会话，便于以后继续载入。"));
    describeAction(saveSessionAsAction_, QStringLiteral("saveSessionAsAction"), i18n::tr("把当前会话另存为新的会话文件。"));
    describeAction(exportScriptAction_, QStringLiteral("exportScriptAction"), i18n::tr("将当前比较会话导出为可由命令行自动执行的 @script.txt 脚本。"));
    exportScriptAction_->setEnabled(false);
    describeAction(loadSessionAction_, QStringLiteral("loadSessionAction"), i18n::tr("载入已有 Compare 会话文件。"));
    describeAction(lockSessionAction_, QStringLiteral("lockSessionAction"), i18n::tr("锁定或解锁当前会话，避免误改参数。"));
    describeAction(binaryCompareAction_, QStringLiteral("binaryCompareAction"), i18n::tr("新建二进制/十六进制比较会话，支持超大文件逐字节比较与十六进制编辑。"));
    describeAction(folderCompareAction_, QStringLiteral("folderCompareAction"), i18n::tr("新建递归文件夹比较会话；文件夹同步预览在此页面内打开。"));
    describeAction(textCompareAction_, QStringLiteral("textCompareAction"), i18n::tr("新建文本比较会话，自动识别编码并支持双栏高亮编辑。"));
    describeAction(clipboardCompareAction_, QStringLiteral("clipboardCompareAction"), i18n::tr("新建剪贴板文本比较会话；直接粘贴两段文本即时对比，无需先保存为文件。"));
    describeAction(textMergeAction_, QStringLiteral("textMergeAction"), i18n::tr("新建三方文本合并会话；选择基准、左侧和右侧文本。"));
    describeAction(folderMergeAction_, QStringLiteral("folderMergeAction"), i18n::tr("新建三方文件夹合并会话；输出到独立空目录。"));
    describeAction(imageCompareAction_, QStringLiteral("imageCompareAction"), i18n::tr("新建图像像素比较会话，支持 PNG、JPG、BMP、GIF、TIFF、WebP、SVG 等常见图像格式。"));
    describeAction(archiveCompareAction_, QStringLiteral("archiveCompareAction"), i18n::tr("新建压缩包比较会话（支持 ZIP/ZIP64、TAR、TAR.GZ/GZ、7z、RAR 条目比较与内容下钻，以及 ZIP/TAR 写入同步与删除）。"));
    describeAction(tableCompareAction_, QStringLiteral("tableCompareAction"), i18n::tr("新建 CSV/TSV/XLSX/XLS/ODS/HTML/JSONL/SQLite 表格比较会话。"));
    describeAction(executableCompareAction_, QStringLiteral("executableCompareAction"), i18n::tr("新建 EXE/DLL 版本信息比较会话；比较元数据，不比较完整程序字节。"));
    describeAction(mediaCompareAction_, QStringLiteral("mediaCompareAction"), i18n::tr("新建媒体标签比较会话；比较标签和流信息，不比较音频波形。"));
    describeAction(registryCompareAction_, QStringLiteral("registryCompareAction"), i18n::tr("新建注册表比较会话，支持 .reg 导出文件与 Windows 本机注册表只读快照对比（绝不写入系统注册表）。"));

    describeAction(nextFileAction_, QStringLiteral("nextDiffFileAction"), i18n::tr("在当前子会话中原地切换到父文件夹的下一个差异或单侧文件。"));
    describeAction(prevFileAction_, QStringLiteral("prevDiffFileAction"), i18n::tr("在当前子会话中原地切换到父文件夹的上一个差异或单侧文件。"));
    describeAction(parentDirAction_, QStringLiteral("parentFolderAction"), i18n::tr("返回当前子会话所属的父文件夹比较并定位到当前文件。"));
    describeAction(copyRightNextAction_, QStringLiteral("copyToRightNextAction"), i18n::tr("安全复制当前文件到右侧，并自动打开父文件夹的下一差异文件。"));
    describeAction(copyLeftNextAction_, QStringLiteral("copyToLeftNextAction"), i18n::tr("安全复制当前文件到左侧，并自动打开父文件夹的下一差异文件。"));
    workflowux::bindCustomShortcut(nextFileAction_, QStringLiteral("nextDiffFile"), QKeySequence(QStringLiteral("Ctrl+M")));
    workflowux::bindCustomShortcut(prevFileAction_, QStringLiteral("prevDiffFile"), QKeySequence(QStringLiteral("Ctrl+Alt+M")));
    workflowux::bindCustomShortcut(parentDirAction_, QStringLiteral("parentFolder"), QKeySequence(QStringLiteral("Alt+Up")));
    workflowux::bindCustomShortcut(copyRightNextAction_, QStringLiteral("copyRightNext"), QKeySequence(QStringLiteral("Alt+Shift+R")));
    workflowux::bindCustomShortcut(copyLeftNextAction_, QStringLiteral("copyLeftNext"), QKeySequence(QStringLiteral("Alt+Shift+L")));
    for (QAction* act : {nextFileAction_, prevFileAction_, parentDirAction_, copyRightNextAction_, copyLeftNextAction_}) {
        act->setShortcutContext(Qt::WindowShortcut);
        act->setEnabled(false);
        act->setVisible(false);
    }

    updateFormatActions();
    lockSessionAction_->setCheckable(true);
    lockSessionAction_->setEnabled(false);
    workflowux::bindCustomShortcut(folderCompareAction_, QStringLiteral("folderCompare"), QKeySequence(i18n::tr("Ctrl+Shift+D")));
    workflowux::bindCustomShortcut(textCompareAction_, QStringLiteral("textCompare"), QKeySequence(i18n::tr("Ctrl+Shift+T")));
    workflowux::bindCustomShortcut(clipboardCompareAction_, QStringLiteral("clipboardCompare"), QKeySequence(i18n::tr("Ctrl+Shift+C")));
    workflowux::bindCustomShortcut(textMergeAction_, QStringLiteral("textMerge"), QKeySequence(i18n::tr("Ctrl+Shift+G")));
    workflowux::bindCustomShortcut(folderMergeAction_, QStringLiteral("folderMerge"), QKeySequence(i18n::tr("Ctrl+Shift+F")));
    workflowux::bindCustomShortcut(imageCompareAction_, QStringLiteral("imageCompare"), QKeySequence(i18n::tr("Ctrl+Shift+I")));
    workflowux::bindCustomShortcut(archiveCompareAction_, QStringLiteral("archiveCompare"), QKeySequence(i18n::tr("Ctrl+Shift+Z")));
    workflowux::bindCustomShortcut(tableCompareAction_, QStringLiteral("tableCompare"), QKeySequence(i18n::tr("Ctrl+Shift+B")));
    workflowux::bindCustomShortcut(executableCompareAction_, QStringLiteral("executableCompare"), QKeySequence(i18n::tr("Ctrl+Shift+V")));
    workflowux::bindCustomShortcut(mediaCompareAction_, QStringLiteral("mediaCompare"), QKeySequence(i18n::tr("Ctrl+Shift+M")));
    workflowux::bindCustomShortcut(registryCompareAction_, QStringLiteral("registryCompare"), QKeySequence(i18n::tr("Ctrl+Shift+R")));

    owner_->menuBar()->setObjectName(QStringLiteral("unusedNativeMenuBar"));
    owner_->menuBar()->hide();
    owner_->menuBar()->setMaximumHeight(0);
    classicMenuBar_ = new QMenuBar(owner_);
    classicMenuBar_->setObjectName(QStringLiteral("sessionMenuBar"));
    classicMenuBar_->hide();
    classicMenuBar_->setMaximumHeight(0);

    QMenu* sessionMenu = new QMenu(i18n::tr("会话(&S)"), owner_);
    sessionMenu->setObjectName(QStringLiteral("sessionMenu"));
    newSessionMenu_ = sessionMenu->addMenu(i18n::tr("新建会话"));
    connect(newSessionMenu_, &QMenu::aboutToShow, owner_, [this]() { ensureMenuIconsLoaded(); });
    newSessionMenu_->setObjectName(QStringLiteral("newSessionMenu"));
    newSessionMenu_->menuAction()->setObjectName(QStringLiteral("newSessionRootAction"));
    newSessionMenu_->menuAction()->setToolTip(i18n::tr("按比较类型新建会话，入口与成熟比较工具习惯保持一致。"));
    newSessionMenu_->menuAction()->setStatusTip(newSessionMenu_->menuAction()->toolTip());
    newSessionMenu_->menuAction()->setWhatsThis(newSessionMenu_->menuAction()->toolTip());
    newSessionMenu_->addAction(binaryCompareAction_);
    newSessionMenu_->addSeparator();
    newSessionMenu_->addAction(folderCompareAction_);
    newSessionMenu_->addAction(folderMergeAction_);
    newSessionMenu_->addSeparator();
    newSessionMenu_->addAction(textCompareAction_);
    newSessionMenu_->addAction(clipboardCompareAction_);
    newSessionMenu_->addAction(textMergeAction_);
    newSessionMenu_->addSeparator();
    newSessionMenu_->addAction(tableCompareAction_);
    newSessionMenu_->addAction(imageCompareAction_);
    newSessionMenu_->addAction(archiveCompareAction_);
    newSessionMenu_->addAction(executableCompareAction_);
    newSessionMenu_->addAction(mediaCompareAction_);
    newSessionMenu_->addAction(registryCompareAction_);
    sessionMenu->addSeparator();
    sessionMenu->addAction(workbenchAction_);
    sessionMenu->addSeparator();
    sessionMenu->addAction(nextFileAction_);
    sessionMenu->addAction(prevFileAction_);
    sessionMenu->addAction(parentDirAction_);
    sessionMenu->addAction(copyRightNextAction_);
    sessionMenu->addAction(copyLeftNextAction_);
    sessionMenu->addSeparator();
    sessionMenu->addAction(viewRecompareAction_);
    sessionMenu->addSeparator();
    sessionMenu->addAction(saveSessionAction_);
    sessionMenu->addAction(saveSessionAsAction_);
    sessionMenu->addAction(exportScriptAction_);
    sessionMenu->addAction(loadSessionAction_);
    sessionMenu->addAction(lockSessionAction_);

    saveSessionDefaultAction_ = new QAction(i18n::tr("将当前规则设为新建默认值"), owner_);
    describeAction(saveSessionDefaultAction_, QStringLiteral("saveSessionDefaultAction"),
                   i18n::tr("把当前工作流页面的对比规则保存为新建会话默认模板（不包含具体文件路径）。"));
    saveSessionDefaultAction_->setEnabled(false);
    resetSessionDefaultAction_ = new QAction(i18n::tr("恢复当前类型新建默认值"), owner_);
    describeAction(resetSessionDefaultAction_, QStringLiteral("resetSessionDefaultAction"),
                   i18n::tr("清除当前工作流类型的自定义默认模板，恢复内置出厂规则。"));
    resetSessionDefaultAction_->setEnabled(false);
    sessionMenu->addAction(saveSessionDefaultAction_);
    sessionMenu->addAction(resetSessionDefaultAction_);
    sessionMenu->addSeparator();
    sessionMenu->addAction(saveWorkspaceAction_);
    sessionMenu->addAction(loadWorkspaceAction_);

    QMenu* fileMenu = new QMenu(i18n::tr("文件(&F)"), owner_);
    fileMenu->addAction(loadSessionAction_);
    fileMenu->addAction(saveSessionAction_);
    fileMenu->addAction(saveSessionAsAction_);
    fileMenu->addSeparator();
    fileMenu->addAction(loadWorkspaceAction_);
    fileMenu->addAction(saveWorkspaceAction_);
    QMenu* toolsMenu = new QMenu(i18n::tr("工具(&T)"), owner_);
    toolsMenu->addAction(settingsAction);
    QMenu* helpMenu = new QMenu(i18n::tr("帮助(&H)"), owner_);
    helpMenu->addAction(helpAction);
    helpMenu->addSeparator();
    helpMenu->addAction(aboutAction);

    defaultMenus_ = {sessionMenu, fileMenu, toolsMenu, helpMenu};
    for (QMenu* menu : std::as_const(defaultMenus_)) {
        classicMenuBar_->addMenu(menu);
        registerMenuShortcuts(menu);
    }
    appMenus_.session = {newSessionMenu_->menuAction(), workbenchAction_,
                         nextFileAction_, prevFileAction_, parentDirAction_,
                         copyRightNextAction_, copyLeftNextAction_,
                         loadSessionAction_, saveSessionAction_, saveSessionAsAction_,
                         exportScriptAction_,
                         lockSessionAction_, saveSessionDefaultAction_, resetSessionDefaultAction_,
                         loadWorkspaceAction_, saveWorkspaceAction_};
    appMenus_.settings = settingsAction;
    appMenus_.help = {helpAction, aboutAction};
    workbenchAction_->setObjectName(i18n::tr("workbenchAction"));

    connect(nextFileAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.stepChildFile) callbacks_.stepChildFile(1); });
    connect(prevFileAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.stepChildFile) callbacks_.stepChildFile(-1); });
    connect(parentDirAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.gotoParentFolder) callbacks_.gotoParentFolder(); });
    connect(copyRightNextAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.copyChildAndNext) callbacks_.copyChildAndNext(true); });
    connect(copyLeftNextAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.copyChildAndNext) callbacks_.copyChildAndNext(false); });
    connect(saveSessionAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.saveSession) callbacks_.saveSession(); });
    connect(saveSessionAsAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.saveSessionAs) callbacks_.saveSessionAs(); });
    connect(exportScriptAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.exportSessionScript) callbacks_.exportSessionScript(); });
    connect(loadSessionAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.loadSession) callbacks_.loadSession(); });
    connect(lockSessionAction_, &QAction::triggered, owner_, [this](bool locked) { if (callbacks_.lockSession) callbacks_.lockSession(locked); });
    connect(saveWorkspaceAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.saveWorkspaceAs) callbacks_.saveWorkspaceAs(); });
    connect(loadWorkspaceAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.loadWorkspace) callbacks_.loadWorkspace(); });
    connect(saveSessionDefaultAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.saveActiveSessionAsDefault) callbacks_.saveActiveSessionAsDefault(); });
    connect(resetSessionDefaultAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.resetActiveSessionDefault) callbacks_.resetActiveSessionDefault(); });

    const auto bindLaunch = [this](QAction* act, const QString& id) {
        connect(act, &QAction::triggered, owner_, [this, id]() { if (callbacks_.launchWorkflow) callbacks_.launchWorkflow(id); });
    };
    bindLaunch(binaryCompareAction_, workflowid::id(workflowid::kBinary));
    bindLaunch(folderCompareAction_, workflowid::id(workflowid::kFolder));
    bindLaunch(textCompareAction_, workflowid::id(workflowid::kText));
    bindLaunch(clipboardCompareAction_, QStringLiteral("clipboard"));
    bindLaunch(textMergeAction_, workflowid::id(workflowid::kTextMerge));
    bindLaunch(folderMergeAction_, workflowid::id(workflowid::kFolderMerge));
    bindLaunch(imageCompareAction_, workflowid::id(workflowid::kImage));
    bindLaunch(archiveCompareAction_, workflowid::id(workflowid::kArchive));
    bindLaunch(tableCompareAction_, workflowid::id(workflowid::kTable));
    bindLaunch(executableCompareAction_, workflowid::id(workflowid::kExecutable));
    bindLaunch(mediaCompareAction_, workflowid::id(workflowid::kMedia));
    bindLaunch(registryCompareAction_, workflowid::id(workflowid::kRegistry));
    connect(workbenchAction_, &QAction::triggered, owner_, [this]() { if (callbacks_.showWorkbench) callbacks_.showWorkbench(); });
    connect(settingsAction, &QAction::triggered, owner_, [this]() { if (callbacks_.showSettings) callbacks_.showSettings(); });
    connect(helpAction, &QAction::triggered, owner_, [this]() {
        QString activeWorkflow;
        if (!onWorkbench_ && store_) {
            const int idx = store_->activeSessionIndex();
            if (idx >= 0 && idx < store_->count()) {
                activeWorkflow = store_->at(idx).workflowId;
            }
        }
        HelpDialog::openForWorkflow(activeWorkflow, owner_);
    });
    connect(aboutAction, &QAction::triggered, owner_, [this]() {
        HelpDialog::openPage(HelpDialog::SoftwareInformationPage, owner_);
    });
    connect(viewRecompareAction_, &QAction::triggered, owner_, [this]() {
        if (callbacks_.dispatchViewRecompare) callbacks_.dispatchViewRecompare();
    });
}

void WindowMenuActionBinder::ensureMenuIconsLoaded()
{
    if (menuIconsLoaded_) {
        return;
    }
    menuIconsLoaded_ = true;
    if (clipboardCompareAction_) clipboardCompareAction_->setIcon(apptheme::icon(apptheme::IconId::Clipboard));
    if (helpAction_) helpAction_->setIcon(apptheme::icon(apptheme::IconId::Help));
    if (aboutAction_) aboutAction_->setIcon(apptheme::icon(apptheme::IconId::Info));
    if (settingsAction_) settingsAction_->setIcon(apptheme::icon(apptheme::IconId::Settings));
    if (exportScriptAction_) exportScriptAction_->setIcon(apptheme::icon(apptheme::IconId::File));
    if (nextFileAction_) nextFileAction_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    if (prevFileAction_) prevFileAction_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    if (parentDirAction_) parentDirAction_->setIcon(apptheme::icon(apptheme::IconId::FolderCompare));
    if (copyRightNextAction_) copyRightNextAction_->setIcon(apptheme::icon(apptheme::IconId::CopyRight));
    if (copyLeftNextAction_) copyLeftNextAction_->setIcon(apptheme::icon(apptheme::IconId::CopyLeft));
    if (saveSessionAction_) saveSessionAction_->setIcon(apptheme::icon(apptheme::IconId::Save));
    if (saveSessionAsAction_) saveSessionAsAction_->setIcon(apptheme::icon(apptheme::IconId::Save));
    if (loadSessionAction_) loadSessionAction_->setIcon(apptheme::icon(apptheme::IconId::Open));
    if (saveWorkspaceAction_) saveWorkspaceAction_->setIcon(apptheme::icon(apptheme::IconId::Save));
    if (loadWorkspaceAction_) loadWorkspaceAction_->setIcon(apptheme::icon(apptheme::IconId::Open));
    if (viewRecompareAction_) viewRecompareAction_->setIcon(apptheme::icon(apptheme::IconId::Reload));
    if (binaryCompareAction_) binaryCompareAction_->setIcon(apptheme::icon(apptheme::IconId::Binary));
    if (folderCompareAction_) folderCompareAction_->setIcon(apptheme::icon(apptheme::IconId::FolderCompare));
    if (textCompareAction_) textCompareAction_->setIcon(apptheme::icon(apptheme::IconId::TextCompare));
    if (textMergeAction_) textMergeAction_->setIcon(apptheme::icon(apptheme::IconId::TextMerge));
    if (folderMergeAction_) folderMergeAction_->setIcon(apptheme::icon(apptheme::IconId::FolderMerge));
    if (imageCompareAction_) imageCompareAction_->setIcon(apptheme::icon(apptheme::IconId::ImageCompare));
    if (archiveCompareAction_) archiveCompareAction_->setIcon(apptheme::icon(apptheme::IconId::ArchiveCompare));
    if (tableCompareAction_) tableCompareAction_->setIcon(apptheme::icon(apptheme::IconId::TableCompare));
    if (executableCompareAction_) executableCompareAction_->setIcon(apptheme::icon(apptheme::IconId::ExecutableCompare));
    if (mediaCompareAction_) mediaCompareAction_->setIcon(apptheme::icon(apptheme::IconId::MediaCompare));
    if (registryCompareAction_) registryCompareAction_->setIcon(apptheme::icon(apptheme::IconId::RegistryCompare));
    if (newSessionMenu_) newSessionMenu_->setIcon(apptheme::icon(apptheme::IconId::Plus));
    if (saveSessionDefaultAction_) saveSessionDefaultAction_->setIcon(apptheme::icon(apptheme::IconId::Save));
    if (resetSessionDefaultAction_) resetSessionDefaultAction_->setIcon(apptheme::icon(apptheme::IconId::Reset));
    if (workbenchAction_) workbenchAction_->setIcon(apptheme::icon(apptheme::IconId::Home));
}

void WindowMenuActionBinder::bindTitleBarMenus(TitleBar* titleBar)
{
    if (!titleBar || !owner_) return;
    titleBar->addButton()->setMenu(newSessionMenu_);
    mainMenuPopup_ = new QMenu(owner_);
    mainMenuPopup_->setObjectName(QStringLiteral("mainMenuPopup"));
    connect(mainMenuPopup_, &QMenu::aboutToShow, owner_, [this]() {
        ensureMenuIconsLoaded();
        const QList<QAction*> old = mainMenuPopup_->actions();
        for (QAction* a : old) mainMenuPopup_->removeAction(a);
        for (QAction* sep : std::as_const(homeMenuSeparators_)) {
            if (sep) {
                sep->deleteLater();
            }
        }
        homeMenuSeparators_.clear();

        if (onWorkbench_) {
            if (newSessionMenu_) mainMenuPopup_->addAction(newSessionMenu_->menuAction());
            homeMenuSeparators_.append(mainMenuPopup_->addSeparator());
            if (loadSessionAction_) mainMenuPopup_->addAction(loadSessionAction_);
            if (loadWorkspaceAction_) mainMenuPopup_->addAction(loadWorkspaceAction_);
            if (saveWorkspaceAction_) mainMenuPopup_->addAction(saveWorkspaceAction_);
            homeMenuSeparators_.append(mainMenuPopup_->addSeparator());
            if (settingsAction_) mainMenuPopup_->addAction(settingsAction_);
            if (helpAction_) mainMenuPopup_->addAction(helpAction_);
            if (aboutAction_) mainMenuPopup_->addAction(aboutAction_);
            return;
        }

        for (QAction* top : classicMenuBar_->actions()) {
            if (!top || !top->isVisible()) continue;
            if (QMenu* sub = top->menu()) {
                if (!hasVisibleAction(sub)) continue;
            }
            mainMenuPopup_->addAction(top);
        }
    });
    titleBar->menuButton()->setMenu(mainMenuPopup_);
}

void WindowMenuActionBinder::clearClassicMenuBar()
{
    if (!classicMenuBar_) return;
    const QList<QAction*> oldActions = classicMenuBar_->actions();
    for (QAction* action : oldActions) {
        classicMenuBar_->removeAction(action);
    }
}

void WindowMenuActionBinder::syncMenus(QWidget* currentPage, QWidget* workbenchPage, TitleBar* titleBar)
{
    if (!classicMenuBar_) return;
    clearClassicMenuBar();
    QMenuBar* embeddedMenus = nullptr;
    if (currentPage && currentPage != workbenchPage) {
        embeddedMenus = currentPage->findChild<QMenuBar*>(QStringLiteral("sessionMenuBar"));
        for (QMenuBar* bar : currentPage->findChildren<QMenuBar*>(QStringLiteral("sessionMenuBar"))) {
            bar->hide();
        }
    }
    if (embeddedMenus) {
        for (QAction* action : embeddedMenus->actions()) {
            if (!action || !action->isVisible()) continue;
            if (QMenu* sub = action->menu()) {
                if (!hasVisibleAction(sub)) continue;
            }
            classicMenuBar_->addAction(action);
        }
    } else {
        for (QMenu* menu : std::as_const(defaultMenus_)) {
            if (!hasVisibleAction(menu)) continue;
            classicMenuBar_->addMenu(menu);
        }
    }
    onWorkbench_ = (!currentPage || currentPage == workbenchPage);
    applyClassicMenuVisibility();
    if (titleBar) titleBar->setHomeActive(onWorkbench_);
    if (callbacks_.syncChildActions) callbacks_.syncChildActions();
    if (callbacks_.updateSessionDefaultActions) callbacks_.updateSessionDefaultActions();
}

void WindowMenuActionBinder::applyClassicMenuVisibility()
{
    if (!classicMenuBar_) return;
    const bool showClassic = apptheme::classicMenu();
    classicMenuBar_->setMaximumHeight(showClassic ? QWIDGETSIZE_MAX : 0);
    classicMenuBar_->setVisible(showClassic);
}

void WindowMenuActionBinder::updateFormatActions()
{
    struct ActionBinding {
        QAction* action;
        const char* id;
    };
    const ActionBinding bindings[] = {
        {binaryCompareAction_, "binary"},
        {textCompareAction_, "text"},
        {textMergeAction_, "text"},
        {tableCompareAction_, "table"},
        {imageCompareAction_, "picture"},
        {archiveCompareAction_, "archive"},
        {executableCompareAction_, "executable"},
        {mediaCompareAction_, "media"},
        {registryCompareAction_, "registry"}
    };
    for (const ActionBinding& binding : bindings) {
        QAction* action = binding.action;
        if (!action) continue;
        QString baseToolTip = action->property("formatBaseToolTip").toString();
        if (baseToolTip.isEmpty()) {
            baseToolTip = action->toolTip();
            action->setProperty("formatBaseToolTip", baseToolTip);
        }
        const bool enabled = formatregistry::isEnabled(QString::fromLatin1(binding.id));
        action->setEnabled(enabled);
        const QString toolTip = enabled
            ? baseToolTip
            : baseToolTip + i18n::tr(" 当前已在设置中禁用，可在工具 → 设置 → 格式与归档中重新启用。");
        action->setToolTip(toolTip);
        action->setStatusTip(toolTip);
        action->setWhatsThis(toolTip);
    }
}

void WindowMenuActionBinder::updateSessionDefaultActions(bool onWorkflow, const QString& workflowId, bool running)
{
    const bool supported = onWorkflow && sessiondefaults::supportedWorkflowIds().contains(workflowId);
    if (saveSessionDefaultAction_) saveSessionDefaultAction_->setEnabled(supported && !running);
    if (resetSessionDefaultAction_) resetSessionDefaultAction_->setEnabled(supported && sessiondefaults::hasDefaultState(workflowId));
}

void WindowMenuActionBinder::updateChildActions(bool hasParent, bool canCopyRight, bool canCopyLeft)
{
    if (nextFileAction_) {
        nextFileAction_->setVisible(hasParent);
        nextFileAction_->setEnabled(hasParent);
    }
    if (prevFileAction_) {
        prevFileAction_->setVisible(hasParent);
        prevFileAction_->setEnabled(hasParent);
    }
    if (parentDirAction_) {
        parentDirAction_->setVisible(hasParent);
        parentDirAction_->setEnabled(hasParent);
    }
    if (copyRightNextAction_) {
        copyRightNextAction_->setVisible(hasParent);
        copyRightNextAction_->setEnabled(canCopyRight);
    }
    if (copyLeftNextAction_) {
        copyLeftNextAction_->setVisible(hasParent);
        copyLeftNextAction_->setEnabled(canCopyLeft);
    }
}

void WindowMenuActionBinder::updateActiveSessionMenuState(bool onWorkbench,
                                                          bool hasActive,
                                                          bool locked,
                                                          bool hasSavedPath,
                                                          bool running)
{
    const bool active = !onWorkbench && hasActive;
    if (saveSessionAction_) saveSessionAction_->setEnabled(active);
    if (saveSessionAsAction_) saveSessionAsAction_->setEnabled(active);
    if (exportScriptAction_) exportScriptAction_->setEnabled(active);
    if (lockSessionAction_) {
        lockSessionAction_->setChecked(active && locked);
        lockSessionAction_->setEnabled(active && hasSavedPath && !running);
    }
}

void WindowMenuActionBinder::setViewActions(const QString& /*workflowId*/, QWidget* page)
{
    if (!viewRecompareAction_) return;
    auto* wf = dynamic_cast<IWorkflowPage*>(page);
    const bool supportsViewRecompare = wf && wf->supportsMenuRecompare();
    viewRecompareAction_->setVisible(supportsViewRecompare);
    viewRecompareAction_->setEnabled(supportsViewRecompare && wf->canRecompare());
}

void WindowMenuActionBinder::applyPreferences()
{
    applyClassicMenuVisibility();
    if (classicMenuBar_) classicMenuBar_->update();
    if (owner_) workflowux::refreshCustomShortcuts(owner_);
}

void WindowMenuActionBinder::openCmdPalette(bool onWorkflow)
{
    if (!owner_ || !store_) return;
    for (QWidget* top : QApplication::topLevelWidgets()) {
        if (auto* menu = qobject_cast<QMenu*>(top)) {
            if (menu->isVisible()) menu->close();
        }
    }
    QVector<CmdItem> items;
    const auto addWorkflow = [&](const QString& id, const QString& title,
                                 const QString& kw, apptheme::IconId icon,
                                 const QString& shortcut = QString()) {
        items.append({id, title, i18n::tr("新建会话"), kw, shortcut, icon,
                      [this, id]() { if (callbacks_.launchWorkflow) callbacks_.launchWorkflow(id); }});
    };
    addWorkflow(workflowid::id(workflowid::kText), i18n::tr("文本比较"), QStringLiteral("wb text txt code"), apptheme::IconId::TextCompare, QStringLiteral("Ctrl+Shift+T"));
    addWorkflow(QStringLiteral("clipboard"), i18n::tr("剪贴板即时比较"), QStringLiteral("jtb clip clipboard"), apptheme::IconId::Clipboard, QStringLiteral("Ctrl+Shift+C"));
    addWorkflow(workflowid::id(workflowid::kFolder), i18n::tr("文件夹比较"), QStringLiteral("wjj dir folder"), apptheme::IconId::FolderCompare, QStringLiteral("Ctrl+Shift+D"));
    addWorkflow(workflowid::id(workflowid::kBinary), i18n::tr("二进制比较"), QStringLiteral("ejz bin hex binary"), apptheme::IconId::Binary);
    addWorkflow(workflowid::id(workflowid::kImage), i18n::tr("图像比较"), QStringLiteral("tx tp image png jpg"), apptheme::IconId::ImageCompare, QStringLiteral("Ctrl+Shift+I"));
    addWorkflow(workflowid::id(workflowid::kTable), i18n::tr("表格比较"), QStringLiteral("bg csv xlsx html table"), apptheme::IconId::TableCompare, QStringLiteral("Ctrl+Shift+B"));
    addWorkflow(workflowid::id(workflowid::kTextMerge), i18n::tr("三方文本合并"), QStringLiteral("hb merge 3way"), apptheme::IconId::TextMerge, QStringLiteral("Ctrl+Shift+G"));
    addWorkflow(workflowid::id(workflowid::kFolderMerge), i18n::tr("文件夹合并"), QStringLiteral("wjjhb folder merge"), apptheme::IconId::FolderMerge, QStringLiteral("Ctrl+Shift+F"));
    addWorkflow(workflowid::id(workflowid::kArchive), i18n::tr("ZIP / ZIP64 比较"), QStringLiteral("ysb zip tar gz 7z rar archive"), apptheme::IconId::ArchiveCompare, QStringLiteral("Ctrl+Shift+Z"));
    addWorkflow(workflowid::id(workflowid::kExecutable), i18n::tr("EXE / DLL 版本比较"), QStringLiteral("exe dll pe"), apptheme::IconId::ExecutableCompare, QStringLiteral("Ctrl+Shift+V"));
    addWorkflow(workflowid::id(workflowid::kMedia), i18n::tr("媒体标签比较"), QStringLiteral("mt media audio video"), apptheme::IconId::MediaCompare, QStringLiteral("Ctrl+Shift+M"));
    addWorkflow(workflowid::id(workflowid::kRegistry), i18n::tr("注册表导出比较"), QStringLiteral("zcb reg registry"), apptheme::IconId::RegistryCompare, QStringLiteral("Ctrl+Shift+R"));

    const QVariantList saved = store_->savedSessionEntries();
    for (int i = 0; i < saved.size() && i < 8; ++i) {
        const QVariantMap entry = saved.at(i).toMap();
        items.append({QStringLiteral("saved_%1").arg(i), entry.value(QStringLiteral("title")).toString(),
                      i18n::tr("已保存会话"),
                      entry.value(QStringLiteral("leftPath")).toString() + QLatin1Char(' ')
                          + entry.value(QStringLiteral("rightPath")).toString(),
                      QString(), apptheme::IconId::Sessions,
                      [this, i]() { if (callbacks_.openHomeSession) callbacks_.openHomeSession(QStringLiteral("saved"), i); }});
    }
    const QVariantList autoSaved = store_->savedEntries();
    for (int i = 0; i < autoSaved.size() && i < 5; ++i) {
        const QVariantMap entry = autoSaved.at(i).toMap();
        items.append({QStringLiteral("auto_%1").arg(i), entry.value(QStringLiteral("title")).toString(),
                      i18n::tr("最近会话"),
                      entry.value(QStringLiteral("leftPath")).toString() + QLatin1Char(' ')
                          + entry.value(QStringLiteral("rightPath")).toString(),
                      QString(), apptheme::IconId::Sessions,
                      [this, i]() { if (callbacks_.openHomeSession) callbacks_.openHomeSession(QStringLiteral("auto"), i); }});
    }
    items.append({workflowid::id(workflowid::kHome), i18n::tr("返回现代主页"), i18n::tr("导航"), QStringLiteral("zy home start"), QString(), apptheme::IconId::Home,
                  [this]() { if (callbacks_.showWorkbench) callbacks_.showWorkbench(); }});
    items.append({QStringLiteral("new_window"), i18n::tr("新建独立窗口"), i18n::tr("窗口"), QStringLiteral("xjck new window"), QStringLiteral("Ctrl+N"), apptheme::IconId::Sessions,
                  [this]() { if (callbacks_.openNewWindow) callbacks_.openNewWindow(); }});
    const int curIdx = store_->activeSessionIndex();
    if (curIdx >= 0) {
        if (store_->count() >= 2 && callbacks_.toggleSplitSession) {
            const bool splitOn = callbacks_.isSplitViewActive && callbacks_.isSplitViewActive();
            items.append({QStringLiteral("split_tab"),
                          splitOn ? i18n::tr("取消主窗口分屏视图") : i18n::tr("并排分屏查看两个会话标签"),
                          i18n::tr("窗口"), QStringLiteral("fp split side by side"), QString(), apptheme::IconId::Sessions,
                          [this]() { if (callbacks_.toggleSplitSession) callbacks_.toggleSplitSession(-1); }});
        }
        items.append({QStringLiteral("detach_tab"), i18n::tr("将当前标签移出到独立新窗口"), i18n::tr("窗口"), QStringLiteral("bq detach tear out window"), QString(), apptheme::IconId::Sessions,
                      [this, curIdx]() { if (callbacks_.detachSession) callbacks_.detachSession(curIdx); }});
        if (saveSessionDefaultAction_ && saveSessionDefaultAction_->isEnabled()) {
            items.append({QStringLiteral("save_session_default"), i18n::tr("将当前规则设为新建默认值"), i18n::tr("会话模板"), QStringLiteral("mr default template save rules"), QString(), apptheme::IconId::Save,
                          [this]() { if (callbacks_.saveActiveSessionAsDefault) callbacks_.saveActiveSessionAsDefault(); }});
        }
        if (resetSessionDefaultAction_ && resetSessionDefaultAction_->isEnabled()) {
            items.append({QStringLiteral("reset_session_default"), i18n::tr("恢复当前类型新建默认值"), i18n::tr("会话模板"), QStringLiteral("hf reset default template rules"), QString(), apptheme::IconId::Reset,
                          [this]() { if (callbacks_.resetActiveSessionDefault) callbacks_.resetActiveSessionDefault(); }});
        }
    }
    for (int i = 0; i < store_->count(); ++i) {
        const auto& s = store_->at(i);
        items.append({QStringLiteral("tab_%1").arg(i), i18n::tr("切换标签：%1").arg(s.title), i18n::tr("已打开标签"),
                      s.workflowId + QLatin1Char(' ') + s.title, QString(), apptheme::IconId::Sessions,
                      [this, i]() { if (callbacks_.activateSession) callbacks_.activateSession(i); }});
    }
    items.append({QStringLiteral("settings"), i18n::tr("打开设置"), i18n::tr("外观与配置"), QStringLiteral("sz settings font theme"), QString(), apptheme::IconId::Settings,
                  [this]() { if (callbacks_.showSettings) callbacks_.showSettings(); }});
    items.append({QStringLiteral("theme_system"), i18n::tr("主题：跟随 Windows 系统"), i18n::tr("外观与配置"), QStringLiteral("zt xt theme system"), QString(), apptheme::IconId::Monitor,
                  [this]() { if (callbacks_.setThemeMode) callbacks_.setThemeMode(QStringLiteral("system")); }});
    items.append({QStringLiteral("theme_light"), i18n::tr("主题：切换为现代浅色"), i18n::tr("外观与配置"), QStringLiteral("zt qs light"), QString(), apptheme::IconId::Sun,
                  [this]() { if (callbacks_.setThemeMode) callbacks_.setThemeMode(QStringLiteral("light")); }});
    items.append({QStringLiteral("theme_dark"), i18n::tr("主题：切换为现代深色"), i18n::tr("外观与配置"), QStringLiteral("zt ss dark"), QString(), apptheme::IconId::Moon,
                  [this]() { if (callbacks_.setThemeMode) callbacks_.setThemeMode(QStringLiteral("dark")); }});
    const bool smoothOn = apptheme::smoothScrolling();
    items.append({QStringLiteral("toggle_smooth_scroll"),
                  smoothOn ? i18n::tr("滚动手感：关闭平滑滚动") : i18n::tr("滚动手感：开启平滑滚动"),
                  i18n::tr("外观与配置"), QStringLiteral("gd ph smooth scroll"), QString(), apptheme::IconId::Settings,
                  [this, smoothOn]() {
        apptheme::setSmoothScrolling(!smoothOn);
        if (callbacks_.showToast) callbacks_.showToast(!smoothOn ? i18n::tr("已开启平滑滚动与差异缓动跳转") : i18n::tr("已关闭平滑滚动"));
    }});
    if (nextFileAction_ && nextFileAction_->isEnabled()) {
        items.append({QStringLiteral("child_next"), i18n::tr("下一差异文件（父文件夹）"), i18n::tr("子会话导航"), QStringLiteral("xy next file diff folder"), QStringLiteral("Ctrl+M"), apptheme::IconId::NextDiff,
                      [this]() { if (callbacks_.stepChildFile) callbacks_.stepChildFile(1); }});
        items.append({QStringLiteral("child_prev"), i18n::tr("上一差异文件（父文件夹）"), i18n::tr("子会话导航"), QStringLiteral("sy prev file diff folder"), QStringLiteral("Ctrl+Alt+M"), apptheme::IconId::PrevDiff,
                      [this]() { if (callbacks_.stepChildFile) callbacks_.stepChildFile(-1); }});
        items.append({QStringLiteral("child_parent"), i18n::tr("返回父文件夹"), i18n::tr("子会话导航"), QStringLiteral("fh parent folder back"), QStringLiteral("Alt+Up"), apptheme::IconId::FolderCompare,
                      [this]() { if (callbacks_.gotoParentFolder) callbacks_.gotoParentFolder(); }});
    }
    if (copyRightNextAction_ && copyRightNextAction_->isEnabled()) {
        items.append({QStringLiteral("child_copy_right"), i18n::tr("复制到右侧并打开下一差异文件"), i18n::tr("子会话导航"), QStringLiteral("fz copy right next"), QStringLiteral("Alt+Shift+R"), apptheme::IconId::CopyRight,
                      [this]() { if (callbacks_.copyChildAndNext) callbacks_.copyChildAndNext(true); }});
    }
    if (copyLeftNextAction_ && copyLeftNextAction_->isEnabled()) {
        items.append({QStringLiteral("child_copy_left"), i18n::tr("复制到左侧并打开下一差异文件"), i18n::tr("子会话导航"), QStringLiteral("fz copy left next"), QStringLiteral("Alt+Shift+L"), apptheme::IconId::CopyLeft,
                      [this]() { if (callbacks_.copyChildAndNext) callbacks_.copyChildAndNext(false); }});
    }
    if (viewRecompareAction_ && viewRecompareAction_->isEnabled()) {
        items.append({QStringLiteral("recompare"), i18n::tr("重新比较当前会话"), i18n::tr("当前页命令"), QStringLiteral("cx recompare refresh"), QStringLiteral("F5"), apptheme::IconId::Reload,
                      [this]() { viewRecompareAction_->trigger(); }});
    }
    if (curIdx >= 0 && curIdx < store_->count()) {
        QWidget* activePage = store_->at(curIdx).page;
        if (auto* clipPage = dynamic_cast<IClipboardWorkflowPage*>(activePage)) {
            items.append({QStringLiteral("compare_selection"),
                          i18n::tr("比较选中片段（轻量草稿对比）"),
                          i18n::tr("当前页命令"),
                          QStringLiteral("bj xq pd compare selection snippet draft"),
                          QString(),
                          apptheme::IconId::TextCompare,
                          [this, clipPage]() {
                if (!clipPage->triggerCompareSelection() && callbacks_.showToast) {
                    callbacks_.showToast(i18n::tr("请先在编辑器中选中一段文本后再比较选区"));
                }
            }});
        }
    }
    if (onWorkflow) {
        items.append({QStringLiteral("print_preview"), i18n::tr("打印预览当前比较结果"), i18n::tr("打印与导出"), QStringLiteral("dy print preview report"), QStringLiteral("Ctrl+P"), apptheme::IconId::File,
                      [this]() { if (callbacks_.printActivePage) callbacks_.printActivePage(false); }});
        items.append({QStringLiteral("export_script"), i18n::tr("导出当前会话为自动化脚本 (@script.txt)"), i18n::tr("打印与导出"), QStringLiteral("dc jb script automation export"), QString(), apptheme::IconId::File,
                      [this]() { if (callbacks_.exportSessionScript) callbacks_.exportSessionScript(); }});
        items.append({QStringLiteral("export_pdf"), i18n::tr("导出当前比较结果为 PDF"), i18n::tr("打印与导出"), QStringLiteral("dc pdf export report"), QString(), apptheme::IconId::Save,
                      [this]() { if (callbacks_.printActivePage) callbacks_.printActivePage(true); }});
    }
    auto* palette = new CmdPalette(owner_);
    palette->setAttribute(Qt::WA_DeleteOnClose);
    palette->setItems(items);
    palette->openCentered(owner_);
}

void WindowMenuActionBinder::openQuickSwitch(TitleBar* titleBar)
{
    if (!owner_ || !store_) return;
    auto* menu = new QMenu(owner_);
    menu->setObjectName(QStringLiteral("quickSwitchMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    if (!store_->isEmpty()) {
        const int activeIdx = store_->activeSessionIndex();
        for (int i = 0; i < store_->count(); ++i) {
            const auto& session = store_->at(i);
            const QString prefix = (i == activeIdx) ? i18n::tr("● ") : i18n::tr("○ ");
            QAction* tabAction = menu->addAction(prefix + session.title);
            connect(tabAction, &QAction::triggered, owner_, [this, i]() {
                if (callbacks_.activateSession) callbacks_.activateSession(i);
            });
        }
        menu->addSeparator();
    }
    QAction* homeAction = menu->addAction(apptheme::icon(apptheme::IconId::Home), i18n::tr("返回现代主页"));
    connect(homeAction, &QAction::triggered, owner_, [this]() { if (callbacks_.showWorkbench) callbacks_.showWorkbench(); });
    if (newSessionMenu_) menu->addMenu(newSessionMenu_);
    menu->addSeparator();
    const bool dark = apptheme::isDark();
    QAction* toggleThemeAction = menu->addAction(
        apptheme::icon(dark ? apptheme::IconId::Sun : apptheme::IconId::Moon),
        dark ? i18n::tr("切换到浅色模式") : i18n::tr("切换到深色模式"));
    connect(toggleThemeAction, &QAction::triggered, owner_, [this, dark]() {
        if (callbacks_.setThemeMode) callbacks_.setThemeMode(dark ? QStringLiteral("light") : QStringLiteral("dark"));
    });
    if (appMenus_.settings) menu->addAction(appMenus_.settings);

    QPoint popupPos;
    if (titleBar && titleBar->searchButton() && titleBar->searchButton()->isVisible()) {
        QToolButton* btn = titleBar->searchButton();
        popupPos = btn->mapToGlobal(QPoint(0, btn->height() + 4));
    } else if (titleBar) {
        popupPos = owner_->mapToGlobal(QPoint(qMax(12, owner_->width() / 2 - 120), titleBar->height() + 4));
    } else {
        popupPos = owner_->mapToGlobal(QPoint(24, 42));
    }
    menu->popup(popupPos);
}

void WindowMenuActionBinder::showTabContextMenu(QTabBar* sessionTabs, const QPoint& pos)
{
    if (!sessionTabs || !store_ || !owner_) return;
    const int idx = sessionTabs->tabAt(pos);
    if (idx < 0 || idx >= store_->count()) return;
    const auto& sess = store_->at(idx);
    const auto* desc = workflowfactory::findWorkflow(sess.workflowId);
    const QJsonObject st = TabSessionStore::workflowState(sess.workflowId, sess.page);
    const QString leftP = (desc && !desc->leftPathKey.isEmpty())
        ? st.value(desc->leftPathKey).toString().trimmed() : QString();
    const QString rightP = (desc && !desc->rightPathKey.isEmpty())
        ? st.value(desc->rightPathKey).toString().trimmed() : QString();
    const QString targetSid = sess.sessionId;

    QMenu menu(owner_);
    QAction* splitAct = menu.addAction(
        (callbacks_.isSplitViewActive && callbacks_.isSplitViewActive())
            ? i18n::tr("切换 / 取消向右分屏")
            : i18n::tr("向右分屏查看"));
    splitAct->setObjectName(QStringLiteral("tabContextSplitAction"));
    splitAct->setEnabled(store_->count() >= 2);
    connect(splitAct, &QAction::triggered, owner_, [this, targetSid]() {
        const int i = store_->sessionIndex(targetSid);
        if (i >= 0 && callbacks_.toggleSplitSession) callbacks_.toggleSplitSession(i);
    });
    QAction* detachAct = menu.addAction(i18n::tr("在独立新窗口中打开"));
    connect(detachAct, &QAction::triggered, owner_, [this, targetSid]() {
        const int i = store_->sessionIndex(targetSid);
        if (i >= 0 && callbacks_.detachSession) callbacks_.detachSession(i);
    });
    if (!leftP.isEmpty() || !rightP.isEmpty()) {
        menu.addSeparator();
        if (!leftP.isEmpty()) {
            QAction* copyLeft = menu.addAction(i18n::tr("复制左侧路径"));
            connect(copyLeft, &QAction::triggered, owner_, [leftP]() {
                if (QClipboard* cb = QApplication::clipboard()) cb->setText(QDir::toNativeSeparators(leftP));
            });
            if (QFileInfo::exists(leftP)) {
                QAction* revealLeft = menu.addAction(i18n::tr("在资源管理器中显示左侧"));
                connect(revealLeft, &QAction::triggered, owner_, [leftP]() {
                    workflowux::revealInExplorer(leftP);
                });
            }
        }
        if (!rightP.isEmpty()) {
            QAction* copyRight = menu.addAction(i18n::tr("复制右侧路径"));
            connect(copyRight, &QAction::triggered, owner_, [rightP]() {
                if (QClipboard* cb = QApplication::clipboard()) cb->setText(QDir::toNativeSeparators(rightP));
            });
            if (QFileInfo::exists(rightP)) {
                QAction* revealRight = menu.addAction(i18n::tr("在资源管理器中显示右侧"));
                connect(revealRight, &QAction::triggered, owner_, [rightP]() {
                    workflowux::revealInExplorer(rightP);
                });
            }
        }
    }
    menu.addSeparator();
    QAction* closeAct = menu.addAction(i18n::tr("关闭此标签"));
    connect(closeAct, &QAction::triggered, owner_, [this, targetSid]() {
        const int i = store_->sessionIndex(targetSid);
        if (i >= 0 && callbacks_.closeSession) callbacks_.closeSession(i);
    });
    QAction* closeOthersAct = menu.addAction(i18n::tr("关闭其他标签"));
    closeOthersAct->setEnabled(store_->count() > 1);
    connect(closeOthersAct, &QAction::triggered, owner_, [this, targetSid]() {
        QStringList idsToClose;
        for (int i = store_->count() - 1; i >= 0; --i) {
            if (store_->at(i).sessionId != targetSid) idsToClose.append(store_->at(i).sessionId);
        }
        for (const QString& sid : std::as_const(idsToClose)) {
            const int cur = store_->sessionIndex(sid);
            if (cur < 0) continue;
            if (callbacks_.closeSession) callbacks_.closeSession(cur);
            if (store_->sessionIndex(sid) >= 0) break;
        }
    });
    QAction* closeRightAct = menu.addAction(i18n::tr("关闭右侧标签"));
    closeRightAct->setEnabled(idx + 1 < store_->count());
    connect(closeRightAct, &QAction::triggered, owner_, [this, targetSid]() {
        const int anchor = store_->sessionIndex(targetSid);
        if (anchor < 0) return;
        QStringList idsToClose;
        for (int i = store_->count() - 1; i > anchor; --i) idsToClose.append(store_->at(i).sessionId);
        for (const QString& sid : std::as_const(idsToClose)) {
            const int cur = store_->sessionIndex(sid);
            if (cur < 0) continue;
            if (callbacks_.closeSession) callbacks_.closeSession(cur);
            if (store_->sessionIndex(sid) >= 0) break;
        }
    });
    menu.exec(sessionTabs->mapToGlobal(pos));
}
