#include "textmergepage.h"
#include "textmergestatecontroller.h"
#include "textmergevisualcontroller.h"
#include "textcodec.h"
#include "textfindbar.h"
#include "textmergewidgets.h"
#include "textminimapwidget.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "diffoverviewwidget.h"
#include "emptystateoverlay.h"
#include "responsivecommandbar.h"
#include "sessionrulesdialog.h"
#include "toggleswitch.h"
#include "workflowux.h"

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
#include <QTableView>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {

inline QString text(const char* value) { return QString::fromUtf8(value); }

} // namespace

TextMergePage::TextMergePage(const QString& basePath,
                                 const QString& leftPath,
                                 const QString& rightPath,
                                 QWidget* parent,
                                 const workflowux::AppMenus& menus)
    : QWidget(parent), state_(std::make_unique<TextMergeStateController>()),
      baseEdit_(new QLineEdit(basePath, this)), leftEdit_(new QLineEdit(leftPath, this)), rightEdit_(new QLineEdit(rightPath, this)),
      baseButton_(new QPushButton(text("浏览"), this)), leftButton_(new QPushButton(text("浏览"), this)), rightButton_(new QPushButton(text("浏览"), this)),
      ignoreWhitespaceCheck_(new ToggleSwitch(text("忽略空白差异"), this)), ignoreCaseCheck_(new ToggleSwitch(text("忽略大小写"), this)), ignoreCommentsCheck_(new ToggleSwitch(text("忽略注释"), this)),
      rulesButton_(new QToolButton(this)), minimapButton_(new QToolButton(this)), rulesWidget_(new QWidget(this)),
      mergeButton_(new QPushButton(text("开始合并"), this)), cancelButton_(new QPushButton(text("取消"), this)), saveButton_(new QPushButton(text("保存结果"), this)),
      mergeAction_(new QAction(text("开始合并"), this)), cancelAction_(new QAction(text("取消"), this)),
      baseBrowseAction_(new QAction(text("选择基准文件..."), this)), leftBrowseAction_(new QAction(text("选择左侧文件..."), this)), rightBrowseAction_(new QAction(text("选择右侧文件..."), this)),
      saveAction_(new QAction(text("保存结果"), this)), pinLeftAction_(new QAction(text("锚定左侧当前行到基准"), this)), pinRightAction_(new QAction(text("锚定右侧当前行到基准"), this)),
      undoAlignAction_(new QAction(text("撤销手工对齐"), this)), clearAlignAction_(new QAction(text("清空手工对齐"), this)),
      findAction_(new QAction(text("查找..."), this)), replaceAction_(new QAction(text("替换..."), this)),
      mergeSummaryLabel_(new QLabel(this)), syncScrollCheck_(new ToggleSwitch(text("同步滚动"), this)),
      conflictActionsWidget_(new QWidget(this)), previousConflictButton_(new QPushButton(text("上一冲突"), this)), nextConflictButton_(new QPushButton(text("下一冲突"), this)),
      conflictPositionLabel_(new QLabel(text("冲突 0 / 0"), this)), useBaseButton_(new QPushButton(text("基准"), this)), useLeftButton_(new QPushButton(text("左侧"), this)),
      useRightButton_(new QPushButton(text("右侧"), this)), useBothButton_(new QPushButton(text("左+右"), this)), useBothRightFirstButton_(new QPushButton(text("右+左"), this)),
      adoptLeftSelectionButton_(new QPushButton(text("采左选区"), this)), adoptRightSelectionButton_(new QPushButton(text("采右选区"), this)),
      conflictTable_(new QTableView(this)), conflictModel_(new MergeConflictTableModel(this)),
      basePreview_(new MergeCodeEdit(this)), leftPreview_(new MergeCodeEdit(this)),
      rightPreview_(new MergeCodeEdit(this)), outputEdit_(new MergeCodeEdit(this)),
      contentSplitter_(new QSplitter(Qt::Vertical, this)),
      outputEditSyncTimer_(new QTimer(this)), taskHost_(new comparetask::AsyncTaskHost(this))
{
    statusBar_ = new workflowux::ShellStatus(
        text("选择左侧和右侧文本文件（基准留空则按两方直接合并）。"), this, false);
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
        workflowux::bindCustomShortcut(saveAction_, QStringLiteral("save"), QKeySequence::Save);
        addAction(saveAction_);
    }
    qRegisterMetaType<QVector<textmerge::TextMergeConflict>>("QVector<textmerge::TextMergeConflict>");
    qRegisterMetaType<QVector<textmerge::TextMergeSection>>("QVector<textmerge::TextMergeSection>");
    setWindowTitle(text("三方文本合并"));
    resize(1100, 760);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);
    const struct { QObject* obj; const char* name; } kNames[] = {
        {baseEdit_, "basePathEdit"}, {leftEdit_, "leftPathEdit"}, {rightEdit_, "rightPathEdit"},
        {baseButton_, "mergeBaseBrowse"}, {leftButton_, "mergeLeftBrowse"}, {rightButton_, "mergeRightBrowse"},
        {rulesButton_, "mergeRulesToggle"}, {rulesWidget_, "mergeRulesWidget"},
        {ignoreWhitespaceCheck_, "mergeIgnoreWhitespace"}, {ignoreCaseCheck_, "mergeIgnoreCase"},
        {ignoreCommentsCheck_, "mergeIgnoreComments"},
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
    baseEdit_->setPlaceholderText(text("可选：留空则按两方文件直接合并"));
    ignoreCommentsCheck_->setToolTip(text("合并时忽略常见语言注释差异（//、/* */、#、--）"));
    pinLeftAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+L")));
    pinLeftAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    pinLeftAction_->setToolTip(text("将左侧光标所在行与基准光标所在行强制对齐，点击开始合并后生效"));
    pinRightAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+R")));
    pinRightAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    pinRightAction_->setToolTip(text("将右侧光标所在行与基准光标所在行强制对齐，点击开始合并后生效"));
    connect(pinLeftAction_, &QAction::triggered, this, [this]() { pinCurrentLine(false); });
    connect(pinRightAction_, &QAction::triggered, this, [this]() { pinCurrentLine(true); });
    connect(undoAlignAction_, &QAction::triggered, this, &TextMergePage::undoAnchor);
    connect(clearAlignAction_, &QAction::triggered, this, &TextMergePage::clearAnchors);
    mergeSummaryLabel_->setProperty("paneMeta", true);
    mergeSummaryLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    mergeSummaryLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    syncScrollCheck_->setChecked(true);
    syncScrollCheck_->setToolTip(text("滚动任意源窗格时，按对齐段落同步滚动其余源窗格"));
    for (QPushButton* btn : {previousConflictButton_, nextConflictButton_, useBaseButton_, useLeftButton_,
                             useRightButton_, useBothButton_, useBothRightFirstButton_,
                             adoptLeftSelectionButton_, adoptRightSelectionButton_}) {
        btn->setProperty("compactAction", true);
    }
    useLeftButton_->setToolTip(text("采用左侧内容 (Alt+L)"));
    useBaseButton_->setToolTip(text("采用基准内容 (Alt+B)"));
    useRightButton_->setToolTip(text("采用右侧内容 (Alt+R)"));
    adoptLeftSelectionButton_->setToolTip(text("将左侧预览中选中的文本（未选则取当前行）采用到当前冲突或合并结果光标处"));
    adoptRightSelectionButton_->setToolTip(text("将右侧预览中选中的文本（未选则取当前行）采用到当前冲突或合并结果光标处"));
    mergeButton_->setProperty("primaryAction", true);
    mergeButton_->setIcon(apptheme::icon(apptheme::IconId::Play));
    cancelButton_->setProperty("dangerAction", true);
    cancelButton_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    saveButton_->setIcon(apptheme::icon(apptheme::IconId::Save));
    rulesButton_->setIcon(apptheme::icon(apptheme::IconId::Rules));
    previousConflictButton_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    nextConflictButton_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    statusLabel_->setProperty("statusRole", true);

    rulesButton_->setText(text("合并规则"));
    rulesButton_->setToolTip(text("显示或隐藏低频合并规则"));
    rulesButton_->setCheckable(true);
    workflowux::setDisclosureButton(rulesButton_, false, text("合并规则"));
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    cancelButton_->setEnabled(false);
    saveButton_->setEnabled(false);
    saveAction_->setEnabled(false);
    outputEdit_->setPlaceholderText(text("合并结果将在这里显示；可以直接编辑或点击左侧来源条切换采纳。"));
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
        {useBothRightFirstButton_, "Alt+Shift+R"},
    };
    for (const auto& entry : kScopedChoiceShortcuts) {
        auto* sc = new QShortcut(QKeySequence(QString::fromLatin1(entry.seq)), this);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, this, [btn = entry.btn]() {
            if (btn && btn->isEnabled()) btn->click();
        });
    }
    useBothButton_->setToolTip(text("采用两侧：先左侧后右侧 (Alt+Shift+B)"));
    useBothRightFirstButton_->setToolTip(text("采用两侧：先右侧后左侧 (Alt+Shift+R)"));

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
    leftPathField_ = textmergewidgets::createPathField(text("左侧"), text("左侧修改"), leftEdit_, leftButton_, paths);
    basePathField_ = textmergewidgets::createPathField(text("基准"), text("基准文件"), baseEdit_, baseButton_, paths);
    rightPathField_ = textmergewidgets::createPathField(text("右侧"), text("右侧修改"), rightEdit_, rightButton_, paths);
    basePathField_->setObjectName(QStringLiteral("mergeBasePathField"));
    leftPathField_->setObjectName(QStringLiteral("mergeLeftPathField"));
    rightPathField_->setObjectName(QStringLiteral("mergeRightPathField"));
    updatePathLayout();

    auto* rulesLayout = new QVBoxLayout(rulesWidget_);
    rulesLayout->setContentsMargins(0, 0, 0, 0);
    rulesLayout->setSpacing(8);
    rulesLayout->addWidget(SessionRulesDialog::createGroupCard(text("文本合并规则"), {
        ignoreWhitespaceCheck_, ignoreCaseCheck_, ignoreCommentsCheck_
    }, rulesWidget_));
    rulesDialog_ = new SessionRulesDialog(text("文本合并规则"), this);
    rulesDialog_->setObjectName(QStringLiteral("textMergeRulesDialog"));
    rulesDialog_->addTab(text("合并规则"), rulesWidget_);
    auto* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    sessionAdvancedRow->hide();

    auto* options = new ResponsiveCommandBar(QStringLiteral("mergeCommandBar"), this);
    options->addButton(mergeButton_, ResponsiveCommandBar::Essential, text("合并"));
    options->addButton(cancelButton_, ResponsiveCommandBar::Essential, text("取消"));
    options->addSeparator(ResponsiveCommandBar::Secondary);
    options->addButton(rulesButton_, ResponsiveCommandBar::Secondary, text("规则"));
    minimapButton_->setObjectName(QStringLiteral("mergeMinimapToggle"));
    minimapButton_->setText(text("缩略图"));
    minimapButton_->setIcon(apptheme::icon(apptheme::IconId::FilterContext));
    minimapButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    minimapButton_->setIconSize(QSize(14, 14));
    minimapButton_->setCheckable(true);
    minimapButton_->setProperty("sectionToggle", true);
    minimapButton_->setToolTip(text("一键显示或隐藏合并结果代码缩略图"));
    options->addButton(minimapButton_, ResponsiveCommandBar::WideOnly, text("缩略图"));
    options->addStretch(1);
    options->addButton(saveButton_, ResponsiveCommandBar::WideOnly);

    sourceSplitter_ = new QSplitter(Qt::Horizontal, this);
    sourceSplitter_->setObjectName(QStringLiteral("mergeSourceSplitter"));
    sourceSplitter_->setChildrenCollapsible(false);
    sourceSplitter_->addWidget(textmergewidgets::createSourcePane(text("左侧修改 (L)"), leftPreview_, sourceSplitter_));
    sourceSplitter_->addWidget(textmergewidgets::createSourcePane(text("基准文件 (B)"), basePreview_, sourceSplitter_));
    sourceSplitter_->addWidget(textmergewidgets::createSourcePane(text("右侧修改 (R)"), rightPreview_, sourceSplitter_));
    sourceSplitter_->setStretchFactor(0, 1);
    sourceSplitter_->setStretchFactor(1, 1);
    sourceSplitter_->setStretchFactor(2, 1);
    connect(sourceSplitter_, &QSplitter::splitterMoved, this, [this](int, int) { updatePathLayout(); });

    contentSplitter_->setObjectName(QStringLiteral("mergeContentSplitter"));
    contentSplitter_->addWidget(sourceSplitter_);
    outputMinimap_ = new TextMinimapWidget(outputEdit_, true, this);
    outputMinimap_->setObjectName(QStringLiteral("mergeOutputMinimap"));
    connect(minimapButton_, &QToolButton::toggled, this, [this](bool vis) {
        if (outputMinimap_) outputMinimap_->setVisible(vis);
        notifyInputsChanged();
    });
    QWidget* outputPane = textmergewidgets::createSourcePane(
        text("合并结果（可编辑）"), outputEdit_, contentSplitter_, mergeSummaryLabel_, syncScrollCheck_, outputMinimap_);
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
    findBar_->setCustomScopes({
        {text("全部窗格"), 0}, {text("合并结果"), 1}, {text("左侧修改"), 2},
        {text("基准文件"), 3}, {text("右侧修改"), 4}
    }, 0);
    sessionContentLayout->addWidget(findBar_);
    sessionContentLayout->addWidget(conflictActionsWidget_);
    sessionContentLayout->addWidget(conflictTable_);

    auto* mergeBody = new QWidget(sessionContent);
    mergeBody->setObjectName(QStringLiteral("mergeBodyContainer"));
    auto* mergeBodyLayout = new QHBoxLayout(mergeBody);
    mergeBodyLayout->setContentsMargins(0, 0, 0, 0);
    mergeBodyLayout->setSpacing(1);
    mergeOverview_ = new DiffOverviewWidget(mergeBody);
    mergeOverview_->setObjectName(QStringLiteral("mergeDifferenceOverview"));
    mergeOverview_->setAccessibleName(text("三方合并差异概览"));
    mergeOverview_->setToolTip(text("全局差异与冲突概览：点击可直接跳转至对应合并区块"));
    mergeOverview_->setFixedWidth(16);
    mergeOverview_->setProperty("textOverviewLineBased", true);
    mergeOverview_->showMarker(true);
    mergeBodyLayout->addWidget(mergeOverview_);
    mergeBodyLayout->addWidget(contentSplitter_, 1);
    emptyOverlay_ = new EmptyStateOverlay(mergeBody);
    emptyOverlay_->setIcon(apptheme::IconId::TextMerge);
    emptyOverlay_->setTitle(text("开始三方文本合并"));
    emptyOverlay_->setDescription(text("拖入左侧、基准、右侧文件（或留空基准进行两方合并），快速解决冲突并保存"));
    emptyOverlay_->setAction(text("选择左侧文件"), [this]() { browseLeft(); });
    emptyOverlay_->attachTo(mergeBody);
    sessionContentLayout->addWidget(mergeBody, 1);

    TextMergeVisualPanes visualPanes{
        baseEdit_, leftEdit_, rightEdit_, basePreview_, leftPreview_, rightPreview_,
        outputEdit_, ignoreWhitespaceCheck_, ignoreCaseCheck_, syncScrollCheck_,
        mergeOverview_, outputMinimap_, mergeSummaryLabel_, findBar_};
    visual_ = std::make_unique<TextMergeVisualController>(visualPanes);
    visual_->initSyntaxHighlighters();
    visual_->configureConflictTable(conflictTable_, conflictModel_);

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

    shellCommands.edit = {{QString(), nullptr, buttonAction(text("采用基准"), useBaseButton_)},
                          {QString(), nullptr, buttonAction(text("采用左侧"), useLeftButton_)},
                          {QString(), nullptr, buttonAction(text("采用右侧"), useRightButton_)},
                          {QString(), nullptr, buttonAction(text("采用两侧（先左后右）"), useBothButton_)},
                          {QString(), nullptr, buttonAction(text("采用两侧（先右后左）"), useBothRightFirstButton_)},
                          {QString(), nullptr, pinLeftAction_}, {QString(), nullptr, pinRightAction_},
                          {QString(), nullptr, undoAlignAction_}, {QString(), nullptr, clearAlignAction_}};
    shellCommands.search = {{QString(), nullptr, findAction_}, {QString(), nullptr, replaceAction_},
                            {QString(), nullptr, buttonAction(text("上一冲突"), previousConflictButton_)},
                            {QString(), nullptr, buttonAction(text("下一冲突"), nextConflictButton_)}};
    shellCommands.tools = {{QString(), nullptr, buttonAction(text("合并规则"), rulesButton_)}};

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell_->layout()), shell_, text("三方文本合并"), shellCommands, menus);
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
        if (!restoring_ && !busy() && saveAction_->isEnabled()
            && !state_->hasUnsavedChanges(outputEdit_->document())
            && !leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) {
            startMerge();
        }
    };
    connect(ignoreWhitespaceCheck_, &QCheckBox::toggled, this, remergeOnRuleChange);
    connect(ignoreCaseCheck_, &QCheckBox::toggled, this, remergeOnRuleChange);
    connect(ignoreCommentsCheck_, &QCheckBox::toggled, this, remergeOnRuleChange);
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
    for (MergeCodeEdit* src : {basePreview_, leftPreview_, rightPreview_}) {
        connect(src->verticalScrollBar(), &QScrollBar::valueChanged, this, [this, src](int) {
            visual_->syncSourceScrollFrom(*state_, src);
        });
        connect(src->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this, src](int) {
            visual_->syncSourceHScrollFrom(src);
        });
    }
    connect(previousConflictButton_, &QPushButton::clicked, this, &TextMergePage::previousConflict);
    connect(nextConflictButton_, &QPushButton::clicked, this, &TextMergePage::nextConflict);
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
    workflowux::configureExport(saveButton_, text("将当前可编辑合并结果保存到目标文件"));
    workflowux::installStandardShortcuts(
        this, mergeButton_, cancelButton_, previousConflictButton_, nextConflictButton_,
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

bool TextMergePage::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

bool TextMergePage::canRecompare() const
{
    return !busy() && !leftEdit_->text().trimmed().isEmpty()
        && !rightEdit_->text().trimmed().isEmpty();
}

bool TextMergePage::triggerRecompare()
{
    if (!canRecompare()) return false;
    startMerge();
    return true;
}

bool TextMergePage::shouldAutoRunMerge() const
{
    if (busy() || hasUnsavedChanges()) return false;
    const QString left = leftEdit_->text().trimmed();
    const QString right = rightEdit_->text().trimmed();
    const QString base = baseEdit_->text().trimmed();
    if (left.isEmpty() || right.isEmpty()) return false;
    return QFileInfo(left).isFile() && QFileInfo(right).isFile() && (base.isEmpty() || QFileInfo(base).isFile());
}

void TextMergePage::scheduleAutoMerge()
{
    if (autoMergeScheduled_ || !shouldAutoRunMerge()) return;
    autoMergeScheduled_ = true;
    QTimer::singleShot(0, this, [this]() {
        autoMergeScheduled_ = false;
        if (shouldAutoRunMerge()) startMerge();
    });
}

void TextMergePage::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

QString TextMergePage::inputPath(int slot) const
{
    if (slot == 0) return baseEdit_->text().trimmed();
    if (slot == 1) return leftEdit_->text().trimmed();
    return rightEdit_->text().trimmed();
}

void TextMergePage::setInputPath(int slot, const QString& path)
{
    if (busy()) return;
    QLineEdit* edit = (slot == 0) ? baseEdit_ : (slot == 1 ? leftEdit_ : rightEdit_);
    MergeCodeEdit* preview = (slot == 0) ? basePreview_ : (slot == 1 ? leftPreview_ : rightPreview_);
    edit->setText(path);
    loadSourcePreview(path, preview);
}

bool TextMergePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("三方合并正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void TextMergePage::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<int> TextMergePage::dropSlot(const QPoint& globalPos) const
{
    const QPoint local = mapFromGlobal(globalPos);
    if (!rect().contains(local) || width() <= 0) return std::nullopt;
    if (const QWidget* hit = childAt(local)) {
        const QList<QPair<int, QList<const QWidget*>>> slotsList = {
            {0, {basePathField_, basePreview_}},
            {1, {leftPathField_, leftPreview_}},
            {2, {rightPathField_, rightPreview_}}
        };
        for (const auto& entry : slotsList) {
            for (const QWidget* widget : entry.second) {
                if (widget && (widget == hit || widget->isAncestorOf(hit))) return entry.first;
            }
        }
        if (workflowux::isNeutralDropTarget(this, hit)
            || outputEdit_ == hit || outputEdit_->isAncestorOf(hit)
            || conflictTable_ == hit || conflictTable_->isAncestorOf(hit)
            || conflictActionsWidget_ == hit || conflictActionsWidget_->isAncestorOf(hit)) {
            return std::nullopt;
        }
    }
    const int third = qBound(0, local.x() * 3 / width(), 2);
    if (third == 0) return 1;
    if (third == 1) return 0;
    return 2;
}

void TextMergePage::dropFiles(const QStringList& paths, std::optional<int> slot)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 3
        || !std::all_of(paths.cbegin(), paths.cend(), [](const QString& p) { return QFileInfo(p).isFile(); })) {
        setDropStatus(text("请拖入一个至三个本地文本文件。"));
        return;
    }
    if (paths.size() == 3) { setInputPath(1, paths.at(0)); setInputPath(0, paths.at(1)); setInputPath(2, paths.at(2)); }
    else if (paths.size() == 2) { setInputPath(1, paths.at(0)); setInputPath(2, paths.at(1)); }
    else {
        const int targetSlot = slot.value_or(inputPath(1).isEmpty() ? 1 : (inputPath(0).isEmpty() ? 0 : 2));
        setInputPath(targetSlot, paths.first());
    }
    if (!inputPath(1).isEmpty() && !inputPath(2).isEmpty() && !hasUnsavedChanges()) startMerge();
}

