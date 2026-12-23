#include "textcomparedialog.h"
#include "externalconverterdialog.h"
#include "structuredtreepanel.h"
#include "textaligncontroller.h"
#include "textcomparetaskrunner.h"
#include "textcomparewidgets.h"
#include "texteditcontroller.h"
#include "textfindbar.h"
#include "textlexer.h"
#include "textpreviewedit.h"
#include "textstructuredbridge.h"
#include "textvisualhighlighter.h"
#include "textwraplayout.h"

#include "apptheme.h"
#include "diffoverviewwidget.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScopeGuard>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableView>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <climits>

namespace {
inline QString text(const char* value) { return QString::fromUtf8(value); }
}

TextCompareDialog::TextCompareDialog(const QString& leftPath,
                                     const QString& rightPath,
                                     QWidget* parent,
                                     const workflowux::AppMenus& appMenus)
    : QWidget(parent),
      taskRunner_(new TextCompareTaskRunner(this)),
      leftEdit_(new QComboBox(this)), rightEdit_(new QComboBox(this)),
      structuredFormatCombo_(new QComboBox(this)), alignModeCombo_(new QComboBox(this)),
      leftButton_(new QPushButton(text("浏览..."), this)), rightButton_(new QPushButton(text("浏览..."), this)),
      cancelButton_(new QPushButton(text("取消"), this)), exportButton_(new QPushButton(text("导出报告"), this)),
      editButton_(new QPushButton(text("主窗格编辑"), this)), differenceListButton_(new QPushButton(text("显示差异列表"), this)),
      ignoreWhitespaceCheck_(new QCheckBox(text("忽略空白差异"), this)), ignoreLeadWsCheck_(new QCheckBox(text("行首空白"), this)),
      ignoreInnerWsCheck_(new QCheckBox(text("行中空白"), this)), ignoreTrailWsCheck_(new QCheckBox(text("行尾空白"), this)),
      ignoreCaseCheck_(new QCheckBox(text("忽略大小写"), this)), compareEolCheck_(new QCheckBox(text("比较换行"), this)),
      ignoreCommentsCheck_(new QCheckBox(text("忽略注释"), this)), orphansImportantCheck_(new QCheckBox(text("孤立行重要"), this)),
      detectMovedCheck_(new QCheckBox(text("检测移动块"), this)), closenessCheck_(new QCheckBox(text("接近匹配"), this)),
      neverAlignCheck_(new QCheckBox(text("绝不对齐差异行"), this)), stopAtMaxCheck_(new QCheckBox(text("达到保留上限后提前停止"), this)),
      ignoreRegexEdit_(new QLineEdit(this)), replacementRulesEdit_(new QLineEdit(this)),
      skewSpin_(new QSpinBox(this)), maxDifferencesSpin_(new QSpinBox(this)),
      titleBar_(new TextTitle(this)), advancedWidget_(new QWidget(this)),
      advancedButton_(new QToolButton(this)), structuredTreeToggle_(new QToolButton(this)),
      homeButton_(new QToolButton(this)), sessionsButton_(new QToolButton(this)), startButton_(new QToolButton(this)),
      leftSaveButton_(new QToolButton(this)), rightSaveButton_(new QToolButton(this)),
      previousDifferenceButton_(new QToolButton(this)), nextDifferenceButton_(new QToolButton(this)),
      allFilterButton_(new QToolButton(this)), differencesFilterButton_(new QToolButton(this)),
      sameFilterButton_(new QToolButton(this)), contextFilterButton_(new QToolButton(this)),
      minorDifferencesButton_(new QToolButton(this)), copyButton_(new QToolButton(this)), swapButton_(new QToolButton(this)),
      statusIconLabel_(new QLabel(this)), comparisonStateLabel_(new QLabel(text("未比较"), this)),
      editModeLabel_(new QLabel(text("只读"), this)), encodingLabel_(new QLabel(QStringLiteral("UTF-8"), this)),
      loadTimeLabel_(new QLabel(text("用时 -"), this)), differencePositionLabel_(new QLabel(text("尚未比较"), this)),
      differenceDetailLabel_(new QLabel(this)), leftMetadataLabel_(new QLabel(this)), rightMetadataLabel_(new QLabel(this)),
      leftLineDetailLabel_(new QLabel(this)), rightLineDetailLabel_(new QLabel(this)),
      leftPreview_(new TextPreviewEdit(QStringLiteral("textLeftLineNumbers"), QStringLiteral("textCopySectionLeftToRight"), Qt::RightArrow, this)),
      rightPreview_(new TextPreviewEdit(QStringLiteral("textRightLineNumbers"), QStringLiteral("textCopySectionRightToLeft"), Qt::LeftArrow, this)),
      alignController_(new TextAlignController(leftPreview_, rightPreview_, this)),
      overview_(new DiffOverviewWidget(this)), gutter_(new TextDiffGutter(leftPreview_, rightPreview_, this)),
      table_(new QTableView(this)), inlineRecompareTimer_(new QTimer(this)), wrapSyncTimer_(new QTimer(this))
{
    edit_ = std::make_unique<TextEditController>(leftPreview_, rightPreview_, alignController_);
    structured_ = std::make_unique<TextStructuredBridge>();

    wrapSyncTimer_->setSingleShot(true);
    connect(wrapSyncTimer_, &QTimer::timeout, this, [this]() { visual_->syncSoftWrapHeights(); });
    auto* sessionStatusBar = new workflowux::ShellStatus(text("请选择左右两个文本文件。"), this);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    const bool embeddedMode = !appMenus.session.isEmpty();

    if (!embeddedMode) textcomparewidgets::installStandalonePalette(this);
    setWindowIcon(QIcon(QStringLiteral(":/app/app_icon.ico")));
    setWindowTitle(text("文本比较 - Compare"));
    if (!embeddedMode) {
        setWindowFlag(Qt::FramelessWindowHint, true);
        textsessioncodec::applyDwmCaption(this);
        QTimer::singleShot(0, this, [this]() { if (isWindow()) textsessioncodec::applyDwmCaption(this); });
    }
    resize(1180, 720);
    setMinimumSize(760, 480);
    setAttribute(Qt::WA_DeleteOnClose);

    textcomparewidgets::configurePathCombos(leftEdit_, rightEdit_, leftButton_, rightButton_, leftPath, rightPath);
    leftInputOrigin_ = leftPath.trimmed().isEmpty() ? texttask::TextInputOrigin::Unknown : texttask::TextInputOrigin::DirectPage;
    rightInputOrigin_ = rightPath.trimmed().isEmpty() ? texttask::TextInputOrigin::Unknown : texttask::TextInputOrigin::DirectPage;
    rememberCurrentPaths();
    const textcomparewidgets::OptionControls optControls{
        ignoreWhitespaceCheck_, ignoreLeadWsCheck_, ignoreInnerWsCheck_, ignoreTrailWsCheck_,
        ignoreCaseCheck_, compareEolCheck_, ignoreCommentsCheck_, orphansImportantCheck_,
        detectMovedCheck_, closenessCheck_, neverAlignCheck_, stopAtMaxCheck_,
        ignoreRegexEdit_, replacementRulesEdit_, structuredFormatCombo_, alignModeCombo_,
        skewSpin_, maxDifferencesSpin_
    };
    textcomparewidgets::configureOptionControls(optControls);
    const textcomparewidgets::ToolbarButtons tbBtns{
        homeButton_, sessionsButton_, allFilterButton_, differencesFilterButton_,
        sameFilterButton_, contextFilterButton_, minorDifferencesButton_, advancedButton_,
        structuredTreeToggle_, copyButton_, previousDifferenceButton_, nextDifferenceButton_,
        swapButton_, startButton_, cancelButton_, exportButton_, editButton_, differenceListButton_
    };
    textcomparewidgets::configureToolbarButtons(tbBtns, embeddedMode);
    textcomparewidgets::configureOverviewWidget(overview_, embeddedMode);
    model_ = new TextResultModel(&differences_, this);
    model_->setObjectName(QStringLiteral("textResultsModel"));
    table_->setModel(model_);
    textcomparewidgets::configureResultTable(table_);
    const QFont fixedFont = apptheme::monoFont();
    textcomparewidgets::configureTextEditors(leftPreview_, rightPreview_, fixedFont);

    inlineRecompareTimer_->setObjectName(QStringLiteral("textInlineRecompareTimer"));
    inlineRecompareTimer_->setSingleShot(true);
    inlineRecompareTimer_->setInterval(300);
    textcomparewidgets::configureStatusLabels(
        progressBar_, statusIconLabel_, statusLabel_, comparisonStateLabel_,
        editModeLabel_, encodingLabel_, loadTimeLabel_, differencePositionLabel_,
        differenceDetailLabel_, leftMetadataLabel_, rightMetadataLabel_,
        leftLineDetailLabel_, rightLineDetailLabel_, leftPath, rightPath);

    TextCompareMenuButtons menuBtns{
        sessionsButton_, leftButton_, rightButton_, leftSaveButton_, rightSaveButton_,
        exportButton_, editButton_, differenceListButton_, advancedButton_,
        previousDifferenceButton_, nextDifferenceButton_,
        {allFilterButton_, differencesFilterButton_, sameFilterButton_, contextFilterButton_}
    };
    menuBar_ = new TextCompareMenuBar(this, embeddedMode, appMenus, menuBtns);
    acts_ = menuBar_->actions();

    titleBar_->setIcon(windowIcon()); titleBar_->setTitle(windowTitle());
    auto* copyMenu = new QMenu(copyButton_);
    copyMenu->addAction(acts_.copyToRight); copyMenu->addAction(acts_.copyToLeft);
    copyButton_->setMenu(copyMenu); copyButton_->setPopupMode(QToolButton::InstantPopup);

    QLabel *leftPathLabel = nullptr, *rightPathLabel = nullptr;
    QWidget* pathContent = textcomparewidgets::buildPathBar(
        this, leftEdit_, rightEdit_, leftButton_, rightButton_,
        leftSaveButton_, rightSaveButton_, &leftPathLabel, &rightPathLabel, embeddedMode);
    auto* controls = textcomparewidgets::buildCommandBar(this, tbBtns, &fileInfoButton_, embeddedMode);
    QWidget::setTabOrder(rightButton_, startButton_);
    QWidget* sessionAdvancedRow = textcomparewidgets::buildAdvancedPanel(
        this, advancedWidget_, optControls, &exportNormalizedButton_, &rulePresetsButton_);
    connect(exportNormalizedButton_, &QPushButton::clicked, this, &TextCompareDialog::promptExportNormalized);

    TextVisualWidgets vw;
    vw.leftPreview = leftPreview_; vw.rightPreview = rightPreview_; vw.overview = overview_; vw.gutter = gutter_;
    vw.differenceDetailLabel = differenceDetailLabel_; vw.leftLineDetailLabel = leftLineDetailLabel_; vw.rightLineDetailLabel = rightLineDetailLabel_;
    vw.leftRulerWidget = textcomparewidgets::buildRulerWidget(this, QStringLiteral("textLeftRuler"), QStringLiteral("textLeftRulerPosition"), QStringLiteral("textLeftRulerFormat"), fixedFont, &vw.leftRulerLabel, &vw.leftRulerFormatLabel);
    vw.rightRulerWidget = textcomparewidgets::buildRulerWidget(this, QStringLiteral("textRightRuler"), QStringLiteral("textRightRulerPosition"), QStringLiteral("textRightRulerFormat"), fixedFont, &vw.rightRulerLabel, &vw.rightRulerFormatLabel);
    QFrame* leftPane = textcomparewidgets::buildPaneFrame(this, QStringLiteral("textLeftPane"), leftPreview_, vw.leftRulerWidget, vw.leftRulerLabel, vw.leftRulerFormatLabel, false);
    QFrame* rightPane = textcomparewidgets::buildPaneFrame(this, QStringLiteral("textRightPane"), rightPreview_, vw.rightRulerWidget, vw.rightRulerLabel, vw.rightRulerFormatLabel, true);
    for (QWidget* w : QList<QWidget*>{leftEdit_, leftButton_, leftSaveButton_, leftPathLabel, leftMetadataLabel_, leftLineDetailLabel_}) w->setProperty("textDropRight", false);
    for (QWidget* w : QList<QWidget*>{rightEdit_, rightButton_, rightSaveButton_, rightPathLabel, rightMetadataLabel_, rightLineDetailLabel_}) w->setProperty("textDropRight", true);

    auto* mainContent = new QFrame(this); mainContent->setObjectName(QStringLiteral("textMainContent"));
    auto* paneSplitter = new QSplitter(Qt::Horizontal, mainContent);
    paneSplitter->setObjectName(QStringLiteral("textPaneSplitter")); paneSplitter->setChildrenCollapsible(false); paneSplitter->setHandleWidth(18);
    paneSplitter->addWidget(leftPane); paneSplitter->addWidget(rightPane);
    paneSplitter->setStretchFactor(0, 1); paneSplitter->setStretchFactor(1, 1);
    if (QSplitterHandle* h = paneSplitter->handle(1)) {
        auto* hl = new QVBoxLayout(h); hl->setContentsMargins(0, 0, 0, 0); gutter_->setParent(h); hl->addWidget(gutter_);
    }
    auto syncPathStretch = [pathContent, paneSplitter]() {
        auto* g = qobject_cast<QGridLayout*>(pathContent->layout());
        const QList<int> sz = paneSplitter->sizes();
        if (!g || sz.size() != 2) return;
        g->setColumnStretch(1, (std::max)(1, sz.at(0))); g->setColumnStretch(5, (std::max)(1, sz.at(1)));
    };
    connect(paneSplitter, &QSplitter::splitterMoved, this, [syncPathStretch](int, int) { syncPathStretch(); });
    gutter_->setResetSplitHandler(syncPathStretch);
    auto* mcLay = new QHBoxLayout(mainContent); mcLay->setContentsMargins(0, 0, 0, 0); mcLay->setSpacing(0);
    mcLay->addWidget(overview_); mcLay->addSpacing(1); mcLay->addWidget(paneSplitter, 1);

    auto* contentSplitter = new QSplitter(Qt::Vertical, this); contentSplitter->setObjectName(QStringLiteral("textContentSplitter"));
    contentSplitter->setChildrenCollapsible(false);
    contentSplitter->addWidget(mainContent); contentSplitter->addWidget(table_);
    contentSplitter->setStretchFactor(0, 3); contentSplitter->setStretchFactor(1, 1); table_->hide();

    auto* sessionContent = new QWidget(this); sessionContent->setObjectName(QStringLiteral("sessionContent"));
    auto* scLay = new QVBoxLayout(sessionContent); scLay->setContentsMargins(0, 0, 0, 0); scLay->setSpacing(0);
    auto* viewStack = new QStackedWidget(sessionContent); viewStack->setObjectName(QStringLiteral("textViewStack"));
    viewStack->addWidget(contentSplitter);
    auto* treePanel = new StructuredTreePanel(viewStack);
    viewStack->addWidget(treePanel);
    structured_->setPanel(treePanel, viewStack);
    scLay->addWidget(viewStack, 1);
    findBar_ = new TextFindBar(sessionContent); scLay->addWidget(findBar_);
    edit_->setFindBar(findBar_);

    QFrame* detailArea = textcomparewidgets::buildDetailArea(
        this, differencePositionLabel_, differenceDetailLabel_, leftLineDetailLabel_, rightLineDetailLabel_, &vw);
    detailArea->setVisible(acts_.details->isChecked());
    connect(vw.prevInlineDiffButton, &QToolButton::clicked, this, [this]() { stepInlineDifference(-1); });
    connect(vw.nextInlineDiffButton, &QToolButton::clicked, this, [this]() { stepInlineDifference(1); });
    connect(vw.copyInlineLeftToRightButton, &QToolButton::clicked, this, [this]() { copyCurrentInlineSegment(true); });
    connect(vw.copyInlineRightToLeftButton, &QToolButton::clicked, this, [this]() { copyCurrentInlineSegment(false); });
    connect(vw.editDetailLeftButton, &QToolButton::clicked, this, [this]() { editCurrentDetailLine(false); });
    connect(vw.editDetailRightButton, &QToolButton::clicked, this, [this]() { editCurrentDetailLine(true); });
    vw.prevInlineDiffAction = acts_.prevInlineDiff; vw.nextInlineDiffAction = acts_.nextInlineDiff;
    vw.hexDetailsAction = acts_.hexDetails; vw.alignmentDetailsAction = acts_.alignDetails; vw.wordWrapAction = acts_.wordWrap;
    visual_ = std::make_unique<TextVisualHighlighter>(vw);
    visual_->initSyntaxHighlighters();

    auto* topArea = new workflowux::CompareShellHeader(controls, pathContent, this);
    topArea->setProperty("sessionSection", QStringLiteral("header"));
    auto* metadataPanel = textcomparewidgets::buildMetadataPanel(topArea, leftMetadataLabel_, rightMetadataLabel_, leftPath, rightPath);
    topArea->addExtension(metadataPanel); topArea->addExtension(sessionAdvancedRow);
    structuredBadgeLabel_ = new QLabel(this); structuredBadgeLabel_->setObjectName(QStringLiteral("textStructuredBadge")); structuredBadgeLabel_->setProperty("statusPill", true); structuredBadgeLabel_->hide();
    sessionStatusBar->addIndicator(statusIconLabel_, true); sessionStatusBar->addIndicator(comparisonStateLabel_);
    sessionStatusBar->addIndicator(structuredBadgeLabel_); sessionStatusBar->addIndicator(editModeLabel_); sessionStatusBar->addIndicator(encodingLabel_);
    encodingButton_ = textsessioncodec::buildEncodingMenuButton(
        this, menuBar_->fileMenu(), sessionStatusBar,
        [this](int mask) { return edit_->encodingOverride(mask == 2); },
        [this](int mask, const QString& key) { setEncodingOverride(mask, key); });
    sessionStatusBar->addIndicator(loadTimeLabel_); progressBar_->setMaximumWidth(180);

    const int menuBarH = embeddedMode ? 0 : menuBar_->sizeHint().height(), tbH = controls->sizeHint().height();
    auto setTopHeight = [this, topArea, metadataPanel, controls, menuBarH, tbH, embeddedMode]() {
        if (embeddedMode) return;
        int bh = !metadataPanel->isHidden() ? 128 : 110;
        if (!advancedWidget_->isHidden()) bh += qMax(54, advancedWidget_->sizeHint().height()) + 4;
        topArea->setFixedHeight(bh - menuBarH - 2 - (controls->isHidden() ? tbH : 0));
    };
    if (embeddedMode) { menuBar_->hide(); titleBar_->hide(); topArea->setMinimumHeight(0); topArea->setMaximumHeight(QWIDGETSIZE_MAX); topArea->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum); }
    else menuBar_->setFixedHeight(menuBarH);
    connect(acts_.fileInfo, &QAction::toggled, this, [this, metadataPanel, setTopHeight](bool vis) {
        if (fileInfoButton_ && fileInfoButton_->isChecked() != vis) { QSignalBlocker b(fileInfoButton_); fileInfoButton_->setChecked(vis); }
        metadataPanel->setVisible(vis); setTopHeight();
    });
    connect(fileInfoButton_, &QToolButton::toggled, acts_.fileInfo, &QAction::setChecked);
    connect(acts_.toolbar, &QAction::toggled, this, [controls, setTopHeight](bool vis) { controls->setVisible(vis); setTopHeight(); });
    metadataPanel->setVisible(acts_.fileInfo->isChecked()); setTopHeight();

    QTabBar* sessionTabs = workflowux::createTitle(this, text("文本比较"));
    auto* layout = new QVBoxLayout(this); layout->setContentsMargins(0, 0, 0, 0); layout->setSpacing(0);
    if (!embeddedMode) layout->addWidget(titleBar_);
    auto* shell = new workflowux::CompareShell(topArea, sessionContent, sessionStatusBar, this, detailArea);
    auto* shellLayout = static_cast<QVBoxLayout*>(shell->layout());
    shellLayout->insertWidget(0, sessionTabs);
    if (!embeddedMode) shellLayout->insertSpacing(0, 2); else sessionTabs->hide();
    shellLayout->insertWidget(0, menuBar_);
    for (QAction* a : {acts_.recompare, acts_.cancel, acts_.swap, acts_.prevSection, acts_.nextSection, acts_.prevDiff, acts_.nextDiff}) a->setParent(shell);
    for (QAction* a : acts_.filter) a->setParent(shell);
    layout->addWidget(shell, 1); statusLabel_->setWordWrap(true);

    // Menu action wiring
    const auto openPresets = [this]() {
        if (isComparisonRunning()) return;
        QString regex = ignoreRegexEdit_->text(); bool ic = ignoreCommentsCheck_->isChecked();
        if (!textsessioncodec::openRulePresetsDialog(this, pathText(leftEdit_), pathText(rightEdit_), &regex, &ic, &ignoreStrings_, &ignoreNumbers_, &ignoreIdentifiers_, &ignorePreprocessor_)) return;
        ignoreRegexEdit_->setText(regex); { QSignalBlocker b(ignoreCommentsCheck_); ignoreCommentsCheck_->setChecked(ic); }
        emit sessionStateChanged();
        if (edit_->inlineEditing()) runInlineRecompare(false, false, true); else if (canRecompare()) recompare();
    };
    connect(rulePresetsButton_, &QPushButton::clicked, this, openPresets);
    connect(structuredTreeToggle_, &QToolButton::toggled, this, &TextCompareDialog::toggleStructuredTreeMode);
    TextCompareMenuBar::MenuActionCallbacks mcb;
    mcb.saveFormat = [this](bool r) { saveInlineWithFormat(r); };
    mcb.exportNormalized = [this]() { promptExportNormalized(); };
    mcb.mergeOutput = [this]() { if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) emit openTextMergeRequested(inputPath(false), inputPath(true)); else QMessageBox::information(this, text("两方合并输出"), text("请先选择左侧和右侧文本文件。")); };
    mcb.printPreview = [this]() { printPreview(); };
    mcb.exportPdf = [this]() { promptExportPdf(); };
    mcb.exportPatch = [this]() { if (isComparisonRunning()) return; QString l, r, err; if (!edit_->currentTextPairForPatch(inputPath(false), inputPath(true), &l, &r, &err)) { QMessageBox::warning(this, text("导出补丁失败"), err); return; } textsessioncodec::openExportPatchDialog(this, inputPath(false), inputPath(true), l, r); };
    mcb.applyPatch = [this]() { if (isComparisonRunning()) return; if (hasUnsavedChanges()) { QMessageBox::information(this, text("应用差异补丁"), text("当前存在未保存的编辑内容，请先保存后再应用补丁。")); return; } QString ap; if (textsessioncodec::openApplyPatchDialog(this, inputPath(false), inputPath(true), &ap)) { statusLabel_->setText(text("补丁已安全写入：%1").arg(ap)); if (canRecompare()) recompare(); } };
    mcb.undoEdit = [this]() { if (edit_->inlineEditing()) alignController_->undo(edit_->focusedPreview() == rightPreview_); };
    mcb.redoEdit = [this]() { if (edit_->inlineEditing()) alignController_->redo(edit_->focusedPreview() == rightPreview_); };
    mcb.queryEditMenu = [this](bool* u, bool* r, bool* c) { const bool isR = edit_->focusedPreview() == rightPreview_; *u = edit_->inlineEditing() && alignController_->canUndo(isR); *r = edit_->inlineEditing() && alignController_->canRedo(isR); *c = !isComparisonRunning() && previewDocumentsLoaded_; };
    mcb.copySelection = [this](bool r) { copySelectedLinesInline(r); };
    mcb.findReplace = [this]() { edit_->showFindBar(true); };
    mcb.pasteClipboard = [this](bool r) { pasteClipboard(r); };
    mcb.compareClipboard = [this]() { compareClipboard(); };
    mcb.rulePresets = openPresets;
    mcb.stepInlineDiff = [this](int d) { stepInlineDifference(d); };
    mcb.toggleBookmark = [this](int n) { QString st; if (edit_->toggleBookmark(n, previewDocumentsLoaded_, &st)) { syncBookmarks(); emit textBookmarksChanged(); emit sessionStateChanged(); } statusLabel_->setText(st); };
    mcb.goToBookmark = [this](int n) { goToBookmark(n); };
    mcb.clearBookmarks = [this]() { clearTextBookmarks(true); };
    mcb.stepBookmark = [this](int d) { stepBookmark(d); };
    mcb.applyFilter = [this](int i) { applyPreviewFilter(i); };
    mcb.toggleTree = [this](bool en) { toggleStructuredTreeMode(en); };
    mcb.externalConverter = [this]() { if (!isComparisonRunning()) { ExternalConverterDialog d(this); if (d.exec() == QDialog::Accepted && canRecompare()) recompare(); } };
    menuBar_->bindMenuActions(this, mcb);
    menuBar_->bindViewToggles(
        this, leftPreview_, rightPreview_, overview_, detailArea,
        [this](bool en) { const bool prev = edit_->applyingInlineDocument(); edit_->setApplyingInlineDocument(true); visual_->setHighlightingEnabled(en); edit_->setApplyingInlineDocument(prev); },
        [this](bool en) { const auto m = en ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap; leftPreview_->setLineWrapMode(m); rightPreview_->setLineWrapMode(m); scheduleWrapHeightSync(); },
        [this](bool vis) { visual_->setRulersVisible(vis); });

    // Task runner & UI signal wiring
    connect(taskRunner_, &TextCompareTaskRunner::taskStateChanged, this, &TextCompareDialog::taskStateChanged);
    connect(taskRunner_, &TextCompareTaskRunner::progressUpdated, this, [this](const textcompare::TextProgress& p) {
        visual_->updateTaskProgress(progressBar_, statusLabel_, loadTimeLabel_, p.bytesReadA + p.bytesReadB, p.sizeA + p.sizeB, p.differencesFound, taskRunner_->elapsedSeconds());
    });
    connect(taskRunner_, &TextCompareTaskRunner::comparisonCompleted, this, &TextCompareDialog::handleComparisonCompleted);
    connect(taskRunner_, &TextCompareTaskRunner::comparisonCanceled, this, [this]() { visual_->updateTaskStopped(statusIconLabel_, statusLabel_, comparisonStateLabel_, loadTimeLabel_, true, {}, taskRunner_->elapsedSeconds()); differencePositionLabel_->setText(text("已取消")); });
    connect(taskRunner_, &TextCompareTaskRunner::comparisonFailed, this, &TextCompareDialog::comparisonFailed);
    connect(taskRunner_, &TextCompareTaskRunner::taskFinished, this, [this]() { setRunning(false); });
    connect(taskRunner_, &TextCompareTaskRunner::largeWindowLoaded, this, &TextCompareDialog::handleLargeWindowLoaded);

    menuBar_->bindButtonSync(swapButton_, startButton_, cancelButton_, previousDifferenceButton_, nextDifferenceButton_);
    connect(acts_.recompare, &QAction::triggered, this, &TextCompareDialog::startCompare);
    connect(acts_.cancel, &QAction::triggered, this, &TextCompareDialog::cancelCompare);
    connect(leftButton_, &QPushButton::clicked, this, &TextCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &TextCompareDialog::browseRight);
    for (QComboBox* c : {leftEdit_, rightEdit_}) connect(c->lineEdit(), &QLineEdit::returnPressed, this, [this]() { if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare(); });
    connect(homeButton_, &QToolButton::clicked, this, &TextCompareDialog::close);
    connect(exportButton_, &QPushButton::clicked, this, &TextCompareDialog::exportReport);
    connect(editButton_, &QPushButton::clicked, this, &TextCompareDialog::openEditor);
    connect(leftSaveButton_, &QToolButton::clicked, this, [this]() { saveInlineSideWithUi(false); });
    connect(rightSaveButton_, &QToolButton::clicked, this, [this]() { saveInlineSideWithUi(true); });
    connect(inlineRecompareTimer_, &QTimer::timeout, this, [this]() { runInlineRecompare(false, false, true); });
    connect(alignController_, &TextAlignController::statusHint, statusLabel_, &QLabel::setText);
    connect(alignController_, &TextAlignController::undoRedoApplied, this, [this](bool) { setInlineDirty(); runInlineRecompare(false, false, true); });
    connect(alignController_, &TextAlignController::sourceLinesEdited, this, [this](bool r, quint64 ln, int d) { if (edit_->shiftManualAlignmentsForEdit(r, ln, d)) { syncAlign(); emit sessionStateChanged(); } });
    for (TextPreviewEdit* p : {leftPreview_, rightPreview_}) {
        connect(p, &QPlainTextEdit::textChanged, this, [this]() {
            scheduleInlineRecompare(); if (acts_.wordWrap && acts_.wordWrap->isChecked()) scheduleWrapHeightSync();
        });
        connect(p->document(), &QTextDocument::modificationChanged, this, [this](bool) { setInlineDirty(); });
        connect(p, &QPlainTextEdit::cursorPositionChanged, this, [this, p]() { syncBookmarks(); syncAlign(); syncCursorStatus(p); });
        p->setContextMenuHook([this, p](QMenu* m, int blk) { populateEditorContextMenu(p, m, blk); });
    }
    leftPreview_->setFocusHandler([this]() { edit_->setLastFocusedRight(false); });
    rightPreview_->setFocusHandler([this]() { edit_->setLastFocusedRight(true); });
    connect(acts_.copyToRight, &QAction::triggered, this, [this]() { applyCurrentSectionCopy(true); });
    connect(acts_.copyToLeft, &QAction::triggered, this, [this]() { applyCurrentSectionCopy(false); });
    connect(acts_.alignWith, &QAction::triggered, this, [this]() {
        if (!comparisonAvailable_ || !previewDocumentsLoaded_ || isComparisonRunning()) { statusLabel_->setText(text("当前尚未完成比较，无法进行手工对齐。")); return; }
        if (previewFilter_ != 0) applyPreviewFilter(0);
        QString st; edit_->beginManualAlignment(previewDocumentsLoaded_, &st); statusLabel_->setText(st); syncAlign();
    });
    connect(acts_.isolateLines, &QAction::triggered, this, [this]() {
        if (!comparisonAvailable_ || !previewDocumentsLoaded_ || isComparisonRunning()) { statusLabel_->setText(text("当前尚未完成比较，无法隔离选中行。")); return; }
        if (previewFilter_ != 0) applyPreviewFilter(0);
        QString st; const bool ok = edit_->isolateSelectedLines(previewDocumentsLoaded_, &st); statusLabel_->setText(st); if (ok) buildAlignPreview();
    });
    connect(acts_.undoManualAlign, &QAction::triggered, this, [this]() { QString st; if (edit_->undoManualAlignment(&st)) { buildAlignPreview(); statusLabel_->setText(st); } });
    connect(acts_.redoManualAlign, &QAction::triggered, this, [this]() { QString st; if (edit_->redoManualAlignment(&st)) { buildAlignPreview(); statusLabel_->setText(st); } });
    connect(acts_.clearManualAligns, &QAction::triggered, this, [this]() { QString st; if (edit_->clearManualAlignments(&st)) { buildAlignPreview(); statusLabel_->setText(st); } else syncAlign(); });
    leftPreview_->setAlignHandler([this](quint64 l) { bool ap = false; QString st; const bool h = edit_->completeManualAlignment(true, l, &ap, &st); if (h) { statusLabel_->setText(st); if (ap) buildAlignPreview(); } return h; });
    rightPreview_->setAlignHandler([this](quint64 l) { bool ap = false; QString st; const bool h = edit_->completeManualAlignment(false, l, &ap, &st); if (h) { statusLabel_->setText(st); if (ap) buildAlignPreview(); } return h; });
    leftPreview_->setCopyHandler([this](int r) { if (r >= 0 && r < differences_.size()) showDifferencePreview(r); applyCurrentSectionCopy(true); });
    rightPreview_->setCopyHandler([this](int r) { if (r >= 0 && r < differences_.size()) showDifferencePreview(r); applyCurrentSectionCopy(false); });
    connect(acts_.prevDiff, &QAction::triggered, this, [this]() {
        if (structured_->isTreeActive()) { structured_->stepDiff(-1); return; }
        if (edit_->inlineRecomparePending() || differences_.isEmpty()) return;
        const int r = currentDifference_ > 0 ? currentDifference_ - 1 : differences_.size() - 1; table_->selectRow(r); showDifferencePreview(r);
    });
    connect(acts_.nextDiff, &QAction::triggered, this, [this]() {
        if (structured_->isTreeActive()) { structured_->stepDiff(1); return; }
        if (edit_->inlineRecomparePending() || differences_.isEmpty()) return;
        int r = currentDifference_ >= 0 ? currentDifference_ + 1 : 0; if (r >= differences_.size()) r = 0; table_->selectRow(r); showDifferencePreview(r);
    });
    connect(acts_.prevSection, &QAction::triggered, this, [this]() {
        if (edit_->inlineRecomparePending() || differences_.isEmpty()) return;
        const auto s = currentDifferenceSection();
        const int r = textsessioncodec::sectionSpan(qBound(0, s.first > 0 ? s.first - 1 : differences_.size() - 1, differences_.size() - 1), differenceBlockA_, differenceBlockB_).first;
        if (r >= 0) { table_->selectRow(r); showDifferencePreview(r); }
    });
    connect(acts_.nextSection, &QAction::triggered, this, [this]() {
        if (edit_->inlineRecomparePending() || differences_.isEmpty()) return;
        const auto s = currentDifferenceSection(); int r = s.first < 0 ? 0 : s.first + s.second; if (r >= differences_.size()) r = 0;
        table_->selectRow(r); showDifferencePreview(r);
    });
    connect(acts_.swap, &QAction::triggered, this, [this]() {
        if (isComparisonRunning()) return;
        edit_->swapSides();
        const QString lp = pathText(leftEdit_); setPathText(leftEdit_, pathText(rightEdit_)); setPathText(rightEdit_, lp); rememberCurrentPaths();
        if (edit_->inlineEditing()) {
            edit_->setApplyingInlineDocument(true); std::swap(comparedLeftPath_, comparedRightPath_);
            alignController_->swapSides(leftPreview_->document()->isModified(), rightPreview_->document()->isModified());
            edit_->setApplyingInlineDocument(false); refreshEncodingLabels(); runInlineRecompare(true, false, true);
        } else { refreshEncodingLabels(); if (comparisonAvailable_) startCompare(); }
    });
    connect(differenceListButton_, &QPushButton::toggled, this, [this](bool vis) { table_->setVisible(vis); differenceListButton_->setText(vis ? text("隐藏差异列表") : text("显示差异列表")); });
    connect(advancedButton_, &QToolButton::toggled, this, [this, setTopHeight](bool vis) { advancedWidget_->setVisible(vis); if (QWidget* pr = advancedWidget_->parentWidget()) pr->setVisible(vis); setTopHeight(); });
    for (QComboBox* c : {leftEdit_, rightEdit_}) {
        const QString key = (c == leftEdit_) ? QStringLiteral("text/leftPathHistory") : QStringLiteral("text/rightPathHistory");
        connect(c->lineEdit(), &QLineEdit::editingFinished, this, [this, c, key]() { textsessioncodec::rememberPath(c, pathText(c), key); if (c == leftEdit_) updateWindowTitle(); refreshEncodingLabels(); });
        connect(c, &QComboBox::activated, this, [this, c, key](int) { textsessioncodec::rememberPath(c, pathText(c), key); if (c == leftEdit_) updateWindowTitle(); refreshEncodingLabels(); });
        connect(c, &QComboBox::currentTextChanged, this, [this](const QString&) { clearTextBookmarks(false); edit_->clearManualAlignmentState(); syncAlign(); emit sessionStateChanged(); });
    }
    for (QCheckBox* ck : {ignoreWhitespaceCheck_, ignoreCaseCheck_, ignoreLeadWsCheck_, ignoreInnerWsCheck_, ignoreTrailWsCheck_, compareEolCheck_, ignoreCommentsCheck_, orphansImportantCheck_, detectMovedCheck_, closenessCheck_, neverAlignCheck_})
        connect(ck, &QCheckBox::toggled, this, [this](bool) { emit sessionStateChanged(); recompareIfReady(); });
    connect(structuredFormatCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { emit sessionStateChanged(); if (!isComparisonRunning()) { if (structured_->isTreeActive()) reloadStructuredTree(); recompareIfReady(); } });
    connect(alignModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        const auto m = static_cast<textcompare::AlignMode>(alignModeCombo_->currentData().toInt());
        closenessCheck_->setEnabled(!isComparisonRunning() && m == textcompare::AlignMode::Standard);
        skewSpin_->setEnabled(!isComparisonRunning() && m != textcompare::AlignMode::Unaligned);
        emit sessionStateChanged(); recompareIfReady();
    });
    connect(skewSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { emit sessionStateChanged(); recompareIfReady(); });
    connect(ignoreRegexEdit_, &QLineEdit::editingFinished, this, [this]() { emit sessionStateChanged(); recompareIfReady(); });
    connect(replacementRulesEdit_, &QLineEdit::editingFinished, this, [this]() { emit sessionStateChanged(); recompareIfReady(); });
    connect(minorDifferencesButton_, &QToolButton::toggled, this, [this](bool) { emit sessionStateChanged(); recompareIfReady(); });
    connect(maxDifferencesSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { emit sessionStateChanged(); });
    connect(stopAtMaxCheck_, &QCheckBox::toggled, this, [this](bool) { emit sessionStateChanged(); });
    connect(acts_.hexDetails, &QAction::toggled, this, [this]() { setLineDetails(currentDifference_); });
    connect(acts_.alignDetails, &QAction::toggled, this, [this]() { setLineDetails(currentDifference_); });
    connect(treePanel, &StructuredTreePanel::switchToTextRequested, this, [this]() { toggleStructuredTreeMode(false); });
    connect(treePanel, &StructuredTreePanel::statusMessage, statusLabel_, &QLabel::setText);
    connect(treePanel, &StructuredTreePanel::saveRequested, this, [this](bool rs) { saveStructuredTreeSide(rs); });
    connect(treePanel, &StructuredTreePanel::dirtyChanged, this, [this](bool, bool) { emit inlineDirtyChanged(hasUnsavedChanges()); updateWindowTitle(); });
    connect(findBar_, &TextFindBar::findRequested, this, [this](bool back) { edit_->runFind(back); });
    connect(findBar_, &TextFindBar::replaceRequested, this, [this](bool all) {
        bool needOpen = false; int n = edit_->runReplace(all, &needOpen);
        if (needOpen) { openEditor(); if (edit_->inlineEditing()) n = edit_->runReplace(all, &needOpen); }
        if (n > 0) { setInlineDirty(); scheduleInlineRecompare(); }
    });
    connect(findBar_, &TextFindBar::criteriaChanged, this, [this]() { edit_->updateFindMatchSummary(); });
    connect(findBar_, &TextFindBar::closed, this, [this]() { edit_->focusedPreview()->setFocus(); });
    visual_->bindPreviewScrollAndFold(this, &previewDocumentsLoaded_, &synchronizingPreviewScroll_,
                                      [this]() { scheduleWrapHeightSync(); },
                                      [this]() { refreshViewportHighlights(); });
    gutter_->setSelectHandler([this](int r) { if (!edit_->inlineRecomparePending() && r >= 0 && r < differences_.size()) { table_->selectRow(r); showDifferencePreview(r, true); } });
    connect(overview_, &DiffOverviewWidget::differenceActivated, this, [this](int r) { if (!edit_->inlineRecomparePending() && r >= 0 && r < differences_.size()) { table_->selectRow(r); showDifferencePreview(r); } });
    connect(overview_, &DiffOverviewWidget::logicalOffsetActivated, this, [this](quint64 off) {
        if (!visual_->scrollToPreviewLine(off, previewDocumentsLoaded_))
            taskRunner_->requestLargeFileWindow(comparedLeftPath_, comparedRightPath_, edit_->encodingOverride(false), edit_->encodingOverride(true), off, off, 0, 0, -1);
    });
    connect(table_, &QTableView::doubleClicked, this, [this](const QModelIndex& i) { openSelectedOffset(i.row(), i.column()); });
    connect(table_, &QTableView::clicked, this, [this](const QModelIndex& i) { if (!edit_->inlineRecomparePending()) showDifferencePreview(i.row()); });

    TextCompareMenuBar::installFindShortcuts(
        this,
        [this](bool rep) { edit_->showFindBar(rep); },
        [this](bool back) { if (findBar_->isVisible() && !findBar_->needle().isEmpty()) edit_->runFind(back); else edit_->showFindBar(false); },
        [this]() { QString st; edit_->goToLinePrompt(this, previewDocumentsLoaded_, &st); if (!st.isEmpty()) statusLabel_->setText(st); },
        [this]() {
            if (edit_->manualAlignmentPending()) { edit_->cancelPendingManualAlignment(); syncAlign(); statusLabel_->setText(text("已取消手动对齐。")); return; }
            if (findBar_->isVisible()) { findBar_->closeBar(); return; }
            if (advancedButton_->isChecked()) advancedButton_->setChecked(false);
        });

    workflowux::configureExport(exportButton_, text("当前文本差异及完整比较结果"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_, previousDifferenceButton_, nextDifferenceButton_);
    workflowux::installLinkedFontZoom(this, {leftPreview_, rightPreview_, vw.detailAlignView});
    textcomparewidgets::installShellActionTags(tbBtns, acts_.recompare, acts_.swap, acts_.prevDiff, acts_.nextDiff, acts_.filter);
    leftLineDetailLabel_->setText(text("» -")); rightLineDetailLabel_->setText(text("» -"));
    setRunning(false);
    workflowux::embedShell(this);
}

