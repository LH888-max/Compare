#include "comparewindow_internal.h"

using namespace comparewindow_detail;

CompareWindow::CompareWindow(QWidget* parent)
    : QMainWindow(parent),
      saveSessionAction_(new QAction(text("保存会话"), this)),
      saveSessionAsAction_(new QAction(text("会话另存为"), this)),
      loadSessionAction_(new QAction(text("载入会话"), this)),
      lockSessionAction_(new QAction(text("锁定会话"), this)),
      saveWorkspaceAction_(new QAction(text("保存完整工作区"), this)),
      loadWorkspaceAction_(new QAction(text("载入完整工作区"), this)),
      binaryCompareAction_(new QAction(text("二进制比较"), this)),
      folderCompareAction_(new QAction(text("比较文件夹"), this)),
      textCompareAction_(new QAction(text("比较文本"), this)),
      clipboardCompareAction_(new QAction(apptheme::icon(apptheme::IconId::Clipboard),
                                          text("剪贴板比较"), this)),
      textMergeAction_(new QAction(text("三方合并文本"), this)),
      folderMergeAction_(new QAction(text("三方合并文件夹"), this)),
      imageCompareAction_(new QAction(text("比较图像"), this)),
      archiveCompareAction_(new QAction(text("比较压缩包 (ZIP/TAR/GZ/7z/RAR)"), this)),
      tableCompareAction_(new QAction(text("比较 CSV / TSV / HTML / XLSX 表格"), this)),
      executableCompareAction_(new QAction(text("比较 EXE/DLL 版本信息"), this)),
      mediaCompareAction_(new QAction(text("比较音频媒体标签"), this)),
      registryCompareAction_(new QAction(text("比较 .reg 注册表导出"), this)),
      workbenchAction_(new QAction(text("主页"), this)),
      viewRecompareAction_(new QAction(text("重新比较"), this)),
      nextFileAction_(new QAction(text("下一差异文件"), this)),
      prevFileAction_(new QAction(text("上一差异文件"), this)),
      parentDirAction_(new QAction(text("返回父文件夹"), this)),
      copyRightNextAction_(new QAction(text("复制到右侧并打开下一差异文件"), this)),
      copyLeftNextAction_(new QAction(text("复制到左侧并打开下一差异文件"), this)),
      statusRestoreTimer_(new QTimer(this))
{
    qApp->installEventFilter(this);
    static const bool quickStyleConfigured = []() {
        QQuickStyle::setStyle(QStringLiteral("Basic"));
        return true;
    }();
    Q_UNUSED(quickStyleConfigured);

    setWindowFlags(windowFlags() | Qt::FramelessWindowHint);
    setWindowIcon(QIcon(QStringLiteral(":/app/app_icon.ico")));
    setWindowTitle(text("Compare 对比大师"));
    setAcceptDrops(true);
    resize(1360, 860);
    setMinimumSize(760, 520);
    statusRestoreTimer_->setSingleShot(true);
    connect(statusRestoreTimer_, &QTimer::timeout, this, &CompareWindow::clearStatus);
    applyStyle();
    connect(&PreferencesBus::instance(), &PreferencesBus::preferencesChanged, this, [this]() {
        updateFormatActions();
        applyStyle();
    });
    if (QGuiApplication::styleHints()) {
        connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged,
                this, [this](Qt::ColorScheme) {
            if (apptheme::currentMode() == apptheme::Mode::System) {
                applyStyle();
            }
        });
    }

    QAction* helpAction = new QAction(text("使用帮助"), this);
    QAction* aboutAction = new QAction(text("关于 Compare"), this);
    QAction* settingsAction = new QAction(text("设置"), this);
    const auto describeAction = [](QAction* action, const QString& objectName,
                                   const QString& description) {
        action->setObjectName(objectName);
        action->setToolTip(description);
        action->setStatusTip(description);
        action->setWhatsThis(description);
    };
    describeAction(viewRecompareAction_, QStringLiteral("viewRecompareAction"),
                   text("按当前视图的输入和规则重新比较；三方合并/同步保留各自确认流程。"));
    viewRecompareAction_->setProperty("viewActionModel", true);
    viewRecompareAction_->setProperty("commandId", QStringLiteral("recompare"));
    viewRecompareAction_->setVisible(false);
    helpAction->setObjectName(QStringLiteral("helpAction"));
    aboutAction->setObjectName(QStringLiteral("aboutAction"));
    settingsAction->setObjectName(QStringLiteral("settingsAction"));
    QAction* cmdPaletteAction = new QAction(text("命令面板"), this);
    cmdPaletteAction->setObjectName(QStringLiteral("cmdPaletteAction"));
    workflowux::bindCustomShortcut(cmdPaletteAction, QStringLiteral("cmdPalette"),
                                   QKeySequence(QStringLiteral("Ctrl+K")));
    cmdPaletteAction->setShortcutContext(Qt::WindowShortcut);
    addAction(cmdPaletteAction);
    connect(cmdPaletteAction, &QAction::triggered, this, &CompareWindow::showCmdPalette);
    helpAction->setShortcut(QKeySequence::HelpContents);
    QShortcut* saveShortcut = new QShortcut(QKeySequence::Save, this);
    saveShortcut->setContext(Qt::WindowShortcut);
    connect(saveShortcut, &QShortcut::activated, this, &CompareWindow::saveActiveOrSession);
    QShortcut* printShortcut = new QShortcut(QKeySequence::Print, this);
    workflowux::bindCustomShortcut(printShortcut, QStringLiteral("printPreview"),
                                   QKeySequence(QKeySequence::Print));
    printShortcut->setContext(Qt::WindowShortcut);
    connect(printShortcut, &QShortcut::activated, this, [this]() { printActivePage(false); });
    QShortcut* closeTabSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+W")), this);
    closeTabSc->setContext(Qt::WindowShortcut);
    connect(closeTabSc, &QShortcut::activated, this, [this]() {
        const int idx = activeSessionIndex();
        if (idx >= 0 && workflowStack_->currentWidget() != workbenchPage_) {
            closeSession(idx);
        }
    });
    QShortcut* nextTabSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Tab")), this);
    nextTabSc->setContext(Qt::WindowShortcut);
    connect(nextTabSc, &QShortcut::activated, this, [this]() {
        if (sessions_.size() > 1) {
            const int cur = activeSessionIndex();
            activateSession((cur + 1) % sessions_.size());
        }
    });
    QShortcut* prevTabSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Tab")), this);
    prevTabSc->setContext(Qt::WindowShortcut);
    connect(prevTabSc, &QShortcut::activated, this, [this]() {
        if (sessions_.size() > 1) {
            const int cur = activeSessionIndex();
            activateSession((cur - 1 + sessions_.size()) % sessions_.size());
        }
    });
    QShortcut* recompareSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+R")), this);
    recompareSc->setContext(Qt::WindowShortcut);
    connect(recompareSc, &QShortcut::activated, this, [this]() {
        QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        if (!current || current == workbenchPage_) return;
        startWorkflowCompare(current);
    });
    QShortcut* focusPathSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+L")), this);
    focusPathSc->setContext(Qt::WindowShortcut);
    connect(focusPathSc, &QShortcut::activated, this, [this]() {
        QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        if (!current || current == workbenchPage_) return;
        if (auto* wf = workflowContract(current); wf && wf->focusPrimaryInput()) {
            return;
        }
        const QList<QLineEdit*> edits = current->findChildren<QLineEdit*>();
        for (QLineEdit* edit : edits) {
            if (edit->isVisible() && edit->isEnabled()
                && edit->objectName().contains(QStringLiteral("Left"), Qt::CaseInsensitive)) {
                edit->setFocus(Qt::ShortcutFocusReason);
                edit->selectAll();
                return;
            }
        }
        const QList<QComboBox*> combos = current->findChildren<QComboBox*>();
        for (QComboBox* combo : combos) {
            if (combo->isVisible() && combo->isEditable() && combo->lineEdit()
                && combo->objectName().contains(QStringLiteral("Left"), Qt::CaseInsensitive)) {
                combo->lineEdit()->setFocus(Qt::ShortcutFocusReason);
                combo->lineEdit()->selectAll();
                return;
            }
        }
    });
    loadSessionAction_->setShortcut(QKeySequence(text("Ctrl+O")));
    saveWorkspaceAction_->setShortcut(QKeySequence(text("Ctrl+Alt+S")));
    loadWorkspaceAction_->setShortcut(QKeySequence(text("Ctrl+Alt+O")));
    describeAction(saveWorkspaceAction_, QStringLiteral("saveWorkspaceAction"),
                   text("保存当前全部会话和窗口状态为完整工作区。"));
    describeAction(loadWorkspaceAction_, QStringLiteral("loadWorkspaceAction"),
                   text("载入完整工作区并恢复其中的会话。"));
    describeAction(saveSessionAction_, QStringLiteral("saveSessionAction"),
                   text("保存当前会话，便于以后继续载入。"));
    describeAction(saveSessionAsAction_, QStringLiteral("saveSessionAsAction"),
                   text("把当前会话另存为新的会话文件。"));
    describeAction(loadSessionAction_, QStringLiteral("loadSessionAction"),
                   text("载入已有 Compare 会话文件。"));
    describeAction(lockSessionAction_, QStringLiteral("lockSessionAction"),
                   text("锁定或解锁当前会话，避免误改参数。"));
    describeAction(binaryCompareAction_, QStringLiteral("binaryCompareAction"),
                   text("新建二进制/十六进制比较会话，支持超大文件逐字节比较与十六进制编辑。"));
    describeAction(folderCompareAction_, QStringLiteral("folderCompareAction"),
                   text("新建递归文件夹比较会话；文件夹同步预览在此页面内打开。"));
    describeAction(textCompareAction_, QStringLiteral("textCompareAction"),
                   text("新建文本比较会话，自动识别编码并支持双栏高亮编辑。"));
    describeAction(clipboardCompareAction_, QStringLiteral("clipboardCompareAction"),
                   text("新建剪贴板文本比较会话；直接粘贴两段文本即时对比，无需先保存为文件。"));
    describeAction(textMergeAction_, QStringLiteral("textMergeAction"),
                   text("新建三方文本合并会话；选择基准、左侧和右侧文本。"));
    describeAction(folderMergeAction_, QStringLiteral("folderMergeAction"),
                   text("新建三方文件夹合并会话；输出到独立空目录。"));
    describeAction(imageCompareAction_, QStringLiteral("imageCompareAction"),
                   text("新建图像像素比较会话，支持 PNG、JPG、BMP、GIF、TIFF、WebP 等常见图像格式。"));
    describeAction(archiveCompareAction_, QStringLiteral("archiveCompareAction"),
                   text("新建压缩包比较会话（只读支持 ZIP/ZIP64、TAR、TAR.GZ/GZ、7z、RAR 条目比较与内容下钻）。"));
    describeAction(tableCompareAction_, QStringLiteral("tableCompareAction"),
                   text("新建 CSV/TSV/HTML/XLSX 表格比较会话。"));
    describeAction(executableCompareAction_, QStringLiteral("executableCompareAction"),
                   text("新建 EXE/DLL 版本信息比较会话；比较元数据，不比较完整程序字节。"));
    describeAction(mediaCompareAction_, QStringLiteral("mediaCompareAction"),
                   text("新建媒体标签比较会话；比较标签和流信息，不比较音频波形。"));
    describeAction(registryCompareAction_, QStringLiteral("registryCompareAction"),
                   text("新建 .reg 注册表导出比较会话；不读取或修改系统注册表。"));
    describeAction(nextFileAction_, QStringLiteral("nextDiffFileAction"),
                   text("在当前子会话中原地切换到父文件夹的下一个差异或单侧文件。"));
    describeAction(prevFileAction_, QStringLiteral("prevDiffFileAction"),
                   text("在当前子会话中原地切换到父文件夹的上一个差异或单侧文件。"));
    describeAction(parentDirAction_, QStringLiteral("parentFolderAction"),
                   text("返回当前子会话所属的父文件夹比较并定位到当前文件。"));
    describeAction(copyRightNextAction_, QStringLiteral("copyToRightNextAction"),
                   text("安全复制当前文件到右侧，并自动打开父文件夹的下一差异文件。"));
    describeAction(copyLeftNextAction_, QStringLiteral("copyToLeftNextAction"),
                   text("安全复制当前文件到左侧，并自动打开父文件夹的下一差异文件。"));
    nextFileAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+M")));
    prevFileAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+M")));
    parentDirAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Up")));
    copyRightNextAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+R")));
    copyLeftNextAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+L")));
    nextFileAction_->setShortcutContext(Qt::WindowShortcut);
    prevFileAction_->setShortcutContext(Qt::WindowShortcut);
    parentDirAction_->setShortcutContext(Qt::WindowShortcut);
    copyRightNextAction_->setShortcutContext(Qt::WindowShortcut);
    copyLeftNextAction_->setShortcutContext(Qt::WindowShortcut);
    nextFileAction_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    prevFileAction_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    parentDirAction_->setIcon(apptheme::icon(apptheme::IconId::FolderCompare));
    copyRightNextAction_->setIcon(apptheme::icon(apptheme::IconId::CopyRight));
    copyLeftNextAction_->setIcon(apptheme::icon(apptheme::IconId::CopyLeft));
    nextFileAction_->setEnabled(false);
    prevFileAction_->setEnabled(false);
    parentDirAction_->setEnabled(false);
    copyRightNextAction_->setEnabled(false);
    copyLeftNextAction_->setEnabled(false);
    connect(nextFileAction_, &QAction::triggered, this, [this]() { stepChildFile(1); });
    connect(prevFileAction_, &QAction::triggered, this, [this]() { stepChildFile(-1); });
    connect(parentDirAction_, &QAction::triggered, this, &CompareWindow::gotoParentFolder);
    connect(copyRightNextAction_, &QAction::triggered, this, [this]() { copyChildAndNext(true); });
    connect(copyLeftNextAction_, &QAction::triggered, this, [this]() { copyChildAndNext(false); });
    updateFormatActions();
    lockSessionAction_->setCheckable(true);
    lockSessionAction_->setEnabled(false);
    workflowux::bindCustomShortcut(folderCompareAction_, QStringLiteral("folderCompare"),
                                   QKeySequence(text("Ctrl+Shift+D")));
    workflowux::bindCustomShortcut(textCompareAction_, QStringLiteral("textCompare"),
                                   QKeySequence(text("Ctrl+Shift+T")));
    workflowux::bindCustomShortcut(clipboardCompareAction_, QStringLiteral("clipboardCompare"),
                                   QKeySequence(text("Ctrl+Shift+C")));
    textMergeAction_->setShortcut(QKeySequence(text("Ctrl+Shift+G")));
    folderMergeAction_->setShortcut(QKeySequence(text("Ctrl+Shift+F")));
    imageCompareAction_->setShortcut(QKeySequence(text("Ctrl+Shift+I")));
    archiveCompareAction_->setShortcut(QKeySequence(text("Ctrl+Shift+Z")));
    tableCompareAction_->setShortcut(QKeySequence(text("Ctrl+Shift+B")));
    executableCompareAction_->setShortcut(QKeySequence(text("Ctrl+Shift+V")));
    mediaCompareAction_->setShortcut(QKeySequence(text("Ctrl+Shift+M")));
    registryCompareAction_->setShortcut(QKeySequence(text("Ctrl+Shift+R")));

    saveSessionAction_->setIcon(apptheme::icon(apptheme::IconId::Save));
    loadSessionAction_->setIcon(apptheme::icon(apptheme::IconId::Open));
    binaryCompareAction_->setIcon(apptheme::icon(apptheme::IconId::Binary));
    folderCompareAction_->setIcon(apptheme::icon(apptheme::IconId::FolderCompare));
    textCompareAction_->setIcon(apptheme::icon(apptheme::IconId::TextCompare));
    textMergeAction_->setIcon(apptheme::icon(apptheme::IconId::TextMerge));
    folderMergeAction_->setIcon(apptheme::icon(apptheme::IconId::FolderMerge));
    imageCompareAction_->setIcon(apptheme::icon(apptheme::IconId::ImageCompare));
    archiveCompareAction_->setIcon(apptheme::icon(apptheme::IconId::ArchiveCompare));
    tableCompareAction_->setIcon(apptheme::icon(apptheme::IconId::TableCompare));
    executableCompareAction_->setIcon(apptheme::icon(apptheme::IconId::ExecutableCompare));
    mediaCompareAction_->setIcon(apptheme::icon(apptheme::IconId::MediaCompare));
    registryCompareAction_->setIcon(apptheme::icon(apptheme::IconId::RegistryCompare));

    menuBar()->setObjectName(QStringLiteral("unusedNativeMenuBar"));
    menuBar()->hide();
    menuBar()->setMaximumHeight(0);
    classicMenuBar_ = new QMenuBar(this);
    classicMenuBar_->setObjectName(QStringLiteral("sessionMenuBar"));
    classicMenuBar_->hide();
    classicMenuBar_->setMaximumHeight(0);
    QMenu* sessionMenu = new QMenu(text("会话(S)"), this);
    sessionMenu->setObjectName(QStringLiteral("sessionMenu"));
    newSessionMenu_ = sessionMenu->addMenu(text("新建会话(N)"));
    newSessionMenu_->setObjectName(QStringLiteral("newSessionMenu"));
    newSessionMenu_->menuAction()->setObjectName(QStringLiteral("newSessionRootAction"));
    newSessionMenu_->menuAction()->setToolTip(
        text("按比较类型新建会话，入口与成熟比较工具习惯保持一致。"));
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
    sessionMenu->addAction(loadSessionAction_);
    sessionMenu->addAction(lockSessionAction_);
    sessionMenu->addSeparator();
    sessionMenu->addAction(saveWorkspaceAction_);
    sessionMenu->addAction(loadWorkspaceAction_);
    QMenu* fileMenu = new QMenu(text("文件(F)"), this);
    fileMenu->addAction(loadSessionAction_);
    fileMenu->addAction(saveSessionAction_);
    fileMenu->addAction(loadWorkspaceAction_);
    fileMenu->addAction(saveWorkspaceAction_);
    fileMenu->addSeparator();
    fileMenu->addAction(binaryCompareAction_);
    fileMenu->addAction(folderCompareAction_);
    fileMenu->addAction(textCompareAction_);
    fileMenu->addAction(textMergeAction_);
    fileMenu->addAction(folderMergeAction_);
    fileMenu->addAction(imageCompareAction_);
    fileMenu->addAction(archiveCompareAction_);
    fileMenu->addAction(tableCompareAction_);
    fileMenu->addAction(executableCompareAction_);
    fileMenu->addAction(mediaCompareAction_);
    fileMenu->addAction(registryCompareAction_);
    QMenu* toolsMenu = new QMenu(text("工具(T)"), this);
    toolsMenu->addAction(settingsAction);
    QMenu* helpMenu = new QMenu(text("帮助(H)"), this);
    helpMenu->addAction(helpAction);
    helpMenu->addSeparator();
    helpMenu->addAction(aboutAction);
    defaultMenus_ = {sessionMenu, fileMenu, toolsMenu, helpMenu};
    for (QMenu* menu : defaultMenus_) {
        classicMenuBar_->addMenu(menu);
    }
    const auto registerMenuShortcuts = [this](auto& self, QMenu* menu) -> void {
        if (!menu) return;
        for (QAction* act : menu->actions()) {
            if (!act) continue;
            if (QMenu* sub = act->menu()) {
                self(self, sub);
            } else if (!act->shortcut().isEmpty() && !actions().contains(act)) {
                addAction(act);
            }
        }
    };
    for (QMenu* menu : defaultMenus_) {
        registerMenuShortcuts(registerMenuShortcuts, menu);
    }
    appMenus_.session = {newSessionMenu_->menuAction(), workbenchAction_,
                         nextFileAction_, prevFileAction_, parentDirAction_,
                         copyRightNextAction_, copyLeftNextAction_,
                         loadSessionAction_, saveSessionAction_, saveSessionAsAction_,
                         lockSessionAction_, loadWorkspaceAction_, saveWorkspaceAction_};
    appMenus_.settings = settingsAction;
    appMenus_.help = {helpAction, aboutAction};

    workbenchAction_->setObjectName(text("workbenchAction"));
    workbenchAction_->setIcon(apptheme::icon(apptheme::IconId::Home));

    sessionTabs_ = workflowux::createTitle(this, text("二进制比较"));
    sessionTabs_->removeTab(0);
    sessionTabs_->setTabsClosable(true);
    sessionTabs_->setMovable(true);
    sessionTabs_->setSelectionBehaviorOnRemove(QTabBar::SelectPreviousTab);
    sessionTabs_->setAccessibleName(text("会话标签"));
    sessionTabs_->setToolTip(text("选择、关闭、拖动重排或向下拖出到独立新窗口"));
    sessionTabs_->setContextMenuPolicy(Qt::CustomContextMenu);
    sessionTabs_->installEventFilter(this);
    connect(sessionTabs_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const int idx = sessionTabs_->tabAt(pos);
        if (idx < 0 || idx >= sessions_.size()) return;
        QMenu menu(this);
        QAction* detachAct = menu.addAction(text("在独立新窗口中打开"));
        connect(detachAct, &QAction::triggered, this, [this, idx]() {
            detachSessionToNewWindow(idx);
        });
        QAction* closeAct = menu.addAction(text("关闭此标签"));
        connect(closeAct, &QAction::triggered, this, [this, idx]() {
            closeSession(idx);
        });
        menu.exec(sessionTabs_->mapToGlobal(pos));
    });
    titleBar_ = new TitleBar(sessionTabs_, this);

    auto* newWinSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+N")), this);
    workflowux::bindCustomShortcut(newWinSc, QStringLiteral("newWindow"),
                                   QKeySequence(QStringLiteral("Ctrl+N")));
    newWinSc->setContext(Qt::WindowShortcut);
    connect(newWinSc, &QShortcut::activated, this, &CompareWindow::openNewWindow);
    auto* cmdPalSc2 = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+P")), this);
    cmdPalSc2->setContext(Qt::WindowShortcut);
    connect(cmdPalSc2, &QShortcut::activated, this, &CompareWindow::openCmdPalette);
    titleBar_->addButton()->setMenu(newSessionMenu_);
    mainMenuPopup_ = new QMenu(this);
    mainMenuPopup_->setObjectName(QStringLiteral("mainMenuPopup"));
    connect(mainMenuPopup_, &QMenu::aboutToShow, this, [this]() {
        const auto hasVisibleAction = [](auto& self, const QMenu* menu) -> bool {
            if (!menu) return false;
            for (QAction* act : menu->actions()) {
                if (!act || act->isSeparator() || !act->isVisible()) continue;
                if (QMenu* sub = act->menu()) {
                    if (self(self, sub)) return true;
                } else {
                    return true;
                }
            }
            return false;
        };
        const QList<QAction*> old = mainMenuPopup_->actions();
        for (QAction* a : old) {
            mainMenuPopup_->removeAction(a);
        }
        for (QAction* top : classicMenuBar_->actions()) {
            if (!top || !top->isVisible()) continue;
            if (QMenu* sub = top->menu()) {
                if (!hasVisibleAction(hasVisibleAction, sub)) continue;
            }
            mainMenuPopup_->addAction(top);
        }
    });
    titleBar_->menuButton()->setMenu(mainMenuPopup_);
    connect(titleBar_, &TitleBar::homeClicked, this, &CompareWindow::showWorkbench);
    connect(titleBar_, &TitleBar::searchClicked, this, &CompareWindow::showCmdPalette);
    connect(titleBar_, &TitleBar::themeToggled, this, [this]() {
        setThemeMode(isDarkTheme() ? QStringLiteral("light") : QStringLiteral("dark"));
    });
    connect(titleBar_, &TitleBar::minClicked, this, &QWidget::showMinimized);
    connect(titleBar_, &TitleBar::maxClicked, this, [this]() {
        if (isMaximized()) {
            showNormal();
        } else {
            showMaximized();
        }
    });
    connect(titleBar_, &TitleBar::closeClicked, this, &QWidget::close);

    workflowStack_ = new QStackedWidget(this);
    workflowStack_->setObjectName(text("workflowStack"));
    connect(workflowStack_, &QStackedWidget::currentChanged, this, [this](int) {
        syncMenus();
    });
    QQuickWidget* navigation = new QQuickWidget(workflowStack_);
    navigation->setObjectName(text("modernNavigation"));
    navigation->setResizeMode(QQuickWidget::SizeRootObjectToView);
    navigation->setClearColor(Qt::transparent);
    navigation->engine()->addImageProvider(
        QStringLiteral("themeicon"), apptheme::createIconProvider());
    navigation->rootContext()->setContextProperty(QStringLiteral("workspace"), this);
    navigation->rootContext()->setContextProperty(
        QStringLiteral("applicationVersion"),
        QStringLiteral(BINARY_FILE_COMPARER_VERSION));
    navigation->setSource(QUrl(QStringLiteral("qrc:/modern/ModernNavigation.qml")));
    workbenchPage_ = navigation;
    workbenchPage_->setObjectName(text("workbenchPage"));
    workflowStack_->addWidget(workbenchPage_);

    QWidget* workspaceShell = new QWidget(this);
    workspaceShell->setObjectName(QStringLiteral("workspaceShell"));
    QVBoxLayout* workspaceShellLayout = new QVBoxLayout(workspaceShell);
    workspaceShellLayout->setContentsMargins(0, 0, 0, 0);
    workspaceShellLayout->setSpacing(0);
    workspaceShellLayout->addWidget(titleBar_);
    workspaceShellLayout->addWidget(classicMenuBar_);
    workspaceShellLayout->addWidget(workflowStack_, 1);
    setCentralWidget(workspaceShell);

    connect(sessionTabs_, &QTabBar::currentChanged, this, [this](int index) {
        if (!synchronizingSessionTabs_ && index >= 0) {
            activateSession(index);
        }
    });
    connect(sessionTabs_, &QTabBar::tabCloseRequested,
            this, &CompareWindow::closeSession);
    connect(sessionTabs_, &QTabBar::tabMoved,
            this, &CompareWindow::moveSession);

    statusBar()->setObjectName(QStringLiteral("workspaceMessageBar"));
    statusBar()->setSizeGripEnabled(false);
    statusBar()->setMinimumHeight(0);
    statusBar()->setMaximumHeight(0);
    connect(statusBar(), &QStatusBar::messageChanged, this, [this](const QString& message) {
        const bool homeActive = workflowStack_ && workflowStack_->currentWidget() == workbenchPage_;
        const bool showWorkspaceBar = homeActive && !message.isEmpty();
        statusBar()->setMaximumHeight(showWorkspaceBar ? 26 : 0);
        statusBar()->setVisible(showWorkspaceBar);
    });

    connect(saveSessionAction_, &QAction::triggered, this, &CompareWindow::saveSession);
    connect(saveSessionAsAction_, &QAction::triggered, this, &CompareWindow::saveSessionAs);
    connect(loadSessionAction_, &QAction::triggered, this, &CompareWindow::loadSession);
    connect(lockSessionAction_, &QAction::triggered, this, &CompareWindow::lockSession);
    connect(saveWorkspaceAction_, &QAction::triggered, this, &CompareWindow::saveWorkspaceAs);
    connect(loadWorkspaceAction_, &QAction::triggered, this, &CompareWindow::loadWorkspace);
    connect(folderCompareAction_, &QAction::triggered, this, &CompareWindow::showFolderCompare);
    connect(textCompareAction_, &QAction::triggered, this, &CompareWindow::showTextCompare);
    connect(clipboardCompareAction_, &QAction::triggered, this, &CompareWindow::showClipboardCompare);
    connect(textMergeAction_, &QAction::triggered, this, &CompareWindow::showTextMerge);
    connect(binaryCompareAction_, &QAction::triggered,
            this, [this]() { openSession(QStringLiteral("binary")); });
    connect(folderMergeAction_, &QAction::triggered, this, &CompareWindow::showFolderMerge);
    connect(imageCompareAction_, &QAction::triggered, this, &CompareWindow::showImageCompare);
    connect(archiveCompareAction_, &QAction::triggered, this, &CompareWindow::showArchiveCompare);
    connect(tableCompareAction_, &QAction::triggered, this, &CompareWindow::showTableCompare);
    connect(executableCompareAction_, &QAction::triggered, this, &CompareWindow::showExecutableCompare);
    connect(mediaCompareAction_, &QAction::triggered, this, &CompareWindow::showMediaCompare);
    connect(registryCompareAction_, &QAction::triggered, this, &CompareWindow::showRegistryCompare);
    connect(workbenchAction_, &QAction::triggered, this, &CompareWindow::showWorkbench);
    connect(settingsAction, &QAction::triggered, this, &CompareWindow::showSettings);
    connect(helpAction, &QAction::triggered, this, [this]() {
        HelpDialog* dialog = new HelpDialog(HelpDialog::QuickStartPage, this);
        dialog->show();
        apptheme::applyWindowFrame(dialog, apptheme::isDark());
    });
    connect(aboutAction, &QAction::triggered, this, [this]() {
        HelpDialog* dialog = new HelpDialog(HelpDialog::SoftwareInformationPage, this);
        dialog->show();
        apptheme::applyWindowFrame(dialog, apptheme::isDark());
    });
    connect(viewRecompareAction_, &QAction::triggered, this, [this]() {
        dispatchViewAction(QStringLiteral("recompare"));
    });

    if (titleBar_) {
        titleBar_->setDark(apptheme::isDark());
    }
    syncMenus();
    showWorkbench();
    if (QCoreApplication::applicationName().compare(QLatin1String("Compare"), Qt::CaseInsensitive) == 0) {
        QSettings geoSettings(QSettings::defaultFormat(), QSettings::UserScope,
                              QStringLiteral("LiHao"), QStringLiteral("Compare"));
        const QByteArray savedGeo = geoSettings.value(QStringLiteral("mainWindow/geometry")).toByteArray();
        if (!savedGeo.isEmpty() && restoreGeometry(savedGeo)) {
            const QRect fg = frameGeometry();
            bool visibleOnScreen = false;
            for (const QScreen* scr : QGuiApplication::screens()) {
                if (scr && scr->availableGeometry().intersects(fg)) {
                    visibleOnScreen = true;
                    break;
                }
            }
            if (!visibleOnScreen) resize(1240, 820);
        }
    }
}