QJsonObject TextMergePage::sessionState() const
{
    QJsonObject obj = state_->buildSessionState(baseEdit_->text(), leftEdit_->text(), rightEdit_->text(),
                                                ignoreWhitespaceCheck_->isChecked(), ignoreCaseCheck_->isChecked(),
                                                ignoreCommentsCheck_->isChecked());
    if (minimapButton_) {
        obj.insert(QStringLiteral("mergeShowMinimap"), minimapButton_->isChecked());
    }
    return obj;
}

bool TextMergePage::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) { if (error) *error = text("三方合并任务仍在运行，请等待结束后再恢复会话。"); return false; }
    restoring_ = true; state_->clearAll(); state_->setUpdatingOutput(true);
    outputEdit_->clear(); outputEdit_->document()->setModified(false); outputEdit_->setOutputLineMetas({});
    if (outputMinimap_) outputMinimap_->clearDifferences();
    state_->setUpdatingOutput(false); rebuildConflictTable(); updateConflictControls();
    visual_->updateMergeSummaryLabel(*state_); notifyDirty();
    const QString base = state.value(QStringLiteral("basePathEdit")).toString();
    const QString left = state.value(QStringLiteral("leftPathEdit")).toString();
    const QString right = state.value(QStringLiteral("rightPathEdit")).toString();
    baseEdit_->setText(base); leftEdit_->setText(left); rightEdit_->setText(right);
    ignoreWhitespaceCheck_->setChecked(state.value(QStringLiteral("mergeIgnoreWhitespace")).toBool());
    ignoreCaseCheck_->setChecked(state.value(QStringLiteral("mergeIgnoreCase")).toBool());
    ignoreCommentsCheck_->setChecked(state.value(QStringLiteral("mergeIgnoreComments")).toBool(false));
    if (minimapButton_ && state.contains(QStringLiteral("mergeShowMinimap"))) {
        minimapButton_->setChecked(state.value(QStringLiteral("mergeShowMinimap")).toBool(false));
    }
    loadSourcePreview(base, basePreview_); loadSourcePreview(left, leftPreview_); loadSourcePreview(right, rightPreview_);
    visual_->updateAnchorMarks(*state_, this); syncAnchorActions(); restoring_ = false; scheduleAutoMerge();
    return true;
}

