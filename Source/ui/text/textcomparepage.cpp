#include "textcomparepage.h"
#include "externalconverterdialog.h"
#include "structuredtreepanel.h"
#include "textaligncontroller.h"
#include "textcomparetaskrunner.h"
#include "textcomparewidgets.h"
#include "texteditcontroller.h"
#include "textfindbar.h"
#include "textlexer.h"
#include "textminimapwidget.h"
#include "textpreviewedit.h"
#include "textstructuredbridge.h"
#include "textvisualhighlighter.h"
#include "textwraplayout.h"

#include "apptheme.h"
#include "diffoverviewwidget.h"
#include "emptystateoverlay.h"
#include "responsivecommandbar.h"
#include "sessionrulesdialog.h"
#include "toggleswitch.h"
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
#include <QShortcut>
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

TextComparePage::TextComparePage(const QString& leftPath,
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
      ignoreWhitespaceCheck_(new ToggleSwitch(text("忽略空白差异"), this)), ignoreLeadWsCheck_(new ToggleSwitch(text("行首空白"), this)),
      ignoreInnerWsCheck_(new ToggleSwitch(text("行中空白"), this)), ignoreTrailWsCheck_(new ToggleSwitch(text("行尾空白"), this)),
      ignoreCaseCheck_(new ToggleSwitch(text("忽略大小写"), this)), compareEolCheck_(new ToggleSwitch(text("比较换行"), this)),
      ignoreCommentsCheck_(new ToggleSwitch(text("忽略注释"), this)), orphansImportantCheck_(new ToggleSwitch(text("孤立行重要"), this)),
      detectMovedCheck_(new ToggleSwitch(text("检测移动块"), this)), closenessCheck_(new ToggleSwitch(text("接近匹配"), this)),
      neverAlignCheck_(new ToggleSwitch(text("绝不对齐差异行"), this)), stopAtMaxCheck_(new ToggleSwitch(text("达到保留上限后提前停止"), this)),
      ignoreRegexEdit_(new QLineEdit(this)), replacementRulesEdit_(new QLineEdit(this)),
      skewSpin_(new QSpinBox(this)), maxDifferencesSpin_(new QSpinBox(this)),
      titleBar_(new TextTitle(this)), advancedWidget_(new QWidget(this)),
      advancedButton_(new QToolButton(this)), structuredTreeToggle_(new QToolButton(this)),
      minimapButton_(new QToolButton(this)), homeButton_(new QToolButton(this)), sessionsButton_(new QToolButton(this)), startButton_(new QToolButton(this)),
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
        structuredTreeToggle_, minimapButton_, copyButton_, previousDifferenceButton_, nextDifferenceButton_,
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
        this, advancedWidget_, optControls, &exportNormalizedButton_, &rulePresetsButton_, &rulesDialog_);
    connect(exportNormalizedButton_, &QPushButton::clicked, this, &TextComparePage::promptExportNormalized);

    TextVisualWidgets vw;
    vw.leftPreview = leftPreview_; vw.rightPreview = rightPreview_; vw.overview = overview_; vw.gutter = gutter_;
    vw.differenceDetailLabel = differenceDetailLabel_; vw.leftLineDetailLabel = leftLineDetailLabel_; vw.rightLineDetailLabel = rightLineDetailLabel_;
    vw.leftRulerWidget = textcomparewidgets::buildRulerWidget(this, QStringLiteral("textLeftRuler"), QStringLiteral("textLeftRulerPosition"), QStringLiteral("textLeftRulerFormat"), fixedFont, &vw.leftRulerLabel, &vw.leftRulerFormatLabel);
    vw.rightRulerWidget = textcomparewidgets::buildRulerWidget(this, QStringLiteral("textRightRuler"), QStringLiteral("textRightRulerPosition"), QStringLiteral("textRightRulerFormat"), fixedFont, &vw.rightRulerLabel, &vw.rightRulerFormatLabel);
    leftMinimap_ = new TextMinimapWidget(leftPreview_, false, this);
    rightMinimap_ = new TextMinimapWidget(rightPreview_, true, this);
    QFrame* leftPane = textcomparewidgets::buildPaneFrame(this, QStringLiteral("textLeftPane"), leftPreview_, vw.leftRulerWidget, vw.leftRulerLabel, vw.leftRulerFormatLabel, false, leftMinimap_);
    QFrame* rightPane = textcomparewidgets::buildPaneFrame(this, QStringLiteral("textRightPane"), rightPreview_, vw.rightRulerWidget, vw.rightRulerLabel, vw.rightRulerFormatLabel, true, rightMinimap_);
    if (acts_.minimap) {
        connect(acts_.minimap, &QAction::toggled, this, [this](bool vis) {
            if (minimapButton_ && minimapButton_->isChecked() != vis) {
                const QSignalBlocker b(minimapButton_);
                minimapButton_->setChecked(vis);
            }
            if (leftMinimap_) leftMinimap_->setVisible(vis);
            if (rightMinimap_) rightMinimap_->setVisible(vis);
            emit sessionStateChanged();
        });
        if (minimapButton_) {
            connect(minimapButton_, &QToolButton::toggled, this, [this](bool vis) {
                if (acts_.minimap && acts_.minimap->isChecked() != vis) {
                    acts_.minimap->setChecked(vis);
                }
            });
        }
    }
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
    emptyOverlay_ = new EmptyStateOverlay(mainContent);
    emptyOverlay_->setIcon(apptheme::IconId::TextCompare);
    emptyOverlay_->setTitle(text("开始文本比较"));
    emptyOverlay_->setDescription(text("拖入两个文本或代码文件，或直接按 Ctrl+V 粘贴剪贴板文本即时对比"));
    emptyOverlay_->setAction(text("选择左侧文件"), [this]() { browseLeft(); });
    emptyOverlay_->attachTo(mainContent);
    auto* blankPasteSc = new QShortcut(QKeySequence::Paste, this);
    blankPasteSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(blankPasteSc, &QShortcut::activated, this, [this]() {
        QWidget* fw = QApplication::focusWidget();
        if (fw && (qobject_cast<QLineEdit*>(fw) || qobject_cast<QComboBox*>(fw))) return;
        if (fw && (fw == leftPreview_ || fw == rightPreview_)) {
            if (!static_cast<QPlainTextEdit*>(fw)->isReadOnly()) {
                static_cast<QPlainTextEdit*>(fw)->paste();
                return;
            }
        }
        compareClipboard();
    });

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
    auto* metadataPanel = textcomparewidgets::buildMetadataPanel(
        topArea, leftMetadataLabel_, rightMetadataLabel_, leftPath, rightPath, &metaChips_,
        [this](bool rightSide, int langCode) {
            if (!visual_) return;
            const bool prev = edit_->applyingInlineDocument();
            edit_->setApplyingInlineDocument(true);
            visual_->setSyntaxLanguageOverride(
                rightSide,
                langCode < 0 ? std::nullopt : std::optional<textlexer::Language>(static_cast<textlexer::Language>(langCode)));
            edit_->setApplyingInlineDocument(prev);
            refreshEncodingLabels();
        },
        [this](int mask, const QString& key) { setEncodingOverride(mask, key); },
        [this](bool) {
            if (compareEolCheck_) compareEolCheck_->setChecked(!compareEolCheck_->isChecked());
        });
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
    layout->addWidget(shell, 1);
    statusLabel_->setWordWrap(false);
    statusLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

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
    connect(structuredTreeToggle_, &QToolButton::toggled, this, &TextComparePage::toggleStructuredTreeMode);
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
    connect(taskRunner_, &TextCompareTaskRunner::taskStateChanged, this, &TextComparePage::taskStateChanged);
    connect(taskRunner_, &TextCompareTaskRunner::progressUpdated, this, [this](const textcompare::TextProgress& p) {
        visual_->updateTaskProgress(progressBar_, statusLabel_, loadTimeLabel_, p.bytesReadA + p.bytesReadB, p.sizeA + p.sizeB, p.differencesFound, taskRunner_->elapsedSeconds());
    });
    connect(taskRunner_, &TextCompareTaskRunner::comparisonCompleted, this, &TextComparePage::handleComparisonCompleted);
    connect(taskRunner_, &TextCompareTaskRunner::comparisonCanceled, this, [this]() { visual_->updateTaskStopped(statusIconLabel_, statusLabel_, comparisonStateLabel_, loadTimeLabel_, true, {}, taskRunner_->elapsedSeconds()); differencePositionLabel_->setText(text("已取消")); });
    connect(taskRunner_, &TextCompareTaskRunner::comparisonFailed, this, &TextComparePage::comparisonFailed);
    connect(taskRunner_, &TextCompareTaskRunner::taskFinished, this, [this]() { setRunning(false); });
    connect(taskRunner_, &TextCompareTaskRunner::largeWindowLoaded, this, &TextComparePage::handleLargeWindowLoaded);

    menuBar_->bindButtonSync(swapButton_, startButton_, cancelButton_, previousDifferenceButton_, nextDifferenceButton_);
    connect(acts_.recompare, &QAction::triggered, this, &TextComparePage::startCompare);
    connect(acts_.cancel, &QAction::triggered, this, &TextComparePage::cancelCompare);
    connect(leftButton_, &QPushButton::clicked, this, &TextComparePage::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &TextComparePage::browseRight);
    for (QComboBox* c : {leftEdit_, rightEdit_}) connect(c->lineEdit(), &QLineEdit::returnPressed, this, [this]() { if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare(); });
    connect(homeButton_, &QToolButton::clicked, this, &TextComparePage::close);
    connect(exportButton_, &QPushButton::clicked, this, &TextComparePage::exportReport);
    connect(editButton_, &QPushButton::clicked, this, &TextComparePage::openEditor);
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
    connect(advancedButton_, &QToolButton::toggled, this, [this](bool vis) {
        if (!rulesDialog_) return;
        if (vis) rulesDialog_->openRules();
        else if (rulesDialog_->isVisible()) rulesDialog_->reject();
    });
    if (rulesDialog_) {
        connect(rulesDialog_, &QDialog::finished, this, [this](int) {
            if (advancedButton_ && advancedButton_->isChecked()) {
                QSignalBlocker b(advancedButton_);
                advancedButton_->setChecked(false);
            }
        });
        rulesDialog_->setApplyHandler([this]() {
            emit sessionStateChanged();
            recompareIfReady();
        });
    }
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
        skewSpin_->setEnabled(!isComparisonRunning() && m != textcompare::AlignMode::Unaligned
                              && m != textcompare::AlignMode::Unsorted);
        detectMovedCheck_->setEnabled(!isComparisonRunning() && m != textcompare::AlignMode::Unsorted);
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
        [this]() { QString st; edit_->goToLinePrompt(this, previewDocumentsLoaded_, &st); if (!st.isEmpty()) statusLabel_->setText(st); });

    workflowux::configureExport(exportButton_, text("当前文本差异及完整比较结果"));
    workflowux::installStandardShortcuts(
        this, startButton_, cancelButton_, previousDifferenceButton_, nextDifferenceButton_,
        [this]() {
            if (edit_->manualAlignmentPending()) {
                edit_->cancelPendingManualAlignment();
                syncAlign();
                statusLabel_->setText(text("已取消手动对齐。"));
                return true;
            }
            if (findBar_->isVisible()) {
                findBar_->closeBar();
                return true;
            }
            if (advancedButton_->isChecked()) {
                advancedButton_->setChecked(false);
                return true;
            }
            return false;
        });
    workflowux::installLinkedFontZoom(this, {leftPreview_, rightPreview_, vw.detailAlignView});
    textcomparewidgets::installShellActionTags(tbBtns, acts_.recompare, acts_.swap, acts_.prevDiff, acts_.nextDiff, acts_.filter);
    leftLineDetailLabel_->setText(text("» -")); rightLineDetailLabel_->setText(text("» -"));
    setRunning(false);
    workflowux::embedShell(this);
}