TextCompareDialog::~TextCompareDialog()
{
    if (taskRunner_) taskRunner_->cancelAndWait();
    if (alignController_) alignController_->cancelAndWait();
}

const texttask::TextTaskRequest& TextCompareDialog::activeTaskRequest() const { return taskRunner_->activeTaskRequest(); }
comparetask::TaskState TextCompareDialog::taskState() const { return taskRunner_->taskState(); }
bool TextCompareDialog::isComparisonRunning() const { return taskRunner_->isRunning(); }
bool TextCompareDialog::canRecompare() const { return acts_.recompare && acts_.recompare->isEnabled(); }
int TextCompareDialog::manualAlignmentCount() const { return edit_->manualAlignmentCount(); }
QVector<TextManualAlignment> TextCompareDialog::manualAlignments() const { return edit_->manualAlignments(); }
QVector<QPair<int, quint64>> TextCompareDialog::textBookmarks() const { return edit_->textBookmarks(); }
int TextCompareDialog::currentInlineSegmentIndex() const { return visual_->currentInlineIndex(); }
int TextCompareDialog::inlineSegmentCount() const { return visual_->inlineSegmentCount(); }
QString TextCompareDialog::inputPath(bool rightSide) const { return (rightSide ? rightEdit_ : leftEdit_)->currentText().trimmed(); }
void TextCompareDialog::setInputPath(bool rightSide, const QString& path) { (rightSide ? rightEdit_ : leftEdit_)->setCurrentText(path); }
void TextCompareDialog::setSession(const QString& sessionId) { taskRunner_->setSessionId(sessionId); }
void TextCompareDialog::setInputOrigin(bool rightSide, texttask::TextInputOrigin origin) { (rightSide ? rightInputOrigin_ : leftInputOrigin_) = origin; emit sessionStateChanged(); }
void TextCompareDialog::setSessionOrigin(texttask::TextSessionOrigin origin) { sessionOrigin_ = origin; emit sessionStateChanged(); }
void TextCompareDialog::setDropStatus(const QString& msg) { statusLabel_->setText(msg); statusLabel_->setToolTip(msg); statusLabel_->setAccessibleDescription(msg); }
bool TextCompareDialog::hasUnsavedChanges() const { return edit_->hasInlineChanges() || structured_->hasDirtySide(); }
bool TextCompareDialog::canPrint() const { return !isComparisonRunning() && comparisonAvailable_; }
void TextCompareDialog::recompare() { if (canRecompare()) acts_.recompare->trigger(); }
void TextCompareDialog::cancelCompare() { requestCancel(); }
void TextCompareDialog::refreshViewportHighlights() { if (previewDocumentsLoaded_ && !differences_.isEmpty() && !edit_->applyingInlineDocument()) applyDifferenceHighlights(currentDifference_, false); }
void TextCompareDialog::scheduleWrapHeightSync() { if (!wrapSyncTimer_) return; if (!acts_.wordWrap || !acts_.wordWrap->isChecked()) { wrapSyncTimer_->stop(); visual_->syncSoftWrapHeights(); } else wrapSyncTimer_->start(0); }

