#include "textcomparedialog_internal.h"
#include "externalconverterdialog.h"

using namespace textcomparedialog_detail;

void TextCompareDialog::buildWorkspaceLayout(TextCompareUiCtx* ctx,
                                             const workflowux::AppMenus& appMenus)
{
    Q_UNUSED(appMenus);
    const bool embeddedMode = ctx->embeddedMode;
    QLabel* leftPathLabel = ctx->leftPathLabel;
    QLabel* rightPathLabel = ctx->rightPathLabel;
    QWidget* pathContent = ctx->pathContent;
    const QString& leftPath = ctx->leftPath;
    const QString& rightPath = ctx->rightPath;

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("textCommandBar"), this);
    controls->setProperty("sessionSection", QStringLiteral("commandBar"));
    controls->setProperty("responsiveWideWidth", 900);
    controls->setProperty("responsiveCompactWidth", 800);
    const auto addSeparator = [controls](ResponsiveCommandBar::Priority priority) {
        QFrame* separator = new QFrame(controls);
        separator->setFrameShape(QFrame::VLine);
        separator->setFrameShadow(QFrame::Sunken);
        separator->setFixedWidth(2);
        controls->addAuxiliaryWidget(separator, priority);
    };
    if (!embeddedMode) {
        controls->addButton(homeButton_, ResponsiveCommandBar::Secondary);
        controls->addButton(sessionsButton_, ResponsiveCommandBar::Secondary);
        addSeparator(ResponsiveCommandBar::Secondary);
    } else {
        homeButton_->hide();
        sessionsButton_->hide();
    }
    controls->addButton(allFilterButton_, ResponsiveCommandBar::Essential);
    controls->addButton(differencesFilterButton_, ResponsiveCommandBar::Essential);
    controls->addButton(sameFilterButton_, ResponsiveCommandBar::Essential);
    controls->addButton(contextFilterButton_, ResponsiveCommandBar::Essential);
    controls->addButton(minorDifferencesButton_, ResponsiveCommandBar::Secondary);
    addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(advancedButton_, ResponsiveCommandBar::Secondary);
    connect(structuredTreeToggle_, &QToolButton::toggled,
            this, &TextCompareDialog::toggleStructuredTreeMode);
    controls->addButton(structuredTreeToggle_, ResponsiveCommandBar::Secondary);
    fileInfoButton_ = new QToolButton(this);
    fileInfoButton_->setObjectName(QStringLiteral("textFileInfoToggle"));
    fileInfoButton_->setText(text("信息"));
    fileInfoButton_->setToolTip(text("显示或隐藏紧凑文件元信息条（编码 / 换行 / 大小 / 修改时间）"));
    fileInfoButton_->setCheckable(true);
    fileInfoButton_->setChecked(!embeddedMode);
    fileInfoButton_->setProperty("compactAction", true);
    controls->addButton(fileInfoButton_, ResponsiveCommandBar::WideOnly);
    addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(copyButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(previousDifferenceButton_, ResponsiveCommandBar::Essential);
    controls->addButton(nextDifferenceButton_, ResponsiveCommandBar::Essential);
    addSeparator(ResponsiveCommandBar::Essential);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(startButton_, ResponsiveCommandBar::Essential);
    controls->addStretch(1);
    for (QPushButton* button : {cancelButton_, exportButton_, editButton_,
                                differenceListButton_}) {
        button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        button->hide();
    }

    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    QVBoxLayout* sessionAdvancedLayout = new QVBoxLayout(sessionAdvancedRow);
    sessionAdvancedLayout->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedLayout->setSpacing(0);
    QVBoxLayout* advancedRoot = new QVBoxLayout(advancedWidget_);
    advancedRoot->setContentsMargins(0, 2, 0, 2);
    advancedRoot->setSpacing(4);
    QHBoxLayout* advancedRow1 = new QHBoxLayout;
    advancedRow1->setContentsMargins(0, 0, 0, 0);
    advancedRow1->setSpacing(8);
    advancedRow1->addWidget(ignoreWhitespaceCheck_);
    advancedRow1->addWidget(ignoreCaseCheck_);
    advancedRow1->addWidget(new QLabel(text("最多保留差异"), this));
    advancedRow1->addWidget(maxDifferencesSpin_);
    advancedRow1->addWidget(stopAtMaxCheck_);
    advancedRow1->addStretch(1);
    QHBoxLayout* advancedRow2 = new QHBoxLayout;
    advancedRow2->setContentsMargins(0, 0, 0, 0);
    advancedRow2->setSpacing(8);
    advancedRow2->addWidget(new QLabel(text("对齐算法"), this));
    advancedRow2->addWidget(alignModeCombo_);
    advancedRow2->addWidget(new QLabel(text("结构化预处理"), this));
    advancedRow2->addWidget(structuredFormatCombo_);
    exportNormalizedButton_ = new QPushButton(text("导出规范化文件"), this);
    exportNormalizedButton_->setObjectName(QStringLiteral("textExportNormalizedButton"));
    exportNormalizedButton_->setProperty("compactAction", true);
    exportNormalizedButton_->setToolTip(
        text("将当前 JSON / YAML / TOML / XML / INI 规范化结果一键导出为独立文件"));
    exportNormalizedButton_->setEnabled(false);
    connect(exportNormalizedButton_, &QPushButton::clicked,
            this, &TextCompareDialog::promptExportNormalized);
    advancedRow2->addWidget(exportNormalizedButton_);
    advancedRow2->addWidget(new QLabel(text("歪斜容差"), this));
    advancedRow2->addWidget(skewSpin_);
    advancedRow2->addWidget(closenessCheck_);
    advancedRow2->addWidget(neverAlignCheck_);
    advancedRow2->addStretch(1);
    QHBoxLayout* advancedRow3 = new QHBoxLayout;
    advancedRow3->setContentsMargins(0, 0, 0, 0);
    advancedRow3->setSpacing(6);
    advancedRow3->addWidget(ignoreLeadWsCheck_);
    advancedRow3->addWidget(ignoreInnerWsCheck_);
    advancedRow3->addWidget(ignoreTrailWsCheck_);
    advancedRow3->addWidget(compareEolCheck_);
    advancedRow3->addWidget(ignoreCommentsCheck_);
    advancedRow3->addWidget(orphansImportantCheck_);
    advancedRow3->addWidget(ignoreRegexEdit_, 1);
    advancedRow3->addWidget(replacementRulesEdit_, 1);
    advancedRow3->addWidget(detectMovedCheck_);
    advancedRoot->addLayout(advancedRow1);
    advancedRoot->addLayout(advancedRow2);
    advancedRoot->addLayout(advancedRow3);
    sessionAdvancedLayout->addWidget(advancedWidget_);
    advancedWidget_->hide();
    sessionAdvancedRow->hide();

    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setAlternatingRowColors(true);
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setStretchLastSection(true);
    const int colWidths[5] = {76, 84, 84, 84, 84};
    for (int column = 0; column < 5; ++column) {
        table_->horizontalHeader()->setSectionResizeMode(column, QHeaderView::Interactive);
        table_->setColumnWidth(column, colWidths[column]);
    }
    table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);

    QLabel* leftPaneTitle = new QLabel(text("左侧内容 A"), this);
    leftPaneTitle->setObjectName(QStringLiteral("textLeftPaneTitle"));
    QLabel* rightPaneTitle = new QLabel(text("右侧内容 B"), this);
    rightPaneTitle->setObjectName(QStringLiteral("textRightPaneTitle"));
    leftPaneTitle->hide();
    rightPaneTitle->hide();
    QFrame* leftPreviewGroup = new QFrame(this);
    leftPreviewGroup->setObjectName(QStringLiteral("textLeftPane"));
    leftPreviewGroup->setFrameShape(QFrame::StyledPanel);
    leftPreviewGroup->setMinimumWidth(120);
    leftRulerFormatLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    leftRulerFormatLabel_->setMinimumWidth(0);
    QVBoxLayout* leftPreviewLayout = new QVBoxLayout(leftPreviewGroup);
    leftPreviewLayout->setContentsMargins(0, 0, 0, 0);
    leftPreviewLayout->setSpacing(0);
    leftPreviewLayout->addWidget(leftPaneTitle);
    leftPreviewLayout->addWidget(leftPreview_);
    QHBoxLayout* leftRulerLayout = new QHBoxLayout(leftRulerWidget_);
    leftRulerLayout->setContentsMargins(4, 0, 4, 0);
    leftRulerLayout->setSpacing(0);
    leftRulerLayout->addWidget(leftRulerLabel_);
    leftRulerLayout->addWidget(leftRulerFormatLabel_, 1);
    leftRulerLayout->addSpacing(64);
    leftPreviewLayout->addWidget(leftRulerWidget_);
    QFrame* rightPreviewGroup = new QFrame(this);
    rightPreviewGroup->setObjectName(QStringLiteral("textRightPane"));
    for (auto* widget : QList<QWidget*>{leftEdit_, leftButton_, leftSaveButton_, leftPathLabel,
                                        leftPreviewGroup, leftMetadataLabel_, leftLineDetailLabel_}) {
        widget->setProperty("textDropRight", false);
    }
    for (auto* widget : QList<QWidget*>{rightEdit_, rightButton_, rightSaveButton_, rightPathLabel,
                                        rightPreviewGroup, rightMetadataLabel_, rightLineDetailLabel_}) {
        widget->setProperty("textDropRight", true);
    }
    rightPreviewGroup->setFrameShape(QFrame::StyledPanel);
    rightPreviewGroup->setMinimumWidth(120);
    rightRulerFormatLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    rightRulerFormatLabel_->setMinimumWidth(0);
    QVBoxLayout* rightPreviewLayout = new QVBoxLayout(rightPreviewGroup);
    rightPreviewLayout->setContentsMargins(0, 0, 0, 0);
    rightPreviewLayout->setSpacing(0);
    rightPreviewLayout->addWidget(rightPaneTitle);
    rightPreviewLayout->addWidget(rightPreview_);
    QHBoxLayout* rightRulerLayout = new QHBoxLayout(rightRulerWidget_);
    rightRulerLayout->setContentsMargins(4, 0, 4, 0);
    rightRulerLayout->setSpacing(0);
    rightRulerLayout->addWidget(rightRulerLabel_);
    rightRulerLayout->addWidget(rightRulerFormatLabel_, 1);
    rightRulerLayout->addSpacing(64);
    rightPreviewLayout->addWidget(rightRulerWidget_);

    QFrame* mainContent = new QFrame(this);
    mainContent->setObjectName(QStringLiteral("textMainContent"));
    mainContent->setProperty("sessionSection", QStringLiteral("content"));
    leftPreview_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QSplitter* paneSplitter = new QSplitter(Qt::Horizontal, mainContent);
    paneSplitter->setObjectName(QStringLiteral("textPaneSplitter"));
    paneSplitter->setChildrenCollapsible(false);
    paneSplitter->setHandleWidth(18);
    paneSplitter->setOpaqueResize(true);
    paneSplitter->addWidget(leftPreviewGroup);
    paneSplitter->addWidget(rightPreviewGroup);
    paneSplitter->setStretchFactor(0, 1);
    paneSplitter->setStretchFactor(1, 1);
    if (QSplitterHandle* handle = paneSplitter->handle(1)) {
        auto* handleLayout = new QVBoxLayout(handle);
        handleLayout->setContentsMargins(0, 0, 0, 0);
        handleLayout->setSpacing(0);
        gutter_->setParent(handle);
        handleLayout->addWidget(gutter_);
    }
    auto syncPathBarStretch = [pathContent = ctx->pathContent, paneSplitter]() {
        if (!pathContent || !paneSplitter) return;
        auto* grid = qobject_cast<QGridLayout*>(pathContent->layout());
        const QList<int> sizes = paneSplitter->sizes();
        if (!grid || sizes.size() != 2) return;
        const int lw = (std::max)(1, sizes.at(0));
        const int rw = (std::max)(1, sizes.at(1));
        grid->setColumnStretch(1, lw);
        grid->setColumnStretch(5, rw);
    };
    connect(paneSplitter, &QSplitter::splitterMoved, this,
            [syncPathBarStretch](int, int) { syncPathBarStretch(); });
    gutter_->setResetSplitHandler(syncPathBarStretch);

    QHBoxLayout* mainContentLayout = new QHBoxLayout(mainContent);
    mainContentLayout->setContentsMargins(0, 0, 0, 0);
    mainContentLayout->setSpacing(0);
    mainContentLayout->addWidget(overview_);
    mainContentLayout->addSpacing(1);
    mainContentLayout->addWidget(paneSplitter, 1);

    QSplitter* contentSplitter = new QSplitter(Qt::Vertical, this);
    contentSplitter->setObjectName(QStringLiteral("textContentSplitter"));
    contentSplitter->addWidget(mainContent);
    contentSplitter->addWidget(table_);
    contentSplitter->setStretchFactor(0, 3);
    contentSplitter->setStretchFactor(1, 1);
    table_->hide();
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    viewStack_ = new QStackedWidget(sessionContent);
    viewStack_->setObjectName(QStringLiteral("textViewStack"));
    viewStack_->addWidget(contentSplitter);
    structuredTreePanel_ = new StructuredTreePanel(viewStack_);
    viewStack_->addWidget(structuredTreePanel_);
    connect(structuredTreePanel_, &StructuredTreePanel::switchToTextRequested, this, [this]() {
        toggleStructuredTreeMode(false);
    });
    connect(structuredTreePanel_, &StructuredTreePanel::statusMessage, this, [this](const QString& msg) {
        statusLabel_->setText(msg);
    });
    connect(structuredTreePanel_, &StructuredTreePanel::saveRequested, this, [this](bool rightSide) {
        saveStructuredTreeSide(rightSide);
    });
    connect(structuredTreePanel_, &StructuredTreePanel::dirtyChanged, this, [this](bool, bool) {
        emit inlineDirtyChanged(hasUnsavedChanges());
        updateWindowTitle();
    });
    sessionContentLayout->addWidget(viewStack_, 1);

    findBar_ = new TextFindBar(sessionContent);
    sessionContentLayout->addWidget(findBar_);

    leftPreview_->setFocusHandler([this]() { lastFocusedRight_ = false; });
    rightPreview_->setFocusHandler([this]() { lastFocusedRight_ = true; });

    connect(findBar_, &TextFindBar::findRequested, this, &TextCompareDialog::runFind);
    connect(findBar_, &TextFindBar::replaceRequested, this, &TextCompareDialog::runReplace);
    connect(findBar_, &TextFindBar::criteriaChanged, this, &TextCompareDialog::updateFindMatchSummary);
    connect(findBar_, &TextFindBar::closed, this, [this]() {
        if (TextPreviewEdit* ed = focusedPreview()) ed->setFocus();
        else leftPreview_->setFocus();
    });
    QShortcut* findSc = new QShortcut(QKeySequence::Find, this);
    workflowux::bindCustomShortcut(findSc, QStringLiteral("find"), QKeySequence::Find);
    findSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findSc, &QShortcut::activated, this, [this]() { showFindBar(false); });
    QShortcut* replaceSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+H")), this);
    workflowux::bindCustomShortcut(replaceSc, QStringLiteral("replace"), QKeySequence(QStringLiteral("Ctrl+H")));
    replaceSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(replaceSc, &QShortcut::activated, this, [this]() { showFindBar(true); });
    QShortcut* findNextSc = new QShortcut(QKeySequence(Qt::Key_F3), this);
    findNextSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findNextSc, &QShortcut::activated, this, [this]() {
        if (findBar_->isVisible() && !findBar_->needle().isEmpty()) runFind(false);
        else showFindBar();
    });
    QShortcut* findPrevSc = new QShortcut(QKeySequence(QStringLiteral("Shift+F3")), this);
    findPrevSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findPrevSc, &QShortcut::activated, this, [this]() {
        if (findBar_->isVisible() && !findBar_->needle().isEmpty()) runFind(true);
        else showFindBar();
    });
    QShortcut* gotoSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+G")), this);
    workflowux::bindCustomShortcut(gotoSc, QStringLiteral("goToLine"), QKeySequence(QStringLiteral("Ctrl+G")));
    gotoSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(gotoSc, &QShortcut::activated, this, &TextCompareDialog::goToLinePrompt);

    auto* topArea = new workflowux::CompareShellHeader(controls, pathContent, this);
    topArea->setProperty("sessionSection", QStringLiteral("header"));
    topArea->setFixedHeight(128);
    leftMetadataLabel_->setText(fileMetadataText(leftPath));
    rightMetadataLabel_->setText(fileMetadataText(rightPath));
    updateRulerFormatLabels();
    QWidget* metadataPanel = new QWidget(topArea);
    metadataPanel->setObjectName(QStringLiteral("textFileInfoPanel"));
    metadataPanel->setMaximumHeight(20);
    QHBoxLayout* metadataLayout = new QHBoxLayout(metadataPanel);
    metadataLayout->setContentsMargins(8, 1, 8, 1);
    metadataLayout->setSpacing(12);
    for (QLabel* metaLabel : {leftMetadataLabel_, rightMetadataLabel_}) {
        metaLabel->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    }
    metadataLayout->addWidget(leftMetadataLabel_, 1);
    metadataLayout->addWidget(rightMetadataLabel_, 1);
    auto* topLayout = static_cast<QVBoxLayout*>(topArea->layout());
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(2);
    ctx->controls = controls;
    ctx->sessionAdvancedRow = sessionAdvancedRow;
    ctx->advancedRow3 = advancedRow3;
    ctx->sessionContent = sessionContent;
    ctx->topArea = topArea;
    ctx->metadataPanel = metadataPanel;
    ctx->topLayout = topLayout;
}