TextComparePage::~TextComparePage()
{
    // Disconnect child input signals before std::unique_ptr members (edit_/visual_/structured_)
    // are destroyed and QWidget::~QWidget() clears focus (emitting QLineEdit::editingFinished).
    for (QComboBox* c : {leftEdit_, rightEdit_}) {
        if (!c) continue;
        c->disconnect(this);
        if (c->lineEdit()) c->lineEdit()->disconnect(this);
    }
    if (ignoreRegexEdit_) ignoreRegexEdit_->disconnect(this);
    if (replacementRulesEdit_) replacementRulesEdit_->disconnect(this);
    if (taskRunner_) taskRunner_->cancelAndWait();
    if (alignController_) alignController_->cancelAndWait();
}

const texttask::TextTaskRequest& TextComparePage::activeTaskRequest() const { return taskRunner_->activeTaskRequest(); }
comparetask::TaskState TextComparePage::taskState() const { return taskRunner_->taskState(); }
bool TextComparePage::isComparisonRunning() const { return taskRunner_->isRunning(); }
bool TextComparePage::canRecompare() const { return acts_.recompare && acts_.recompare->isEnabled(); }
int TextComparePage::manualAlignmentCount() const { return edit_->manualAlignmentCount(); }
QVector<TextManualAlignment> TextComparePage::manualAlignments() const { return edit_->manualAlignments(); }
QVector<QPair<int, quint64>> TextComparePage::textBookmarks() const { return edit_->textBookmarks(); }
int TextComparePage::currentInlineSegmentIndex() const { return visual_->currentInlineIndex(); }
int TextComparePage::inlineSegmentCount() const { return visual_->inlineSegmentCount(); }
QString TextComparePage::inputPath(bool rightSide) const { return (rightSide ? rightEdit_ : leftEdit_)->currentText().trimmed(); }
void TextComparePage::setInputPath(bool rightSide, const QString& path) { (rightSide ? rightEdit_ : leftEdit_)->setCurrentText(path); }
void TextComparePage::setSession(const QString& sessionId) { taskRunner_->setSessionId(sessionId); }
void TextComparePage::setInputOrigin(bool rightSide, texttask::TextInputOrigin origin) { (rightSide ? rightInputOrigin_ : leftInputOrigin_) = origin; emit sessionStateChanged(); }
void TextComparePage::setSessionOrigin(texttask::TextSessionOrigin origin) { sessionOrigin_ = origin; emit sessionStateChanged(); }
void TextComparePage::setDropStatus(const QString& msg) { statusLabel_->setText(msg); statusLabel_->setToolTip(msg); statusLabel_->setAccessibleDescription(msg); }
bool TextComparePage::hasUnsavedChanges() const { return edit_->hasInlineChanges() || structured_->hasDirtySide(); }
bool TextComparePage::saveUnsavedChanges() { return saveDirty(); }
QString TextComparePage::workflowId() const { return workflowid::id(workflowid::kText); }
bool TextComparePage::isBusy() const { return isComparisonRunning(); }
void TextComparePage::setWorkflowSessionId(const QString& sessionId) { setSession(sessionId); }
void TextComparePage::onRestoredFromPersistence(bool isWorkspace) { setSessionOrigin(isWorkspace ? texttask::TextSessionOrigin::WorkspaceRestore : texttask::TextSessionOrigin::SavedSession); }
bool TextComparePage::triggerRecompare() { recompare(); return true; }
bool TextComparePage::supportsPrint() const { return true; }
void TextComparePage::printWorkflowPreview() { printPreview(); }
void TextComparePage::promptWorkflowExportPdf() { promptExportPdf(); }
bool TextComparePage::openWorkflowPair(const QString& leftPath, const QString& rightPath, bool autoStart) { Q_UNUSED(autoStart); openPair(leftPath, rightPath); return true; }
bool TextComparePage::previewWorkflowSingleSide(bool rightSide, const QString& path) { previewSingleSide(rightSide, path); return true; }
bool TextComparePage::enterWorkflowClipboardMode() { enterClipboardMode(); return true; }
bool TextComparePage::canPrint() const { return !isComparisonRunning() && comparisonAvailable_; }
void TextComparePage::recompare() { if (canRecompare()) acts_.recompare->trigger(); }
void TextComparePage::cancelCompare() { requestCancel(); }
void TextComparePage::refreshViewportHighlights() { if (previewDocumentsLoaded_ && !differences_.isEmpty() && !edit_->applyingInlineDocument()) applyDifferenceHighlights(currentDifference_, false); if (acts_.wordWrap && acts_.wordWrap->isChecked()) scheduleWrapHeightSync(); }
void TextComparePage::scheduleWrapHeightSync() { if (!wrapSyncTimer_) return; if (!acts_.wordWrap || !acts_.wordWrap->isChecked()) { wrapSyncTimer_->stop(); visual_->syncSoftWrapHeights(); } else wrapSyncTimer_->start(16); }

