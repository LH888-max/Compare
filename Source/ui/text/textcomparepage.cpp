#include "textcomparepage.h"
#include "structuredtreepanel.h"
#include "textaligncontroller.h"
#include "textcomparetaskrunner.h"
#include "textcomparewidgets.h"
#include "textdetailbar.h"
#include "texteditcontroller.h"
#include "textfindbar.h"
#include "textlexer.h"
#include "textminimapwidget.h"
#include "textpagemenucontroller.h"
#include "textpreviewedit.h"
#include "textstructuredbridge.h"
#include "textvirtualcoordinator.h"
#include "textvisualhighlighter.h"

#include "apptheme.h"
#include "diffoverviewwidget.h"
#include "emptystateoverlay.h"
#include "responsivecommandbar.h"
#include "sessionrulesdialog.h"
#include "toggleswitch.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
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
#include <QShortcut>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableView>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

TextComparePage::TextComparePage(const QString& leftPath,
                                     const QString& rightPath,
                                     QWidget* parent,
                                     const workflowux::AppMenus& appMenus)
    : QWidget(parent),
      taskRunner_(new TextCompareTaskRunner(this)),
      leftEdit_(new QComboBox(this)), rightEdit_(new QComboBox(this)),
      leftButton_(new QPushButton(i18n::tr("浏览..."), this)), rightButton_(new QPushButton(i18n::tr("浏览..."), this)),
      cancelButton_(new QPushButton(i18n::tr("取消"), this)), exportButton_(new QPushButton(i18n::tr("导出报告"), this)),
      editButton_(new QPushButton(i18n::tr("主窗格编辑"), this)), differenceListButton_(new QPushButton(i18n::tr("显示差异列表"), this)),
      opts_{new ToggleSwitch(i18n::tr("忽略空白差异"), this), new ToggleSwitch(i18n::tr("行首空白"), this),
            new ToggleSwitch(i18n::tr("行中空白"), this), new ToggleSwitch(i18n::tr("行尾空白"), this),
            new ToggleSwitch(i18n::tr("忽略大小写"), this), new ToggleSwitch(i18n::tr("比较换行"), this),
            new ToggleSwitch(i18n::tr("忽略注释"), this), new ToggleSwitch(i18n::tr("忽略字符串"), this),
            new ToggleSwitch(i18n::tr("忽略数字"), this), new ToggleSwitch(i18n::tr("忽略标识符"), this),
            new ToggleSwitch(i18n::tr("忽略预处理指令"), this),
            new ToggleSwitch(i18n::tr("新增或删除的独有行视为重要差异"), this),
            new ToggleSwitch(i18n::tr("检测移动块"), this), new ToggleSwitch(i18n::tr("接近匹配"), this),
            new ToggleSwitch(i18n::tr("绝不对齐差异行"), this),
            new QLineEdit(this), new QLineEdit(this), new QComboBox(this), new QComboBox(this)},
      titleBar_(new TextTitle(this)), advancedWidget_(new QWidget(this)),
      advancedButton_(new QToolButton(this)), structuredTreeToggle_(new QToolButton(this)),
      minimapButton_(new QToolButton(this)), homeButton_(new QToolButton(this)), sessionsButton_(new QToolButton(this)), startButton_(new QToolButton(this)),
      leftSaveButton_(new QToolButton(this)), rightSaveButton_(new QToolButton(this)),
      previousDifferenceButton_(new QToolButton(this)), nextDifferenceButton_(new QToolButton(this)),
      allFilterButton_(new QToolButton(this)), differencesFilterButton_(new QToolButton(this)),
      sameFilterButton_(new QToolButton(this)), contextFilterButton_(new QToolButton(this)),
      minorDifferencesButton_(new QToolButton(this)), copyButton_(new QToolButton(this)), swapButton_(new QToolButton(this)),
      statusIconLabel_(new QLabel(this)), comparisonStateLabel_(new QLabel(i18n::tr("未比较"), this)),
      editModeLabel_(new QLabel(i18n::tr("只读"), this)), encodingLabel_(new QLabel(QStringLiteral("UTF-8"), this)),
      loadTimeLabel_(new QLabel(i18n::tr("用时 -"), this)), differencePositionLabel_(new QLabel(i18n::tr("尚未比较"), this)),
      differenceDetailLabel_(new QLabel(this)), leftMetadataLabel_(new QLabel(this)), rightMetadataLabel_(new QLabel(this)),
      leftPreview_(new TextPreviewEdit(QStringLiteral("textLeftLineNumbers"), QStringLiteral("textCopySectionLeftToRight"), Qt::RightArrow, this)),
      rightPreview_(new TextPreviewEdit(QStringLiteral("textRightLineNumbers"), QStringLiteral("textCopySectionRightToLeft"), Qt::LeftArrow, this)),
      alignController_(new TextAlignController(leftPreview_, rightPreview_, this)),
      overview_(new DiffOverviewWidget(this)), gutter_(new TextDiffGutter(leftPreview_, rightPreview_, this)),
      table_(new QTableView(this)), inlineRecompareTimer_(new QTimer(this)), wrapSyncTimer_(new QTimer(this))
{
    edit_ = std::make_unique<TextEditController>(leftPreview_, rightPreview_, alignController_);
    edit_->setDiffBlockSources(&differenceBlockA_, &differenceBlockB_);
    structured_ = std::make_unique<TextStructuredBridge>();
    comparedOptions_.stopAfterMaxDifferences = false;

    wrapSyncTimer_->setSingleShot(true);
    connect(wrapSyncTimer_, &QTimer::timeout, this, [this]() { visual_->syncSoftWrapHeights(); });
    auto* sessionStatusBar = new workflowux::ShellStatus(i18n::tr("请选择左右两个文本文件。"), this);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    const bool embeddedMode = !appMenus.session.isEmpty();

    if (!embeddedMode) textcomparewidgets::installStandalonePalette(this);
    setWindowIcon(QIcon(QStringLiteral(":/app/app_icon.ico")));
    setWindowTitle(i18n::tr("文本比较"));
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
    textcomparewidgets::configureOptionControls(opts_);
    const textcomparewidgets::ToolbarButtons tbBtns{
        homeButton_, sessionsButton_, allFilterButton_, differencesFilterButton_,
        sameFilterButton_, contextFilterButton_, minorDifferencesButton_, advancedButton_,
        structuredTreeToggle_, minimapButton_, bookmarksButton_, copyButton_, previousDifferenceButton_, nextDifferenceButton_,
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
        leftPath, rightPath);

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

    leftReadOnlyButton_ = workflowux::createReadOnlyLockButton(i18n::tr("左侧文件"), QStringLiteral("textLeftReadOnlyLock"), this);
    rightReadOnlyButton_ = workflowux::createReadOnlyLockButton(i18n::tr("右侧文件"), QStringLiteral("textRightReadOnlyLock"), this);
    bookmarksButton_ = new QToolButton(this);
    QLabel *leftPathLabel = nullptr, *rightPathLabel = nullptr;
    QWidget* pathContent = textcomparewidgets::buildPathBar(
        this, leftEdit_, rightEdit_, leftButton_, rightButton_,
        leftSaveButton_, rightSaveButton_, &leftPathLabel, &rightPathLabel, embeddedMode,
        leftReadOnlyButton_, rightReadOnlyButton_);
    connect(leftReadOnlyButton_, &QToolButton::toggled, this, [this](bool l) { applyReadOnlyLockStates(); statusLabel_->setText(l ? i18n::tr("左侧文本已设为只读锁定。") : i18n::tr("已解除左侧文本只读锁定。")); });
    connect(rightReadOnlyButton_, &QToolButton::toggled, this, [this](bool l) { applyReadOnlyLockStates(); statusLabel_->setText(l ? i18n::tr("右侧文本已设为只读锁定。") : i18n::tr("已解除右侧文本只读锁定。")); });
    connect(bookmarksButton_, &QToolButton::clicked, this, &TextComparePage::showBookmarkListPopover);
    auto* bmListSc = new QShortcut(QKeySequence(QStringLiteral("Alt+F2")), this);
    bmListSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(bmListSc, &QShortcut::activated, this, &TextComparePage::showBookmarkListPopover);
    textcomparewidgets::ToolbarButtons tbBtnsWithBm = tbBtns;
    tbBtnsWithBm.bookmarks = bookmarksButton_;
    auto* controls = textcomparewidgets::buildCommandBar(this, tbBtnsWithBm, &fileInfoButton_, embeddedMode);
    QWidget::setTabOrder(rightButton_, startButton_);
    QWidget* sessionAdvancedRow = textcomparewidgets::buildAdvancedPanel(
        this, advancedWidget_, opts_, &exportNormalizedButton_, &rulePresetsButton_, &rulesDialog_);
    connect(exportNormalizedButton_, &QPushButton::clicked, this, &TextComparePage::promptExportNormalized);

    TextVisualWidgets vw;
    vw.leftPreview = leftPreview_; vw.rightPreview = rightPreview_; vw.overview = overview_; vw.gutter = gutter_;
    vw.differenceDetailLabel = differenceDetailLabel_;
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
    auto* mainContent = new QFrame(this); mainContent->setObjectName(QStringLiteral("textMainContent"));
    auto* paneSplitter = new QSplitter(Qt::Horizontal, mainContent);
    paneSplitter->setObjectName(QStringLiteral("textPaneSplitter")); paneSplitter->setChildrenCollapsible(false); paneSplitter->setHandleWidth(18);
    paneSplitter->addWidget(leftPane); paneSplitter->addWidget(rightPane);
    paneSplitter->setStretchFactor(0, 1); paneSplitter->setStretchFactor(1, 1);
    workflowux::persistSplitter(paneSplitter, QStringLiteral("text_panes"));
    if (QSplitterHandle* h = paneSplitter->handle(1)) {
        auto* hl = new QVBoxLayout(h); hl->setContentsMargins(0, 0, 0, 0); gutter_->setParent(h); hl->addWidget(gutter_);
    }
    auto syncPathStretch = [pathContent, paneSplitter]() {
        auto* g = qobject_cast<QGridLayout*>(pathContent->layout());
        const QList<int> sz = paneSplitter->sizes();
        if (!g || sz.size() != 2) return;
        const int lc = pathContent->property("bfcLeftEditCol").toInt();
        const int rc = pathContent->property("bfcRightEditCol").toInt();
        g->setColumnStretch(lc > 0 ? lc : 1, (std::max)(1, sz.at(0)));
        g->setColumnStretch(rc > 0 ? rc : 5, (std::max)(1, sz.at(1)));
    };
    connect(paneSplitter, &QSplitter::splitterMoved, this, [syncPathStretch](int, int) { syncPathStretch(); });
    gutter_->setResetSplitHandler(syncPathStretch);
    auto* mcLay = new QHBoxLayout(mainContent); mcLay->setContentsMargins(0, 0, 0, 0); mcLay->setSpacing(0);
    paneStack_ = new QStackedWidget(mainContent);
    paneStack_->setObjectName(QStringLiteral("textPaneStack"));
    virtualView_ = new TextVirtualCoordinator(this);
    paneStack_->addWidget(paneSplitter);
    paneStack_->addWidget(virtualView_->containerWidget());
    mcLay->addWidget(overview_); mcLay->addSpacing(1); mcLay->addWidget(paneStack_, 1);
    TextPageMenuController::wireVirtualView({
        this, virtualView_, statusLabel_, overview_, edit_.get(), nullptr,
        [this](int r) { if (!edit_->inlineRecomparePending() && r >= 0 && r < differences_.size()) { table_->selectRow(r); showDifferencePreview(r, false); } },
        [this](quint64 lo, quint64 ro) { emit openOffsetsRequested(comparedLeftPath_, comparedRightPath_, lo, ro); },
        [this]() { setInlineDirty(); updateCopyActions(); },
        [this]() { updateCopyActions(); setInlineDirty(); emit recompareAvailabilityChanged(); },
        [this](bool l2r) { applyCurrentSectionCopy(l2r); },
        [this](bool r) { saveInlineSideWithUi(r); },
        [this]() { refreshEncodingLabels(); setInlineDirty(); emit documentSaved(); },
        [this](const QString& err) { setInlineDirty(); if (!err.isEmpty()) QMessageBox::warning(this, i18n::tr("保存失败"), err); }
    });
    connect(virtualView_, &TextVirtualCoordinator::cursorPositionChanged, this, [this](bool r, quint64 ln, int col) {
        if (visual_) visual_->setRulerCursor(r, ln, col);
    });
    emptyOverlay_ = new EmptyStateOverlay(mainContent);
    emptyOverlay_->setIcon(apptheme::IconId::TextCompare);
    emptyOverlay_->setTitle(i18n::tr("开始文本比较"));
    emptyOverlay_->setDescription(i18n::tr("拖入两个文本或代码文件，或直接按 Ctrl+V 粘贴剪贴板文本即时对比"));
    emptyOverlay_->setAction(i18n::tr("选择左侧文件"), [this]() { browseLeft(); });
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
    const auto alignBannerUi = TextPageMenuController::buildManualAlignBanner(
        sessionContent, acts_.clearManualAligns, [this]() {
            if (edit_->manualAlignmentPending()) {
                edit_->cancelPendingManualAlignment();
                statusLabel_->setText(i18n::tr("已取消手工对齐选择。"));
                syncAlign();
            }
        });
    manualAlignBanner_ = alignBannerUi.banner;
    manualAlignBannerLabel_ = alignBannerUi.label;
    manualAlignClearBtn_ = alignBannerUi.clearBtn;
    manualAlignCancelBtn_ = alignBannerUi.cancelBtn;
    scLay->addWidget(manualAlignBanner_);
    auto* viewStack = new QStackedWidget(sessionContent); viewStack->setObjectName(QStringLiteral("textViewStack"));
    viewStack->addWidget(contentSplitter);
    auto* treePanel = new StructuredTreePanel(viewStack);
    viewStack->addWidget(treePanel);
    structured_->setPanel(treePanel, viewStack);
    scLay->addWidget(viewStack, 1);
    findBar_ = new TextFindBar(sessionContent); scLay->addWidget(findBar_);
    edit_->setFindBar(findBar_);

    QFrame* detailArea = textcomparewidgets::buildDetailArea(
        this, differencePositionLabel_, differenceDetailLabel_, &vw);
    detailArea->setVisible(acts_.details->isChecked());
    connect(vw.prevInlineDiffButton, &QToolButton::clicked, this, [this]() { stepInlineDifference(-1); });
    connect(vw.nextInlineDiffButton, &QToolButton::clicked, this, [this]() { stepInlineDifference(1); });
    connect(vw.copyInlineLeftToRightButton, &QToolButton::clicked, this, [this]() { copyCurrentInlineSegment(true); });
    connect(vw.copyInlineRightToLeftButton, &QToolButton::clicked, this, [this]() { copyCurrentInlineSegment(false); });
    connect(vw.editDetailLeftButton, &QToolButton::clicked, this, [this]() { editCurrentDetailLine(false); });
    connect(vw.editDetailRightButton, &QToolButton::clicked, this, [this]() { editCurrentDetailLine(true); });
    if (vw.detailBar) {
        connect(vw.detailBar, &TextDetailBar::modeChanged, this, [this](TextDetailBar::Mode mode) {
            const bool hex = (mode == TextDetailBar::Mode::Utf8Hex);
            if (acts_.hexDetails && acts_.hexDetails->isChecked() != hex) {
                acts_.hexDetails->setChecked(hex);
            }
        });
    }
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
            if (opts_.compareEol) opts_.compareEol->setChecked(!opts_.compareEol->isChecked());
        });
    topArea->addExtension(metadataPanel); topArea->addExtension(sessionAdvancedRow);
    structuredBadgeLabel_ = new QLabel(this); structuredBadgeLabel_->setObjectName(QStringLiteral("textStructuredBadge")); structuredBadgeLabel_->setProperty("role", QStringLiteral("keyCap")); structuredBadgeLabel_->hide();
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

    QTabBar* sessionTabs = workflowux::createTitle(this, i18n::tr("文本比较"));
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
        if (!TextPageMenuController::openRulePresetsDialog(this, pathText(leftEdit_), pathText(rightEdit_), opts_)) return;
        emit sessionStateChanged();
        if (edit_->inlineEditing()) runInlineRecompare(false, false, true); else if (canRecompare()) recompare();
    };
    connect(rulePresetsButton_, &QPushButton::clicked, this, openPresets);
    connect(structuredTreeToggle_, &QToolButton::toggled, this, &TextComparePage::toggleStructuredTreeMode);
    TextPageMenuController::MenuWiringContext wctx;
    wctx.owner = this; wctx.edit = edit_.get(); wctx.alignController = alignController_;
    wctx.virtualView = virtualView_; wctx.rightPreview = rightPreview_; wctx.statusLabel = statusLabel_;
    wctx.previewDocumentsLoaded = &previewDocumentsLoaded_;
    wctx.isRunning = [this]() { return isComparisonRunning(); };
    wctx.canRecompare = [this]() { return canRecompare(); };
    wctx.hasUnsavedChanges = [this]() { return hasUnsavedChanges(); };
    wctx.inputPath = [this](bool r) { return inputPath(r); };
    wctx.isSideReadOnly = [this](bool r) { return isSideReadOnly(r); };
    wctx.saveFormat = [this](bool r) { saveInlineWithFormat(r); };
    wctx.exportNormalized = [this]() { promptExportNormalized(); };
    wctx.openTextMerge = [this](const QString& l, const QString& r) { emit openTextMergeRequested(l, r); };
    wctx.printPreview = [this]() { printPreview(); };
    wctx.exportPdf = [this]() { promptExportPdf(); };
    wctx.recompare = [this]() { recompare(); };
    wctx.copySelection = [this](bool r) { copySelectedLinesInline(r); };
    wctx.pasteClipboard = [this](bool r) { pasteClipboard(r); };
    wctx.compareClipboard = [this]() { compareClipboard(); };
    wctx.compareSelection = [this]() { triggerCompareSelection(); };
    wctx.canCompareSelection = [this]() { return canCompareSelection(); };
    wctx.openRulePresets = openPresets;
    wctx.stepInlineDiff = [this](int d) { stepInlineDifference(d); };
    wctx.toggleBookmark = [this](int n) { QString st; if (edit_->toggleBookmark(n, previewDocumentsLoaded_, &st)) { syncBookmarks(); emit textBookmarksChanged(); emit sessionStateChanged(); } statusLabel_->setText(st); };
    wctx.toggleQuickBookmark = [this]() { toggleQuickBookmarkAtLine(0); };
    wctx.goToBookmark = [this](int n) { goToBookmark(n); };
    wctx.clearBookmarks = [this]() { clearTextBookmarks(true); };
    wctx.stepBookmark = [this](int d) { stepBookmark(d); };
    wctx.applyFilter = [this](int i) { applyPreviewFilter(i); };
    wctx.toggleTree = [this](bool en) { toggleStructuredTreeMode(en); };
    menuBar_->bindMenuActions(this, TextPageMenuController::buildMenuActionCallbacks(wctx));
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
    connect(taskRunner_, &TextCompareTaskRunner::comparisonCanceled, this, [this]() { visual_->updateTaskStopped(statusIconLabel_, statusLabel_, comparisonStateLabel_, loadTimeLabel_, true, {}, taskRunner_->elapsedSeconds()); differencePositionLabel_->setText(i18n::tr("已取消")); });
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
        if (!comparisonAvailable_ || !previewDocumentsLoaded_ || isComparisonRunning()) { statusLabel_->setText(i18n::tr("当前尚未完成比较，无法进行手工对齐。")); return; }
        if (previewFilter_ != 0) applyPreviewFilter(0);
        QString st; edit_->beginManualAlignment(previewDocumentsLoaded_, &st); statusLabel_->setText(st); syncAlign();
    });
    connect(acts_.isolateLines, &QAction::triggered, this, [this]() {
        if (!comparisonAvailable_ || !previewDocumentsLoaded_ || isComparisonRunning()) { statusLabel_->setText(i18n::tr("当前尚未完成比较，无法隔离选中行。")); return; }
        if (previewFilter_ != 0) applyPreviewFilter(0);
        QString st; const bool ok = edit_->isolateSelectedLines(previewDocumentsLoaded_, &st); statusLabel_->setText(st); if (ok) buildAlignPreview();
    });
    connect(acts_.undoManualAlign, &QAction::triggered, this, [this]() { QString st; if (edit_->undoManualAlignment(&st)) { buildAlignPreview(); statusLabel_->setText(st); } });
    connect(acts_.redoManualAlign, &QAction::triggered, this, [this]() { QString st; if (edit_->redoManualAlignment(&st)) { buildAlignPreview(); statusLabel_->setText(st); } });
    connect(acts_.clearManualAligns, &QAction::triggered, this, [this]() { QString st; if (edit_->clearManualAlignments(&st)) { buildAlignPreview(); statusLabel_->setText(st); } else syncAlign(); });
    leftPreview_->setAlignHandler([this](quint64 l) { bool ap = false; QString st; const bool h = edit_->completeManualAlignment(true, l, &ap, &st); if (h) { statusLabel_->setText(st); if (ap) buildAlignPreview(); else syncAlign(); } return h; });
    rightPreview_->setAlignHandler([this](quint64 l) { bool ap = false; QString st; const bool h = edit_->completeManualAlignment(false, l, &ap, &st); if (h) { statusLabel_->setText(st); if (ap) buildAlignPreview(); else syncAlign(); } return h; });
    auto cancelPendingAlignEsc = [this]() -> bool {
        if (!edit_ || !edit_->manualAlignmentPending()) return false;
        edit_->cancelPendingManualAlignment();
        statusLabel_->setText(i18n::tr("已取消手工对齐选择。"));
        syncAlign();
        return true;
    };
    leftPreview_->setEscapeHandler(cancelPendingAlignEsc);
    rightPreview_->setEscapeHandler(cancelPendingAlignEsc);
    leftPreview_->setBookmarkToggleHandler([this](quint64 line) { toggleQuickBookmarkAtLine(line); });
    rightPreview_->setBookmarkToggleHandler([this](quint64 line) { toggleQuickBookmarkAtLine(line); });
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
        if (s.first < 0) { const int r = currentDifference_ > 0 ? currentDifference_ - 1 : differences_.size() - 1; table_->selectRow(r); showDifferencePreview(r); return; }
        const int r = textsessioncodec::sectionSpan(qBound(0, s.first > 0 ? s.first - 1 : differences_.size() - 1, differences_.size() - 1), differenceBlockA_, differenceBlockB_).first;
        if (r >= 0) { table_->selectRow(r); showDifferencePreview(r); }
    });
    connect(acts_.nextSection, &QAction::triggered, this, [this]() {
        if (edit_->inlineRecomparePending() || differences_.isEmpty()) return;
        const auto s = currentDifferenceSection();
        int r = s.first < 0 ? ((currentDifference_ >= 0 && currentDifference_ + 1 < differences_.size()) ? currentDifference_ + 1 : 0) : (s.first + s.second);
        if (r >= differences_.size()) r = 0;
        table_->selectRow(r); showDifferencePreview(r);
    });
    connect(acts_.swap, &QAction::triggered, this, [this]() {
        if (isComparisonRunning()) return;
        if (!edit_->inlineEditing() && hasUnsavedChanges() && !confirmDiscardInlineEdits(i18n::tr("交换左右文件"))) return;
        edit_->swapSides();
        if (leftReadOnlyButton_ && rightReadOnlyButton_) { const bool lro = leftReadOnlyButton_->isChecked(), rro = rightReadOnlyButton_->isChecked(); QSignalBlocker bl(leftReadOnlyButton_), br(rightReadOnlyButton_); leftReadOnlyButton_->setChecked(rro); rightReadOnlyButton_->setChecked(lro); applyReadOnlyLockStates(); }
        const QString lp = pathText(leftEdit_); setPathText(leftEdit_, pathText(rightEdit_)); setPathText(rightEdit_, lp); rememberCurrentPaths();
        if (edit_->inlineEditing()) {
            edit_->setApplyingInlineDocument(true); std::swap(comparedLeftPath_, comparedRightPath_);
            alignController_->swapSides(leftPreview_->document()->isModified(), rightPreview_->document()->isModified());
            edit_->setApplyingInlineDocument(false); refreshEncodingLabels(); runInlineRecompare(true, false, true);
        } else { refreshEncodingLabels(); if (comparisonAvailable_) startCompare(); }
    });
    connect(differenceListButton_, &QPushButton::toggled, this, [this](bool vis) { table_->setVisible(vis); differenceListButton_->setText(vis ? i18n::tr("隐藏差异列表") : i18n::tr("显示差异列表")); });
    TextPageMenuController::wireOptionsAndRules({
        this, leftEdit_, rightEdit_, advancedButton_, minorDifferencesButton_, rulesDialog_, opts_,
        [this]() { return isComparisonRunning(); },
        [this]() { return structured_ && structured_->isTreeActive(); },
        [this]() { reloadStructuredTree(); },
        [this]() { recompareIfReady(); },
        [this]() { emit sessionStateChanged(); },
        [this]() { updateWindowTitle(); refreshEncodingLabels(); },
        [this]() { clearTextBookmarks(false); edit_->clearManualAlignmentState(); syncAlign(); emit sessionStateChanged(); }
    });
    connect(acts_.hexDetails, &QAction::toggled, this, [this]() { setLineDetails(currentDifference_); });
    connect(acts_.alignDetails, &QAction::toggled, this, [this]() { setLineDetails(currentDifference_); });
    connect(treePanel, &StructuredTreePanel::switchToTextRequested, this, [this]() { toggleStructuredTreeMode(false); });
    connect(treePanel, &StructuredTreePanel::statusMessage, statusLabel_, &QLabel::setText);
    connect(treePanel, &StructuredTreePanel::saveRequested, this, [this](bool rs) { saveStructuredTreeSide(rs); });
    connect(treePanel, &StructuredTreePanel::dirtyChanged, this, [this](bool, bool) { emit inlineDirtyChanged(hasUnsavedChanges()); updateWindowTitle(); });
    TextPageMenuController::wireFindBar(
        this, findBar_, edit_.get(), virtualView_,
        [this]() { openEditor(); },
        [this]() { setInlineDirty(); scheduleInlineRecompare(); });
    visual_->bindPreviewScrollAndFold(this, &previewDocumentsLoaded_, &synchronizingPreviewScroll_,
                                      [this]() { scheduleWrapHeightSync(); },
                                      [this]() { refreshViewportHighlights(); });
    gutter_->setSelectHandler([this](int r) { if (!edit_->inlineRecomparePending() && r >= 0 && r < differences_.size()) { table_->selectRow(r); showDifferencePreview(r, true); } });
    connect(overview_, &DiffOverviewWidget::differenceActivated, this, [this](int r) { if (!edit_->inlineRecomparePending() && r >= 0 && r < differences_.size()) { table_->selectRow(r); showDifferencePreview(r); } });
    connect(overview_, &DiffOverviewWidget::logicalOffsetActivated, this, [this](quint64 off) {
        if (virtualView_ && virtualView_->isActive()) {
            virtualView_->scrollToByteOffset(off);
            return;
        }
        if (!visual_->scrollToPreviewLine(off, previewDocumentsLoaded_))
            taskRunner_->requestLargeFileWindow(comparedLeftPath_, comparedRightPath_, edit_->encodingOverride(false), edit_->encodingOverride(true), off, off, 0, 0, -1);
    });
    connect(table_, &QTableView::doubleClicked, this, [this](const QModelIndex& i) { openSelectedOffset(i.row(), i.column()); });
    connect(table_, &QTableView::clicked, this, [this](const QModelIndex& i) { if (!edit_->inlineRecomparePending()) showDifferencePreview(i.row()); });

    TextCompareMenuBar::installFindShortcuts(
        this,
        [this](bool rep) { edit_->showFindBar(rep && !(virtualView_ && virtualView_->isActive())); },
        [this](bool back) {
            if (findBar_->isVisible() && !findBar_->needle().isEmpty()) {
                if (virtualView_ && virtualView_->isActive()) virtualView_->runStreamingFind(findBar_, back);
                else edit_->runFind(back);
            } else {
                edit_->showFindBar(false);
            }
        },
        [this]() {
            QString st;
            if (virtualView_ && virtualView_->isActive()) virtualView_->goToLinePrompt(this, &st);
            else edit_->goToLinePrompt(this, previewDocumentsLoaded_, &st);
            if (!st.isEmpty()) statusLabel_->setText(st);
        });

    workflowux::configureExport(exportButton_, i18n::tr("当前文本差异及完整比较结果"));
    workflowux::installStandardShortcuts(
        this, startButton_, cancelButton_, previousDifferenceButton_, nextDifferenceButton_,
        [this]() {
            if (edit_->manualAlignmentPending()) {
                edit_->cancelPendingManualAlignment();
                syncAlign();
                statusLabel_->setText(i18n::tr("已取消手动对齐。"));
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
    workflowux::installLinkedFontZoom(this, {leftPreview_, rightPreview_, vw.detailBar->leftEditor(), vw.detailBar->rightEditor()});
    textcomparewidgets::installShellActionTags(tbBtns, acts_.recompare, acts_.swap, acts_.prevDiff, acts_.nextDiff, acts_.filter);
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
    if (opts_.ignoreRegex) opts_.ignoreRegex->disconnect(this);
    if (opts_.replacementRules) opts_.replacementRules->disconnect(this);
    if (virtualView_) {
        virtualView_->cancelAndWait();
        virtualView_->deactivate();
    }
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
bool TextComparePage::hasUnsavedChanges() const
{
    return edit_->hasInlineChanges()
        || structured_->hasDirtySide()
        || (virtualView_ && virtualView_->hasUnsavedChanges());
}
bool TextComparePage::saveUnsavedChanges() { return saveDirty(); }
QString TextComparePage::workflowId() const { return workflowid::id(workflowid::kText); }
bool TextComparePage::isBusy() const
{
    return isComparisonRunning() || (virtualView_ && (virtualView_->isSaving() || virtualView_->isIndexing()));
}
void TextComparePage::setWorkflowSessionId(const QString& sessionId) { setSession(sessionId); }
void TextComparePage::onRestoredFromPersistence(bool isWorkspace) { setSessionOrigin(isWorkspace ? texttask::TextSessionOrigin::WorkspaceRestore : texttask::TextSessionOrigin::SavedSession); }
bool TextComparePage::triggerRecompare() { recompare(); return true; }
bool TextComparePage::supportsPrint() const { return true; }
void TextComparePage::printWorkflowPreview() { printPreview(); }
void TextComparePage::promptWorkflowExportPdf() { promptExportPdf(); }
bool TextComparePage::openWorkflowPair(const QString& leftPath, const QString& rightPath, bool autoStart) { Q_UNUSED(autoStart); openPair(leftPath, rightPath); return true; }
bool TextComparePage::openWorkflowPairAtLine(const QString& leftPath, const QString& rightPath, bool rightSide, quint64 line1Based)
{
    pendingJumpRightSide_ = rightSide;
    pendingJumpLine1Based_ = line1Based;
    if (leftPath.isEmpty() != rightPath.isEmpty()) {
        previewSingleSide(leftPath.isEmpty(), leftPath.isEmpty() ? rightPath : leftPath);
        return true;
    }
    openPair(leftPath, rightPath);
    return true;
}
bool TextComparePage::previewWorkflowSingleSide(bool rightSide, const QString& path) { previewSingleSide(rightSide, path); return true; }
bool TextComparePage::enterWorkflowClipboardMode() { enterClipboardMode(); return true; }
bool TextComparePage::canPrint() const { return !isComparisonRunning() && comparisonAvailable_; }
void TextComparePage::recompare() { if (canRecompare()) acts_.recompare->trigger(); }
void TextComparePage::cancelCompare() { requestCancel(); }
void TextComparePage::refreshViewportHighlights() { if (previewDocumentsLoaded_ && !differences_.isEmpty() && !edit_->applyingInlineDocument()) applyDifferenceHighlights(currentDifference_, false); if (acts_.wordWrap && acts_.wordWrap->isChecked()) scheduleWrapHeightSync(); }
void TextComparePage::scheduleWrapHeightSync() { if (!wrapSyncTimer_) return; if (!acts_.wordWrap || !acts_.wordWrap->isChecked()) { wrapSyncTimer_->stop(); visual_->syncSoftWrapHeights(); } else wrapSyncTimer_->start(16); }