void TextCompareDialog::requestCancel()
{
    if (alignController_) alignController_->cancelAsyncRecompare();
    taskRunner_->requestCancel();
    if (isComparisonRunning()) { acts_.cancel->setEnabled(false); statusLabel_->setText(text("正在取消文本比较...")); }
}

textcompare::TextCompareOptions TextCompareDialog::currentOptions() const
{
    textcompare::TextCompareOptions o;
    o.ignoreWhitespace = ignoreWhitespaceCheck_->isChecked(); o.ignoreLeadWs = ignoreLeadWsCheck_->isChecked();
    o.ignoreInnerWs = ignoreInnerWsCheck_->isChecked(); o.ignoreTrailWs = ignoreTrailWsCheck_->isChecked();
    o.ignoreCase = ignoreCaseCheck_->isChecked(); o.compareEol = compareEolCheck_->isChecked();
    o.ignoreComments = ignoreCommentsCheck_->isChecked(); o.ignoreStrings = ignoreStrings_; o.ignoreNumbers = ignoreNumbers_;
    o.ignoreIdentifiers = ignoreIdentifiers_; o.ignorePreprocessor = ignorePreprocessor_;
    o.orphansImportant = orphansImportantCheck_->isChecked(); o.hideMinor = minorDifferencesButton_->isChecked();
    for (const QString& p : ignoreRegexEdit_->text().trimmed().split(QLatin1Char(';'), Qt::SkipEmptyParts)) if (!p.trimmed().isEmpty()) o.ignorePatterns.append(p.trimmed());
    for (const QString& p : replacementRulesEdit_->text().trimmed().split(QLatin1Char(';'), Qt::SkipEmptyParts)) if (!p.trimmed().isEmpty()) o.replacementRules.append(p.trimmed());
    o.detectMovedBlocks = detectMovedCheck_->isChecked();
    o.structuredFormat = static_cast<textcompare::StructuredFormat>(structuredFormatCombo_->currentData().toInt());
    o.alignMode = static_cast<textcompare::AlignMode>(alignModeCombo_->currentData().toInt());
    o.skewTolerance = skewSpin_->value(); o.useCloseness = closenessCheck_->isChecked(); o.neverAlignDiffs = neverAlignCheck_->isChecked();
    o.maxDifferences = static_cast<quint64>(maxDifferencesSpin_->value()); o.stopAfterMaxDifferences = stopAtMaxCheck_->isChecked();
    o.lookaheadLines = comparedOptions_.lookaheadLines; o.maxSegmentBytes = comparedOptions_.maxSegmentBytes;
    const QString lp = inputPath(false).trimmed(), rp = inputPath(true).trimmed();
    o.languageHintPath = textlexer::detectLanguage(lp) != textlexer::Language::Plain ? lp : rp;
    o.leftEncodingOverride = edit_->encodingOverride(false); o.rightEncodingOverride = edit_->encodingOverride(true); o.manualAlignments = edit_->manualAlignments();
    return o;
}