int TextMergePage::anchorCount() const
{
    return state_->anchorCount();
}

QString TextMergePage::outputPath() const
{
    return state_->outputPath();
}

void TextMergePage::runFind(bool backwards) { if (visual_) visual_->runFind(backwards); }
void TextMergePage::runReplace(bool replaceAll) { if (visual_) visual_->runReplace(replaceAll, busy()); }

bool TextMergePage::addAnchor(bool rightSide, quint64 baseLine, quint64 sideLine, QString* error)
{
    if (busy()) {
        if (error) *error = text("合并任务正在运行，请等待结束后再添加手工对齐。");
        return false;
    }
    const bool twoWay = baseEdit_->text().trimmed().isEmpty();
    const quint64 firstMax = static_cast<quint64>(
        TextMergeStateController::effectiveDocumentLineCount((twoWay ? leftPreview_ : basePreview_)->document()));
    const MergeCodeEdit* secondEdit = twoWay ? rightPreview_ : (rightSide ? rightPreview_ : leftPreview_);
    const quint64 secondMax = static_cast<quint64>(
        TextMergeStateController::effectiveDocumentLineCount(secondEdit->document()));
    QString status;
    if (!state_->addAnchor(twoWay, rightSide, firstMax, secondMax, baseLine, sideLine, &status, error)) {
        return false;
    }
    visual_->updateAnchorMarks(*state_, this);
    syncAnchorActions();
    statusLabel_->setText(status);
    return true;
}