CompareWindow::~CompareWindow()
{
    qApp->removeEventFilter(this);
    for (const OpenSession& session : sessions_) {
        if (session.page) {
            disconnect(session.page, 0, this, 0);
        }
    }
    if (workbenchPage_) {
        if (workflowStack_) {
            workflowStack_->removeWidget(workbenchPage_);
        }
        delete workbenchPage_;
        workbenchPage_ = 0;
    }
}

bool CompareWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == sessionTabs_ && event) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                tabTearIndex_ = sessionTabs_->tabAt(me->position().toPoint());
                tabTearPressPos_ = me->globalPosition().toPoint();
                tabTearDragging_ = (tabTearIndex_ >= 0);
            }
        } else if (event->type() == QEvent::MouseMove && tabTearDragging_) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (!(me->buttons() & Qt::LeftButton)) {
                tabTearDragging_ = false;
            } else {
                const QPoint gp = me->globalPosition().toPoint();
                const QRect barGlobal(sessionTabs_->mapToGlobal(QPoint(0, 0)), sessionTabs_->size());
                if (gp.y() > barGlobal.bottom() + 36 || gp.y() < barGlobal.top() - 36) {
                    const int idx = tabTearIndex_;
                    tabTearDragging_ = false;
                    tabTearIndex_ = -1;
                    detachSessionToNewWindow(idx, gp);
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            tabTearDragging_ = false;
            tabTearIndex_ = -1;
        }
    }
    QWidget* target = qobject_cast<QWidget*>(watched);
    if (!target || !event) {
        return QMainWindow::eventFilter(watched, event);
    }
    QWidget* owner = target;
    while (owner && owner != this) {
        owner = owner->parentWidget();
    }
    if (owner != this) {
        return QMainWindow::eventFilter(watched, event);
    }

    IWorkflowPage* wfPage = dropWorkflowPage(target, this);
    if (!wfPage && workflowStack_) {
        wfPage = workflowContract(workflowStack_->currentWidget());
    }

    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove ||
        event->type() == QEvent::Drop) {
        auto* drop = static_cast<QDropEvent*>(event);
        if (drop->mimeData()->hasUrls() && wfPage && wfPage->rejectBusyDrop()) {
            drop->ignore();
            return true;
        }
    }

    if (event->type() == QEvent::DragEnter) {
        QDragEnterEvent* drag = static_cast<QDragEnterEvent*>(event);
        if (drag->mimeData()->hasUrls()) {
            drag->acceptProposedAction();
            showStatus(text("可以在当前页面释放本地文件或文件夹。"));
            return true;
        }
    } else if (event->type() == QEvent::DragMove) {
        QDragMoveEvent* drag = static_cast<QDragMoveEvent*>(event);
        if (drag->mimeData()->hasUrls()) {
            drag->acceptProposedAction();
            showStatus(text("松开以载入比较输入。"));
            return true;
        }
    } else if (event->type() == QEvent::Drop) {
        QDropEvent* drop = static_cast<QDropEvent*>(event);
        if (drop->mimeData()->hasUrls()) {
            QVariantList urls;
            for (const QUrl& url : drop->mimeData()->urls()) {
                urls.append(QVariant::fromValue(url));
            }
            handleDrop(urls, target, drop->position());
            drop->acceptProposedAction();
            return true;
        }
    } else if (event->type() == QEvent::DragLeave) {
        clearStatus();
    }
    return QMainWindow::eventFilter(watched, event);
}