texttask::TextSessionState TextCompareDialog::sessionState() const
{
    texttask::TextSessionState s;
    s.leftPath = inputPath(false); s.rightPath = inputPath(true); s.options = currentOptions();
    s.bookmarks = textBookmarks(); s.dirty = hasUnsavedChanges(); s.generation = taskRunner_->taskGeneration();
    s.leftInputOrigin = leftInputOrigin_; s.rightInputOrigin = rightInputOrigin_; s.sessionOrigin = sessionOrigin_;
    return s;
}

QJsonObject TextCompareDialog::workflowSessionState() const
{
    return textsessioncodec::serializeWorkflowState(sessionState(), manualAlignments(), acts_.fileInfo != nullptr, acts_.fileInfo && acts_.fileInfo->isChecked());
}

bool TextCompareDialog::restoreWorkflowSessionState(const QJsonObject& state, QString* error)
{
    texttask::TextSessionState s; QVector<TextManualAlignment> aligns; bool hasInfo = false, showInfo = false;
    if (!textsessioncodec::parseWorkflowState(state, &s, &aligns, &hasInfo, &showInfo, error)) return false;
    if (!restoreSessionState(s, error)) return false;
    if (acts_.fileInfo && hasInfo) acts_.fileInfo->setChecked(showInfo);
    if (!aligns.isEmpty()) setManualAlignments(aligns);
    return true;
}

bool TextCompareDialog::restoreSessionState(const texttask::TextSessionState& state, QString* error)
{
    if (state.options.maxDifferences == 0 || state.options.maxDifferences > 1000000) { if (error) *error = text("文本会话的最大差异数超出有效范围。"); return false; }
    if (state.bookmarks.size() > 10) { if (error) *error = text("文本会话书签数量超出上限。"); return false; }
    setInputPath(false, state.leftPath); setInputPath(true, state.rightPath);
    ignoreWhitespaceCheck_->setChecked(state.options.ignoreWhitespace); ignoreLeadWsCheck_->setChecked(state.options.ignoreLeadWs);
    ignoreInnerWsCheck_->setChecked(state.options.ignoreInnerWs); ignoreTrailWsCheck_->setChecked(state.options.ignoreTrailWs);
    ignoreCaseCheck_->setChecked(state.options.ignoreCase); compareEolCheck_->setChecked(state.options.compareEol);
    ignoreCommentsCheck_->setChecked(state.options.ignoreComments);
    ignoreStrings_ = state.options.ignoreStrings; ignoreNumbers_ = state.options.ignoreNumbers;
    ignoreIdentifiers_ = state.options.ignoreIdentifiers; ignorePreprocessor_ = state.options.ignorePreprocessor;
    orphansImportantCheck_->setChecked(state.options.orphansImportant); minorDifferencesButton_->setChecked(state.options.hideMinor);
    ignoreRegexEdit_->setText(state.options.ignorePatterns.join(QStringLiteral("; ")));
    replacementRulesEdit_->setText(state.options.replacementRules.join(QStringLiteral("; ")));
    detectMovedCheck_->setChecked(state.options.detectMovedBlocks);
    if (const int idx = structuredFormatCombo_->findData(static_cast<int>(state.options.structuredFormat)); idx >= 0) structuredFormatCombo_->setCurrentIndex(idx);
    if (const int idx = alignModeCombo_->findData(static_cast<int>(state.options.alignMode)); idx >= 0) alignModeCombo_->setCurrentIndex(idx);
    skewSpin_->setValue(qBound(1, state.options.skewTolerance, 100000)); closenessCheck_->setChecked(state.options.useCloseness);
    neverAlignCheck_->setChecked(state.options.neverAlignDiffs); maxDifferencesSpin_->setValue(static_cast<int>(state.options.maxDifferences));
    stopAtMaxCheck_->setChecked(state.options.stopAfterMaxDifferences); comparedOptions_ = state.options;
    edit_->setEncodingOverride(false, state.options.leftEncodingOverride); edit_->setEncodingOverride(true, state.options.rightEncodingOverride);
    refreshEncodingLabels(); setTextBookmarks(state.bookmarks);
    leftInputOrigin_ = state.leftInputOrigin; rightInputOrigin_ = state.rightInputOrigin; sessionOrigin_ = state.sessionOrigin;
    return true;
}

void TextCompareDialog::bindHostSignals(QObject* receiver, const std::function<void()>& onInputs, const std::function<void()>& onBusy, const std::function<void()>& onDirty)
{
    if (!receiver) return;
    if (onDirty) connect(this, &TextCompareDialog::inlineDirtyChanged, receiver, [onDirty](bool) { onDirty(); });
    if (onInputs) connect(this, &TextCompareDialog::sessionStateChanged, receiver, [onInputs]() { onInputs(); });
    if (onBusy) {
        connect(this, &TextCompareDialog::taskStateChanged, receiver, [onBusy](const QString& tid, const QString& sid, quint64 g, comparetask::TaskState) { if (!tid.isEmpty() && !sid.isEmpty() && g != 0) onBusy(); });
        connect(this, &TextCompareDialog::recompareAvailabilityChanged, receiver, [onBusy]() { onBusy(); });
    }
}

void TextCompareDialog::applyPreferences() { workflowux::refreshPagePreferences(this); structured_->applyThemePalette(); visual_->rehighlightAll(); if (previewDocumentsLoaded_) applyDifferenceHighlights(currentDifference_); if (overview_) overview_->update(); if (gutter_) gutter_->update(); }
bool TextCompareDialog::rejectBusyDrop() { if (!isComparisonRunning()) return false; setDropStatus(text("文本比较正在运行，暂不能替换输入；请等待当前比较结束。")); return true; }
bool TextCompareDialog::handleDropPaths(const QStringList& paths, QWidget* target, const QPointF& position, std::optional<bool> forcedSide)
{
    if (rejectBusyDrop() || paths.isEmpty()) return true;
    if (forcedSide.has_value()) { if (QFileInfo(paths.constFirst()).isDir()) return false; setInputPath(*forcedSide, paths.constFirst()); if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare(); return true; }
    dropFiles(paths, target, position); return true;
}
void TextCompareDialog::dropFiles(const QStringList& paths, QWidget* target, const QPointF& position)
{
    QString err;
    if (!textsessioncodec::validateDropPaths(paths, edit_->inlineEditing(), edit_->hasInlineChanges(), &err)) { if (!err.isEmpty()) setDropStatus(err); return; }
    if (edit_->inlineEditing()) leaveInline();
    const bool pair = paths.size() == 2;
    bool right = !inputPath(false).isEmpty() && inputPath(true).isEmpty();
    if (!pair && target && position.x() >= 0 && position.y() >= 0) if (const auto r = workflowux::resolveDropSide(this, target->mapToGlobal(position.toPoint()), {leftEdit_, leftButton_, leftPreview_}, {rightEdit_, rightButton_, rightPreview_})) right = *r;
    for (qsizetype i = 0; i < paths.size(); ++i) { const bool side = pair ? i == 1 : right; setInputPath(side, paths.at(i)); setInputOrigin(side, texttask::TextInputOrigin::FileDrop); }
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
}

void TextCompareDialog::startCompare()
{
    if (isComparisonRunning()) return;
    leftPreview_->setEmptySide(false); rightPreview_->setEmptySide(false);
    if (edit_->inlineEditing()) { if (!edit_->hasInlineChanges()) leaveInline(); else { runInlineRecompare(false, false, true); return; } }
    const QString lp = pathText(leftEdit_).trimmed(), rp = pathText(rightEdit_).trimmed();
    if (lp.isEmpty() || rp.isEmpty()) { statusLabel_->setText(text("请选择左右两个文本文件后再开始比较。")); return; }
    edit_->maybeClearAlignForCompare(); syncAlign(); rememberCurrentPaths();
    const auto opts = currentOptions();
    advancedButton_->setChecked(false); advancedWidget_->hide();
    comparedLeftPath_ = lp; comparedRightPath_ = rp; comparedOptions_ = opts;
    refreshEncodingLabels(); differencesFound_ = 0; maxDifferencesReached_ = false;
    model_->setRows({}); differenceBlockA_.clear(); differenceBlockB_.clear();
    visual_->setOverviewUsesPreviewLines(false); overview_->clearDifferences();
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    taskRunner_->cancelLargeFileWindow(); visual_->invalidateInlineDiffCache();
    edit_->setInlineRecomparePending(false); comparisonAvailable_ = false; previewDocumentsLoaded_ = false;
    currentDifference_ = -1; differenceListButton_->setChecked(false); showDifferencePreview(-1);
    progressBar_->setValue(0); statusIconLabel_->hide(); statusLabel_->setText(text("正在流式比较文本..."));
    differencePositionLabel_->setText(text("正在比较"));
    comparisonStateLabel_->setText(text("扫描中")); editModeLabel_->setText(text("只读")); loadTimeLabel_->setText(text("用时 0.0 秒"));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    setRunning(true);
    taskRunner_->startCompare(lp, rp, opts);
}