void TextComparePage::requestCancel()
{
    if (alignController_) alignController_->cancelAsyncRecompare();
    taskRunner_->requestCancel();
    if (isComparisonRunning()) { acts_.cancel->setEnabled(false); statusLabel_->setText(text("正在取消文本比较...")); }
}

textcompare::TextCompareOptions TextComparePage::currentOptions() const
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

texttask::TextSessionState TextComparePage::sessionState() const
{
    texttask::TextSessionState s;
    s.leftPath = inputPath(false); s.rightPath = inputPath(true); s.options = currentOptions();
    s.bookmarks = textBookmarks(); s.dirty = hasUnsavedChanges(); s.generation = taskRunner_->taskGeneration();
    s.leftInputOrigin = leftInputOrigin_; s.rightInputOrigin = rightInputOrigin_; s.sessionOrigin = sessionOrigin_;
    return s;
}

QJsonObject TextComparePage::workflowSessionState() const
{
    QJsonObject obj = textsessioncodec::serializeWorkflowState(sessionState(), manualAlignments(), acts_.fileInfo != nullptr, acts_.fileInfo && acts_.fileInfo->isChecked());
    if (acts_.minimap) {
        obj.insert(QStringLiteral("textShowMinimap"), acts_.minimap->isChecked());
    }
    return obj;
}

