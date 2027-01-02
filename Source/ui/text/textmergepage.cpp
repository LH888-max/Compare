#include "textmergepage.h"
#include "structuredmergepanel.h"
#include "textmergestatecontroller.h"
#include "textmergevisualcontroller.h"
#include "textcodec.h"
#include "textdetailbar.h"
#include "textdiffribbon.h"
#include "textfindbar.h"
#include "textmergewidgets.h"
#include "textminimapwidget.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "diffoverviewwidget.h"
#include "emptystateoverlay.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "textimportancerulespanel.h"
#include "toggleswitch.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAction>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollBar>
#include <QShortcut>
#include <QSizePolicy>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableView>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>


TextMergePage::TextMergePage(const QString& basePath,
                                 const QString& leftPath,
                                 const QString& rightPath,
                                 QWidget* parent,
                                 const workflowux::AppMenus& menus)
    : QWidget(parent), state_(std::make_unique<TextMergeStateController>()),
      baseEdit_(new QLineEdit(basePath, this)), leftEdit_(new QLineEdit(leftPath, this)), rightEdit_(new QLineEdit(rightPath, this)),
      baseButton_(new QPushButton(i18n::tr("浏览"), this)), leftButton_(new QPushButton(i18n::tr("浏览"), this)), rightButton_(new QPushButton(i18n::tr("浏览"), this)),
      ignoreWhitespaceCheck_(new ToggleSwitch(i18n::tr("忽略空白差异"), this)), ignoreCaseCheck_(new ToggleSwitch(i18n::tr("忽略大小写"), this)), ignoreCommentsCheck_(new ToggleSwitch(i18n::tr("忽略注释"), this)),
      ignoreRegexEdit_(new QLineEdit(this)), replacementRulesEdit_(new QLineEdit(this)),
      rulesButton_(new QToolButton(this)), structuredTreeButton_(new QToolButton(this)), minimapButton_(new QToolButton(this)),
      mergeButton_(new QPushButton(i18n::tr("开始合并"), this)), cancelButton_(new QPushButton(i18n::tr("取消"), this)), saveButton_(new QPushButton(i18n::tr("保存结果"), this)),
      mergeAction_(new QAction(i18n::tr("开始合并"), this)), cancelAction_(new QAction(i18n::tr("取消"), this)),
      baseBrowseAction_(new QAction(i18n::tr("选择基准文件..."), this)), leftBrowseAction_(new QAction(i18n::tr("选择左侧文件..."), this)), rightBrowseAction_(new QAction(i18n::tr("选择右侧文件..."), this)),
      saveAction_(new QAction(i18n::tr("保存结果"), this)), pinLeftAction_(new QAction(i18n::tr("锚定左侧当前行到基准"), this)), pinRightAction_(new QAction(i18n::tr("锚定右侧当前行到基准"), this)),
      undoAlignAction_(new QAction(i18n::tr("撤销手工对齐"), this)), clearAlignAction_(new QAction(i18n::tr("清空手工对齐"), this)),
      findAction_(new QAction(i18n::tr("查找..."), this)), replaceAction_(new QAction(i18n::tr("替换..."), this)),
      structuredTreeAction_(new QAction(i18n::tr("结构化树合并视图"), this)),
      mergeSummaryLabel_(new QLabel(this)), syncScrollCheck_(new ToggleSwitch(i18n::tr("同步滚动"), this)),
      previousDiffButton_(new QPushButton(i18n::tr("上一差异"), this)), nextDiffButton_(new QPushButton(i18n::tr("下一差异"), this)),
      diffPositionLabel_(new QLabel(i18n::tr("差异 0 / 0"), this)),
      conflictActionsWidget_(new QWidget(this)), previousConflictButton_(new QPushButton(i18n::tr("上一冲突"), this)), nextConflictButton_(new QPushButton(i18n::tr("下一冲突"), this)),
      conflictPositionLabel_(new QLabel(i18n::tr("冲突 0 / 0"), this)), useBaseButton_(new QPushButton(i18n::tr("基准"), this)), useLeftButton_(new QPushButton(i18n::tr("左侧"), this)),
      useRightButton_(new QPushButton(i18n::tr("右侧"), this)), useBothButton_(new QPushButton(i18n::tr("左+右"), this)), useBothRightFirstButton_(new QPushButton(i18n::tr("右+左"), this)),
      adoptLeftSelectionButton_(new QPushButton(i18n::tr("采左选区"), this)), adoptRightSelectionButton_(new QPushButton(i18n::tr("采右选区"), this)),
      conflictTable_(new QTableView(this)), conflictModel_(new MergeConflictTableModel(this)),
      basePreview_(new MergeCodeEdit(this)), leftPreview_(new MergeCodeEdit(this)),
      rightPreview_(new MergeCodeEdit(this)), outputEdit_(new MergeCodeEdit(this)),
      contentSplitter_(new QSplitter(Qt::Vertical, this)),
      outputEditSyncTimer_(new QTimer(this)), taskHost_(new comparetask::AsyncTaskHost(this))
{
    statusBar_ = new workflowux::ShellStatus(
        i18n::tr("选择左侧和右侧文本文件（基准留空则按两方直接合并）。"), this);
    progressBar_ = statusBar_->progressBar();
    statusLabel_ = statusBar_->messageLabel();
    connect(mergeAction_, &QAction::triggered, this, &TextMergePage::startMerge);
    connect(cancelAction_, &QAction::triggered, this, &TextMergePage::cancelMerge);
    connect(baseBrowseAction_, &QAction::triggered, this, &TextMergePage::browseBase);
    connect(leftBrowseAction_, &QAction::triggered, this, &TextMergePage::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &TextMergePage::browseRight);
    connect(saveAction_, &QAction::triggered, this, &TextMergePage::saveResult);
    if (menus.session.isEmpty()) {
        saveAction_->setShortcut(QKeySequence::Save);
        saveAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        addAction(saveAction_);
    }
    qRegisterMetaType<QVector<textmerge::TextMergeConflict>>("QVector<textmerge::TextMergeConflict>");
    qRegisterMetaType<QVector<textmerge::TextMergeSection>>("QVector<textmerge::TextMergeSection>");
    setWindowTitle(i18n::tr("三方文本合并"));
    resize(1100, 760);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);
    const struct { QObject* obj; const char* name; } kNames[] = {
        {baseEdit_, "basePathEdit"}, {leftEdit_, "leftPathEdit"}, {rightEdit_, "rightPathEdit"},
        {baseButton_, "mergeBaseBrowse"}, {leftButton_, "mergeLeftBrowse"}, {rightButton_, "mergeRightBrowse"},
        {rulesButton_, "mergeRulesToggle"},
        {ignoreWhitespaceCheck_, "mergeIgnoreWhitespace"}, {ignoreCaseCheck_, "mergeIgnoreCase"},
        {ignoreCommentsCheck_, "mergeIgnoreComments"},
        {ignoreRegexEdit_, "mergeIgnoreRegex"}, {replacementRulesEdit_, "mergeReplacementRules"},
        {previousDiffButton_, "previousMergeDiffButton"}, {nextDiffButton_, "nextMergeDiffButton"},
        {diffPositionLabel_, "mergeDiffPositionLabel"},
        {pinLeftAction_, "mergePinLeftAction"}, {pinRightAction_, "mergePinRightAction"},
        {undoAlignAction_, "mergeUndoAlignAction"}, {clearAlignAction_, "mergeClearAlignAction"},
        {mergeButton_, "mergeButton"}, {cancelButton_, "mergeCancelButton"}, {saveButton_, "mergeSaveButton"},
        {progressBar_, "mergeProgress"}, {statusLabel_, "mergeStatus"}, {outputEdit_, "mergeOutputEdit"},
        {conflictActionsWidget_, "mergeConflictActions"},
        {previousConflictButton_, "previousConflictButton"}, {nextConflictButton_, "nextConflictButton"},
        {conflictPositionLabel_, "conflictPositionLabel"},
        {useBaseButton_, "useBaseConflictButton"}, {useLeftButton_, "useLeftConflictButton"},
        {useRightButton_, "useRightConflictButton"}, {useBothButton_, "useBothConflictButton"},
        {useBothRightFirstButton_, "useBothRightFirstConflictButton"},
        {adoptLeftSelectionButton_, "mergeAdoptLeftSelectionButton"},
        {adoptRightSelectionButton_, "mergeAdoptRightSelectionButton"},
        {mergeSummaryLabel_, "mergeSummaryLabel"}, {syncScrollCheck_, "mergeSyncScrollCheck"},
        {conflictTable_, "conflictTable"}, {basePreview_, "mergeBasePreview"},
        {leftPreview_, "mergeLeftPreview"}, {rightPreview_, "mergeRightPreview"},
    };
    for (const auto& entry : kNames) entry.obj->setObjectName(QString::fromLatin1(entry.name));
    baseEdit_->setPlaceholderText(i18n::tr("可选：留空则按两方文件直接合并"));
    ignoreCommentsCheck_->setToolTip(i18n::tr("合并时忽略常见语言注释差异（//、/* */、#、--）"));
    pinLeftAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+L")));
    pinLeftAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    pinLeftAction_->setToolTip(i18n::tr("将左侧光标所在行与基准光标所在行强制对齐，点击开始合并后生效"));
    pinRightAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+R")));
    pinRightAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    pinRightAction_->setToolTip(i18n::tr("将右侧光标所在行与基准光标所在行强制对齐，点击开始合并后生效"));
    connect(pinLeftAction_, &QAction::triggered, this, [this]() { pinCurrentLine(false); });
    connect(pinRightAction_, &QAction::triggered, this, [this]() { pinCurrentLine(true); });
    connect(undoAlignAction_, &QAction::triggered, this, &TextMergePage::undoAnchor);
    connect(clearAlignAction_, &QAction::triggered, this, &TextMergePage::clearAnchors);
    mergeSummaryLabel_->setProperty("role", QStringLiteral("mutedHint"));
    mergeSummaryLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    mergeSummaryLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    syncScrollCheck_->setChecked(true);
    syncScrollCheck_->setToolTip(i18n::tr("滚动任意源窗格时，按对齐段落同步滚动其余源窗格"));
    for (QPushButton* btn : {previousDiffButton_, nextDiffButton_, previousConflictButton_, nextConflictButton_,
                             useBaseButton_, useLeftButton_, useRightButton_, useBothButton_, useBothRightFirstButton_,
                             adoptLeftSelectionButton_, adoptRightSelectionButton_}) {
        btn->setProperty("compactAction", true);
    }
    previousDiffButton_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    nextDiffButton_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    previousDiffButton_->setToolTip(i18n::tr("跳转到上一处差异（含自动合并与冲突，F7）"));
    nextDiffButton_->setToolTip(i18n::tr("跳转到下一处差异（含自动合并与冲突，F8）"));
    previousConflictButton_->setToolTip(i18n::tr("跳转到上一处待解冲突 (Shift+F7)"));
    nextConflictButton_->setToolTip(i18n::tr("跳转到下一处待解冲突 (Shift+F8)"));
    diffPositionLabel_->setProperty("role", QStringLiteral("mutedHint"));
    useLeftButton_->setToolTip(i18n::tr("采用左侧内容 (Alt+L)"));
    useBaseButton_->setToolTip(i18n::tr("采用基准内容 (Alt+B)"));
    useRightButton_->setToolTip(i18n::tr("采用右侧内容 (Alt+R)"));
    adoptLeftSelectionButton_->setToolTip(i18n::tr("将左侧预览中选中的文本（未选则取当前行）采用到当前冲突或合并结果光标处"));
    adoptRightSelectionButton_->setToolTip(i18n::tr("将右侧预览中选中的文本（未选则取当前行）采用到当前冲突或合并结果光标处"));
    mergeButton_->setProperty("primaryAction", true);
    mergeButton_->setIcon(apptheme::icon(apptheme::IconId::Play));
    cancelButton_->setProperty("dangerAction", true);
    cancelButton_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    saveButton_->setIcon(apptheme::icon(apptheme::IconId::Save));
    rulesButton_->setIcon(apptheme::icon(apptheme::IconId::Rules));
    previousConflictButton_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    nextConflictButton_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    statusLabel_->setProperty("statusRole", true);

    rulesButton_->setText(i18n::tr("规则"));
    rulesButton_->setToolTip(i18n::tr("显示或隐藏合并规则"));
    rulesButton_->setCheckable(true);
    workflowux::setDisclosureButton(rulesButton_, false, i18n::tr("规则"));
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    cancelButton_->setEnabled(false);
    saveButton_->setEnabled(false);
    saveAction_->setEnabled(false);
    outputEdit_->setPlaceholderText(i18n::tr("合并结果将在这里显示；可以直接编辑或点击左侧来源条切换采纳。"));
    outputEdit_->setLineWrapMode(QPlainTextEdit::NoWrap);
    outputEdit_->setSourceBarEnabled(true);
    const QFont fixedFont = apptheme::monoFont();
    for (MergeCodeEdit* preview : {basePreview_, leftPreview_, rightPreview_}) {
        preview->setReadOnly(true);
        preview->setLineWrapMode(QPlainTextEdit::NoWrap);
        preview->setProperty("flushViewport", true);
        preview->setFont(fixedFont);
    }
    outputEdit_->setProperty("flushViewport", true);
    outputEdit_->setFont(fixedFont);
    const struct { QPushButton* btn; const char* seq; } kScopedChoiceShortcuts[] = {
        {useLeftButton_, "Alt+L"},
        {useBaseButton_, "Alt+B"},
        {useRightButton_, "Alt+R"},
        {useBothButton_, "Alt+Shift+B"},
        {useBothRightFirstButton_, "Alt+Shift+V"},
    };
    for (const auto& entry : kScopedChoiceShortcuts) {
        auto* sc = new QShortcut(QKeySequence(QString::fromLatin1(entry.seq)), this);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, this, [btn = entry.btn]() {
            if (btn && btn->isEnabled()) btn->click();
        });
    }
    useBothButton_->setToolTip(i18n::tr("采用两侧：先左侧后右侧 (Alt+Shift+B)"));
    useBothRightFirstButton_->setToolTip(i18n::tr("采用两侧：先右侧后左侧 (Alt+Shift+V)"));

    conflictActionsWidget_->setProperty("flatActionBar", true);
    auto* conflictActionsLayout = new QHBoxLayout(conflictActionsWidget_);
    conflictActionsLayout->setContentsMargins(8, 3, 8, 3); conflictActionsLayout->setSpacing(4);
    for (QWidget* w : QWidgetList{useLeftButton_, useBaseButton_, useRightButton_, useBothButton_,
                                  useBothRightFirstButton_, adoptLeftSelectionButton_, adoptRightSelectionButton_}) {
        conflictActionsLayout->addWidget(w);
    }
    conflictActionsLayout->addStretch(1);
    conflictActionsLayout->addWidget(conflictPositionLabel_);
    conflictActionsLayout->addWidget(previousConflictButton_);
    conflictActionsLayout->addWidget(nextConflictButton_);
    conflictActionsWidget_->hide();

    auto* paths = new QWidget(this);
    paths->setObjectName(QStringLiteral("mergePathBar"));
    pathLayout_ = new QGridLayout(paths);
    pathLayout_->setContentsMargins(0, 0, 0, 0);
    pathLayout_->setHorizontalSpacing(6);
    pathLayout_->setVerticalSpacing(3);
    leftReadOnlyButton_ = workflowux::createReadOnlyLockButton(
        i18n::tr("左侧文件"), QStringLiteral("mergeLeftReadOnlyLock"), paths);
    rightReadOnlyButton_ = workflowux::createReadOnlyLockButton(
        i18n::tr("右侧文件"), QStringLiteral("mergeRightReadOnlyLock"), paths);
    outputReadOnlyButton_ = workflowux::createReadOnlyLockButton(
        i18n::tr("合并输出"), QStringLiteral("mergeOutputReadOnlyLock"), this);
    leftPathField_ = textmergewidgets::createPathField(i18n::tr("左侧"), i18n::tr("左侧修改"), leftEdit_, leftButton_, paths, leftReadOnlyButton_);
    basePathField_ = textmergewidgets::createPathField(i18n::tr("基准"), i18n::tr("基准文件"), baseEdit_, baseButton_, paths);
    rightPathField_ = textmergewidgets::createPathField(i18n::tr("右侧"), i18n::tr("右侧修改"), rightEdit_, rightButton_, paths, rightReadOnlyButton_);
    connect(leftReadOnlyButton_, &QToolButton::toggled, this, [this](bool locked) {
        applyReadOnlyLockStates();
        statusLabel_->setText(locked ? i18n::tr("左侧源路径已设为只读锁定。") : i18n::tr("已解除左侧源路径只读锁定。"));
    });
    connect(rightReadOnlyButton_, &QToolButton::toggled, this, [this](bool locked) {
        applyReadOnlyLockStates();
        statusLabel_->setText(locked ? i18n::tr("右侧源路径已设为只读锁定。") : i18n::tr("已解除右侧源路径只读锁定。"));
    });
    connect(outputReadOnlyButton_, &QToolButton::toggled, this, [this](bool locked) {
        applyReadOnlyLockStates();
        statusLabel_->setText(locked ? i18n::tr("合并结果区已设为只读锁定。") : i18n::tr("已解除合并结果区只读锁定。"));
    });
    basePathField_->setObjectName(QStringLiteral("mergeBasePathField"));
    leftPathField_->setObjectName(QStringLiteral("mergeLeftPathField"));
    rightPathField_->setObjectName(QStringLiteral("mergeRightPathField"));
    updatePathLayout();

    rulesDialog_ = new SessionRulesDialog(i18n::tr("文本合并规则"), this);
    rulesDialog_->setObjectName(QStringLiteral("textMergeRulesDialog"));
    auto* rulesTab = new QWidget(rulesDialog_);
    auto* rulesLayout = new QVBoxLayout(rulesTab);
    rulesLayout->setContentsMargins(0, 0, 0, 0);
    rulesLayout->setSpacing(8);
    rulesLayout->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("文本合并规则"), {
        ignoreWhitespaceCheck_, ignoreCaseCheck_, ignoreCommentsCheck_
    }, rulesTab));
    rulesDialog_->addTab(i18n::tr("合并规则"), rulesTab);
    TextImportanceRulesPanel::BackingControls mergeImpBacking;
    mergeImpBacking.ignoreRegexBacking = ignoreRegexEdit_;
    mergeImpBacking.replacementBacking = replacementRulesEdit_;
    auto* mergeImpPanel = new TextImportanceRulesPanel(mergeImpBacking, rulesDialog_);
    mergeImpPanel->setObjectName(QStringLiteral("mergeImportanceRulesPanel"));
    rulesDialog_->addTab(i18n::tr("重要度与替换"), mergeImpPanel);
    auto* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    sessionAdvancedRow->hide();

    auto* options = new ResponsiveCommandBar(QStringLiteral("mergeCommandBar"), this);
    options->addButton(mergeButton_, ResponsiveCommandBar::Essential, i18n::tr("合并"));
    options->addButton(cancelButton_, ResponsiveCommandBar::Essential, i18n::tr("取消"));
    workflowux::bindReloadCancelSlot(mergeButton_, cancelButton_, false);
    options->addSeparator(ResponsiveCommandBar::Secondary);
    options->addButton(previousDiffButton_, ResponsiveCommandBar::Essential, i18n::tr("上一差异"));
    options->addButton(nextDiffButton_, ResponsiveCommandBar::Essential, i18n::tr("下一差异"));
    options->addAuxiliaryWidget(diffPositionLabel_, ResponsiveCommandBar::WideOnly);
    options->addSeparator(ResponsiveCommandBar::Secondary);
    options->addButton(rulesButton_, ResponsiveCommandBar::Secondary, i18n::tr("规则"));
    auto* textViewBtn = new QToolButton(this);
    textViewBtn->setObjectName(QStringLiteral("mergeTextViewToggle"));
    textViewBtn->setText(i18n::tr("文本"));
    textViewBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    textViewBtn->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    textViewBtn->setIconSize(QSize(14, 14));
    textViewBtn->setCheckable(true);
    textViewBtn->setChecked(true);
    textViewBtn->setProperty("filterPill", true);
    textViewBtn->setToolTip(i18n::tr("三方文本行级合并视图"));
    structuredTreeButton_->setObjectName(QStringLiteral("mergeStructuredTreeToggle"));
    structuredTreeButton_->setText(i18n::tr("结构化树"));
    structuredTreeButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    structuredTreeButton_->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    structuredTreeButton_->setIconSize(QSize(14, 14));
    structuredTreeButton_->setCheckable(true);
    structuredTreeButton_->setProperty("filterPill", true);
    structuredTreeButton_->setToolTip(i18n::tr("切换 JSON / YAML / TOML / XML / INI 树级三方结构化语义合并视图"));
    structuredTreeAction_->setObjectName(QStringLiteral("mergeStructuredTreeAction"));
    structuredTreeAction_->setCheckable(true);
    auto* viewSeg = new SegmentedGroup(this);
    viewSeg->setObjectName(QStringLiteral("textMergeViewSegment"));
    viewSeg->setButtons({textViewBtn, structuredTreeButton_});
    connect(textViewBtn, &QToolButton::clicked, this, [this]() {
        if (structuredTreeButton_->isChecked()) structuredTreeButton_->setChecked(false);
        else setStructuredTreeMode(false);
    });
    connect(structuredTreeButton_, &QToolButton::toggled, this, [textViewBtn](bool checked) {
        if (textViewBtn) textViewBtn->setChecked(!checked);
    });
    options->addWidget(viewSeg);
    minimapButton_->setObjectName(QStringLiteral("mergeMinimapToggle"));
    minimapButton_->setText(i18n::tr("代码缩略图"));
    minimapButton_->setIcon(apptheme::icon(apptheme::IconId::FilterContext));
    minimapButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    minimapButton_->setIconSize(QSize(14, 14));
    minimapButton_->setCheckable(true);
    minimapButton_->setProperty("sectionToggle", true);
    minimapButton_->setToolTip(i18n::tr("一键显示或隐藏合并结果代码缩略图"));
    options->addButton(minimapButton_, ResponsiveCommandBar::WideOnly, i18n::tr("代码缩略图"));
    options->addStretch(1);
    options->addButton(saveButton_, ResponsiveCommandBar::WideOnly);

    sourceSplitter_ = new QSplitter(Qt::Horizontal, this);
    sourceSplitter_->setObjectName(QStringLiteral("mergeSourceSplitter"));
    sourceSplitter_->setChildrenCollapsible(false);
    sourceSplitter_->setHandleWidth(18);
    const auto makeProvBadge = [this](const QString& objName) {
        auto* badge = new QLabel(i18n::tr("来源"), this);
        badge->setObjectName(objName);
        badge->setProperty("role", QStringLiteral("keyCap"));
        badge->hide();
        return badge;
    };
    QLabel* leftProvBadge = makeProvBadge(QStringLiteral("mergeLeftProvenanceBadge"));
    QLabel* baseProvBadge = makeProvBadge(QStringLiteral("mergeBaseProvenanceBadge"));
    QLabel* rightProvBadge = makeProvBadge(QStringLiteral("mergeRightProvenanceBadge"));
    sourceSplitter_->addWidget(textmergewidgets::createSourcePane(
        i18n::tr("左侧修改 (L)"), leftPreview_, sourceSplitter_, nullptr, leftProvBadge));
    sourceSplitter_->addWidget(textmergewidgets::createSourcePane(
        i18n::tr("基准文件 (B)"), basePreview_, sourceSplitter_, nullptr, baseProvBadge));
    sourceSplitter_->addWidget(textmergewidgets::createSourcePane(
        i18n::tr("右侧修改 (R)"), rightPreview_, sourceSplitter_, nullptr, rightProvBadge));
    sourceSplitter_->setStretchFactor(0, 1);
    sourceSplitter_->setStretchFactor(1, 1);
    sourceSplitter_->setStretchFactor(2, 1);
    MergeDiffGutter* leftBaseGutter = nullptr;
    MergeDiffGutter* baseRightGutter = nullptr;
    if (QSplitterHandle* h1 = sourceSplitter_->handle(1)) {
        auto* hl = new QVBoxLayout(h1);
        hl->setContentsMargins(0, 0, 0, 0);
        leftBaseGutter = new MergeDiffGutter(leftPreview_, basePreview_, false, h1);
        hl->addWidget(leftBaseGutter);
    }
    if (QSplitterHandle* h2 = sourceSplitter_->handle(2)) {
        auto* hl = new QVBoxLayout(h2);
        hl->setContentsMargins(0, 0, 0, 0);
        baseRightGutter = new MergeDiffGutter(basePreview_, rightPreview_, true, h2);
        hl->addWidget(baseRightGutter);
    }
    const auto jumpByRibbonSection = [this](int sectionIndex) {
        const QVector<int> diffs = differenceSectionIndices();
        const int diffIdx = diffs.indexOf(sectionIndex);
        if (diffIdx >= 0) selectDifference(diffIdx);
    };
    for (MergeDiffGutter* g : {leftBaseGutter, baseRightGutter}) {
        if (!g) continue;
        g->setSelectHandler(jumpByRibbonSection);
        g->setResetSplitHandler([this]() { updatePathLayout(); });
    }
    connect(sourceSplitter_, &QSplitter::splitterMoved, this, [this](int, int) {
        updatePathLayout();
        if (visual_) visual_->refreshDiffGutters(-2);
    });

    contentSplitter_->setObjectName(QStringLiteral("mergeContentSplitter"));
    contentSplitter_->addWidget(sourceSplitter_);
    outputMinimap_ = new TextMinimapWidget(outputEdit_, true, this);
    outputMinimap_->setObjectName(QStringLiteral("mergeOutputMinimap"));
    QWidget* outputHeaderTools = new QWidget(contentSplitter_);
    auto* outputHeaderToolsLay = new QHBoxLayout(outputHeaderTools);
    outputHeaderToolsLay->setContentsMargins(0, 0, 0, 0);
    outputHeaderToolsLay->setSpacing(6);
    outputHeaderToolsLay->addWidget(outputReadOnlyButton_);
    outputHeaderToolsLay->addWidget(syncScrollCheck_);
    QWidget* outputPane = textmergewidgets::createSourcePane(
        i18n::tr("合并结果（可编辑）"), outputEdit_, contentSplitter_, mergeSummaryLabel_, outputHeaderTools, outputMinimap_);
    outputPane->setObjectName(QStringLiteral("mergeOutputPane"));
    contentSplitter_->addWidget(outputPane);
    contentSplitter_->setChildrenCollapsible(false);
    contentSplitter_->setStretchFactor(0, 1);
    contentSplitter_->setStretchFactor(1, 1);
    contentSplitter_->setSizes(QList<int>() << 1 << 1);
    workflowux::persistSplitter(sourceSplitter_, QStringLiteral("textmerge_sources"));
    workflowux::persistSplitter(contentSplitter_, QStringLiteral("textmerge_content"));

    auto* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    auto* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(3);
    findBar_ = new TextFindBar(sessionContent);
    findBar_->setObjectName(QStringLiteral("mergeFindBar"));
    findBar_->setDiffLinesOnlyVisible(false);
    findBar_->setCustomScopes({
        {i18n::tr("全部窗格"), 0}, {i18n::tr("合并结果"), 1}, {i18n::tr("左侧修改"), 2},
        {i18n::tr("基准文件"), 3}, {i18n::tr("右侧修改"), 4}
    }, 0);
    sessionContentLayout->addWidget(findBar_);
    sessionContentLayout->addWidget(conflictActionsWidget_);

    conflictTablePanel_ = new QFrame(sessionContent);
    conflictTablePanel_->setObjectName(QStringLiteral("mergeConflictTablePanel"));
    conflictTablePanel_->setProperty("surfacePane", true);
    auto* conflictPanelLay = new QVBoxLayout(conflictTablePanel_);
    conflictPanelLay->setContentsMargins(0, 0, 0, 0);
    conflictPanelLay->setSpacing(0);
    auto* conflictHdr = new QWidget(conflictTablePanel_);
    auto* conflictHdrLay = new QHBoxLayout(conflictHdr);
    conflictHdrLay->setContentsMargins(8, 2, 8, 2);
    conflictHdrLay->setSpacing(6);
    auto* conflictHdrTitle = new QLabel(i18n::tr("冲突列表"), conflictHdr);
    conflictHdrTitle->setProperty("paneHeader", true);
    auto* conflictCloseBtn = new QToolButton(conflictHdr);
    conflictCloseBtn->setObjectName(QStringLiteral("mergeConflictTableCloseButton"));
    conflictCloseBtn->setAutoRaise(true);
    conflictCloseBtn->setProperty("compactAction", true);
    conflictCloseBtn->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    conflictCloseBtn->setIconSize(QSize(12, 12));
    conflictCloseBtn->setToolTip(i18n::tr("隐藏冲突列表"));
    conflictHdrLay->addWidget(conflictHdrTitle);
    conflictHdrLay->addStretch(1);
    conflictHdrLay->addWidget(conflictCloseBtn);
    conflictPanelLay->addWidget(conflictHdr);
    conflictPanelLay->addWidget(conflictTable_);
    sessionContentLayout->addWidget(conflictTablePanel_);

    auto* mergeBody = new QWidget(sessionContent);
    mergeBody->setObjectName(QStringLiteral("mergeBodyContainer"));
    auto* mergeBodyLayout = new QHBoxLayout(mergeBody);
    mergeBodyLayout->setContentsMargins(0, 0, 0, 0);
    mergeBodyLayout->setSpacing(1);
    mergeOverview_ = new DiffOverviewWidget(mergeBody);
    mergeOverview_->setObjectName(QStringLiteral("mergeDifferenceOverview"));
    mergeOverview_->setAccessibleName(i18n::tr("三方合并差异概览"));
    mergeOverview_->setToolTip(i18n::tr("全局差异与冲突概览：点击可直接跳转至对应合并区块"));
    mergeOverview_->setFixedWidth(16);
    mergeOverview_->setProperty("textOverviewLineBased", true);
    mergeOverview_->showMarker(true);
    mergeBodyLayout->addWidget(mergeOverview_);
    mergeBodyLayout->addWidget(contentSplitter_, 1);
    emptyOverlay_ = new EmptyStateOverlay(mergeBody);
    emptyOverlay_->setIcon(apptheme::IconId::TextMerge);
    emptyOverlay_->setTitle(i18n::tr("开始三方文本合并"));
    emptyOverlay_->setDescription(i18n::tr("拖入左侧、基准、右侧文件（或留空基准进行两方合并），快速解决冲突并保存"));
    emptyOverlay_->setAction(i18n::tr("选择左侧文件"), [this]() { browseLeft(); });
    emptyOverlay_->attachTo(mergeBody);
    mergeViewStack_ = new QStackedWidget(sessionContent);
    mergeViewStack_->setObjectName(QStringLiteral("mergeViewStack"));
    mergeViewStack_->addWidget(mergeBody);
    structuredMergePanel_ = new StructuredMergePanel(mergeViewStack_);
    mergeViewStack_->addWidget(structuredMergePanel_);
    mergeViewStack_->setCurrentIndex(0);
    sessionContentLayout->addWidget(mergeViewStack_, 1);

    detailBar_ = new TextDetailBar(sessionContent);
    detailBar_->setObjectName(QStringLiteral("mergeTextDetailBar"));
    auto* detailHeader = new QWidget(sessionContent);
    detailHeader->setObjectName(QStringLiteral("mergeTextDetailHeader"));
    auto* detailHeaderLay = new QHBoxLayout(detailHeader);
    detailHeaderLay->setContentsMargins(8, 2, 8, 2);
    detailHeaderLay->setSpacing(6);
    auto* detailTitle = new QLabel(i18n::tr("行内字符对齐详情"), detailHeader);
    detailTitle->setProperty("paneHeader", true);
    detailHeaderLay->addWidget(detailTitle);
    detailHeaderLay->addWidget(detailBar_->movedBadge());
    detailHeaderLay->addStretch(1);
    auto* detailModeSeg = new SegmentedGroup(detailHeader);
    detailModeSeg->setObjectName(QStringLiteral("mergeTextDetailModeSegment"));
    detailModeSeg->setButtons({detailBar_->alignModeButton(), detailBar_->hexModeButton()});
    detailHeaderLay->addWidget(detailModeSeg);
    auto* detailCloseBtn = new QToolButton(detailHeader);
    detailCloseBtn->setObjectName(QStringLiteral("mergeTextDetailCloseButton"));
    detailCloseBtn->setAutoRaise(true);
    detailCloseBtn->setProperty("compactAction", true);
    detailCloseBtn->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    detailCloseBtn->setIconSize(QSize(12, 12));
    detailCloseBtn->setToolTip(i18n::tr("隐藏行内字符对齐详情"));
    detailHeaderLay->addWidget(detailCloseBtn);
    auto* detailWrap = new QFrame(sessionContent);
    detailWrap->setObjectName(QStringLiteral("mergeTextDetailContainer"));
    detailWrap->setProperty("surfacePane", true);
    auto* detailWrapLay = new QVBoxLayout(detailWrap);
    detailWrapLay->setContentsMargins(0, 0, 0, 0);
    detailWrapLay->setSpacing(0);
    detailWrapLay->addWidget(detailHeader);
    detailWrapLay->addWidget(detailBar_);
    detailContainer_ = detailWrap;
    sessionContentLayout->addWidget(detailWrap);
    connect(outputEdit_, &QPlainTextEdit::cursorPositionChanged, this, &TextMergePage::updateMergeDetailBar);
    connect(leftPreview_, &QPlainTextEdit::cursorPositionChanged, this, &TextMergePage::updateMergeDetailBar);
    connect(rightPreview_, &QPlainTextEdit::cursorPositionChanged, this, &TextMergePage::updateMergeDetailBar);

    TextMergeVisualPanes visualPanes{
        baseEdit_, leftEdit_, rightEdit_, basePreview_, leftPreview_, rightPreview_,
        outputEdit_, ignoreWhitespaceCheck_, ignoreCaseCheck_, syncScrollCheck_,
        mergeOverview_, outputMinimap_, mergeSummaryLabel_, findBar_,
        leftBaseGutter, baseRightGutter, leftProvBadge, baseProvBadge, rightProvBadge};
    visual_ = std::make_unique<TextMergeVisualController>(visualPanes);
    visual_->initSyntaxHighlighters();
    visual_->configureConflictTable(conflictTable_, conflictModel_);
    workflowux::persistHeaderWidths(conflictTable_->horizontalHeader(),
                                    QStringLiteral("textmerge_conflicts_hdr"));

    connect(mergeOverview_, &DiffOverviewWidget::differenceActivated, this, [this](int idx) {
        visual_->scrollToOverviewDifference(idx);
    });
    connect(mergeOverview_, &DiffOverviewWidget::logicalOffsetActivated, this, [this](quint64 line0) {
        visual_->scrollToOverviewLine(line0);
    });

    auto* sessionHeader = new workflowux::CompareShellHeader(options, paths, this);
    sessionHeader->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    sessionHeader->addExtension(sessionAdvancedRow);
    shell_ = new workflowux::CompareShell(sessionHeader, sessionContent, statusBar_, this);

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, mergeAction_}, {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, baseBrowseAction_}, {QString(), nullptr, leftBrowseAction_},
                          {QString(), nullptr, rightBrowseAction_}, {QString(), nullptr, saveAction_}};
    const auto buttonAction = [this](const QString& label, QAbstractButton* button) {
        QAction* action = new QAction(label, this);
        connect(action, &QAction::triggered, button, &QPushButton::click);
        return action;
    };
    findAction_->setObjectName(QStringLiteral("mergeFindAction"));
    findAction_->setShortcut(QKeySequence::Find);
    findAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    workflowux::bindCustomShortcut(findAction_, QStringLiteral("find"), QKeySequence::Find);
    addAction(findAction_);
    replaceAction_->setObjectName(QStringLiteral("mergeReplaceAction"));
    replaceAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+H")));
    replaceAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    workflowux::bindCustomShortcut(replaceAction_, QStringLiteral("replace"), QKeySequence(QStringLiteral("Ctrl+H")));
    addAction(replaceAction_);
    connect(findAction_, &QAction::triggered, this, [this]() { visual_->openFindBar(false); });
    connect(replaceAction_, &QAction::triggered, this, [this]() { visual_->openFindBar(true); });
    const auto bindFindSc = [this](const QKeySequence& seq, bool back) {
        auto* sc = new QShortcut(seq, this);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, this, [this, back]() {
            if (findBar_->isVisible() && !findBar_->needle().isEmpty()) visual_->runFind(back);
            else visual_->openFindBar(false);
        });
    };
    bindFindSc(QKeySequence(Qt::Key_F3), false);
    bindFindSc(QKeySequence(Qt::SHIFT | Qt::Key_F3), true);

    shellCommands.edit = {{QString(), nullptr, buttonAction(i18n::tr("采用基准"), useBaseButton_)},
                          {QString(), nullptr, buttonAction(i18n::tr("采用左侧"), useLeftButton_)},
                          {QString(), nullptr, buttonAction(i18n::tr("采用右侧"), useRightButton_)},
                          {QString(), nullptr, buttonAction(i18n::tr("采用两侧（先左后右）"), useBothButton_)},
                          {QString(), nullptr, buttonAction(i18n::tr("采用两侧（先右后左）"), useBothRightFirstButton_)},
                          {QString(), nullptr, pinLeftAction_}, {QString(), nullptr, pinRightAction_},
                          {QString(), nullptr, undoAlignAction_}, {QString(), nullptr, clearAlignAction_}};
    detailPanelAction_ = workflowux::registerOptionalPanel(
        this, detailContainer_, i18n::tr("行内字符对齐详情"),
        QStringLiteral("textmerge/showDetailPanel"), false, nullptr, detailCloseBtn);
    if (detailPanelAction_) {
        connect(detailPanelAction_, &QAction::toggled, this, [this](bool vis) {
            if (vis) updateMergeDetailBar();
        });
    }
    conflictTableAction_ = workflowux::registerOptionalPanel(
        this, conflictTablePanel_, i18n::tr("冲突列表"),
        QStringLiteral("textmerge/showConflictTable"), false, nullptr, conflictCloseBtn);
    minimapAction_ = workflowux::registerOptionalPanel(
        this, outputMinimap_, i18n::tr("代码缩略图"),
        QStringLiteral("textmerge/showMinimap"), false, minimapButton_);
    if (minimapAction_) {
        connect(minimapAction_, &QAction::toggled, this, [this](bool) { notifyInputsChanged(); });
    }
    auto* syncScrollAction = new QAction(i18n::tr("同步滚动"), this);
    syncScrollAction->setCheckable(true);
    syncScrollAction->setChecked(syncScrollCheck_->isChecked());
    connect(syncScrollAction, &QAction::toggled, syncScrollCheck_, &QCheckBox::setChecked);
    connect(syncScrollCheck_, &QCheckBox::toggled, syncScrollAction, &QAction::setChecked);

    shellCommands.search = {{QString(), nullptr, findAction_}, {QString(), nullptr, replaceAction_},
                            {QString(), nullptr, buttonAction(i18n::tr("上一处差异"), previousDiffButton_)},
                            {QString(), nullptr, buttonAction(i18n::tr("下一处差异"), nextDiffButton_)},
                            {QString(), nullptr, buttonAction(i18n::tr("上一冲突"), previousConflictButton_)},
                            {QString(), nullptr, buttonAction(i18n::tr("下一冲突"), nextConflictButton_)}};
    shellCommands.view = {{QString(), nullptr, detailPanelAction_},
                          {QString(), nullptr, conflictTableAction_},
                          {QString(), nullptr, minimapAction_},
                          {QString(), nullptr, syncScrollAction},
                          {QString(), nullptr, structuredTreeAction_}};
    shellCommands.tools = {{QString(), nullptr, buttonAction(i18n::tr("合并规则"), rulesButton_)},
                           {QString(), nullptr, structuredTreeAction_}};

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell_->layout()), shell_, i18n::tr("三方文本合并"), shellCommands, menus);
    layout->addWidget(shell_, 1);
    statusLabel_->setWordWrap(false);
    statusLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    statusLabel_->setToolTip(statusLabel_->text());

    for (QLineEdit* edit : {baseEdit_, leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, [this]() {
            if (!restoring_ && state_->anchorCount() > 0) clearAnchors();
            notifyInputsChanged();
        });
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) {
                startMerge();
            }
        });
    }
    const auto remergeOnRuleChange = [this]() {
        notifyInputsChanged();
        if (!restoring_ && !busy() && (!rulesDialog_ || !rulesDialog_->isVisible())
            && saveAction_->isEnabled()
            && !state_->hasUnsavedChanges(outputEdit_->document())
            && !leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) {
            startMerge();
        }
    };
    connect(ignoreWhitespaceCheck_, &QCheckBox::toggled, this, remergeOnRuleChange);
    connect(ignoreCaseCheck_, &QCheckBox::toggled, this, remergeOnRuleChange);
    connect(ignoreCommentsCheck_, &QCheckBox::toggled, this, remergeOnRuleChange);
    connect(ignoreRegexEdit_, &QLineEdit::textChanged, this, remergeOnRuleChange);
    connect(replacementRulesEdit_, &QLineEdit::textChanged, this, remergeOnRuleChange);
    if (rulesDialog_) {
        rulesDialog_->setApplyHandler(remergeOnRuleChange);
    }
    syncAnchorActions();
    connect(baseButton_, &QPushButton::clicked, this, &TextMergePage::browseBase);
    connect(leftButton_, &QPushButton::clicked, this, &TextMergePage::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &TextMergePage::browseRight);
    connect(mergeButton_, &QPushButton::clicked, this, &TextMergePage::startMerge);
    connect(cancelButton_, &QPushButton::clicked, this, &TextMergePage::cancelMerge);
    connect(saveButton_, &QPushButton::clicked, this, &TextMergePage::saveResult);
    connect(rulesButton_, &QToolButton::toggled, this, [this](bool visible) {
        if (!rulesDialog_) return;
        workflowux::setDisclosureButton(rulesButton_, visible);
        if (visible) rulesDialog_->openRules();
        else if (rulesDialog_->isVisible()) rulesDialog_->reject();
    });
    connect(structuredTreeButton_, &QToolButton::toggled, this, [this](bool checked) {
        setStructuredTreeMode(checked);
    });
    connect(structuredTreeAction_, &QAction::toggled, this, [this](bool checked) {
        setStructuredTreeMode(checked);
    });
    connect(structuredMergePanel_, &StructuredMergePanel::mergedTextChanged,
            this, &TextMergePage::syncStructuredTreeMergedText);
    connect(structuredMergePanel_, &StructuredMergePanel::statusMessage,
            this, [this](const QString& msg) { statusLabel_->setText(msg); });
    connect(structuredMergePanel_, &StructuredMergePanel::switchToTextRequested,
            this, [this]() { setStructuredTreeMode(false); });
    if (rulesDialog_) {
        connect(rulesDialog_, &QDialog::finished, this, [this](int) {
            if (rulesButton_ && rulesButton_->isChecked()) {
                rulesButton_->setChecked(false);
            }
        });
    }
    connect(conflictTable_, &QTableView::clicked, this, [this](const QModelIndex& index) {
        if (index.isValid()) jumpToConflict(index.row(), index.column());
    });
    connect(conflictTable_, &QTableView::doubleClicked, this, [this](const QModelIndex& index) {
        if (index.isValid()) jumpToConflict(index.row(), index.column());
    });
    outputEdit_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(outputEdit_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        visual_->showOutputContextMenu(
            this, pos, useLeftButton_->isEnabled(), useBaseButton_->isEnabled(),
            [this](MergeConflictChoice c) { applyConflictChoice(c); },
            [this]() { previousDifference(); },
            [this]() { nextDifference(); },
            [this]() { previousConflict(); },
            [this]() { nextConflict(); });
    });
    connect(findBar_, &TextFindBar::findRequested, this, [this](bool back) { visual_->runFind(back); });
    connect(findBar_, &TextFindBar::replaceRequested, this, [this](bool all) { visual_->runReplace(all, busy()); });
    connect(findBar_, &TextFindBar::criteriaChanged, this, [this]() { visual_->updateFindSummary(); });
    connect(findBar_, &TextFindBar::closed, this, [this]() {
        visual_->clearSearchHighlights();
        outputEdit_->setFocus();
    });
    connect(outputEdit_, &MergeCodeEdit::gutterSourceClicked, this, &TextMergePage::handleOutputGutterClick);
    connect(outputEdit_, &MergeCodeEdit::gutterContextMenuRequested, this, &TextMergePage::showOutputGutterMenu);
    connect(outputEdit_, &MergeCodeEdit::conflictInlineActionClicked, this, [this](int blockNumber, int choiceCode) {
        if (busy() || blockNumber < 0) return;
        const int secIdx = outputEdit_->sectionIndexAtBlock(blockNumber);
        if (secIdx < 0 || secIdx >= state_->trackedSections().size()) return;
        MergeConflictChoice choice = MergeConflictChoice::UseLeft;
        switch (choiceCode) {
        case 0: choice = MergeConflictChoice::UseBase; break;
        case 1: choice = MergeConflictChoice::UseLeft; break;
        case 2: choice = MergeConflictChoice::UseRight; break;
        case 3: choice = MergeConflictChoice::UseBoth; break;
        case 4: choice = MergeConflictChoice::UseBothRightFirst; break;
        default: return;
        }
        applySectionChoice(secIdx, choice);
    });
    connect(outputEdit_, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
        if (!state_ || state_->updatingOutput() || busy() || !visual_) return;
        const int blk = outputEdit_->textCursor().blockNumber();
        visual_->highlightProvenanceForOutputBlock(*state_, blk, this, statusLabel_);
    });
    for (MergeCodeEdit* src : {basePreview_, leftPreview_, rightPreview_}) {
        connect(src->verticalScrollBar(), &QScrollBar::valueChanged, this, [this, src](int) {
            visual_->syncSourceScrollFrom(*state_, src);
        });
        connect(src->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this, src](int) {
            visual_->syncSourceHScrollFrom(src);
        });
    }
    connect(previousDiffButton_, &QPushButton::clicked, this, &TextMergePage::previousDifference);
    connect(nextDiffButton_, &QPushButton::clicked, this, &TextMergePage::nextDifference);
    connect(previousConflictButton_, &QPushButton::clicked, this, &TextMergePage::previousConflict);
    connect(nextConflictButton_, &QPushButton::clicked, this, &TextMergePage::nextConflict);
    auto* prevConflictSc = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F7), this);
    prevConflictSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(prevConflictSc, &QShortcut::activated, this, [this]() {
        if (previousConflictButton_->isEnabled()) previousConflictButton_->click();
    });
    auto* nextConflictSc = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F8), this);
    nextConflictSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(nextConflictSc, &QShortcut::activated, this, [this]() {
        if (nextConflictButton_->isEnabled()) nextConflictButton_->click();
    });
    const struct { QPushButton* btn; void (TextMergePage::*slot)(); } kChoiceBtns[] = {
        {useBaseButton_, &TextMergePage::useBaseConflict},
        {useLeftButton_, &TextMergePage::useLeftConflict},
        {useRightButton_, &TextMergePage::useRightConflict},
        {useBothButton_, &TextMergePage::useBothConflict},
        {useBothRightFirstButton_, &TextMergePage::useBothRightFirstConflict},
    };
    for (const auto& entry : kChoiceBtns) connect(entry.btn, &QPushButton::clicked, this, entry.slot);
    connect(adoptLeftSelectionButton_, &QPushButton::clicked, this, [this]() { adoptSelectionFrom(false); });
    connect(adoptRightSelectionButton_, &QPushButton::clicked, this, [this]() { adoptSelectionFrom(true); });
    connect(outputEdit_->document(), &QTextDocument::contentsChange,
            this, [this](int pos, int rem, int add) {
        state_->onOutputContentsChange(outputEdit_->document(), pos, rem, add);
    });
    outputEditSyncTimer_->setSingleShot(true);
    outputEditSyncTimer_->setInterval(60);
    connect(outputEditSyncTimer_, &QTimer::timeout, this, &TextMergePage::syncUiAfterOutputEdit);
    connect(outputEdit_->document(), &QTextDocument::contentsChanged, this, [this]() {
        if (!state_->updatingOutput()
            && (!state_->trackedConflicts().isEmpty() || !state_->trackedSections().isEmpty())) {
            if (outputEdit_->document()->blockCount() <= 1500
                && state_->trackedSections().size() <= 256) {
                outputEditSyncTimer_->stop();
                syncUiAfterOutputEdit();
            } else {
                outputEditSyncTimer_->start();
            }
        }
    });
    connect(outputEdit_->document(), &QTextDocument::modificationChanged, this, [this](bool) {
        notifyDirty();
    });
    workflowux::configureExport(saveButton_, i18n::tr("将当前可编辑合并结果保存到目标文件"));
    workflowux::installStandardShortcuts(
        this, mergeButton_, cancelButton_, previousDiffButton_, nextDiffButton_,
        [this]() {
            if (findBar_ && findBar_->isVisible()) {
                findBar_->closeBar();
                return true;
            }
            return false;
        });
    workflowux::installLinkedFontZoom(this, {basePreview_, leftPreview_, rightPreview_, outputEdit_});
    workflowux::setTabSequence({leftEdit_, leftButton_, baseEdit_, baseButton_,
                                rightEdit_, rightButton_, mergeButton_, cancelButton_,
                                rulesButton_, saveButton_, previousConflictButton_,
                                nextConflictButton_, outputEdit_});
    for (int i = 0; i < 3; ++i) {
        previewHosts_[i] = new comparetask::AsyncTaskHost(this);
    }
    updateConflictControls();
    updateStructuredTreeAvailability();
    loadSourcePreview(basePath, basePreview_);
    loadSourcePreview(leftPath, leftPreview_);
    loadSourcePreview(rightPath, rightPreview_);
    setRunning(false);
    const auto syncEmptyOverlay = [this]() {
        if (!emptyOverlay_) return;
        const bool isEmpty = !busy()
            && baseEdit_->text().trimmed().isEmpty()
            && leftEdit_->text().trimmed().isEmpty()
            && rightEdit_->text().trimmed().isEmpty()
            && outputEdit_->document()->isEmpty();
        emptyOverlay_->setVisible(isEmpty);
    };
    syncEmptyOverlay();
    for (QLineEdit* ed : {baseEdit_, leftEdit_, rightEdit_}) {
        connect(ed, &QLineEdit::textChanged, this, [syncEmptyOverlay](const QString&) { syncEmptyOverlay(); });
    }
    connect(outputEdit_, &QPlainTextEdit::textChanged, this, syncEmptyOverlay);
    scheduleAutoMerge();
}

TextMergePage::~TextMergePage()
{
    if (taskHost_) taskHost_->cancelAndWait();
    for (int i = 0; i < 3; ++i) {
        if (previewHosts_[i]) previewHosts_[i]->cancelAndWait();
    }
}

void TextMergePage::applyPreferences()
{
    workflowux::refreshPagePreferences(this);
    if (detailBar_) detailBar_->refreshTheme();
    if (leftReadOnlyButton_) workflowux::updateReadOnlyLockButton(leftReadOnlyButton_, i18n::tr("左侧文件"), leftReadOnlyButton_->isChecked());
    if (rightReadOnlyButton_) workflowux::updateReadOnlyLockButton(rightReadOnlyButton_, i18n::tr("右侧文件"), rightReadOnlyButton_->isChecked());
    if (outputReadOnlyButton_) workflowux::updateReadOnlyLockButton(outputReadOnlyButton_, i18n::tr("合并输出"), outputReadOnlyButton_->isChecked());
}