void TextCompareDialog::comparisonFailed(const QString& err) { visual_->updateTaskStopped(statusIconLabel_, statusLabel_, comparisonStateLabel_, loadTimeLabel_, false, err, taskRunner_->elapsedSeconds()); differencePositionLabel_->setText(text("比较失败")); workflowux::setRetryState(startButton_, text("重新比较"), true); }
void TextCompareDialog::handleTaskState(const QString& tid, const QString& sid, quint64 g, comparetask::TaskState st) { taskRunner_->handleTaskState(tid, sid, g, st); }
void TextCompareDialog::handleTaskProgress(const QString& tid, const QString& sid, quint64 g, const textcompare::TextProgress& p) { taskRunner_->handleTaskProgress(tid, sid, g, p); }
void TextCompareDialog::handleTaskResult(const texttask::TextTaskResult& result) { taskRunner_->handleTaskResult(result); }
void TextCompareDialog::handleComparisonCompleted(bool equal, bool maxDiffReached, quint64 diffFound,
                                                  const QVector<textcompare::TextDifference>& diffs, const QString& notice)
{
    differencesFound_ = diffFound; maxDifferencesReached_ = maxDiffReached; comparisonAvailable_ = true;
    model_->setRows(diffs);
    previewDocumentsLoaded_ = loadPreviewDocuments();
    visual_->updateOverviewFromDifferences(differences_, differenceBlockA_, differenceBlockB_, previewDocumentsLoaded_, comparedLeftPath_, comparedRightPath_);
    const qint64 ls = (std::max)(qint64(0), QFileInfo(comparedLeftPath_).size()), rs = (std::max)(qint64(0), QFileInfo(comparedRightPath_).size());
    const bool autoLive = previewDocumentsLoaded_ && !edit_->previewReadOnlyFallback() && !maxDiffReached
        && structured_->activeFormat() == textcompare::StructuredFormat::None
        && static_cast<quint64>(ls) + static_cast<quint64>(rs) <= 8ull * 1024ull * 1024ull;
    if (autoLive) attachAutoLiveEdit(equal);
    if (structured_->isTreeActive() && !structured_->hasDirtySide()) reloadStructuredTree();
    visual_->syncLineEndings(edit_->leftSnapshot(), edit_->rightSnapshot());
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    showDifferencePreview(differences_.isEmpty() ? -1 : 0);
    applyPreviewFilter(previewFilter_); scheduleWrapHeightSync();
    progressBar_->setValue(maxDiffReached && comparedOptions_.stopAfterMaxDifferences ? progressBar_->value() : 1000);
    visual_->updateComparisonStatus(
        statusIconLabel_, statusLabel_, comparisonStateLabel_, loadTimeLabel_, editModeLabel_,
        equal, maxDiffReached, comparedOptions_.stopAfterMaxDifferences,
        textsessioncodec::differenceSectionCount(differences_, differenceBlockA_, differenceBlockB_),
        diffFound, diffs, taskRunner_->elapsedSeconds(), autoLive, notice);
}

void TextCompareDialog::handleLargeWindowLoaded(const textwindow::TextWindowSlice& leftSlice,
                                                const textwindow::TextWindowSlice& rightSlice, int highlightRow)
{
    if (previewDocumentsLoaded_) return;
    const bool prev = edit_->applyingInlineDocument(); edit_->setApplyingInlineDocument(true);
    const QString st = taskRunner_->applyLargeWindowSlices(leftSlice, rightSlice, highlightRow, leftPreview_, rightPreview_, overview_);
    edit_->setApplyingInlineDocument(prev);
    if (highlightRow >= 0 && highlightRow < differences_.size()) applyDifferenceHighlights(highlightRow, false);
    else { leftPreview_->setExtraSelections({}); rightPreview_->setExtraSelections({}); leftPreview_->setProperty("inlineHighlightedRowCount", 0); rightPreview_->setProperty("inlineHighlightedRowCount", 0); }
    statusLabel_->setText(st); scheduleWrapHeightSync();
}

void TextCompareDialog::setRunning(bool running)
{
    const bool wasEn = acts_.recompare && acts_.recompare->isEnabled();
    const bool allowNav = !running && !edit_->inlineRecomparePending() && !differences_.isEmpty();
    textcomparewidgets::applyRunningWidgetStates(
        running,
        {ignoreWhitespaceCheck_, ignoreLeadWsCheck_, ignoreInnerWsCheck_, ignoreTrailWsCheck_, ignoreCaseCheck_, compareEolCheck_, ignoreCommentsCheck_, orphansImportantCheck_, detectMovedCheck_, closenessCheck_, neverAlignCheck_, stopAtMaxCheck_, ignoreRegexEdit_, replacementRulesEdit_, structuredFormatCombo_, alignModeCombo_, skewSpin_, maxDifferencesSpin_},
        {homeButton_, sessionsButton_, allFilterButton_, differencesFilterButton_, sameFilterButton_, contextFilterButton_, minorDifferencesButton_, advancedButton_, structuredTreeToggle_, copyButton_, previousDifferenceButton_, nextDifferenceButton_, swapButton_, startButton_, cancelButton_, exportButton_, editButton_, differenceListButton_},
        leftEdit_, rightEdit_, leftButton_, rightButton_,
        canPrint(), comparisonAvailable_, !differences_.isEmpty(), allowNav, previewDocumentsLoaded_,
        acts_.swap, acts_.recompare, acts_.cancel, acts_.filter, acts_.prevSection, acts_.nextSection,
        acts_.prevDiff, acts_.nextDiff, acts_.printPreview, acts_.exportPdf,
        acts_.pasteLeft, acts_.pasteRight, acts_.compareClip, acts_.exportPatch, acts_.applyPatch,
        acts_.rulePresets, rulePresetsButton_, encodingButton_, overview_, progressBar_);
    structured_->updateUi(structuredBadgeLabel_, exportNormalizedButton_, acts_.exportNormalized, running);
    setInlineDirty(); updateCopyActions(); syncBookmarks(); syncAlign();
    if (wasEn != (acts_.recompare && acts_.recompare->isEnabled())) emit recompareAvailabilityChanged();
}

bool TextCompareDialog::loadPreviewDocuments()
{
    edit_->setPreviewReadOnlyFallback(false);
    visual_->setSyntaxPaths(comparedLeftPath_, comparedRightPath_);
    visual_->setRulerFormats(textsessioncodec::rulerFormatText(pathText(leftEdit_).trimmed(), edit_->encodingOverride(false)),
                             textsessioncodec::rulerFormatText(pathText(rightEdit_).trimmed(), edit_->encodingOverride(true)));
    differenceBlockA_.fill(-1, differences_.size()); differenceBlockB_.fill(-1, differences_.size());
    const QFileInfo li(comparedLeftPath_), ri(comparedRightPath_);
    if (!li.exists() || !ri.exists() || li.size() < 0 || ri.size() < 0
        || static_cast<quint64>(li.size()) + static_cast<quint64>(ri.size()) > textsessioncodec::kMaximumPreviewBytes) {
        leftPreview_->setSourceLines({1}); rightPreview_->setSourceLines({1}); return false;
    }
    textedit::TextDocumentSnapshot left, right;
    if (!edit_->loadPreviewSide(comparedLeftPath_, edit_->encodingOverride(false), &left)
        || !edit_->loadPreviewSide(comparedRightPath_, edit_->encodingOverride(true), &right)) return false;
    edit_->leftSnapshot() = left; edit_->rightSnapshot() = right;
    structured_->preprocessPair(comparedLeftPath_, comparedRightPath_, comparedOptions_.structuredFormat, &left.text, &right.text);
    bool lT = false, rT = false;
    const QString dL = textsessioncodec::truncateLongLinesForPreview(left.text, &lT);
    const QString dR = textsessioncodec::truncateLongLinesForPreview(right.text, &rT);
    if (lT || rT) edit_->setPreviewReadOnlyFallback(true);
    structured_->updateUi(structuredBadgeLabel_, exportNormalizedButton_, acts_.exportNormalized, isComparisonRunning());
    visual_->populateAlignedPreview(dL, dR, differences_, maxDifferencesReached_, &differenceBlockA_, &differenceBlockB_);
    return true;
}

void TextCompareDialog::showDifferencePreview(int row, bool moveCursor)
{
    if (row < 0 || row >= differences_.size()) {
        currentDifference_ = -1;
        if (!previewDocumentsLoaded_) {
            if (comparisonAvailable_ && QFileInfo::exists(comparedLeftPath_) && QFileInfo::exists(comparedRightPath_))
                taskRunner_->requestLargeFileWindow(comparedLeftPath_, comparedRightPath_, edit_->encodingOverride(false), edit_->encodingOverride(true), 0, 0, 1, 1, -1);
            else { leftPreview_->clear(); rightPreview_->clear(); }
        } else {
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            leftPreview_->setExtraSelections(edit_->inlineEditing() ? alignController_->placeholderSelections(false, dark) : QList<QTextEdit::ExtraSelection>());
            rightPreview_->setExtraSelections(edit_->inlineEditing() ? alignController_->placeholderSelections(true, dark) : QList<QTextEdit::ExtraSelection>());
        }
        differencePositionLabel_->setText(!comparisonAvailable_ ? (isComparisonRunning() ? text("正在比较") : text("尚未比较")) : (differences_.isEmpty() ? text("没有差异") : text("请选择差异")));
        differenceDetailLabel_->hide(); setLineDetails(-1); overview_->setSelectedIndex(-1); gutter_->setCurrentRow(-1); updateCopyActions(); return;
    }
    if (currentDifference_ != row) visual_->setCurrentInlineIndex(0);
    currentDifference_ = row;
    const auto& d = differences_.at(row);
    differencePositionLabel_->setText(text("差异 %1 / %2 · A 行 %3 · B 行 %4").arg(row + 1).arg(differences_.size()).arg(textsessioncodec::lineText(d.lineA), textsessioncodec::lineText(d.lineB)));
    overview_->setSelectedIndex(row); gutter_->setCurrentRow(row); setLineDetails(row);
    if (previewDocumentsLoaded_) { applyDifferenceHighlights(row, moveCursor); visual_->updateOverviewViewport(true); updateCopyActions(); return; }
    taskRunner_->setLargeWindowTargetBlocks(0, 0);
    leftPreview_->setPlainText(d.textA); rightPreview_->setPlainText(d.textB);
    leftPreview_->setSourceLines({d.lineA}); rightPreview_->setSourceLines({d.lineB});
    applyDifferenceHighlights(row, moveCursor); updateCopyActions();
    taskRunner_->requestLargeFileWindow(comparedLeftPath_, comparedRightPath_, edit_->encodingOverride(false), edit_->encodingOverride(true), d.lineA != 0 ? d.offsetA : d.offsetB, d.lineB != 0 ? d.offsetB : d.offsetA, d.lineA, d.lineB, row);
}

void TextCompareDialog::applyDifferenceHighlights(int row, bool moveCursor)
{
    visual_->applyDifferenceHighlights(row, moveCursor, differences_, differenceBlockA_, differenceBlockB_, comparedOptions_, previewDocumentsLoaded_, edit_->inlineEditing(), isComparisonRunning(), taskRunner_->largeWindowTargetBlockA(), taskRunner_->largeWindowTargetBlockB(), alignController_, &navigatingDifference_);
}

void TextCompareDialog::applyPreviewFilter(int filter)
{
    previewFilter_ = filter; for (int i = 0; i < 4; ++i) acts_.filter[i]->setChecked(filter == i);
    bool app = edit_->applyingInlineDocument();
    visual_->applyPreviewFilter(filter, differences_, differenceBlockA_, differenceBlockB_, previewDocumentsLoaded_, currentDifference_, taskRunner_->largeWindowTargetBlockA(), taskRunner_->largeWindowTargetBlockB(), &app);
    edit_->setApplyingInlineDocument(app); scheduleWrapHeightSync(); refreshViewportHighlights();
}

void TextCompareDialog::setLineDetails(int row)
{
    visual_->setLineDetails(row, differences_, differenceBlockA_, differenceBlockB_, comparedOptions_, previewDocumentsLoaded_, edit_->inlineEditing(), isComparisonRunning());
}

QPair<int, int> TextCompareDialog::currentDifferenceSection() const { return textsessioncodec::sectionSpan(currentDifference_, differenceBlockA_, differenceBlockB_); }

void TextCompareDialog::updateCopyActions()
{
    const auto sec = currentDifferenceSection();
    const bool en = sec.first >= 0 && sec.second > 0 && comparisonAvailable_ && previewDocumentsLoaded_ && !maxDifferencesReached_ && !isComparisonRunning() && !edit_->inlineRecomparePending();
    copyButton_->setEnabled(en); acts_.copyToRight->setEnabled(en); acts_.copyToLeft->setEnabled(en);
    visual_->updateCopyActionTooltips(copyButton_, acts_.copyToRight, acts_.copyToLeft, sec.second, maxDifferencesReached_, previewDocumentsLoaded_, edit_->inlineEditing());
    visual_->updateCopyMarkers(differences_, differenceBlockA_, differenceBlockB_, comparisonAvailable_, previewDocumentsLoaded_, maxDifferencesReached_, isComparisonRunning(), edit_->inlineRecomparePending(), edit_->inlineEditing());
}

void TextCompareDialog::setInlineNavigationPending(bool pending)
{
    edit_->setInlineRecomparePending(pending);
    const bool allow = !pending && !isComparisonRunning() && !differences_.isEmpty();
    acts_.prevSection->setEnabled(allow); acts_.nextSection->setEnabled(allow);
    acts_.prevDiff->setEnabled(allow); acts_.nextDiff->setEnabled(allow);
    updateCopyActions();
}

void TextCompareDialog::recompareIfReady()
{
    if (isComparisonRunning() || edit_->applyingInlineDocument()) return;
    if (edit_->inlineEditing()) runInlineRecompare(false, false, true);
    else if (comparisonAvailable_) startCompare();
}

void TextCompareDialog::syncCursorStatus(TextPreviewEdit* editor)
{
    if (!editor || edit_->applyingInlineDocument() || navigatingDifference_) return;
    const QTextCursor c = editor->textCursor();
    visual_->setRulerCursor(editor == rightPreview_, editor->sourceLineAt(c.blockNumber()), c.positionInBlock() + 1);
    if (!previewDocumentsLoaded_) return;
    const auto& blks = (editor == rightPreview_) ? differenceBlockB_ : differenceBlockA_;
    for (int i = 0; i < blks.size(); ++i) if (blks.at(i) == c.blockNumber()) { if (currentDifference_ != i) { currentDifference_ = i; setLineDetails(i); } return; }
}