bool TextMergePage::pinCurrentLine(bool rightSide)
{
    const bool twoWay = baseEdit_->text().trimmed().isEmpty();
    const quint64 firstLine = static_cast<quint64>(
        (twoWay ? leftPreview_ : basePreview_)->textCursor().blockNumber() + 1);
    const MergeCodeEdit* secondEdit = twoWay ? rightPreview_ : (rightSide ? rightPreview_ : leftPreview_);
    const quint64 secondLine = static_cast<quint64>(secondEdit->textCursor().blockNumber() + 1);
    QString err;
    if (!addAnchor(twoWay ? true : rightSide, firstLine, secondLine, &err)) {
        statusLabel_->setText(err);
        return false;
    }
    return true;
}

void TextMergePage::undoAnchor()
{
    QString status;
    if (busy() || !state_->undoAnchor(&status)) return;
    visual_->updateAnchorMarks(*state_, this);
    syncAnchorActions();
    statusLabel_->setText(status);
}

void TextMergePage::clearAnchors()
{
    if (busy()) return;
    state_->clearAnchors();
    visual_->updateAnchorMarks(*state_, this);
    syncAnchorActions();
    statusLabel_->setText(text("已清空全部三方合并手工对齐锚点。"));
}

void TextMergePage::syncAnchorActions()
{
    const bool enabled = !busy();
    pinLeftAction_->setEnabled(enabled);
    pinRightAction_->setEnabled(enabled);
    undoAlignAction_->setEnabled(enabled && state_->canUndoAnchor());
    clearAlignAction_->setEnabled(enabled && state_->anchorCount() > 0);
}