void CompareWindow::closeEvent(QCloseEvent* event)
{
    if (hasRunningTask()) {
        if (!closePending_) {
            const QMessageBox::StandardButton choice = QMessageBox::question(
                this, text("比较仍在进行"),
                text("当前比较尚未完成，关闭窗口将停止当前比较。要继续比较吗？"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
            if (choice == QMessageBox::Yes) {
                event->ignore();
                return;
            }
            closePending_ = true;
        }
        cancelTasks();
        event->ignore();
        QTimer::singleShot(100, this, &CompareWindow::finishClose);
        return;
    }
    closePending_ = false;
    captureSessionState(activeSessionIndex());
    int dirtyCount = 0;
    bool hasUnsavedEdits = false;
    for (const OpenSession& session : sessions_) {
        const bool contentDirty = pageHasUnsavedEdits(session);
        if (contentDirty) {
            hasUnsavedEdits = true;
        }
        if (session.dirty || contentDirty) {
            ++dirtyCount;
        }
    }
    if (hasUnsavedEdits) {
        QMessageBox box(QMessageBox::Question,
                        text("关闭未保存会话"),
                        text("当前有 %1 个未保存会话（含未保存的文本或字节修改）。是否先保存再关闭？")
                            .arg(qMax(1, dirtyCount)),
                        QMessageBox::Save | QMessageBox::Yes | QMessageBox::No,
                        this);
        box.setDefaultButton(QMessageBox::No);
        if (auto* btn = box.button(QMessageBox::Save)) btn->setText(text("保存并关闭"));
        if (auto* btn = box.button(QMessageBox::Yes)) btn->setText(text("放弃并关闭"));
        if (auto* btn = box.button(QMessageBox::No)) btn->setText(text("取消"));
        const int chosen = box.exec();
        if (chosen == QMessageBox::No) {
            event->ignore();
            return;
        }
        if (chosen == QMessageBox::Save) {
            bool allSaved = true;
            for (const OpenSession& session : sessions_) {
                if (session.contract && session.contract->hasUnsavedChanges()
                    && !session.contract->saveUnsavedChanges()) {
                    allSaved = false;
                }
            }
            if (!allSaved) {
                event->ignore();
                return;
            }
        }
    } else if (dirtyCount > 0
               && QMessageBox::question(
                      this,
                      text("关闭未保存会话"),
                      text("当前有 %1 个未保存会话（参数或文本修改）。关闭并放弃这些修改吗？")
                          .arg(dirtyCount),
                      QMessageBox::Yes | QMessageBox::No,
                      QMessageBox::No) != QMessageBox::Yes) {
        event->ignore();
        return;
    }
    if (QCoreApplication::applicationName().compare(QLatin1String("Compare"), Qt::CaseInsensitive) == 0) {
        QSettings geoSettings(QSettings::defaultFormat(), QSettings::UserScope,
                              QStringLiteral("LiHao"), QStringLiteral("Compare"));
        geoSettings.setValue(QStringLiteral("mainWindow/geometry"), saveGeometry());
    }
    saveAutoSession();
    QMainWindow::closeEvent(event);
}

void CompareWindow::ensureNativeFrame()
{
#ifdef Q_OS_WIN
    if (!testAttribute(Qt::WA_WState_Created)
        || QGuiApplication::platformName() != QLatin1String("windows")) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (!hwnd) {
        return;
    }
    if (!nativeStyleApplied_) {
        const LONG_PTR current = GetWindowLongPtrW(hwnd, GWL_STYLE);
        const LONG_PTR wanted = current | WS_CAPTION | WS_THICKFRAME
            | WS_MAXIMIZEBOX | WS_MINIMIZEBOX | WS_SYSMENU;
        if (wanted != current) {
            SetWindowLongPtrW(hwnd, GWL_STYLE, wanted);
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                         SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE
                             | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        nativeStyleApplied_ = true;
    }
    apptheme::applyMainChrome(this, apptheme::isDark());
#endif
}

bool CompareWindow::event(QEvent* event)
{
    const bool handled = QMainWindow::event(event);
    if (event && event->type() == QEvent::WinIdChange) {
        nativeStyleApplied_ = false;
        ensureNativeFrame();
    }
    return handled;
}

void CompareWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event && event->type() == QEvent::WindowStateChange && titleBar_) {
        titleBar_->setMaximized(isMaximized());
    }
}

bool CompareWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result)
{
#ifdef Q_OS_WIN
    if (eventType == QByteArrayLiteral("windows_generic_MSG")
        && QGuiApplication::platformName() == QLatin1String("windows")
        && message && result) {
        MSG* msg = static_cast<MSG*>(message);
        if (msg->message == WM_NCCALCSIZE) {
            if (msg->wParam == TRUE) {
                auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam);
                if (IsZoomed(msg->hwnd)) {
                    HMONITOR monitor = MonitorFromWindow(msg->hwnd, MONITOR_DEFAULTTONEAREST);
                    MONITORINFO mi = {};
                    mi.cbSize = sizeof(mi);
                    if (monitor && GetMonitorInfoW(monitor, &mi)) {
                        params->rgrc[0] = mi.rcWork;
                    }
                }
            }
            *result = 0;
            return true;
        }
        if (msg->message == WM_NCHITTEST) {
            RECT wr = {};
            if (!GetWindowRect(msg->hwnd, &wr)) {
                return false;
            }
            const int x = GET_X_LPARAM(msg->lParam);
            const int y = GET_Y_LPARAM(msg->lParam);
            if (!IsZoomed(msg->hwnd)) {
                const int border = qMax(5, qRound(6.0 * devicePixelRatioF()));
                const bool onLeft = x >= wr.left && x < wr.left + border;
                const bool onRight = x <= wr.right && x > wr.right - border;
                const bool onTop = y >= wr.top && y < wr.top + border;
                const bool onBottom = y <= wr.bottom && y > wr.bottom - border;
                if (onTop && onLeft) { *result = HTTOPLEFT; return true; }
                if (onTop && onRight) { *result = HTTOPRIGHT; return true; }
                if (onBottom && onLeft) { *result = HTBOTTOMLEFT; return true; }
                if (onBottom && onRight) { *result = HTBOTTOMRIGHT; return true; }
                if (onLeft) { *result = HTLEFT; return true; }
                if (onRight) { *result = HTRIGHT; return true; }
                if (onTop) { *result = HTTOP; return true; }
                if (onBottom) { *result = HTBOTTOM; return true; }
            }
            const int physW = wr.right - wr.left;
            const int physH = wr.bottom - wr.top;
            if (titleBar_ && titleBar_->isVisible() && physW > 0 && physH > 0) {
                const int lx = qRound(double(x - wr.left) * double(width()) / double(physW));
                const int ly = qRound(double(y - wr.top) * double(height()) / double(physH));
                const QPoint barPos = titleBar_->mapFrom(this, QPoint(lx, ly));
                const TitleBar::HitZone zone = titleBar_->hitTestLocal(barPos);
                if (zone == TitleBar::HitZone::MaxButton) {
                    *result = HTMAXBUTTON;
                    return true;
                }
                if (zone == TitleBar::HitZone::Caption) {
                    *result = HTCAPTION;
                    return true;
                }
            }
            *result = HTCLIENT;
            return true;
        }
        if (msg->message == WM_NCMOUSEMOVE) {
            if (titleBar_) {
                titleBar_->setMaxHovered(msg->wParam == HTMAXBUTTON);
            }
            TRACKMOUSEEVENT tme = {};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_NONCLIENT | TME_LEAVE;
            tme.hwndTrack = msg->hwnd;
            TrackMouseEvent(&tme);
            return false;
        }
        if (msg->message == WM_NCMOUSELEAVE) {
            if (titleBar_) {
                titleBar_->setMaxHovered(false);
                titleBar_->setMaxPressed(false);
            }
            return false;
        }
        if (msg->message == WM_NCLBUTTONDOWN && msg->wParam == HTMAXBUTTON) {
            if (titleBar_) {
                titleBar_->setMaxPressed(true);
            }
            *result = 0;
            return true;
        }
        if (msg->message == WM_NCLBUTTONUP && msg->wParam == HTMAXBUTTON) {
            if (titleBar_) {
                titleBar_->setMaxPressed(false);
                titleBar_->setMaxHovered(false);
            }
            if (isMaximized()) {
                showNormal();
            } else {
                showMaximized();
            }
            *result = 0;
            return true;
        }
    }
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}