bool TextComparePage::restoreWorkflowSessionState(const QJsonObject& state, QString* error)
{
    texttask::TextSessionState s; QVector<TextManualAlignment> aligns; bool hasInfo = false, showInfo = false;
    if (!textsessioncodec::parseWorkflowState(state, &s, &aligns, &hasInfo, &showInfo, error)) return false;
    if (!restoreSessionState(s, error)) return false;
    if (acts_.fileInfo && hasInfo) acts_.fileInfo->setChecked(showInfo);
    if (acts_.minimap && state.contains(QStringLiteral("textShowMinimap"))) {
        acts_.minimap->setChecked(state.value(QStringLiteral("textShowMinimap")).toBool(false));
    }
    if (!aligns.isEmpty()) setManualAlignments(aligns);
    return true;
}

bool TextComparePage::restoreSessionState(const texttask::TextSessionState& state, QString* error)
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

void TextComparePage::bindHostSignals(QObject* receiver, const std::function<void()>& onInputs, const std::function<void()>& onBusy, const std::function<void()>& onDirty)
{
    if (!receiver) return;
    if (onDirty) connect(this, &TextComparePage::inlineDirtyChanged, receiver, [onDirty](bool) { onDirty(); });
    if (onInputs) connect(this, &TextComparePage::sessionStateChanged, receiver, [onInputs]() { onInputs(); });
    if (onBusy) {
        connect(this, &TextComparePage::taskStateChanged, receiver, [onBusy](const QString& tid, const QString& sid, quint64 g, comparetask::TaskState) { if (!tid.isEmpty() && !sid.isEmpty() && g != 0) onBusy(); });
        connect(this, &TextComparePage::recompareAvailabilityChanged, receiver, [onBusy]() { onBusy(); });
    }
}