void TextMergePage::setOutputPath(const QString& path)
{
    if (state_->setOutputPath(path)) {
        statusLabel_->setText(text("已绑定输出路径（Ctrl+S 直接保存）：")
                              + QDir::toNativeSeparators(state_->outputPath()));
    }
}

bool TextMergePage::saveResult()
{
    if (outputEditSyncTimer_ && outputEditSyncTimer_->isActive()) {
        outputEditSyncTimer_->stop();
        syncUiAfterOutputEdit();
    }
    const QString textToSave = outputEdit_->toPlainText();
    const QByteArray utf8Check = textToSave.toUtf8();
    if (TextMergeStateController::hasConflictMarker(utf8Check)
        && QMessageBox::question(this, text("仍有冲突标记"),
                                 text("合并结果中仍有冲突标记。确定仍要保存吗？"),
                                 QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel)
               != QMessageBox::Save) {
        return false;
    }
    QString path = state_->outputPath();
    if (path.isEmpty()) path = QFileDialog::getSaveFileName(this, text("保存合并结果"));
    if (path.isEmpty()) return false;
    QString error;
    if (!state_->commitSavedText(path, textToSave, utf8Check, &error)) {
        QMessageBox::critical(this, text("保存失败"), error);
        return false;
    }
    outputEdit_->document()->setModified(false);
    notifyDirty();
    statusLabel_->setText(text("已保存合并结果：") + path);
    emit mergedFileSaved(path);
    return true;
}