void CompareWindow::syncMenus()
{
    if (!classicMenuBar_) {
        return;
    }
    const auto hasVisibleAction = [](auto& self, const QMenu* menu) -> bool {
        if (!menu) return false;
        for (QAction* act : menu->actions()) {
            if (!act || act->isSeparator() || !act->isVisible()) continue;
            if (QMenu* sub = act->menu()) {
                if (self(self, sub)) return true;
            } else {
                return true;
            }
        }
        return false;
    };
    const QList<QAction*> oldActions = classicMenuBar_->actions();
    for (QAction* action : oldActions) {
        classicMenuBar_->removeAction(action);
    }
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    QMenuBar* embeddedMenus = nullptr;
    if (current && current != workbenchPage_) {
        embeddedMenus = current->findChild<QMenuBar*>(QStringLiteral("sessionMenuBar"));
        for (QMenuBar* bar : current->findChildren<QMenuBar*>(QStringLiteral("sessionMenuBar"))) {
            bar->hide();
        }
    }
    if (embeddedMenus) {
        for (QAction* action : embeddedMenus->actions()) {
            if (!action || !action->isVisible()) continue;
            if (QMenu* sub = action->menu()) {
                if (!hasVisibleAction(hasVisibleAction, sub)) continue;
            }
            classicMenuBar_->addAction(action);
        }
    } else {
        for (QMenu* menu : defaultMenus_) {
            if (!hasVisibleAction(hasVisibleAction, menu)) continue;
            classicMenuBar_->addMenu(menu);
        }
    }
    classicMenuBar_->hide();
    classicMenuBar_->setMaximumHeight(0);
    if (titleBar_) {
        titleBar_->setHomeActive(!current || current == workbenchPage_);
    }
    syncChildActions();
}