void TextComparePage::bindDocumentSavedSignal(QObject* receiver, const std::function<void()>& onSaved)
{
    if (!receiver || !onSaved) return;
    connect(this, &TextComparePage::documentSaved, receiver, [onSaved]() { onSaved(); });
}

void TextComparePage::applyPreferences() { workflowux::refreshPagePreferences(this); structured_->applyThemePalette(); visual_->rehighlightAll(); if (previewDocumentsLoaded_) applyDifferenceHighlights(currentDifference_); if (overview_) overview_->update(); if (gutter_) gutter_->update(); }
bool TextComparePage::rejectBusyDrop() { if (!isComparisonRunning()) return false; setDropStatus(text("文本比较正在运行，暂不能替换输入；请等待当前比较结束。")); return true; }
bool TextComparePage::handleDropPaths(const QStringList& paths, QWidget* target, const QPointF& position, std::optional<bool> forcedSide)
{
    if (rejectBusyDrop() || paths.isEmpty()) return true;
    if (forcedSide.has_value()) { if (QFileInfo(paths.constFirst()).isDir()) return false; setInputPath(*forcedSide, paths.constFirst()); if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare(); return true; }
    dropFiles(paths, target, position); return true;
}
void TextComparePage::dropFiles(const QStringList& paths, QWidget* target, const QPointF& position)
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

void TextComparePage::startCompare()
{
    if (isComparisonRunning()) return;
    leftPreview_->setEmptySide(false); rightPreview_->setEmptySide(false);
    if (edit_->inlineEditing()) {
        const bool hasBoundPaths = !pathText(leftEdit_).trimmed().isEmpty()
            || !pathText(rightEdit_).trimmed().isEmpty();
        if (!edit_->hasInlineChanges() && hasBoundPaths) leaveInline();
        else { runInlineRecompare(false, false, true); return; }
    }
    const QString lp = pathText(leftEdit_).trimmed(), rp = pathText(rightEdit_).trimmed();
    if (lp.isEmpty() || rp.isEmpty()) { statusLabel_->setText(text("请选择左右两个文本文件后再开始比较。")); return; }
    edit_->maybeClearAlignForCompare(); syncAlign(); rememberCurrentPaths();
    const auto opts = currentOptions();
    advancedButton_->setChecked(false);
    const bool sameFiles = (lp == comparedLeftPath_ && rp == comparedRightPath_ && previewDocumentsLoaded_);
    setProperty("bfcSameFileRecompare", sameFiles);
    setProperty("bfcSavedScroll", (sameFiles && leftPreview_->verticalScrollBar()) ? leftPreview_->verticalScrollBar()->value() : 0);
    comparedLeftPath_ = lp; comparedRightPath_ = rp; comparedOptions_ = opts;
    refreshEncodingLabels(); differencesFound_ = 0; maxDifferencesReached_ = false;
    model_->setRows({}); differenceBlockA_.clear(); differenceBlockB_.clear();
    visual_->setOverviewUsesPreviewLines(false);
    if (!sameFiles) {
        overview_->clearDifferences();
        if (leftMinimap_) leftMinimap_->clearDifferences();
        if (rightMinimap_) rightMinimap_->clearDifferences();
        gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    }
    taskRunner_->cancelLargeFileWindow(); visual_->invalidateInlineDiffCache();
    edit_->setInlineRecomparePending(false); comparisonAvailable_ = false; previewDocumentsLoaded_ = false;
    currentDifference_ = -1; differenceListButton_->setChecked(false);
    if (!sameFiles) {
        showDifferencePreview(-1);
    }
    progressBar_->setValue(0); statusIconLabel_->hide(); statusLabel_->setText(text("正在流式比较文本..."));
    differencePositionLabel_->setText(text("正在比较"));
    comparisonStateLabel_->setText(text("扫描中")); editModeLabel_->setText(text("只读")); loadTimeLabel_->setText(text("用时 0.0 秒"));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    setRunning(true);
    taskRunner_->startCompare(lp, rp, opts, edit_->encodingOverride(false), edit_->encodingOverride(true));
}