void TextCompareDialog::populateEditorContextMenu(TextPreviewEdit* editor, QMenu* menu, int blk)
{
    if (!editor) return;
    const bool isR = (editor == rightPreview_);
    const bool canCopy = comparisonAvailable_ && previewDocumentsLoaded_ && !maxDifferencesReached_ && !edit_->inlineRecomparePending();
    textcomparewidgets::populateEditorContextMenu(this, menu, isR, blk, canCopy, isR ? differenceBlockB_ : differenceBlockA_, differences_, acts_.alignWith, acts_.isolateLines,
        [this, isR](int i) { showDifferencePreview(i, false); applyCurrentSectionCopy(!isR); },
        [this](quint64 pl, bool tr) { if (previewFilter_ != 0) applyPreviewFilter(0); TextPreviewEdit* d = tr ? rightPreview_ : leftPreview_; if (const int tb = d ? d->blockForSourceLine(pl) : -1; tb >= 0) { d->setTextCursor(QTextCursor(d->document()->findBlockByNumber(tb))); d->centerCursor(); statusLabel_->setText(text("已跳转到移动配对行：第 %1 行。").arg(pl)); } },
        [this](bool rep) { edit_->showFindBar(rep); },
        [this]() { QString st; edit_->goToLinePrompt(this, previewDocumentsLoaded_, &st); if (!st.isEmpty()) statusLabel_->setText(st); });
}