void TextCompareDialog::buildMenusAndShell(TextCompareUiCtx* ctx,
                                           const workflowux::AppMenus& appMenus)
{
    const bool embeddedMode = ctx->embeddedMode;
    ResponsiveCommandBar* controls = ctx->controls;
    QWidget* sessionAdvancedRow = ctx->sessionAdvancedRow;
    QHBoxLayout* advancedRow3 = ctx->advancedRow3;
    QWidget* sessionContent = ctx->sessionContent;
    workflowux::CompareShellHeader* topArea = ctx->topArea;
    QWidget* metadataPanel = ctx->metadataPanel;
    QVBoxLayout* topLayout = ctx->topLayout;
    workflowux::ShellStatus* sessionStatusBar = ctx->sessionStatusBar;

    QMenuBar* menuBar = new QMenuBar(this);
    menuBar->setObjectName(QStringLiteral("sessionMenuBar"));
    if (appMenus.session.isEmpty()) {
        menuBar->setStyleSheet(QStringLiteral(
            "QMenuBar { background-color: #ffffff; }"
            "QMenuBar::item:selected { background-color: #cce8ff; }"));
    }
    const auto addButtonAction = [menuBar](QMenu* menu,
                                           const QString& title,
                                           QAbstractButton* button) {
        QAction* action = menu->addAction(title);
        action->setCheckable(button->isCheckable());
        QObject::connect(action, &QAction::triggered, button, [button]() { button->click(); });
        QObject::connect(menu, &QMenu::aboutToShow, action, [action, button]() {
            action->setEnabled(button->isEnabled());
            if (button->isCheckable()) action->setChecked(button->isChecked());
        });
        return action;
    };
    QMenu* sessionMenu = menuBar->addMenu(text("会话(S)"));
    if (!appMenus.session.isEmpty()) {
        sessionMenu->addActions(appMenus.session);
        sessionMenu->addSeparator();
    }
    recompareAction_ = new QAction(text("重新比较"), this);
    cancelAction_ = new QAction(text("取消"), this);
    recompareAction_->setObjectName(QStringLiteral("textStartButtonMenuAction"));
    cancelAction_->setObjectName(QStringLiteral("textCancelButtonMenuAction"));
    sessionMenu->addAction(recompareAction_);
    sessionMenu->addAction(cancelAction_);
    swapAction_ = new QAction(text("交换"), this);
    swapAction_->setObjectName(QStringLiteral("textSwapAction"));
    swapAction_->setToolTip(text("交换左右文本并重新比较"));
    sessionMenu->addAction(swapAction_);
    connect(swapAction_, &QAction::changed, swapButton_, [this]() {
        swapButton_->setEnabled(swapAction_->isEnabled());
    });
    connect(swapButton_, &QToolButton::clicked, swapAction_, &QAction::trigger);
    connect(recompareAction_, &QAction::triggered, this, &TextCompareDialog::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &TextCompareDialog::cancelCompare);
    connect(recompareAction_, &QAction::changed, startButton_, [this]() {
        startButton_->setEnabled(recompareAction_->isEnabled());
    });
    connect(cancelAction_, &QAction::changed, cancelButton_, [this]() {
        cancelButton_->setEnabled(cancelAction_->isEnabled());
    });
    sessionsButton_->setMenu(sessionMenu);
    sessionsButton_->setPopupMode(QToolButton::InstantPopup);
    QMenu* fileMenu = menuBar->addMenu(text("文件(F)"));
    addButtonAction(fileMenu, text("选择左侧文件..."), leftButton_);
    addButtonAction(fileMenu, text("选择右侧文件..."), rightButton_);
    addButtonAction(fileMenu, text("保存左侧文本"), leftSaveButton_);
    addButtonAction(fileMenu, text("保存右侧文本"), rightSaveButton_);
    QAction* saveLeftFormatAct = fileMenu->addAction(text("另存左侧（转换编码/换行）..."));
    saveLeftFormatAct->setObjectName(QStringLiteral("textSaveLeftFormatAction"));
    connect(saveLeftFormatAct, &QAction::triggered, this, [this]() { saveInlineWithFormat(false); });
    QAction* saveRightFormatAct = fileMenu->addAction(text("另存右侧（转换编码/换行）..."));
    saveRightFormatAct->setObjectName(QStringLiteral("textSaveRightFormatAction"));
    connect(saveRightFormatAct, &QAction::triggered, this, [this]() { saveInlineWithFormat(true); });
    addButtonAction(fileMenu, text("导出报告..."), exportButton_);
    exportNormalizedAction_ = fileMenu->addAction(text("导出规范化文件..."));
    exportNormalizedAction_->setObjectName(QStringLiteral("textExportNormalizedAction"));
    exportNormalizedAction_->setEnabled(false);
    connect(exportNormalizedAction_, &QAction::triggered,
            this, &TextCompareDialog::promptExportNormalized);
    QAction* mergeOutputAct = fileMenu->addAction(text("两方合并输出到新文件..."));
    mergeOutputAct->setObjectName(QStringLiteral("textMergeOutputAction"));
    connect(mergeOutputAct, &QAction::triggered, this, [this]() {
        const QString left = inputPath(false);
        const QString right = inputPath(true);
        if (left.isEmpty() || right.isEmpty()) {
            QMessageBox::information(this, text("两方合并输出"), text("请先选择左侧和右侧文本文件。"));
            return;
        }
        emit openTextMergeRequested(left, right);
    });
    fileMenu->addSeparator();
    printPreviewAction_ = fileMenu->addAction(text("打印预览..."));
    printPreviewAction_->setObjectName(QStringLiteral("textPrintPreviewAction"));
    printPreviewAction_->setEnabled(false);
    connect(printPreviewAction_, &QAction::triggered, this, &TextCompareDialog::printPreview);
    exportPdfAction_ = fileMenu->addAction(text("导出 PDF..."));
    exportPdfAction_->setObjectName(QStringLiteral("textExportPdfAction"));
    exportPdfAction_->setEnabled(false);
    connect(exportPdfAction_, &QAction::triggered, this, &TextCompareDialog::promptExportPdf);
    QMenu* editMenu = menuBar->addMenu(text("编辑(E)"));
    addButtonAction(editMenu, text("主窗格编辑"), editButton_);
    undoEditAction_ = editMenu->addAction(text("撤销编辑 (Ctrl+Z)"));
    undoEditAction_->setObjectName(QStringLiteral("textUndoEditAction"));
    connect(undoEditAction_, &QAction::triggered, this, [this]() {
        if (!inlineEditing_ || !alignController_) return;
        alignController_->undo(focusedPreview() == rightPreview_);
    });
    redoEditAction_ = editMenu->addAction(text("重做编辑 (Ctrl+Y)"));
    redoEditAction_->setObjectName(QStringLiteral("textRedoEditAction"));
    connect(redoEditAction_, &QAction::triggered, this, [this]() {
        if (!inlineEditing_ || !alignController_) return;
        alignController_->redo(focusedPreview() == rightPreview_);
    });
    connect(editMenu, &QMenu::aboutToShow, this, [this]() {
        const bool isRight = focusedPreview() == rightPreview_;
        undoEditAction_->setEnabled(inlineEditing_ && alignController_ && alignController_->canUndo(isRight));
        redoEditAction_->setEnabled(inlineEditing_ && alignController_ && alignController_->canRedo(isRight));
        const bool canCopySel = !isComparisonRunning() && previewDocumentsLoaded_;
        if (copySelectionToRightAction_) copySelectionToRightAction_->setEnabled(canCopySel);
        if (copySelectionToLeftAction_) copySelectionToLeftAction_->setEnabled(canCopySel);
    });
    editMenu->addSeparator();
    editMenu->addAction(copyToRightAction_);
    editMenu->addAction(copyToLeftAction_);
    copySelectionToRightAction_ = editMenu->addAction(text("复制当前行/选区到右侧"));
    copySelectionToRightAction_->setObjectName(QStringLiteral("textCopySelectionToRightAction"));
    connect(copySelectionToRightAction_, &QAction::triggered, this,
            [this]() { copySelectedLinesInline(true); });
    copySelectionToLeftAction_ = editMenu->addAction(text("复制当前行/选区到左侧"));
    copySelectionToLeftAction_->setObjectName(QStringLiteral("textCopySelectionToLeftAction"));
    connect(copySelectionToLeftAction_, &QAction::triggered, this,
            [this]() { copySelectedLinesInline(false); });
    QAction* replaceMenuAct = editMenu->addAction(text("查找与替换 (Ctrl+H)..."));
    replaceMenuAct->setObjectName(QStringLiteral("textFindReplaceAction"));
    connect(replaceMenuAct, &QAction::triggered, this, [this]() { showFindBar(true); });
    editMenu->addSeparator();
    pasteLeftAction_ = editMenu->addAction(apptheme::icon(apptheme::IconId::Clipboard),
                                           text("粘贴剪贴板到左侧"));
    pasteLeftAction_->setObjectName(QStringLiteral("textPasteLeftAction"));
    pasteLeftAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+L")));
    pasteLeftAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    pasteLeftAction_->setToolTip(text("将系统剪贴板文本载入左侧窗格并即时比较"));
    pasteRightAction_ = editMenu->addAction(apptheme::icon(apptheme::IconId::Clipboard),
                                            text("粘贴剪贴板到右侧"));
    pasteRightAction_->setObjectName(QStringLiteral("textPasteRightAction"));
    pasteRightAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+R")));
    pasteRightAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    pasteRightAction_->setToolTip(text("将系统剪贴板文本载入右侧窗格并即时比较"));
    compareClipAction_ = editMenu->addAction(apptheme::icon(apptheme::IconId::Clipboard),
                                             text("与剪贴板比较"));
    compareClipAction_->setObjectName(QStringLiteral("textCompareClipboardAction"));
    compareClipAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+V")));
    compareClipAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    compareClipAction_->setToolTip(text("将剪贴板内容载入空白侧或当前焦点侧并立即比较"));
    connect(pasteLeftAction_, &QAction::triggered, this, [this]() { pasteClipboard(false); });
    connect(pasteRightAction_, &QAction::triggered, this, [this]() { pasteClipboard(true); });
    connect(compareClipAction_, &QAction::triggered, this, &TextCompareDialog::compareClipboard);
    editMenu->addSeparator();
    editMenu->addAction(alignWithAction_);
    editMenu->addAction(isolateLinesAction_);
    editMenu->addSeparator();
    editMenu->addAction(undoManualAlignmentAction_);
    editMenu->addAction(redoManualAlignmentAction_);
    editMenu->addAction(clearManualAlignmentsAction_);
    QMenu* searchMenu = menuBar->addMenu(text("搜索(R)"));
    searchMenu->addAction(nextDifferenceAction_);
    searchMenu->addAction(previousDifferenceAction_);
    prevInlineDiffAction_ = searchMenu->addAction(text("上一行内字符差异"));
    prevInlineDiffAction_->setObjectName(QStringLiteral("textPrevInlineDiffAction"));
    prevInlineDiffAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+Left")));
    prevInlineDiffAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    prevInlineDiffAction_->setEnabled(false);
    connect(prevInlineDiffAction_, &QAction::triggered, this, [this]() { stepInlineDifference(-1); });
    nextInlineDiffAction_ = searchMenu->addAction(text("下一行内字符差异"));
    nextInlineDiffAction_->setObjectName(QStringLiteral("textNextInlineDiffAction"));
    nextInlineDiffAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+Right")));
    nextInlineDiffAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    nextInlineDiffAction_->setEnabled(false);
    connect(nextInlineDiffAction_, &QAction::triggered, this, [this]() { stepInlineDifference(1); });
    searchMenu->addSeparator();
    previousSectionAction_ = searchMenu->addAction(text("上一差异区段"));
    nextSectionAction_ = searchMenu->addAction(text("下一差异区段"));
    previousSectionAction_->setObjectName(previousDifferenceButton_->objectName() + QStringLiteral("MenuAction"));
    nextSectionAction_->setObjectName(nextDifferenceButton_->objectName() + QStringLiteral("MenuAction"));
    connect(previousSectionAction_, &QAction::changed, previousDifferenceButton_, [this]() {
        previousDifferenceButton_->setEnabled(previousSectionAction_->isEnabled());
    });
    connect(nextSectionAction_, &QAction::changed, nextDifferenceButton_, [this]() {
        nextDifferenceButton_->setEnabled(nextSectionAction_->isEnabled());
    });
    connect(previousDifferenceButton_, &QToolButton::clicked, previousSectionAction_, &QAction::trigger);
    connect(nextDifferenceButton_, &QToolButton::clicked, nextSectionAction_, &QAction::trigger);
    searchMenu->addSeparator();
    QMenu* toggleBookmarkMenu = searchMenu->addMenu(text("切换编号书签"));
    QMenu* goToBookmarkMenu = searchMenu->addMenu(text("转到编号书签"));
    for (int number = 0; number <= 9; ++number) {
        QAction* toggleAction = toggleBookmarkMenu->addAction(
            text("书签 %1").arg(number));
        toggleAction->setObjectName(
            QStringLiteral("textToggleBookmark%1Action").arg(number));
        toggleAction->setShortcut(QKeySequence(
            QStringLiteral("Ctrl+Shift+%1").arg(number)));
        toggleAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        toggleAction->setToolTip(
            text("在当前比较行切换编号书签 %1").arg(number));
        connect(toggleAction, &QAction::triggered, this,
                [this, number]() { toggleTextBookmark(number); });
        toggleBookmarkActions_.append(toggleAction);

        QAction* goToAction = goToBookmarkMenu->addAction(
            text("书签 %1").arg(number));
        goToAction->setObjectName(
            QStringLiteral("textGoToBookmark%1Action").arg(number));
        goToAction->setShortcut(QKeySequence(
            QStringLiteral("Ctrl+%1").arg(number)));
        goToAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        goToAction->setToolTip(
            text("转到编号书签 %1").arg(number));
        connect(goToAction, &QAction::triggered, this,
                [this, number]() { goToBookmark(number); });
        goToBookmarkActions_.append(goToAction);
    }
    searchMenu->addAction(clearBookmarksAction_);
    connect(clearBookmarksAction_, &QAction::triggered, this,
            [this]() { clearTextBookmarks(true); });
    setupV63Actions(fileMenu, editMenu, searchMenu, advancedRow3);
    QMenu* viewMenu = menuBar->addMenu(text("视图(V)"));
    const QList<QToolButton*> shellFilterButtons = {
        allFilterButton_, differencesFilterButton_, sameFilterButton_, contextFilterButton_};
    for (int i = 0; i < shellFilterButtons.size(); ++i) {
        auto* button = shellFilterButtons.at(i);
        auto* action = viewMenu->addAction(button->text());
        filterActions_[i] = action;
        action->setObjectName(button->objectName() + QStringLiteral("MenuAction"));
        action->setCheckable(true);
        action->setChecked(i == previewFilter_);
        action->setToolTip(button->toolTip());
        connect(action, &QAction::changed, button, [action, button]() {
            button->setEnabled(action->isEnabled());
            button->setChecked(action->isChecked());
        });
        connect(button, &QToolButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::triggered, this, [this, i]() { applyPreviewFilter(i); });
    }
    addButtonAction(viewMenu, text("差异列表"), differenceListButton_);
    structuredTreeToggleAction_ = viewMenu->addAction(text("树形语义对比视图"));
    structuredTreeToggleAction_->setObjectName(QStringLiteral("textStructuredTreeViewAction"));
    structuredTreeToggleAction_->setCheckable(true);
    structuredTreeToggleAction_->setChecked(false);
    structuredTreeToggleAction_->setToolTip(
        text("在纯文本视图与原生结构化语义树视图之间切换"));
    connect(structuredTreeToggleAction_, &QAction::toggled,
            this, &TextCompareDialog::toggleStructuredTreeMode);
    viewMenu->addSeparator();
    QAction* visibleWhitespaceAction = viewMenu->addAction(text("可见空白字符"));
    visibleWhitespaceAction->setObjectName(
        QStringLiteral("textVisibleWhitespaceAction"));
    visibleWhitespaceAction->setCheckable(true);
    visibleWhitespaceAction->setChecked(false);
    visibleWhitespaceAction->setToolTip(text("显示或隐藏左右编辑窗中的空格和制表符"));
    connect(visibleWhitespaceAction, &QAction::toggled, this,
            [this](bool visible) {
        for (TextPreviewEdit* preview : {leftPreview_, rightPreview_}) {
            QTextOption option = preview->document()->defaultTextOption();
            QTextOption::Flags flags = option.flags();
            flags.setFlag(QTextOption::ShowTabsAndSpaces, visible);
            option.setFlags(flags);
            preview->document()->setDefaultTextOption(option);
            preview->viewport()->update();
        }
    });
    showLineEndingsAction_ = viewMenu->addAction(text("显示换行符 (CRLF/LF)"));
    showLineEndingsAction_->setObjectName(QStringLiteral("textShowLineEndingsAction"));
    showLineEndingsAction_->setCheckable(true);
    showLineEndingsAction_->setChecked(false);
    showLineEndingsAction_->setToolTip(text("在每行末尾显示 CRLF / LF / CR 换行标志"));
    connect(showLineEndingsAction_, &QAction::toggled, this,
            [this](bool visible) {
        leftPreview_->setShowLineEndings(visible);
        rightPreview_->setShowLineEndings(visible);
    });
    QAction* lineNumbersAction = viewMenu->addAction(text("行号"));
    lineNumbersAction->setObjectName(QStringLiteral("textLineNumbersAction"));
    lineNumbersAction->setCheckable(true);
    lineNumbersAction->setChecked(true);
    lineNumbersAction->setToolTip(text("显示或隐藏左右编辑窗的行号"));
    connect(lineNumbersAction, &QAction::toggled, this,
            [this](bool visible) {
        leftPreview_->setLineNumbers(visible);
        rightPreview_->setLineNumbers(visible);
    });
    QAction* syntaxHighlightingAction = viewMenu->addAction(text("语法高亮"));
    syntaxHighlightingAction->setObjectName(
        QStringLiteral("textSyntaxHighlightingAction"));
    syntaxHighlightingAction->setCheckable(true);
    syntaxHighlightingAction->setChecked(true);
    syntaxHighlightingAction->setToolTip(
        text("显示或隐藏轻量源码语法着色；当前不提供完整文件格式规则"));
    connect(syntaxHighlightingAction, &QAction::toggled, this,
            [this](bool enabled) {
        const bool prev = applyingInlineDocument_;
        applyingInlineDocument_ = true;
        leftSyntaxHighlighter_->setHighlightingEnabled(enabled);
        rightSyntaxHighlighter_->setHighlightingEnabled(enabled);
        applyingInlineDocument_ = prev;
    });
    wordWrapAction_ = viewMenu->addAction(text("自动换行"));
    wordWrapAction_->setObjectName(QStringLiteral("textWordWrapAction"));
    wordWrapAction_->setCheckable(true);
    wordWrapAction_->setChecked(false);
    wordWrapAction_->setToolTip(text("启用或禁用左右编辑窗中的长行换行（左右视觉行高自动对齐）"));
    connect(wordWrapAction_, &QAction::toggled, this,
            [this](bool enabled) {
        const QPlainTextEdit::LineWrapMode mode = enabled
            ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap;
        leftPreview_->setLineWrapMode(mode);
        rightPreview_->setLineWrapMode(mode);
        scheduleWrapHeightSync();
    });
    QAction* rulerAction = viewMenu->addAction(text("标尺"));
    rulerAction->setObjectName(QStringLiteral("textRulerAction"));
    rulerAction->setCheckable(true);
    rulerAction->setChecked(true);
    rulerAction->setToolTip(text("显示或隐藏左右编辑窗底部的行详情标尺"));
    connect(rulerAction, &QAction::toggled, this,
            [this](bool visible) {
        leftRulerWidget_->setVisible(visible);
        rightRulerWidget_->setVisible(visible);
    });
    QAction* thumbnailAction = viewMenu->addAction(text("缩略图"));
    thumbnailAction->setObjectName(QStringLiteral("textThumbnailAction"));
    thumbnailAction->setCheckable(true);
    thumbnailAction->setChecked(true);
    thumbnailAction->setToolTip(text("显示或隐藏编辑窗左侧的差异缩略图"));
    connect(thumbnailAction, &QAction::toggled,
            overview_, &QWidget::setVisible);
    QAction* textDetailsAction = viewMenu->addAction(text("文本详情"));
    textDetailsAction->setObjectName(QStringLiteral("textDetailsAction"));
    textDetailsAction->setCheckable(true);
    textDetailsAction->setChecked(!embeddedMode);
    textDetailsAction->setToolTip(text("显示或隐藏编辑窗底部的文本详情面板"));
    viewMenu->addAction(hexDetailsAction_);
    viewMenu->addAction(alignmentDetailsAction_);
    QAction* fileInfoAction = viewMenu->addAction(text("文件信息"));
    fileInfoAction_ = fileInfoAction;
    fileInfoAction->setObjectName(QStringLiteral("textFileInfoAction"));
    fileInfoAction->setCheckable(true);
    fileInfoAction->setChecked(!embeddedMode);
    fileInfoAction->setToolTip(text("显示或隐藏左右编辑窗顶部的紧凑文件元信息条（编码 / 换行 / 大小 / 修改时间）"));
    QAction* toolbarAction = viewMenu->addAction(text("工具栏"));
    toolbarAction->setObjectName(QStringLiteral("textToolbarAction"));
    toolbarAction->setCheckable(true);
    toolbarAction->setChecked(true);
    toolbarAction->setToolTip(text("显示或隐藏文本比较工具栏"));
    const int menuBarHeight = embeddedMode ? 0 : menuBar->sizeHint().height();
    const int menuBarSpacing = topLayout->spacing();
    if (!embeddedMode) {
        menuBar->setFixedHeight(menuBarHeight);
        topArea->setFixedHeight(128 - menuBarHeight - menuBarSpacing);
    } else {
        menuBar->hide();
        titleBar_->hide();
        topArea->setMinimumHeight(0);
        topArea->setMaximumHeight(QWIDGETSIZE_MAX);
        topArea->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    }
    const int toolbarHeight = controls->sizeHint().height();
    const auto setTopHeight = [topArea, metadataPanel, controls,
                                      menuBarHeight, menuBarSpacing,
                                      toolbarHeight, embeddedMode, this]() {
        if (embeddedMode) {
            return;
        }
        const bool showMeta = !metadataPanel->isHidden();
        const bool showAdv = !advancedWidget_->isHidden();
        int baseHeight = showMeta ? 128 : 110;
        if (showAdv) {
            const int advH = qMax(54, advancedWidget_->sizeHint().height());
            baseHeight = (showMeta ? 128 : 110) + advH + 4;
        }
        topArea->setFixedHeight(baseHeight
                                - menuBarHeight - menuBarSpacing
                                - (controls->isHidden() ? toolbarHeight : 0));
    };
    connect(fileInfoAction, &QAction::toggled, this,
            [metadataPanel, setTopHeight, this](bool visible) {
        if (fileInfoButton_ && fileInfoButton_->isChecked() != visible) {
            const QSignalBlocker block(fileInfoButton_);
            fileInfoButton_->setChecked(visible);
        }
        metadataPanel->setVisible(visible);
        setTopHeight();
    });
    if (fileInfoButton_) {
        connect(fileInfoButton_, &QToolButton::toggled, fileInfoAction, &QAction::setChecked);
    }
    connect(toolbarAction, &QAction::toggled, this,
            [controls, setTopHeight](bool visible) {
        controls->setVisible(visible);
        setTopHeight();
    });
    metadataPanel->setVisible(fileInfoAction->isChecked());
    setTopHeight();
    QMenu* toolsMenu = menuBar->addMenu(text("工具(T)"));
    addButtonAction(toolsMenu, text("高级规则"), advancedButton_);
    QAction* extConvAction = toolsMenu->addAction(text("外部文件转换器..."));
    extConvAction->setObjectName(QStringLiteral("textExternalConverterAction"));
    connect(extConvAction, &QAction::triggered, this, [this]() {
        if (isComparisonRunning()) return;
        ExternalConverterDialog dlg(this);
        if (dlg.exec() == QDialog::Accepted && canRecompare()) {
            recompare();
        }
    });
    if (appMenus.settings) toolsMenu->addAction(appMenus.settings);
    QMenu* helpMenu = menuBar->addMenu(text("帮助(H)"));
    QAction* helpAction = helpMenu->addAction(text("文本比较说明"));
    helpMenu->addActions(appMenus.help);
    connect(helpAction, &QAction::triggered, this, [this]() {
        statusLabel_->setText(text("提示：左右窗格可直接编辑并动态重比；F7/F8 跳转差异，Ctrl+F 查找，Ctrl+S 保存。"));
    });
    connect(hexDetailsAction_, &QAction::toggled, this, [this]() {
        setLineDetails(currentDifference_);
    });
    connect(alignmentDetailsAction_, &QAction::toggled, this, [this]() {
        setLineDetails(currentDifference_);
    });
    topArea->addExtension(metadataPanel);
    topArea->addExtension(sessionAdvancedRow);

    QFrame* detailArea = new QFrame(this);
    detailArea_ = detailArea;
    detailArea->setObjectName(QStringLiteral("textDetailArea"));
    detailArea->setFrameShape(QFrame::StyledPanel);
    detailArea->setFixedHeight(76);
    connect(textDetailsAction, &QAction::toggled,
            detailArea, &QWidget::setVisible);
    detailArea->setVisible(textDetailsAction->isChecked());
    QVBoxLayout* detailLayout = new QVBoxLayout(detailArea);
    detailLayout->setContentsMargins(0, 2, 0, 2);
    detailLayout->setSpacing(1);
    QHBoxLayout* detailHeaderLayout = new QHBoxLayout;
    detailHeaderLayout->setContentsMargins(0, 0, 0, 0);
    detailHeaderLayout->setSpacing(8);
    detailHeaderLayout->addWidget(differencePositionLabel_);
    detailHeaderLayout->addWidget(differenceDetailLabel_, 1);
    prevInlineDiffButton_ = new QToolButton(detailArea);
    prevInlineDiffButton_->setObjectName(QStringLiteral("textPrevInlineDiffButton"));
    prevInlineDiffButton_->setText(text("◀ 行内"));
    prevInlineDiffButton_->setAutoRaise(true);
    prevInlineDiffButton_->setToolTip(text("跳转到当前行的上一处字符差异 (Alt+Shift+Left)"));
    prevInlineDiffButton_->setEnabled(false);
    prevInlineDiffButton_->hide();
    inlineDiffPosLabel_ = new QLabel(text("行内 0 / 0"), detailArea);
    inlineDiffPosLabel_->setObjectName(QStringLiteral("textInlineDiffPosLabel"));
    inlineDiffPosLabel_->hide();
    nextInlineDiffButton_ = new QToolButton(detailArea);
    nextInlineDiffButton_->setObjectName(QStringLiteral("textNextInlineDiffButton"));
    nextInlineDiffButton_->setText(text("行内 ▶"));
    nextInlineDiffButton_->setAutoRaise(true);
    nextInlineDiffButton_->setToolTip(text("跳转到当前行的下一处字符差异 (Alt+Shift+Right)"));
    nextInlineDiffButton_->setEnabled(false);
    nextInlineDiffButton_->hide();
    connect(prevInlineDiffButton_, &QToolButton::clicked, this, [this]() { stepInlineDifference(-1); });
    connect(nextInlineDiffButton_, &QToolButton::clicked, this, [this]() { stepInlineDifference(1); });
    detailHeaderLayout->addWidget(prevInlineDiffButton_);
    detailHeaderLayout->addWidget(inlineDiffPosLabel_);
    detailHeaderLayout->addWidget(nextInlineDiffButton_);
    copyInlineLeftToRightButton_ = new QToolButton(detailArea);
    copyInlineLeftToRightButton_->setObjectName(QStringLiteral("textCopyInlineLeftToRightButton"));
    copyInlineLeftToRightButton_->setText(text("词 A→B"));
    copyInlineLeftToRightButton_->setAutoRaise(true);
    copyInlineLeftToRightButton_->setToolTip(text("仅将当前行内差异词/片段从左侧采纳到右侧（保留撤销栈）"));
    copyInlineLeftToRightButton_->setEnabled(false);
    copyInlineLeftToRightButton_->hide();
    copyInlineRightToLeftButton_ = new QToolButton(detailArea);
    copyInlineRightToLeftButton_->setObjectName(QStringLiteral("textCopyInlineRightToLeftButton"));
    copyInlineRightToLeftButton_->setText(text("词 B→A"));
    copyInlineRightToLeftButton_->setAutoRaise(true);
    copyInlineRightToLeftButton_->setToolTip(text("仅将当前行内差异词/片段从右侧采纳到左侧（保留撤销栈）"));
    copyInlineRightToLeftButton_->setEnabled(false);
    copyInlineRightToLeftButton_->hide();
    editDetailLeftButton_ = new QToolButton(detailArea);
    editDetailLeftButton_->setObjectName(QStringLiteral("textEditDetailLeftButton"));
    editDetailLeftButton_->setText(text("改左行"));
    editDetailLeftButton_->setAutoRaise(true);
    editDetailLeftButton_->setToolTip(text("在详情区就地编辑当前左侧完整行"));
    editDetailLeftButton_->setEnabled(false);
    editDetailLeftButton_->hide();
    editDetailRightButton_ = new QToolButton(detailArea);
    editDetailRightButton_->setObjectName(QStringLiteral("textEditDetailRightButton"));
    editDetailRightButton_->setText(text("改右行"));
    editDetailRightButton_->setAutoRaise(true);
    editDetailRightButton_->setToolTip(text("在详情区就地编辑当前右侧完整行"));
    editDetailRightButton_->setEnabled(false);
    editDetailRightButton_->hide();
    connect(copyInlineLeftToRightButton_, &QToolButton::clicked, this, [this]() { copyCurrentInlineSegment(true); });
    connect(copyInlineRightToLeftButton_, &QToolButton::clicked, this, [this]() { copyCurrentInlineSegment(false); });
    connect(editDetailLeftButton_, &QToolButton::clicked, this, [this]() { editCurrentDetailLine(false); });
    connect(editDetailRightButton_, &QToolButton::clicked, this, [this]() { editCurrentDetailLine(true); });
    detailHeaderLayout->addWidget(copyInlineLeftToRightButton_);
    detailHeaderLayout->addWidget(copyInlineRightToLeftButton_);
    detailHeaderLayout->addWidget(editDetailLeftButton_);
    detailHeaderLayout->addWidget(editDetailRightButton_);
    detailLayout->addLayout(detailHeaderLayout);
    QVBoxLayout* lineDetailLayout = new QVBoxLayout;
    lineDetailLayout->setContentsMargins(0, 0, 0, 0);
    lineDetailLayout->setSpacing(0);
    lineDetailLayout->addWidget(leftLineDetailLabel_);
    lineDetailLayout->addWidget(rightLineDetailLabel_);
    detailLayout->addLayout(lineDetailLayout);
    detailAlignView_ = new QPlainTextEdit(detailArea);
    detailAlignView_->setObjectName(QStringLiteral("textDetailAlignView"));
    detailAlignView_->setReadOnly(true);
    detailAlignView_->setLineWrapMode(QPlainTextEdit::NoWrap);
    detailAlignView_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    detailAlignView_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    detailAlignView_->setFont(apptheme::monoFont(9));
    detailAlignView_->setFixedHeight(56);
    detailAlignView_->setFrameShape(QFrame::StyledPanel);
    detailAlignView_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(detailAlignView_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QMenu menu(detailAlignView_);
        QAction* actCopyL2R = menu.addAction(text("采纳当前行内词到右侧 (A→B)"));
        actCopyL2R->setEnabled(copyInlineLeftToRightButton_ && copyInlineLeftToRightButton_->isEnabled());
        connect(actCopyL2R, &QAction::triggered, this, [this]() { copyCurrentInlineSegment(true); });
        QAction* actCopyR2L = menu.addAction(text("采纳当前行内词到左侧 (B→A)"));
        actCopyR2L->setEnabled(copyInlineRightToLeftButton_ && copyInlineRightToLeftButton_->isEnabled());
        connect(actCopyR2L, &QAction::triggered, this, [this]() { copyCurrentInlineSegment(false); });
        menu.addSeparator();
        QAction* actEditL = menu.addAction(text("就地编辑左侧当前行..."));
        actEditL->setEnabled(editDetailLeftButton_ && editDetailLeftButton_->isEnabled());
        connect(actEditL, &QAction::triggered, this, [this]() { editCurrentDetailLine(false); });
        QAction* actEditR = menu.addAction(text("就地编辑右侧当前行..."));
        actEditR->setEnabled(editDetailRightButton_ && editDetailRightButton_->isEnabled());
        connect(actEditR, &QAction::triggered, this, [this]() { editCurrentDetailLine(true); });
        menu.exec(detailAlignView_->mapToGlobal(pos));
    });
    detailLayout->addWidget(detailAlignView_);

    structuredBadgeLabel_ = new QLabel(this);
    structuredBadgeLabel_->setObjectName(QStringLiteral("textStructuredBadge"));
    structuredBadgeLabel_->setProperty("statusPill", true);
    structuredBadgeLabel_->hide();
    sessionStatusBar->addIndicator(statusIconLabel_, true);
    sessionStatusBar->addIndicator(comparisonStateLabel_);
    sessionStatusBar->addIndicator(structuredBadgeLabel_);
    sessionStatusBar->addIndicator(editModeLabel_);
    sessionStatusBar->addIndicator(encodingLabel_);
    setupEncodingControls(fileMenu, sessionStatusBar);
    sessionStatusBar->addIndicator(loadTimeLabel_);
    progressBar_->setMaximumWidth(180);

    QTabBar* sessionTabs = workflowux::createTitle(
        this, text("文本比较"));

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    if (!embeddedMode) {
        layout->addWidget(titleBar_);
    }
    auto* shell = new workflowux::CompareShell(
        topArea, sessionContent, sessionStatusBar, this, detailArea);
    auto* shellLayout = static_cast<QVBoxLayout*>(shell->layout());
    shellLayout->insertWidget(0, sessionTabs);
    if (!embeddedMode) {
        shellLayout->insertSpacing(0, menuBarSpacing);
    } else {
        sessionTabs->hide();
    }
    shellLayout->insertWidget(0, menuBar);
    recompareAction_->setParent(shell);
    cancelAction_->setParent(shell);
    swapAction_->setParent(shell);
    for (QAction* action : filterActions_) action->setParent(shell);
    previousSectionAction_->setParent(shell);
    nextSectionAction_->setParent(shell);
    previousDifferenceAction_->setParent(shell);
    nextDifferenceAction_->setParent(shell);
    layout->addWidget(shell, 1);
    statusLabel_->setWordWrap(true);
    ctx->setTopHeight = setTopHeight;
}