void TextComparePage::comparisonFailed(const QString& err) { visual_->updateTaskStopped(statusIconLabel_, statusLabel_, comparisonStateLabel_, loadTimeLabel_, false, err, taskRunner_->elapsedSeconds()); differencePositionLabel_->setText(text("比较失败")); workflowux::setRetryState(startButton_, text("重新比较"), true); }
void TextComparePage::handleTaskState(const QString& tid, const QString& sid, quint64 g, comparetask::TaskState st) { taskRunner_->handleTaskState(tid, sid, g, st); }
void TextComparePage::handleTaskProgress(const QString& tid, const QString& sid, quint64 g, const textcompare::TextProgress& p) { taskRunner_->handleTaskProgress(tid, sid, g, p); }
void TextComparePage::handleTaskResult(const texttask::TextTaskResult& result) { taskRunner_->handleTaskResult(result); }
void TextComparePage::handleComparisonCompleted(bool equal, bool maxDiffReached, quint64 diffFound,
                                                  const QVector<textcompare::TextDifference>& diffs, const QString& notice)
{
    differencesFound_ = diffFound; maxDifferencesReached_ = maxDiffReached; comparisonAvailable_ = true;
    model_->setRows(diffs);
    const qint64 ls = (std::max)(qint64(0), QFileInfo(comparedLeftPath_).size()), rs = (std::max)(qint64(0), QFileInfo(comparedRightPath_).size());
    const bool canAutoLiveCandidate = !maxDiffReached
        && static_cast<quint64>(ls) + static_cast<quint64>(rs) <= 8ull * 1024ull * 1024ull;
    bool deferredAutoLive = false;
    previewDocumentsLoaded_ = loadPreviewDocuments(canAutoLiveCandidate, &deferredAutoLive);
    const bool autoLive = previewDocumentsLoaded_ && deferredAutoLive;
    if (autoLive) attachAutoLiveEdit(equal);
    visual_->updateOverviewFromDifferences(differences_, differenceBlockA_, differenceBlockB_, previewDocumentsLoaded_, comparedLeftPath_, comparedRightPath_);
    if (structured_->isTreeActive() && !structured_->hasDirtySide()) reloadStructuredTree();
    visual_->syncLineEndings(edit_->leftSnapshot(), edit_->rightSnapshot());
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    if (leftMinimap_) leftMinimap_->setDifferences(differences_, differenceBlockA_);
    if (rightMinimap_) rightMinimap_->setDifferences(differences_, differenceBlockB_);
    showDifferencePreview(differences_.isEmpty() ? -1 : 0);
    if (property("bfcSameFileRecompare").toBool()) {
        const int savedScroll = property("bfcSavedScroll").toInt();
        if (leftPreview_->verticalScrollBar() && savedScroll > 0) {
            leftPreview_->verticalScrollBar()->setValue(qMin(savedScroll, leftPreview_->verticalScrollBar()->maximum()));
        }
        setProperty("bfcSameFileRecompare", false);
    }
    applyPreviewFilter(previewFilter_); scheduleWrapHeightSync();
    progressBar_->setValue(maxDiffReached && comparedOptions_.stopAfterMaxDifferences ? progressBar_->value() : 1000);
    visual_->updateComparisonStatus(
        statusIconLabel_, statusLabel_, comparisonStateLabel_, loadTimeLabel_, editModeLabel_,
        equal, maxDiffReached, comparedOptions_.stopAfterMaxDifferences,
        textsessioncodec::differenceSectionCount(differences_, differenceBlockA_, differenceBlockB_),
        diffFound, diffs, taskRunner_->elapsedSeconds(), autoLive, notice);
}