bool TextCompareDialog::confirmDiscardInlineEdits(const QString& actionLabel)
{
    if (!edit_->hasInlineChanges()) return true;
    QMessageBox box(QMessageBox::Question, text("存在未保存的编辑"), text("当前有未保存的文本修改，%1将丢失这些修改。是否先保存？").arg(actionLabel), QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    const int c = box.exec(); if (c == QMessageBox::Cancel) return false; if (c == QMessageBox::Save) return saveDirty(); return true;
}

void TextCompareDialog::browseLeft()
{
    if (!confirmDiscardInlineEdits(text("更换左侧文件"))) return;
    const QString p = QFileDialog::getOpenFileName(this, text("选择左侧文本文件"));
    if (!p.isEmpty()) { leaveInline(); setPathText(leftEdit_, p); setInputOrigin(false, texttask::TextInputOrigin::DirectPage); textsessioncodec::rememberPath(leftEdit_, p, QStringLiteral("text/leftPathHistory")); refreshEncodingLabels(); if (!pathText(rightEdit_).trimmed().isEmpty()) startCompare(); }
}
void TextCompareDialog::browseRight()
{
    if (!confirmDiscardInlineEdits(text("更换右侧文件"))) return;
    const QString p = QFileDialog::getOpenFileName(this, text("选择右侧文本文件"));
    if (!p.isEmpty()) { leaveInline(); setPathText(rightEdit_, p); setInputOrigin(true, texttask::TextInputOrigin::DirectPage); textsessioncodec::rememberPath(rightEdit_, p, QStringLiteral("text/rightPathHistory")); refreshEncodingLabels(); if (!pathText(leftEdit_).trimmed().isEmpty()) startCompare(); }
}
void TextCompareDialog::openEditor()
{
    if (edit_->inlineEditing()) { statusLabel_->setText(text("主窗格已处于编辑模式；F5 重新比较当前未保存内容。")); leftPreview_->setFocus(); return; }
    const QString lp = pathText(leftEdit_).trimmed(), rp = pathText(rightEdit_).trimmed();
    if (lp.isEmpty() || rp.isEmpty()) { QMessageBox::warning(this, text("缺少文件"), text("请选择左右两个文本文件。")); return; }
    if (isComparisonRunning()) { QMessageBox::warning(this, text("正在比较"), text("请等待当前文本比较结束后再进入主窗格编辑。")); return; }
    comparedLeftPath_ = lp; comparedRightPath_ = rp; comparedOptions_ = currentOptions();
    if (loadInlineDocumentsWithUi()) leftPreview_->setFocus();
}
bool TextCompareDialog::loadInlineDocumentsWithUi()
{
    QString st; if (!edit_->loadInlineDocuments(this, comparedLeftPath_, comparedRightPath_, &st)) { statusLabel_->setText(st); return false; }
    edit_->clearManualAlignmentState(); syncAlign(); inlineRecompareTimer_->stop(); alignController_->reset();
    edit_->setApplyingInlineDocument(true);
    leftPreview_->setPlainText(edit_->leftSnapshot().text); rightPreview_->setPlainText(edit_->rightSnapshot().text);
    leftPreview_->document()->setModified(false); rightPreview_->document()->setModified(false);
    edit_->enterInlineBuffers(this, editButton_, startButton_);
    alignController_->setActive(true); alignController_->syncLinearFromEditors(true);
    edit_->setApplyingInlineDocument(false); previewFilter_ = 0; setInlineDirty(); setRunning(false);
    runInlineRecompare(true, true, false); return true;
}
void TextCompareDialog::leaveInline() { inlineRecompareTimer_->stop(); edit_->leaveInlineBuffers(this, editButton_, startButton_); setInlineDirty(); setRunning(false); }
void TextCompareDialog::openPair(const QString& lp, const QString& rp) { if (isComparisonRunning()) return; leaveInline(); leftPreview_->setEmptySide(false); rightPreview_->setEmptySide(false); setInputPath(false, lp); setInputPath(true, rp); startCompare(); }
void TextCompareDialog::previewSingleSide(bool rightSide, const QString& path)
{
    if (isComparisonRunning() || path.trimmed().isEmpty()) return; leaveInline();
    setInputPath(rightSide, path); setInputPath(!rightSide, QString());
    textedit::TextDocumentSnapshot loaded;
    if (!edit_->loadPreviewSide(path, edit_->encodingOverride(rightSide), &loaded)) { statusLabel_->setText(text("无法加载单侧文本预览。")); return; }
    bool trunc = false; const QString disp = textsessioncodec::truncateLongLinesForPreview(loaded.text, &trunc);
    if (trunc) edit_->setPreviewReadOnlyFallback(true);
    edit_->clearManualAlignmentState(); syncAlign(); inlineRecompareTimer_->stop(); edit_->setApplyingInlineDocument(true);
    if (rightSide) { comparedLeftPath_.clear(); comparedRightPath_ = path; edit_->leftSnapshot() = {}; edit_->rightSnapshot() = loaded; leftPreview_->clear(); rightPreview_->setPlainText(disp); leftPreview_->setEmptySide(true); rightPreview_->setEmptySide(false); leftMetadataLabel_->setText(text("左侧：空")); rightMetadataLabel_->setText(textsessioncodec::fileMetadataText(path, edit_->encodingOverride(true))); }
    else { comparedLeftPath_ = path; comparedRightPath_.clear(); edit_->leftSnapshot() = loaded; edit_->rightSnapshot() = {}; leftPreview_->setPlainText(disp); rightPreview_->clear(); leftPreview_->setEmptySide(false); rightPreview_->setEmptySide(true); leftMetadataLabel_->setText(textsessioncodec::fileMetadataText(path, edit_->encodingOverride(false))); rightMetadataLabel_->setText(text("右侧：空")); }
    leftPreview_->document()->setModified(false); rightPreview_->document()->setModified(false); edit_->setApplyingInlineDocument(false);
    differences_.clear(); differenceBlockA_.clear(); differenceBlockB_.clear(); model_->setRows({}); overview_->clearDifferences();
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_); visual_->setSyntaxPaths(comparedLeftPath_, comparedRightPath_);
    refreshEncodingLabels(); comparisonAvailable_ = false; previewDocumentsLoaded_ = true; visual_->syncLineEndings(edit_->leftSnapshot(), edit_->rightSnapshot());
    statusLabel_->setText(text("单侧内容预览：%1（另一侧为空）").arg(QFileInfo(path).fileName())); setRunning(false);
}
void TextCompareDialog::enterClipboardMode()
{
    if (isComparisonRunning()) return;
    const QString clip = QApplication::clipboard() ? QApplication::clipboard()->text() : QString();
    if (!clip.isEmpty() && setBufferText(false, clip, true)) { rightPreview_->setFocus(); return; }
    if (!edit_->inlineEditing()) {
        edit_->clearManualAlignmentState(); syncAlign(); inlineRecompareTimer_->stop(); edit_->setApplyingInlineDocument(true);
        edit_->leftSnapshot() = {}; edit_->rightSnapshot() = {}; edit_->leftSnapshot().lineEnding = "\n"; edit_->rightSnapshot().lineEnding = "\n";
        comparedLeftPath_.clear(); comparedRightPath_.clear(); setPathText(leftEdit_, {}); setPathText(rightEdit_, {});
        leftPreview_->clear(); rightPreview_->clear(); leftPreview_->document()->setModified(false); rightPreview_->document()->setModified(false);
        edit_->enterInlineBuffers(this, editButton_, startButton_); alignController_->setActive(true); alignController_->syncLinearFromEditors(true);
        edit_->setApplyingInlineDocument(false);
    }
    setProperty("textClipboardMode", true); applyPreviewFilter(0); setInlineDirty(); setRunning(false); leftPreview_->setFocus();
}
bool TextCompareDialog::pasteClipboard(bool rightSide)
{
    const QString clip = QApplication::clipboard() ? QApplication::clipboard()->text() : QString();
    if (clip.isEmpty()) { statusLabel_->setText(text("剪贴板中没有可比较的文本内容。")); return false; }
    return setBufferText(rightSide, clip, true);
}
void TextCompareDialog::compareClipboard()
{
    if (isComparisonRunning()) return;
    const bool le = pathText(leftEdit_).trimmed().isEmpty() && alignController_->realText(false).isEmpty();
    const bool re = pathText(rightEdit_).trimmed().isEmpty() && alignController_->realText(true).isEmpty();
    pasteClipboard(le ? false : (re ? true : (edit_->focusedPreview() == rightPreview_)));
}
bool TextCompareDialog::setBufferText(bool rightSide, const QString& content, bool fromClipboard)
{
    if (isComparisonRunning()) return false;
    const quint64 nb = static_cast<quint64>(content.toUtf8().size());
    const QString op = rightSide ? pathText(leftEdit_).trimmed() : pathText(rightEdit_).trimmed();
    quint64 ob = edit_->inlineEditing() ? static_cast<quint64>(alignController_->realText(!rightSide).toUtf8().size()) : (op.isEmpty() ? 0 : static_cast<quint64>(QFileInfo(op).size()));
    if (nb + ob > textsessioncodec::kMaximumPreviewBytes) { statusLabel_->setText(text("剪贴板文本与另一侧内容合计超过 64 MiB 内存上限。")); return false; }
    textedit::TextDocumentSnapshot otherLoaded; bool loadDisk = !edit_->inlineEditing() && !op.isEmpty();
    if (loadDisk) { QString err; if (!textedit::loadTextDocument(op, textsessioncodec::kMaximumPreviewBytes, &otherLoaded, &err)) { statusLabel_->setText(err); return false; } }
    edit_->clearManualAlignmentState(); syncAlign(); inlineRecompareTimer_->stop(); alignController_->cancelAsyncRecompare();
    const QString preservedReal = edit_->inlineEditing() ? alignController_->realText(!rightSide) : QString();
    const bool preservedMod = edit_->inlineEditing() && (rightSide ? leftPreview_ : rightPreview_)->document()->isModified();
    edit_->setApplyingInlineDocument(true);
    if (!edit_->inlineEditing()) {
        if (loadDisk) { (rightSide ? edit_->leftSnapshot() : edit_->rightSnapshot()) = otherLoaded; (rightSide ? comparedLeftPath_ : comparedRightPath_) = op; (rightSide ? leftPreview_ : rightPreview_)->setPlainText(otherLoaded.text); (rightSide ? leftPreview_ : rightPreview_)->document()->setModified(false); }
        else { (rightSide ? edit_->leftSnapshot() : edit_->rightSnapshot()) = {}; (rightSide ? edit_->leftSnapshot() : edit_->rightSnapshot()).lineEnding = "\n"; (rightSide ? comparedLeftPath_ : comparedRightPath_).clear(); (rightSide ? leftPreview_ : rightPreview_)->clear(); (rightSide ? leftPreview_ : rightPreview_)->document()->setModified(false); }
        edit_->enterInlineBuffers(this, editButton_, startButton_);
    } else { (rightSide ? leftPreview_ : rightPreview_)->setPlainText(preservedReal); (rightSide ? leftPreview_ : rightPreview_)->document()->setModified(preservedMod); }
    textedit::TextDocumentSnapshot snap; snap.text = content; snap.lineEnding = "\n"; snap.size = static_cast<qint64>(nb); snap.encoding = textcodec::Encoding::Utf8;
    (rightSide ? edit_->rightSnapshot() : edit_->leftSnapshot()) = snap; (rightSide ? comparedRightPath_ : comparedLeftPath_).clear();
    setPathText(rightSide ? rightEdit_ : leftEdit_, {}); (rightSide ? rightPreview_ : leftPreview_)->setPlainText(content); (rightSide ? rightPreview_ : leftPreview_)->document()->setModified(false);
    (rightSide ? rightMetadataLabel_ : leftMetadataLabel_)->setText(textsessioncodec::bufferMetaText(content, fromClipboard));
    alignController_->setActive(true); alignController_->syncLinearFromEditors(true); edit_->setApplyingInlineDocument(false);
    setProperty("textClipboardMode", true); previewFilter_ = 0; setInlineDirty(); setRunning(false);
    runInlineRecompare(true, !preservedMod, false); return true;
}
bool TextCompareDialog::saveInlineTo(bool rightSide, const QString& path)
{
    QString st; if (!edit_->saveInlineTo(rightSide, path, &st)) { statusLabel_->setText(st); return false; }
    (rightSide ? comparedRightPath_ : comparedLeftPath_) = path; setPathText(rightSide ? rightEdit_ : leftEdit_, path);
    textsessioncodec::rememberPath(rightSide ? rightEdit_ : leftEdit_, path, rightSide ? QStringLiteral("text/rightPathHistory") : QStringLiteral("text/leftPathHistory"));
    refreshEncodingLabels(); setInlineDirty(); statusLabel_->setText(st); return true;
}
void TextCompareDialog::saveInlineSideWithUi(bool rightSide)
{
    QString t, st; if (edit_->saveInlineSide(this, rightSide, &t, &st)) { if (!t.isEmpty()) { (rightSide ? comparedRightPath_ : comparedLeftPath_) = t; setPathText(rightSide ? rightEdit_ : leftEdit_, t); textsessioncodec::rememberPath(rightSide ? rightEdit_ : leftEdit_, t, rightSide ? QStringLiteral("text/rightPathHistory") : QStringLiteral("text/leftPathHistory")); } refreshEncodingLabels(); setInlineDirty(); } statusLabel_->setText(st);
}
void TextCompareDialog::saveInlineWithFormat(bool rightSide)
{
    if (!edit_->inlineEditing()) { openEditor(); if (!edit_->inlineEditing()) return; }
    QString t, st; if (edit_->saveInlineWithFormatDialog(this, rightSide, &t, &st)) { (rightSide ? comparedRightPath_ : comparedLeftPath_) = t; setPathText(rightSide ? rightEdit_ : leftEdit_, t); textsessioncodec::rememberPath(rightSide ? rightEdit_ : leftEdit_, t, rightSide ? QStringLiteral("text/rightPathHistory") : QStringLiteral("text/leftPathHistory")); refreshEncodingLabels(); setInlineDirty(); } if (!st.isEmpty()) statusLabel_->setText(st);
}
bool TextCompareDialog::saveDirty()
{
    if (!hasUnsavedChanges()) return true;
    bool ok = true;
    if (edit_->inlineEditing()) { if (leftPreview_->document()->isModified()) { QString t, s; ok = edit_->saveInlineSide(this, false, &t, &s) && ok; } if (rightPreview_->document()->isModified()) { QString t, s; ok = edit_->saveInlineSide(this, true, &t, &s) && ok; } }
    if (structured_->hasDirtySide(false)) ok = saveStructuredTreeSide(false) && ok;
    if (structured_->hasDirtySide(true)) ok = saveStructuredTreeSide(true) && ok;
    setInlineDirty(); return ok && !hasUnsavedChanges();
}
void TextCompareDialog::setInlineDirty()
{
    if (!edit_->inlineEditing()) { leftSaveButton_->setEnabled(false); rightSaveButton_->setEnabled(false); return; }
    const bool lm = leftPreview_->document()->isModified(), rm = rightPreview_->document()->isModified();
    const bool lc = edit_->leftSnapshot().path.isEmpty() && !alignController_->realText(false).isEmpty();
    const bool rc = edit_->rightSnapshot().path.isEmpty() && !alignController_->realText(true).isEmpty();
    const bool was = property("textInlineUnsaved").toBool(), dirty = lm || rm;
    leftSaveButton_->setEnabled(!isComparisonRunning() && (lm || lc)); rightSaveButton_->setEnabled(!isComparisonRunning() && (rm || rc));
    setProperty("textInlineUnsaved", dirty); if (was != dirty) emit inlineDirtyChanged(dirty);
    editModeLabel_->setText((lm && rm) ? text("编辑 · 左右未保存") : (lm ? text("编辑 · 左未保存") : (rm ? text("编辑 · 右未保存") : (edit_->leftSnapshot().path.isEmpty() || edit_->rightSnapshot().path.isEmpty() ? text("编辑 · 剪贴板") : text("实时编辑")))));
}
void TextCompareDialog::invalidateInlineDifferences()
{
    edit_->setInlineRecomparePending(false); visual_->invalidateInlineDiffCache(); model_->setRows({}); differenceBlockA_.clear(); differenceBlockB_.clear();
    differencesFound_ = 0; maxDifferencesReached_ = false; comparisonAvailable_ = false; currentDifference_ = -1;
    overview_->clearDifferences(); gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_); showDifferencePreview(-1);
    comparisonStateLabel_->setText(text("待重比")); updateCopyActions(); setRunning(false);
}
void TextCompareDialog::scheduleInlineRecompare()
{
    if (!edit_->inlineEditing() || edit_->applyingInlineDocument() || alignController_->isSuppressingTracking()) return;
    inlineRecompareTimer_->stop(); alignController_->cancelAsyncRecompare(); setInlineDirty();
    if (leftPreview_->document()->characterCount() + rightPreview_->document()->characterCount() > textsessioncodec::kAutoRecompareMax) {
        invalidateInlineDifferences(); statusLabel_->setText(text("当前编辑内容较大，已暂停自动重比较；按 F5 可手动重比较。")); return;
    }
    setInlineNavigationPending(true); statusLabel_->setText(text("文本已修改，旧差异导航已失效；正在动态重新比较…")); inlineRecompareTimer_->start();
}
void TextCompareDialog::runInlineRecompare(bool forceRebuildDocs, bool resetUndo, bool preserveCursor)
{
    if (!edit_->inlineEditing()) return; inlineRecompareTimer_->stop(); alignController_->cancelAsyncRecompare();
    comparedOptions_ = currentOptions();
    const QString rl = alignController_->realText(false), rr = alignController_->realText(true);
    if (edit_->leftSnapshot().path.isEmpty()) leftMetadataLabel_->setText(textsessioncodec::bufferMetaText(rl, true));
    if (edit_->rightSnapshot().path.isEmpty()) rightMetadataLabel_->setText(textsessioncodec::bufferMetaText(rr, true));
    textcompare::IncrementalUpdateResult inc;
    if (!forceRebuildDocs && alignController_->tryIncrementalRecompare(rl, rr, comparedOptions_, &inc)) {
        const bool keepCache = !comparedOptions_.detectMovedBlocks;
        if (keepCache) visual_->invalidateInlineDiffRange(inc.affectedDiffStart, inc.affectedDiffOldEnd, inc.affectedDiffNewEnd);
        applyInlineCompareResult(inc.result, false, false, preserveCursor, keepCache); return;
    }
    if (rl.size() + rr.size() > 256 * 1024 && !forceRebuildDocs) {
        alignController_->requestAsyncRecompare(rl, rr, comparedOptions_, [this, rl, rr, preserveCursor](const textcompare::TextCompareResult& res) {
            if (!edit_->inlineEditing()) return;
            alignController_->syncIncrementalBaseline(rl, rr, comparedOptions_, res);
            applyInlineCompareResult(res, false, false, preserveCursor);
        });
        return;
    }
    const auto fullRes = textcompare::compareTextContents(rl, rr, comparedOptions_);
    alignController_->syncIncrementalBaseline(rl, rr, comparedOptions_, fullRes);
    applyInlineCompareResult(fullRes, forceRebuildDocs, resetUndo, preserveCursor);
}
void TextCompareDialog::applyInlineCompareResult(const textcompare::TextCompareResult& result, bool forceRebuildDocs, bool resetUndo, bool preserveCursor, bool keepInlineCache)
{
    if (!result.ok) { invalidateInlineDifferences(); statusLabel_->setText(text("动态重比较失败：") + result.error); return; }
    edit_->setInlineRecomparePending(false); if (!keepInlineCache) visual_->invalidateInlineDiffCache();
    const bool allowPh = !result.maxDifferencesReached && (!alignController_->realText(false).isEmpty() || !edit_->leftSnapshot().path.isEmpty()) && (!alignController_->realText(true).isEmpty() || !edit_->rightSnapshot().path.isEmpty());
    const bool pl = leftPreview_->viewport()->updatesEnabled(), pr = rightPreview_->viewport()->updatesEnabled();
    leftPreview_->viewport()->setUpdatesEnabled(false); rightPreview_->viewport()->setUpdatesEnabled(false);
    const auto g = qScopeGuard([this, pl, pr]() { leftPreview_->viewport()->setUpdatesEnabled(pl); rightPreview_->viewport()->setUpdatesEnabled(pr); leftPreview_->viewport()->update(); rightPreview_->viewport()->update(); });
    edit_->setApplyingInlineDocument(true);
    const auto aligned = alignController_->applyCompareResult(result, allowPh, forceRebuildDocs, resetUndo);
    edit_->setApplyingInlineDocument(false);
    differencesFound_ = result.progress.differencesFound; maxDifferencesReached_ = result.maxDifferencesReached;
    comparisonAvailable_ = true; previewDocumentsLoaded_ = true; currentDifference_ = -1;
    model_->setRows(result.differences); differenceBlockA_ = aligned.diffBlocksA; differenceBlockB_ = aligned.diffBlocksB;
    updateInlineOverview(); gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    applyPreviewFilter(previewFilter_); visual_->syncLineEndings(edit_->leftSnapshot(), edit_->rightSnapshot());
    int targetRow = differences_.isEmpty() ? -1 : 0;
    if (preserveCursor && !differences_.isEmpty()) {
        TextPreviewEdit* f = edit_->focusedPreview(); const int cb = f ? f->textCursor().blockNumber() : 0;
        const auto& bs = (f == rightPreview_) ? differenceBlockB_ : differenceBlockA_; int bd = INT_MAX;
        for (int i = 0; i < bs.size(); ++i) if (qAbs(bs.at(i) - cb) < bd) { bd = qAbs(bs.at(i) - cb); targetRow = i; }
    }
    showDifferencePreview(targetRow, !preserveCursor); scheduleWrapHeightSync(); progressBar_->setValue(1000);
    visual_->updateInlineStatus(statusIconLabel_, statusLabel_, comparisonStateLabel_, loadTimeLabel_, result.equal, result.progress.differencesFound, result.differences);
    setInlineDirty(); setRunning(false);
}
void TextCompareDialog::updateInlineOverview() { visual_->updateOverviewFromDifferences(differences_, differenceBlockA_, differenceBlockB_, true, comparedLeftPath_, comparedRightPath_); }
void TextCompareDialog::attachAutoLiveEdit(bool equal)
{
    textcompare::TextCompareResult res; res.ok = true; res.equal = equal; res.maxDifferencesReached = maxDifferencesReached_; res.differences = differences_; res.progress.differencesFound = differencesFound_;
    edit_->setApplyingInlineDocument(true); leftPreview_->setPlainText(edit_->leftSnapshot().text); rightPreview_->setPlainText(edit_->rightSnapshot().text);
    edit_->enterInlineBuffers(this, editButton_, startButton_); alignController_->reset(); alignController_->setActive(true); alignController_->syncLinearFromEditors(true);
    const auto al = alignController_->applyCompareResult(res, true, true, true); differenceBlockA_ = al.diffBlocksA; differenceBlockB_ = al.diffBlocksB;
    alignController_->syncIncrementalBaseline(alignController_->realText(false), alignController_->realText(true), comparedOptions_, res);
    leftPreview_->document()->setModified(false); rightPreview_->document()->setModified(false); edit_->setApplyingInlineDocument(false); setInlineDirty();
}
void TextCompareDialog::applyCurrentSectionCopy(bool l2r)
{
    if (isComparisonRunning() || edit_->inlineRecomparePending() || currentDifference_ < 0 || currentDifference_ >= differences_.size()) return;
    if (!edit_->inlineEditing() && !loadInlineDocumentsWithUi()) return;
    applyHunkInline(qBound(0, currentDifference_, differences_.size() - 1), l2r);
}
void TextCompareDialog::applyHunkInline(int row, bool l2r)
{
    if (isComparisonRunning() || edit_->inlineRecomparePending() || maxDifferencesReached_ || !previewDocumentsLoaded_ || row < 0 || row >= differences_.size()) return;
    if (!edit_->inlineEditing()) { openEditor(); if (!edit_->inlineEditing() || differences_.isEmpty()) return; row = qBound(0, row, differences_.size() - 1); }
    currentDifference_ = row; const auto sec = currentDifferenceSection();
    if (sec.first >= 0 && sec.second > 0 && alignController_->adoptHunk(sec.first, sec.first + sec.second - 1, differences_, differenceBlockA_, differenceBlockB_, l2r)) {
        setInlineDirty(); runInlineRecompare(false, false, true);
        statusLabel_->setText(l2r ? text("已就地采纳差异段到右侧（Ctrl+Z 撤销，Ctrl+S 保存）。") : text("已就地采纳差异段到左侧（Ctrl+Z 撤销，Ctrl+S 保存）。"));
    }
}
void TextCompareDialog::copySelectedLinesInline(bool l2r)
{
    if (isComparisonRunning() || !previewDocumentsLoaded_) return;
    TextPreviewEdit* src = l2r ? leftPreview_ : rightPreview_; const QTextCursor s = src->textCursor(); const int a = s.anchor(), p = s.position();
    if (!edit_->inlineEditing()) { openEditor(); if (!edit_->inlineEditing()) return; QTextCursor r(src->document()); const int mp = (std::max)(0, src->document()->characterCount() - 1); r.setPosition(qBound(0, a, mp)); r.setPosition(qBound(0, p, mp), QTextCursor::KeepAnchor); src->setTextCursor(r); }
    const int n = alignController_->copySelectedLines(l2r);
    if (n >= 0) { setInlineDirty(); runInlineRecompare(false, false, true); statusLabel_->setText(l2r ? text("已复制所选 %1 行到右侧。").arg(n) : text("已复制所选 %1 行到左侧。").arg(n)); }
}
void TextCompareDialog::copyCurrentInlineSegment(bool l2r)
{
    if (!edit_->inlineEditing() || !previewDocumentsLoaded_ || isComparisonRunning() || currentDifference_ < 0 || currentDifference_ >= differences_.size()) return;
    QString st; if (edit_->copyCurrentInlineSegment(differences_.at(currentDifference_), differenceBlockA_.value(currentDifference_, -1), differenceBlockB_.value(currentDifference_, -1), visual_->currentInlineIndex(), comparedOptions_, l2r, &st)) statusLabel_->setText(st);
}
void TextCompareDialog::editCurrentDetailLine(bool rightSide)
{
    if (!edit_->inlineEditing() || !previewDocumentsLoaded_ || isComparisonRunning() || currentDifference_ < 0 || currentDifference_ >= differences_.size()) return;
    QString st; if (edit_->editDetailLineDialog(this, differences_.at(currentDifference_), differenceBlockA_.value(currentDifference_, -1), differenceBlockB_.value(currentDifference_, -1), rightSide, &st)) statusLabel_->setText(st);
}
void TextCompareDialog::stepInlineDifference(int delta)
{
    const int tot = visual_->inlineSegmentCount(); if (tot <= 0 || currentDifference_ < 0 || currentDifference_ >= differences_.size()) return;
    const int cur = visual_->currentInlineIndex(); visual_->setCurrentInlineIndex(cur < 0 ? 0 : (cur + delta + tot) % tot);
    setLineDetails(currentDifference_); applyDifferenceHighlights(currentDifference_);
    visual_->focusCurrentInlineSegment(currentDifference_, differences_, differenceBlockA_, differenceBlockB_, previewDocumentsLoaded_, edit_->inlineEditing(), isComparisonRunning(), taskRunner_->largeWindowTargetBlockA(), taskRunner_->largeWindowTargetBlockB());
}
void TextCompareDialog::setTextBookmarks(const QVector<QPair<int, quint64>>& bms) { if (edit_->setTextBookmarks(bms)) { syncBookmarks(); emit textBookmarksChanged(); emit sessionStateChanged(); } }
void TextCompareDialog::stepBookmark(int delta) { const int n = edit_->stepBookmarkNumber(delta, previewDocumentsLoaded_); if (n >= 0 && !isComparisonRunning()) goToBookmark(n); else statusLabel_->setText(text("当前没有已设置的文本书签。")); }
void TextCompareDialog::goToBookmark(int number)
{
    if (!edit_->bookmarkMap().contains(number)) { statusLabel_->setText(text("文本书签 %1 不存在。").arg(number)); return; }
    if (previewFilter_ != 0) applyPreviewFilter(0);
    const quint64 line = edit_->bookmarkMap().value(number);
    TextPreviewEdit* pri = edit_->focusedPreview(); TextPreviewEdit* peer = (pri == leftPreview_) ? rightPreview_ : leftPreview_;
    int tb = pri->blockForSourceLine(line); if (tb < 0) tb = peer->blockForSourceLine(line);
    if (tb < 0) { statusLabel_->setText(text("文本书签 %1 的第 %2 行已超出当前文本范围。").arg(number).arg(line)); return; }
    for (TextPreviewEdit* p : {pri, peer}) { p->setTextCursor(QTextCursor(p->document()->findBlockByNumber(qBound(0, tb, qMax(0, p->document()->blockCount() - 1))))); p->centerCursor(); }
    statusLabel_->setText(text("文本书签 %1：第 %2 行。").arg(number).arg(line)); syncBookmarks();
}
void TextCompareDialog::clearTextBookmarks(bool showStatus) { if (edit_->clearBookmarks()) { syncBookmarks(); if (showStatus) statusLabel_->setText(text("已清空全部文本书签。")); emit textBookmarksChanged(); emit sessionStateChanged(); } }
void TextCompareDialog::syncBookmarks()
{
    const bool idle = !isComparisonRunning(), canT = idle && edit_->currentBookmarkLine(previewDocumentsLoaded_) != 0;
    for (QAction* a : std::as_const(acts_.toggleBookmarks)) a->setEnabled(canT);
    for (int i = 0; i < acts_.goToBookmarks.size(); ++i) acts_.goToBookmarks.at(i)->setEnabled(idle && edit_->bookmarkMap().contains(i));
    const bool any = idle && !edit_->bookmarkMap().isEmpty();
    acts_.clearBookmarks->setEnabled(any); if (acts_.nextBookmark) acts_.nextBookmark->setEnabled(any); if (acts_.prevBookmark) acts_.prevBookmark->setEnabled(any);
}
void TextCompareDialog::setManualAlignments(const QVector<TextManualAlignment>& aligns) { edit_->setManualAlignments(aligns); if (previewDocumentsLoaded_) { buildAlignPreview(); applyDifferenceHighlights(currentDifference_, false); } syncAlign(); emit sessionStateChanged(); }
void TextCompareDialog::syncAlign()
{
    const bool av = !isComparisonRunning() && comparisonAvailable_ && previewDocumentsLoaded_;
    acts_.alignWith->setEnabled(av); acts_.isolateLines->setEnabled(av); acts_.undoManualAlign->setEnabled(av && edit_->canUndoManualAlignment()); acts_.redoManualAlign->setEnabled(av && edit_->canRedoManualAlignment()); acts_.clearManualAligns->setEnabled(av && edit_->manualAlignmentCount() > 0);
    setProperty("textManualAlignmentCount", edit_->manualAlignmentCount()); setProperty("textManualAlignmentPending", edit_->manualAlignmentPending());
}
void TextCompareDialog::buildAlignPreview()
{
    inlineRecompareTimer_->stop(); alignController_->cancelAsyncRecompare(); const QString keptStatus = statusLabel_->text(); comparedOptions_ = currentOptions();
    if (edit_->inlineEditing()) applyInlineCompareResult(textcompare::compareTextContents(alignController_->realText(false), alignController_->realText(true), comparedOptions_), true, false, false);
    else {
        QString lt = edit_->leftSnapshot().text, rt = edit_->rightSnapshot().text; textcompare::TextCompareOptions eff = comparedOptions_;
        if (eff.structuredFormat != textcompare::StructuredFormat::None) { structured_->preprocessPair(comparedLeftPath_, comparedRightPath_, eff.structuredFormat, &lt, &rt); eff.structuredFormat = textcompare::StructuredFormat::None; }
        if (const auto res = textcompare::compareTextContents(lt, rt, eff); res.ok) { differencesFound_ = res.progress.differencesFound; maxDifferencesReached_ = res.maxDifferencesReached; model_->setRows(res.differences); }
        previewDocumentsLoaded_ = loadPreviewDocuments(); if (previewDocumentsLoaded_) updateInlineOverview();
        gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_); applyPreviewFilter(0); showDifferencePreview(differences_.isEmpty() ? -1 : 0);
    }
    if (!keptStatus.isEmpty()) statusLabel_->setText(keptStatus); edit_->markAlign(); syncAlign();
}
void TextCompareDialog::toggleStructuredTreeMode(bool enabled)
{
    if (!enabled && !structured_->beginExitTreeMode(this, structuredTreeToggle_, acts_.structuredTreeToggle, [this](bool rs) { return saveStructuredTreeSide(rs); }, [this]() { emit inlineDirtyChanged(hasUnsavedChanges()); })) return;
    bool shouldRecompare = false;
    if (!structured_->setTreeMode(enabled, structuredTreeToggle_, acts_.structuredTreeToggle, &shouldRecompare)) return;
    if (enabled) reloadStructuredTree(); else if (shouldRecompare && comparisonAvailable_ && !isComparisonRunning()) recompare();
}
bool TextCompareDialog::reloadStructuredTree()
{
    const QString lp = !comparedLeftPath_.isEmpty() ? comparedLeftPath_ : inputPath(false), rp = !comparedRightPath_.isEmpty() ? comparedRightPath_ : inputPath(true);
    QString lr, rr;
    if (edit_->inlineEditing()) { lr = alignController_->realText(false); rr = alignController_->realText(true); }
    else if (!edit_->leftSnapshot().text.isEmpty() && edit_->leftSnapshot().path == lp && edit_->rightSnapshot().path == rp) { lr = edit_->leftSnapshot().text; rr = edit_->rightSnapshot().text; }
    else if (!lp.isEmpty() && !rp.isEmpty()) { QString err; if (!textedit::loadTextDocument(lp, textsessioncodec::kMaximumPreviewBytes, &edit_->leftSnapshot(), &err, edit_->encodingOverride(false)) || !textedit::loadTextDocument(rp, textsessioncodec::kMaximumPreviewBytes, &edit_->rightSnapshot(), &err, edit_->encodingOverride(true))) { statusLabel_->setText(text("无法加载结构化树视图：") + err); return false; } lr = edit_->leftSnapshot().text; rr = edit_->rightSnapshot().text; }
    QString st; const bool ok = structured_->reloadTree(this, lr, rr, static_cast<textcompare::StructuredFormat>(structuredFormatCombo_->currentData().toInt()), lp, rp, &st);
    if (ok && !st.isEmpty()) statusLabel_->setText(st); return ok;
}
bool TextCompareDialog::saveStructuredTreeSide(bool rightSide)
{
    QString p = inputPath(rightSide), st; QString& cp = rightSide ? comparedRightPath_ : comparedLeftPath_;
    const bool ok = structured_->saveTreeSide(this, rightSide, rightSide ? &edit_->rightSnapshot() : &edit_->leftSnapshot(), &p, &cp, &st);
    if (ok) { setInputPath(rightSide, p); (rightSide ? rightPreview_ : leftPreview_)->document()->setModified(false); refreshEncodingLabels(); emit inlineDirtyChanged(hasUnsavedChanges()); }
    if (!st.isEmpty()) statusLabel_->setText(st); return ok;
}
bool TextCompareDialog::exportNormalizedFiles(const QString& l, const QString& r, QString* e) const { return structured_->exportNormalizedFiles(l, r, e); }
void TextCompareDialog::promptExportNormalized() { QString st; structured_->promptExportNormalized(this, comparedLeftPath_, &st); if (!st.isEmpty()) statusLabel_->setText(st); }
bool TextCompareDialog::exportUnifiedPatchTo(const QString& pp, int ctx, QString* e) const { return edit_->exportUnifiedPatchTo(pp, inputPath(false), inputPath(true), ctx, e); }
bool TextCompareDialog::applyUnifiedPatchFromText(const QString& pt, bool tr, bool rev, QString* e)
{
    if (isComparisonRunning()) { if (e) *e = text("当前正在比较中。"); return false; }
    QString st; if (!edit_->applyUnifiedPatchFromText(pt, inputPath(tr), tr, rev, &st, e)) return false;
    statusLabel_->setText(st); if (canRecompare()) recompare(); return true;
}
void TextCompareDialog::exportReport() { if (!comparisonAvailable_) return; QString p; if (textsessioncodec::exportComparisonReport(this, comparedLeftPath_, comparedRightPath_, comparedOptions_, differencesFound_, maxDifferencesReached_, differences_, &p)) statusLabel_->setText(text("文本比较报告已导出：") + p); }
bool TextCompareDialog::exportPdfReport(const QString& p, QString* e) const { if (!canPrint()) { if (e) *e = text("当前没有可导出的文本比较结果。"); return false; } return textsessioncodec::exportPdfReport(p, comparedLeftPath_, comparedRightPath_, comparedOptions_, differencesFound_, maxDifferencesReached_, differences_, e); }
void TextCompareDialog::printPreview() { if (canPrint()) textsessioncodec::printPreviewReport(this, comparedLeftPath_, comparedRightPath_, comparedOptions_, differencesFound_, maxDifferencesReached_, differences_); }
void TextCompareDialog::promptExportPdf() { QString p; if (canPrint() && textsessioncodec::promptExportPdfReport(this, comparedLeftPath_, comparedRightPath_, comparedOptions_, differencesFound_, maxDifferencesReached_, differences_, &p)) statusLabel_->setText(text("文本比较 PDF 已保存：") + p); }
void TextCompareDialog::openSelectedOffset(int row, int col) { Q_UNUSED(col); if (row < 0 || row >= differences_.size()) return; const auto& d = differences_.at(row); emit openOffsetsRequested(comparedLeftPath_, comparedRightPath_, d.lineA != 0 ? d.offsetA : d.offsetB, d.lineB != 0 ? d.offsetB : d.offsetA); }
void TextCompareDialog::refreshEncodingLabels()
{
    const QString lp = pathText(leftEdit_).trimmed(), rp = pathText(rightEdit_).trimmed();
    leftMetadataLabel_->setText(textsessioncodec::fileMetadataText(lp, edit_->encodingOverride(false)));
    rightMetadataLabel_->setText(textsessioncodec::fileMetadataText(rp, edit_->encodingOverride(true)));
    encodingLabel_->setText(textsessioncodec::encodingCapsuleText(lp, rp, edit_->encodingOverride(false), edit_->encodingOverride(true)));
    visual_->setRulerFormats(textsessioncodec::rulerFormatText(lp, edit_->encodingOverride(false)),
                             textsessioncodec::rulerFormatText(rp, edit_->encodingOverride(true)));
}
void TextCompareDialog::setEncodingOverride(int mask, const QString& key)
{
    if (isComparisonRunning() || (edit_->hasInlineChanges() && !confirmDiscardInlineEdits(text("切换文本编码")))) return;
    if (mask & 1) edit_->setEncodingOverride(false, key); if (mask & 2) edit_->setEncodingOverride(true, key);
    refreshEncodingLabels(); emit sessionStateChanged();
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) { if (edit_->inlineEditing()) leaveInline(); startCompare(); }
    else if (!inputPath(false).isEmpty()) previewSingleSide(false, inputPath(false));
    else if (!inputPath(true).isEmpty()) previewSingleSide(true, inputPath(true));
}
QString TextCompareDialog::pathText(const QComboBox* combo) const { return combo ? combo->currentText() : QString(); }
void TextCompareDialog::setPathText(QComboBox* combo, const QString& path) { textsessioncodec::setPathText(combo, path); if (combo == leftEdit_) updateWindowTitle(); }
void TextCompareDialog::updateWindowTitle() { QString fn = QFileInfo(pathText(leftEdit_).trimmed()).fileName(); setWindowTitle((fn.isEmpty() ? text("未命名") : fn) + text(" - 文本比较 - Compare")); titleBar_->setTitle(windowTitle()); }
void TextCompareDialog::rememberCurrentPaths() { textsessioncodec::rememberPath(leftEdit_, pathText(leftEdit_), QStringLiteral("text/leftPathHistory")); textsessioncodec::rememberPath(rightEdit_, pathText(rightEdit_), QStringLiteral("text/rightPathHistory")); updateWindowTitle(); }
void TextCompareDialog::closeEvent(QCloseEvent* event) { if (!edit_->hasInlineChanges()) { requestCancel(); QWidget::closeEvent(event); return; } if (QMessageBox::question(this, text("放弃未保存修改"), text("文本主窗格仍有未保存修改，确定关闭吗？"), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) { requestCancel(); event->accept(); } else event->ignore(); }
void TextCompareDialog::changeEvent(QEvent* event) { QWidget::changeEvent(event); if (edit_ && visual_ && event && (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)) { const bool p = edit_->applyingInlineDocument(); edit_->setApplyingInlineDocument(true); visual_->rehighlightAll(); edit_->setApplyingInlineDocument(p); } }
void TextCompareDialog::showEvent(QShowEvent* event) { QWidget::showEvent(event); if (isWindow()) { titleBar_->updateMaximizeButton(); textsessioncodec::applyDwmCaption(this); } }