bool TextMergePage::hasUnsavedChanges() const
{
    return state_->hasUnsavedChanges(outputEdit_->document());
}

void TextMergePage::notifyDirty()
{
    bool dirty = false;
    if (state_->consumeDirtyChange(outputEdit_->document(), &dirty)) {
        emit dirtyChanged(dirty);
    }
}

void TextMergePage::closeEvent(QCloseEvent* event)
{
    const auto cancelAllHosts = [this]() {
        if (taskHost_) taskHost_->requestCancel();
        for (int i = 0; i < 3; ++i) {
            if (previewHosts_[i]) previewHosts_[i]->requestCancel();
        }
    };
    if (!isWindow() || !hasUnsavedChanges()) {
        cancelAllHosts();
        QWidget::closeEvent(event);
        return;
    }
    int choice = QMessageBox::Cancel;
    TextMergeStateController::confirmUnsavedMerge(
        this, text("合并结果尚未保存"), text("当前合并结果仍有未保存修改。关闭前是否先保存？"), &choice);
    if (choice == QMessageBox::Cancel || (choice == QMessageBox::Save && !saveResult())) {
        event->ignore();
        return;
    }
    cancelAllHosts();
    event->accept();
}

void TextMergePage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (isWindow() && shell_ && shell_->layout()) {
        const bool compact = height() < 640;
        shell_->layout()->setContentsMargins(8, compact ? 0 : 2, 8, compact ? 0 : 2);
        shell_->layout()->setSpacing(compact ? 0 : 4);
        if (statusBar_) statusBar_->setMinimumHeight(compact ? qMax(24, statusBar_->sizeHint().height()) : 28);
    }
    updatePathLayout();
}