void TextComparePage::handleLargeWindowLoaded(const textwindow::TextWindowSlice& leftSlice,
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

void TextComparePage::setRunning(bool running)
{
    const bool wasEn = acts_.recompare && acts_.recompare->isEnabled();
    const bool allowNav = !running && !edit_->inlineRecomparePending() && !differences_.isEmpty();
    textcomparewidgets::applyRunningWidgetStates(
        running,
        {ignoreWhitespaceCheck_, ignoreLeadWsCheck_, ignoreInnerWsCheck_, ignoreTrailWsCheck_, ignoreCaseCheck_, compareEolCheck_, ignoreCommentsCheck_, orphansImportantCheck_, detectMovedCheck_, closenessCheck_, neverAlignCheck_, stopAtMaxCheck_, ignoreRegexEdit_, replacementRulesEdit_, structuredFormatCombo_, alignModeCombo_, skewSpin_, maxDifferencesSpin_},
        {homeButton_, sessionsButton_, allFilterButton_, differencesFilterButton_, sameFilterButton_, contextFilterButton_, minorDifferencesButton_, advancedButton_, structuredTreeToggle_, minimapButton_, copyButton_, previousDifferenceButton_, nextDifferenceButton_, swapButton_, startButton_, cancelButton_, exportButton_, editButton_, differenceListButton_},
        leftEdit_, rightEdit_, leftButton_, rightButton_,
        canPrint(), comparisonAvailable_, !differences_.isEmpty(), allowNav, previewDocumentsLoaded_,
        acts_.swap, acts_.recompare, acts_.cancel, acts_.filter, acts_.prevSection, acts_.nextSection,
        acts_.prevDiff, acts_.nextDiff, acts_.printPreview, acts_.exportPdf,
        acts_.pasteLeft, acts_.pasteRight, acts_.compareClip, acts_.exportPatch, acts_.applyPatch,
        acts_.rulePresets, rulePresetsButton_, encodingButton_, overview_, progressBar_);
    structured_->updateUi(structuredBadgeLabel_, exportNormalizedButton_, acts_.exportNormalized, running);
    setInlineDirty(); updateCopyActions(); syncBookmarks(); syncAlign();
    if (emptyOverlay_) {
        const bool isEmpty = !running && !comparisonAvailable_ && !previewDocumentsLoaded_
            && !edit_->inlineEditing()
            && leftPreview_->document()->isEmpty() && rightPreview_->document()->isEmpty();
        emptyOverlay_->setVisible(isEmpty);
    }
    if (wasEn != (acts_.recompare && acts_.recompare->isEnabled())) emit recompareAvailabilityChanged();
}

bool TextComparePage::loadPreviewDocuments(bool deferPopulateIfEditable, bool* deferredForAutoLive)
{
    if (deferredForAutoLive) *deferredForAutoLive = false;
    edit_->setPreviewReadOnlyFallback(false);
    visual_->setSyntaxPaths(comparedLeftPath_, comparedRightPath_);
    visual_->setRulerFormats(textsessioncodec::rulerFormatText(pathText(leftEdit_).trimmed(), edit_->encodingOverride(false)),
                             textsessioncodec::rulerFormatText(pathText(rightEdit_).trimmed(), edit_->encodingOverride(true)));
    differenceBlockA_.fill(-1, differences_.size()); differenceBlockB_.fill(-1, differences_.size());
    TextCompareTaskRunner::PreparedPreview prepared;
    if (taskRunner_->takePreparedPreview(&prepared)) {
        edit_->leftSnapshot() = std::move(prepared.leftSnap);
        edit_->rightSnapshot() = std::move(prepared.rightSnap);
        edit_->setPreviewReadOnlyFallback(prepared.readOnlyFallback);
        structured_->applyPreprocessed(prepared.activeFormat, prepared.normalizedLeft, prepared.normalizedRight);
        structured_->updateUi(structuredBadgeLabel_, exportNormalizedButton_, acts_.exportNormalized, isComparisonRunning());
        const bool shouldDeferAutoLive = deferPopulateIfEditable
            && !edit_->previewReadOnlyFallback()
            && structured_->activeFormat() == textcompare::StructuredFormat::None;
        if (shouldDeferAutoLive) {
            if (deferredForAutoLive) *deferredForAutoLive = true;
            visual_->invalidateInlineDiffCache();
            return true;
        }
        if (prepared.hasAligned) {
            visual_->applyPrecomputedAlignedPreview(
                prepared.displayLeft, prepared.displayRight,
                prepared.aligned, prepared.diffBlockA, prepared.diffBlockB,
                differences_, &differenceBlockA_, &differenceBlockB_);
        } else {
            const bool disableAlignedPlaceholders = maxDifferencesReached_
                || comparedOptions_.alignMode == textcompare::AlignMode::Unsorted;
            visual_->populateAlignedPreview(
                prepared.displayLeft, prepared.displayRight, differences_,
                disableAlignedPlaceholders, &differenceBlockA_, &differenceBlockB_);
        }
        return true;
    }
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
    const bool shouldDeferAutoLive = deferPopulateIfEditable
        && !edit_->previewReadOnlyFallback()
        && structured_->activeFormat() == textcompare::StructuredFormat::None;
    if (shouldDeferAutoLive) {
        if (deferredForAutoLive) *deferredForAutoLive = true;
        visual_->invalidateInlineDiffCache();
        return true;
    }
    const bool disableAlignedPlaceholders = maxDifferencesReached_
        || comparedOptions_.alignMode == textcompare::AlignMode::Unsorted;
    visual_->populateAlignedPreview(dL, dR, differences_, disableAlignedPlaceholders, &differenceBlockA_, &differenceBlockB_);
    return true;
}

void TextComparePage::showDifferencePreview(int row, bool moveCursor)
{
    if (row < 0 || row >= differences_.size()) {
        currentDifference_ = -1;
        if (!previewDocumentsLoaded_) {
            if (comparisonAvailable_ && QFileInfo::exists(comparedLeftPath_) && QFileInfo::exists(comparedRightPath_))
                taskRunner_->requestLargeFileWindow(comparedLeftPath_, comparedRightPath_, edit_->encodingOverride(false), edit_->encodingOverride(true), 0, 0, 1, 1, -1);
            else { leftPreview_->clear(); rightPreview_->clear(); }
        } else {
            const bool dark = apptheme::isAppDarkPalette();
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

void TextComparePage::applyDifferenceHighlights(int row, bool moveCursor)
{
    visual_->applyDifferenceHighlights(row, moveCursor, differences_, differenceBlockA_, differenceBlockB_, comparedOptions_, previewDocumentsLoaded_, edit_->inlineEditing(), isComparisonRunning(), taskRunner_->largeWindowTargetBlockA(), taskRunner_->largeWindowTargetBlockB(), alignController_, &navigatingDifference_);
}

void TextComparePage::applyPreviewFilter(int filter)
{
    previewFilter_ = filter; for (int i = 0; i < 4; ++i) acts_.filter[i]->setChecked(filter == i);
    bool app = edit_->applyingInlineDocument();
    visual_->applyPreviewFilter(filter, differences_, differenceBlockA_, differenceBlockB_, previewDocumentsLoaded_, currentDifference_, taskRunner_->largeWindowTargetBlockA(), taskRunner_->largeWindowTargetBlockB(), &app);
    edit_->setApplyingInlineDocument(app); scheduleWrapHeightSync(); refreshViewportHighlights();
}

void TextComparePage::setLineDetails(int row)
{
    visual_->setLineDetails(row, differences_, differenceBlockA_, differenceBlockB_, comparedOptions_, previewDocumentsLoaded_, edit_->inlineEditing(), isComparisonRunning());
}

QPair<int, int> TextComparePage::currentDifferenceSection() const { return textsessioncodec::sectionSpan(currentDifference_, differenceBlockA_, differenceBlockB_); }

void TextComparePage::updateCopyActions()
{
    const auto sec = currentDifferenceSection();
    const bool en = sec.first >= 0 && sec.second > 0 && comparisonAvailable_ && previewDocumentsLoaded_ && !maxDifferencesReached_ && !isComparisonRunning() && !edit_->inlineRecomparePending();
    copyButton_->setEnabled(en); acts_.copyToRight->setEnabled(en); acts_.copyToLeft->setEnabled(en);
    visual_->updateCopyActionTooltips(copyButton_, acts_.copyToRight, acts_.copyToLeft, sec.second, maxDifferencesReached_, previewDocumentsLoaded_, edit_->inlineEditing());
    visual_->updateCopyMarkers(differences_, differenceBlockA_, differenceBlockB_, comparisonAvailable_, previewDocumentsLoaded_, maxDifferencesReached_, isComparisonRunning(), edit_->inlineRecomparePending(), edit_->inlineEditing());
}

void TextComparePage::setInlineNavigationPending(bool pending)
{
    edit_->setInlineRecomparePending(pending);
    const bool allow = !pending && !isComparisonRunning() && !differences_.isEmpty();
    acts_.prevSection->setEnabled(allow); acts_.nextSection->setEnabled(allow);
    acts_.prevDiff->setEnabled(allow); acts_.nextDiff->setEnabled(allow);
    updateCopyActions();
}

void TextComparePage::recompareIfReady()
{
    if (isComparisonRunning() || edit_->applyingInlineDocument()) return;
    if (edit_->inlineEditing()) runInlineRecompare(false, false, true);
    else if (comparisonAvailable_) startCompare();
}

void TextComparePage::syncCursorStatus(TextPreviewEdit* editor)
{
    if (!editor || edit_->applyingInlineDocument() || navigatingDifference_) return;
    const QTextCursor c = editor->textCursor();
    visual_->setRulerCursor(editor == rightPreview_, editor->sourceLineAt(c.blockNumber()), c.positionInBlock() + 1);
    if (!previewDocumentsLoaded_) return;
    const auto& blks = (editor == rightPreview_) ? differenceBlockB_ : differenceBlockA_;
    for (int i = 0; i < blks.size(); ++i) if (blks.at(i) == c.blockNumber()) { if (currentDifference_ != i) { currentDifference_ = i; setLineDetails(i); } return; }
}

void TextComparePage::populateEditorContextMenu(TextPreviewEdit* editor, QMenu* menu, int blk)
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