void CompareWindow::openQuickSwitch()
{
    QMenu* menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("quickSwitchMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);

    if (!sessions_.isEmpty()) {
        for (int i = 0; i < sessions_.size(); ++i) {
            const OpenSession& session = sessions_.at(i);
            const QString prefix = (i == activeSessionIndex()) ? text("● ") : text("○ ");
            QAction* tabAction = menu->addAction(prefix + session.title);
            connect(tabAction, &QAction::triggered, this, [this, i]() {
                activateSession(i);
            });
        }
        menu->addSeparator();
    }
    QAction* homeAction = menu->addAction(apptheme::icon(apptheme::IconId::Home), text("返回现代主页"));
    connect(homeAction, &QAction::triggered, this, &CompareWindow::showWorkbench);
    if (newSessionMenu_) {
        menu->addMenu(newSessionMenu_);
    }
    menu->addSeparator();
    QAction* toggleThemeAction = menu->addAction(
        apptheme::icon(isDarkTheme() ? apptheme::IconId::Sun : apptheme::IconId::Moon),
        isDarkTheme() ? text("切换到现代浅色") : text("切换到石墨深色"));
    connect(toggleThemeAction, &QAction::triggered, this, [this]() {
        setThemeMode(isDarkTheme() ? QStringLiteral("light") : QStringLiteral("dark"));
    });
    if (appMenus_.settings) {
        menu->addAction(appMenus_.settings);
    }

    QPoint popupPos;
    if (titleBar_ && titleBar_->searchButton() && titleBar_->searchButton()->isVisible()) {
        QToolButton* btn = titleBar_->searchButton();
        popupPos = btn->mapToGlobal(QPoint(0, btn->height() + 4));
    } else if (titleBar_) {
        popupPos = mapToGlobal(QPoint(qMax(12, width() / 2 - 120), titleBar_->height() + 4));
    } else {
        popupPos = mapToGlobal(QPoint(24, 42));
    }
    menu->popup(popupPos);
}

QLabel* CompareWindow::activeStatusLabel() const
{
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    if (!current || current == workbenchPage_) {
        return nullptr;
    }
    for (QLabel* label : current->findChildren<QLabel*>()) {
        if (label->property("statusRole").toBool()) {
            return label;
        }
    }
    return nullptr;
}

void CompareWindow::showStatus(const QString& message, int timeoutMs)
{
    if (statusRestoreTimer_) {
        statusRestoreTimer_->stop();
    }
    if (QLabel* label = activeStatusLabel()) {
        statusBar()->clearMessage();
        statusBar()->setMaximumHeight(0);
        statusBar()->hide();
        if (savedStatusLabel_ != label) {
            savedStatusLabel_ = label;
            savedStatusText_ = label->text();
        }
        transientStatusText_ = message;
        label->setText(message);
        if (timeoutMs > 0 && statusRestoreTimer_) {
            statusRestoreTimer_->start(timeoutMs);
        }
        return;
    }
    savedStatusLabel_.clear();
    transientStatusText_.clear();
    statusBar()->showMessage(message, timeoutMs);
}

void CompareWindow::clearStatus()
{
    if (statusRestoreTimer_) {
        statusRestoreTimer_->stop();
    }
    if (savedStatusLabel_) {
        if (!transientStatusText_.isEmpty()
            && savedStatusLabel_->text() == transientStatusText_) {
            savedStatusLabel_->setText(savedStatusText_);
        }
        savedStatusLabel_.clear();
    }
    transientStatusText_.clear();
    statusBar()->clearMessage();
    statusBar()->setMaximumHeight(0);
    statusBar()->hide();
}

void CompareWindow::showSettings()
{
    SettingsDialog* dialog = new SettingsDialog(this);
    connect(dialog, &QDialog::accepted, this, [this]() {
        showStatus(text("设置已保存并应用到所有窗口。"), 8000);
    });
    dialog->show();
    apptheme::applyWindowFrame(dialog, apptheme::isDark());
}

void CompareWindow::updateFormatActions()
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
        QString baseToolTip = action->property("formatBaseToolTip").toString();
        if (baseToolTip.isEmpty()) {
            baseToolTip = action->toolTip();
            action->setProperty("formatBaseToolTip", baseToolTip);
        }
        const bool enabled = formatregistry::isEnabled(QString::fromLatin1(binding.id));
        action->setEnabled(enabled);
        const QString toolTip = enabled
            ? baseToolTip
            : baseToolTip + text(" 当前已在设置中禁用，可在工具 → 设置 → 格式与归档中重新启用。");
        action->setToolTip(toolTip);
        action->setStatusTip(toolTip);
        action->setWhatsThis(toolTip);
    }
}

void CompareWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    ensureNativeFrame();
    if (titleBar_) {
        titleBar_->setMaximized(isMaximized());
    }
}

void CompareWindow::applyStyle()
{
    const bool dark = apptheme::isDark();
    QPixmapCache::clear();
    if (qApp) {
        qApp->setPalette(apptheme::buildPalette(dark));
    }
    setStyleSheet(apptheme::buildStyleSheet(dark));
    ensureNativeFrame();
    if (titleBar_) {
        titleBar_->setDark(dark);
        titleBar_->setMaximized(isMaximized());
    }
    if (classicMenuBar_) {
        classicMenuBar_->update();
    }

    if (sessionTabs_) {
        for (int i = 0; i < sessionTabs_->count(); ++i) {
            if (QWidget* btn = sessionTabs_->tabButton(i, QTabBar::RightSide)) {
                btn->update();
            }
        }
        sessionTabs_->update();
    }

    for (const OpenSession& entry : sessions_) {
        if (entry.contract) {
            entry.contract->applyPreferences();
        }
    }
    workflowux::refreshCustomShortcuts(this);
    const QList<QAbstractItemView*> itemViews = findChildren<QAbstractItemView*>();
    for (QAbstractItemView* iv : itemViews) {
        if (iv->viewport()) iv->viewport()->update();
    }

    emit themeChanged();
}