void TextMergePage::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event && event->type() == QEvent::PaletteChange) {
        visual_->refreshOnPaletteChange();
        if (state_->conflictNavigationValid() && state_->currentConflict() >= 0
            && state_->currentConflict() < state_->activeConflictIndices().size()) {
            selectConflict(state_->currentConflict());
        }
    }
}

void TextMergePage::browseBase()
{
    const QString path = workflowux::browseOpenFile(
        this, text("选择基准文本"), baseEdit_->text(), leftEdit_->text(), QStringLiteral("textmerge"));
    if (path.isEmpty()) return;
    baseEdit_->setText(path); loadSourcePreview(path, basePreview_);
    if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty() && !hasUnsavedChanges()) startMerge();
}
void TextMergePage::browseLeft()
{
    const QString path = workflowux::browseOpenFile(
        this, text("选择左侧文本"), leftEdit_->text(), rightEdit_->text(), QStringLiteral("textmerge"));
    if (path.isEmpty()) return;
    leftEdit_->setText(path); loadSourcePreview(path, leftPreview_);
    if (!rightEdit_->text().trimmed().isEmpty() && !hasUnsavedChanges()) startMerge();
}
void TextMergePage::browseRight()
{
    const QString path = workflowux::browseOpenFile(
        this, text("选择右侧文本"), rightEdit_->text(), leftEdit_->text(), QStringLiteral("textmerge"));
    if (path.isEmpty()) return;
    rightEdit_->setText(path); loadSourcePreview(path, rightPreview_);
    if (!leftEdit_->text().trimmed().isEmpty() && !hasUnsavedChanges()) startMerge();
}

