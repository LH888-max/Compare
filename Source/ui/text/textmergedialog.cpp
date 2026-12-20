#include "textmergedialog.h"
#include "textcodec.h"
#include "textfindbar.h"
#include "textmergewidgets.h"
#include "textsyntax.h"

#include "asynctaskhost.h"
#include "apptheme.h"
#include "diffoverviewwidget.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QApplication>
#include <QCheckBox>
#include <QAction>
#include <QCloseEvent>
#include <QColor>
#include <QDir>
#include <QFileDialog>
#include <QFile>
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
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QScrollBar>
#include <QShortcut>
#include <QSizePolicy>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextFormat>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#include "textmergedialog_internal.h"

using namespace textmergedialog_detail;

namespace {

QWidget* pathField(const QString& badge, const QString& toolTip,
                   QLineEdit* edit, QPushButton* button, QWidget* parent)
{
    QFrame* container = new QFrame(parent);
    QHBoxLayout* layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    QLabel* label = new QLabel(badge, container);
    label->setToolTip(toolTip);
    label->setAccessibleName(toolTip);
    label->setBuddy(edit);
    label->setProperty("paneHeader", true);
    workflowux::configurePathField(label, edit, button, toolTip + text("路径"));
    label->setMinimumWidth(32);
    label->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    label->setAlignment(Qt::AlignCenter);
    edit->setMinimumWidth(0);
    layout->addWidget(label);
    layout->addWidget(edit, 1);
    layout->addWidget(button);
    return container;
}

QWidget* sourcePane(const QString& title,
                    QPlainTextEdit* editor,
                    QWidget* parent,
                    QWidget* headerTrailing = nullptr,
                    QWidget* headerExtra = nullptr)
{
    QFrame* pane = new QFrame(parent);
    pane->setProperty("surfacePane", true);
    QVBoxLayout* layout = new QVBoxLayout(pane);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);
    if (!title.isEmpty() || headerTrailing || headerExtra) {
        QWidget* headerRow = new QWidget(pane);
        QHBoxLayout* headerLayout = new QHBoxLayout(headerRow);
        headerLayout->setContentsMargins(4, 0, 4, 0);
        headerLayout->setSpacing(8);
        if (!title.isEmpty()) {
            QLabel* header = new QLabel(title, headerRow);
            header->setProperty("paneHeader", true);
            headerLayout->addWidget(header);
        }
        if (headerExtra) {
            headerExtra->setParent(headerRow);
            headerLayout->addWidget(headerExtra);
        }
        headerLayout->addStretch(1);
        if (headerTrailing) {
            headerTrailing->setParent(headerRow);
            headerLayout->addWidget(headerTrailing, 1);
        }
        layout->addWidget(headerRow);
    }
    layout->addWidget(editor);
    return pane;
}

} // namespace

TextMergeDialog::TextMergeDialog(const QString& basePath,
                                 const QString& leftPath,
                                 const QString& rightPath,
                                 QWidget* parent,
                                 const workflowux::AppMenus& menus)
    : QDialog(parent),
      shell_(nullptr),
      statusBar_(nullptr),
      baseEdit_(new QLineEdit(basePath, this)),
      leftEdit_(new QLineEdit(leftPath, this)),
      rightEdit_(new QLineEdit(rightPath, this)),
      baseButton_(new QPushButton(text("浏览"), this)),
      leftButton_(new QPushButton(text("浏览"), this)),
      rightButton_(new QPushButton(text("浏览"), this)),
      basePathField_(0),
      leftPathField_(0),
      rightPathField_(0),
      pathLayout_(0),
      ignoreWhitespaceCheck_(new QCheckBox(text("忽略空白差异"), this)),
      ignoreCaseCheck_(new QCheckBox(text("忽略大小写"), this)),
      ignoreCommentsCheck_(new QCheckBox(text("忽略注释"), this)),
      lookaheadSpin_(new QSpinBox(this)),
      rulesButton_(new QToolButton(this)),
      rulesWidget_(new QWidget(this)),
      mergeButton_(new QPushButton(text("开始合并"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      saveButton_(new QPushButton(text("保存结果"), this)),
      mergeAction_(new QAction(text("开始合并"), this)),
      cancelAction_(new QAction(text("取消"), this)),
      baseBrowseAction_(new QAction(text("选择基准文件..."), this)),
      leftBrowseAction_(new QAction(text("选择左侧文件..."), this)),
      rightBrowseAction_(new QAction(text("选择右侧文件..."), this)),
      saveAction_(new QAction(text("保存结果"), this)),
      pinLeftAction_(new QAction(text("锚定左侧当前行到基准"), this)),
      pinRightAction_(new QAction(text("锚定右侧当前行到基准"), this)),
      undoAlignAction_(new QAction(text("撤销手工对齐"), this)),
      clearAlignAction_(new QAction(text("清空手工对齐"), this)),
      findAction_(new QAction(text("查找..."), this)),
      replaceAction_(new QAction(text("替换..."), this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      mergeSummaryLabel_(new QLabel(this)),
      syncScrollCheck_(new QCheckBox(text("同步滚动"), this)),
      findBar_(nullptr),
      conflictActionsWidget_(new QWidget(this)),
      previousConflictButton_(new QPushButton(text("上一冲突"), this)),
      nextConflictButton_(new QPushButton(text("下一冲突"), this)),
      conflictPositionLabel_(new QLabel(text("冲突 0 / 0"), this)),
      useBaseButton_(new QPushButton(text("基准"), this)),
      useLeftButton_(new QPushButton(text("左侧"), this)),
      useRightButton_(new QPushButton(text("右侧"), this)),
      useBothButton_(new QPushButton(text("左+右"), this)),
      useBothRightFirstButton_(new QPushButton(text("右+左"), this)),
      adoptLeftSelectionButton_(new QPushButton(text("采左选区"), this)),
      adoptRightSelectionButton_(new QPushButton(text("采右选区"), this)),
      conflictTable_(new QTableWidget(this)),
      basePreview_(new MergeCodeEdit(this)),
      leftPreview_(new MergeCodeEdit(this)),
      rightPreview_(new MergeCodeEdit(this)),
      outputEdit_(new MergeCodeEdit(this)),
      contentSplitter_(new QSplitter(Qt::Vertical, this)),
      taskHost_(new comparetask::AsyncTaskHost(this)),
      currentConflict_(-1),
      conflictNavigationValid_(false),
      updatingOutput_(false)
{
    statusBar_ = new workflowux::ShellStatus(
        text("选择左侧和右侧文本文件（基准留空则按两方直接合并）。"), this, false);
    progressBar_ = statusBar_->progressBar();
    statusLabel_ = statusBar_->messageLabel();
    connect(mergeAction_, &QAction::triggered, this, &TextMergeDialog::startMerge);
    connect(cancelAction_, &QAction::triggered, this, &TextMergeDialog::cancelMerge);
    connect(baseBrowseAction_, &QAction::triggered, this, &TextMergeDialog::browseBase);
    connect(leftBrowseAction_, &QAction::triggered, this, &TextMergeDialog::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &TextMergeDialog::browseRight);
    connect(saveAction_, &QAction::triggered, this, &TextMergeDialog::saveResult);
    if (menus.session.isEmpty()) {
        saveAction_->setShortcut(QKeySequence::Save);
        saveAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        workflowux::bindCustomShortcut(saveAction_, QStringLiteral("save"), QKeySequence::Save);
        addAction(saveAction_);
    }
    qRegisterMetaType<QVector<textmerge::TextMergeConflict> >(
        "QVector<textmerge::TextMergeConflict>");
    qRegisterMetaType<QVector<textmerge::TextMergeSection> >(
        "QVector<textmerge::TextMergeSection>");
    setWindowTitle(text("三方文本合并"));
    resize(1100, 760);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);
    baseEdit_->setObjectName(QStringLiteral("basePathEdit"));
    baseEdit_->setPlaceholderText(text("可选：留空则按两方文件直接合并"));
    leftEdit_->setObjectName(QStringLiteral("leftPathEdit"));
    rightEdit_->setObjectName(QStringLiteral("rightPathEdit"));
    baseButton_->setObjectName(QStringLiteral("mergeBaseBrowse"));
    leftButton_->setObjectName(QStringLiteral("mergeLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("mergeRightBrowse"));
    rulesButton_->setObjectName(QStringLiteral("mergeRulesToggle"));
    rulesWidget_->setObjectName(QStringLiteral("mergeRulesWidget"));
    ignoreWhitespaceCheck_->setObjectName(QStringLiteral("mergeIgnoreWhitespace"));
    ignoreCaseCheck_->setObjectName(QStringLiteral("mergeIgnoreCase"));
    ignoreCommentsCheck_->setObjectName(QStringLiteral("mergeIgnoreComments"));
    ignoreCommentsCheck_->setToolTip(text("合并时忽略常见语言注释差异（//、/* */、#、--）"));
    lookaheadSpin_->setObjectName(QStringLiteral("mergeLookahead"));
    pinLeftAction_->setObjectName(QStringLiteral("mergePinLeftAction"));
    pinLeftAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+L")));
    pinLeftAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    pinLeftAction_->setToolTip(text("将左侧光标所在行与基准光标所在行强制对齐，点击开始合并后生效"));
    pinRightAction_->setObjectName(QStringLiteral("mergePinRightAction"));
    pinRightAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+R")));
    pinRightAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    pinRightAction_->setToolTip(text("将右侧光标所在行与基准光标所在行强制对齐，点击开始合并后生效"));
    undoAlignAction_->setObjectName(QStringLiteral("mergeUndoAlignAction"));
    clearAlignAction_->setObjectName(QStringLiteral("mergeClearAlignAction"));
    connect(pinLeftAction_, &QAction::triggered, this, [this]() { pinCurrentLine(false); });
    connect(pinRightAction_, &QAction::triggered, this, [this]() { pinCurrentLine(true); });
    connect(undoAlignAction_, &QAction::triggered, this, &TextMergeDialog::undoAnchor);
    connect(clearAlignAction_, &QAction::triggered, this, &TextMergeDialog::clearAnchors);
    mergeButton_->setObjectName(QStringLiteral("mergeButton"));
    cancelButton_->setObjectName(QStringLiteral("mergeCancelButton"));
    saveButton_->setObjectName(QStringLiteral("mergeSaveButton"));
    progressBar_->setObjectName(QStringLiteral("mergeProgress"));
    statusLabel_->setObjectName(QStringLiteral("mergeStatus"));
    outputEdit_->setObjectName(QStringLiteral("mergeOutputEdit"));
    conflictActionsWidget_->setObjectName(QStringLiteral("mergeConflictActions"));
    previousConflictButton_->setObjectName(QStringLiteral("previousConflictButton"));
    nextConflictButton_->setObjectName(QStringLiteral("nextConflictButton"));
    conflictPositionLabel_->setObjectName(QStringLiteral("conflictPositionLabel"));
    useBaseButton_->setObjectName(QStringLiteral("useBaseConflictButton"));
    useLeftButton_->setObjectName(QStringLiteral("useLeftConflictButton"));
    useRightButton_->setObjectName(QStringLiteral("useRightConflictButton"));
    useBothButton_->setObjectName(QStringLiteral("useBothConflictButton"));
    useBothRightFirstButton_->setObjectName(QStringLiteral("useBothRightFirstConflictButton"));
    adoptLeftSelectionButton_->setObjectName(QStringLiteral("mergeAdoptLeftSelectionButton"));
    adoptRightSelectionButton_->setObjectName(QStringLiteral("mergeAdoptRightSelectionButton"));
    mergeSummaryLabel_->setObjectName(QStringLiteral("mergeSummaryLabel"));
    mergeSummaryLabel_->setProperty("paneMeta", true);
    mergeSummaryLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    mergeSummaryLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    syncScrollCheck_->setObjectName(QStringLiteral("mergeSyncScrollCheck"));
    syncScrollCheck_->setChecked(true);
    syncScrollCheck_->setToolTip(text("滚动任意源窗格时，按对齐段落同步滚动其余源窗格"));
    for (QPushButton* btn : {previousConflictButton_, nextConflictButton_,
                             useBaseButton_, useLeftButton_, useRightButton_,
                             useBothButton_, useBothRightFirstButton_,
                             adoptLeftSelectionButton_, adoptRightSelectionButton_}) {
        btn->setProperty("compactAction", true);
    }
    useLeftButton_->setToolTip(text("采用左侧内容 (Alt+L)"));
    useBaseButton_->setToolTip(text("采用基准内容 (Alt+B)"));
    useRightButton_->setToolTip(text("采用右侧内容 (Alt+R)"));
    adoptLeftSelectionButton_->setToolTip(text("将左侧预览中选中的文本（未选则取当前行）采用到当前冲突或合并结果光标处"));
    adoptRightSelectionButton_->setToolTip(text("将右侧预览中选中的文本（未选则取当前行）采用到当前冲突或合并结果光标处"));
    conflictTable_->setObjectName(QStringLiteral("conflictTable"));
    basePreview_->setObjectName(QStringLiteral("mergeBasePreview"));
    leftPreview_->setObjectName(QStringLiteral("mergeLeftPreview"));
    rightPreview_->setObjectName(QStringLiteral("mergeRightPreview"));
    mergeButton_->setProperty("primaryAction", true);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);

    lookaheadSpin_->setRange(1, 4096);
    lookaheadSpin_->setValue(64);
    lookaheadSpin_->setToolTip(text("保留会话兼容参数；当前已默认采用全局 Patience/Myers 对齐"));
    rulesButton_->setText(text("合并规则"));
    rulesButton_->setToolTip(text("显示或隐藏低频合并规则"));
    rulesButton_->setProperty("sectionToggle", true);
    rulesButton_->setCheckable(true);
    rulesButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    rulesButton_->setArrowType(Qt::RightArrow);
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
        preview->setFont(fixedFont);
    }
    outputEdit_->setFont(fixedFont);
    baseSyntax_ = new TextSyntaxHighlighter(basePreview_);
    baseSyntax_->setObjectName(QStringLiteral("mergeBaseSyntaxHighlighter"));
    leftSyntax_ = new TextSyntaxHighlighter(leftPreview_);
    leftSyntax_->setObjectName(QStringLiteral("mergeLeftSyntaxHighlighter"));
    rightSyntax_ = new TextSyntaxHighlighter(rightPreview_);
    rightSyntax_->setObjectName(QStringLiteral("mergeRightSyntaxHighlighter"));
    outputSyntax_ = new TextSyntaxHighlighter(outputEdit_);
    outputSyntax_->setObjectName(QStringLiteral("mergeOutputSyntaxHighlighter"));
    useLeftButton_->setShortcut(QKeySequence(QStringLiteral("Alt+L")));
    useBaseButton_->setShortcut(QKeySequence(QStringLiteral("Alt+B")));
    useRightButton_->setShortcut(QKeySequence(QStringLiteral("Alt+R")));
    useBothButton_->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+B")));
    useBothButton_->setToolTip(text("采用两侧：先左侧后右侧 (Alt+Shift+B)"));
    useBothRightFirstButton_->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+R")));
    useBothRightFirstButton_->setToolTip(text("采用两侧：先右侧后左侧 (Alt+Shift+R)"));

    QHBoxLayout* conflictActionsLayout = new QHBoxLayout(conflictActionsWidget_);
    conflictActionsLayout->setContentsMargins(0, 0, 0, 0);
    conflictActionsLayout->setSpacing(4);
    conflictActionsLayout->addWidget(useLeftButton_);
    conflictActionsLayout->addWidget(useBaseButton_);
    conflictActionsLayout->addWidget(useRightButton_);
    conflictActionsLayout->addWidget(useBothButton_);
    conflictActionsLayout->addWidget(useBothRightFirstButton_);
    conflictActionsLayout->addWidget(adoptLeftSelectionButton_);
    conflictActionsLayout->addWidget(adoptRightSelectionButton_);
    conflictActionsLayout->addStretch(1);
    conflictActionsLayout->addWidget(conflictPositionLabel_);
    conflictActionsLayout->addWidget(previousConflictButton_);
    conflictActionsLayout->addWidget(nextConflictButton_);
    conflictActionsWidget_->hide();

    QWidget* paths = new QWidget(this);
    paths->setObjectName(QStringLiteral("mergePathBar"));
    pathLayout_ = new QGridLayout(paths);
    pathLayout_->setContentsMargins(0, 0, 0, 0);
    pathLayout_->setHorizontalSpacing(6);
    pathLayout_->setVerticalSpacing(3);
    leftPathField_ = pathField(text("左侧"), text("左侧修改"), leftEdit_, leftButton_, paths);
    basePathField_ = pathField(text("基准"), text("基准文件"), baseEdit_, baseButton_, paths);
    rightPathField_ = pathField(text("右侧"), text("右侧修改"), rightEdit_, rightButton_, paths);
    basePathField_->setObjectName(QStringLiteral("mergeBasePathField"));
    leftPathField_->setObjectName(QStringLiteral("mergeLeftPathField"));
    rightPathField_->setObjectName(QStringLiteral("mergeRightPathField"));
    updatePathLayout();

    QHBoxLayout* rulesLayout = new QHBoxLayout(rulesWidget_);
    rulesLayout->setContentsMargins(0, 0, 0, 0);
    rulesLayout->setSpacing(6);
    rulesLayout->addWidget(ignoreWhitespaceCheck_);
    rulesLayout->addWidget(ignoreCaseCheck_);
    rulesLayout->addWidget(ignoreCommentsCheck_);
    rulesLayout->addWidget(new QLabel(text("重同步前瞻行"), rulesWidget_));
    rulesLayout->addWidget(lookaheadSpin_);
    rulesLayout->addStretch(1);
    rulesWidget_->hide();
    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    QVBoxLayout* sessionAdvancedLayout = new QVBoxLayout(sessionAdvancedRow);
    sessionAdvancedLayout->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedLayout->setSpacing(0);
    sessionAdvancedLayout->addWidget(rulesWidget_);
    sessionAdvancedRow->hide();

    ResponsiveCommandBar* options = new ResponsiveCommandBar(
        QStringLiteral("mergeCommandBar"), this);
    options->addButton(mergeButton_, ResponsiveCommandBar::Essential, text("合并"));
    options->addButton(cancelButton_, ResponsiveCommandBar::Essential, text("取消"));
    options->addButton(rulesButton_, ResponsiveCommandBar::Secondary, text("规则"));
    options->addStretch(1);
    options->addButton(saveButton_, ResponsiveCommandBar::WideOnly);

    conflictTable_->setColumnCount(3);
    conflictTable_->setHorizontalHeaderLabels(QStringList()
        << text("冲突序号") << text("基准行范围") << text("结果行范围"));
    conflictTable_->verticalHeader()->setVisible(false);
    conflictTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
    conflictTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
    conflictTable_->setColumnWidth(0, 88);
    conflictTable_->setColumnWidth(1, 132);
    conflictTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    conflictTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    conflictTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    conflictTable_->setMaximumHeight(84);
    conflictTable_->hide();

    sourceSplitter_ = new QSplitter(Qt::Horizontal, this);
    sourceSplitter_->setObjectName(QStringLiteral("mergeSourceSplitter"));
    sourceSplitter_->setChildrenCollapsible(false);
    sourceSplitter_->addWidget(sourcePane(text("左侧修改 (L)"), leftPreview_, sourceSplitter_));
    sourceSplitter_->addWidget(sourcePane(text("基准文件 (B)"), basePreview_, sourceSplitter_));
    sourceSplitter_->addWidget(sourcePane(text("右侧修改 (R)"), rightPreview_, sourceSplitter_));
    sourceSplitter_->setStretchFactor(0, 1);
    sourceSplitter_->setStretchFactor(1, 1);
    sourceSplitter_->setStretchFactor(2, 1);
    connect(sourceSplitter_, &QSplitter::splitterMoved, this, [this](int, int) {
        updatePathLayout();
    });

    contentSplitter_->setObjectName(QStringLiteral("mergeContentSplitter"));
    contentSplitter_->addWidget(sourceSplitter_);
    QWidget* outputPane = sourcePane(
        text("合并结果（可编辑）"), outputEdit_, contentSplitter_, mergeSummaryLabel_, syncScrollCheck_);
    outputPane->setObjectName(QStringLiteral("mergeOutputPane"));
    contentSplitter_->addWidget(outputPane);
    contentSplitter_->setChildrenCollapsible(false);
    contentSplitter_->setStretchFactor(0, 1);
    contentSplitter_->setStretchFactor(1, 1);
    contentSplitter_->setSizes(QList<int>() << 1 << 1);
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(3);
    findBar_ = new TextFindBar(sessionContent);
    findBar_->setObjectName(QStringLiteral("mergeFindBar"));
    findBar_->setCustomScopes({
        {text("全部窗格"), 0},
        {text("合并结果"), 1},
        {text("左侧修改"), 2},
        {text("基准文件"), 3},
        {text("右侧修改"), 4}
    }, 0);
    sessionContentLayout->addWidget(findBar_);
    sessionContentLayout->addWidget(conflictActionsWidget_);
    sessionContentLayout->addWidget(conflictTable_);

    QWidget* mergeBody = new QWidget(sessionContent);
    mergeBody->setObjectName(QStringLiteral("mergeBodyContainer"));
    QHBoxLayout* mergeBodyLayout = new QHBoxLayout(mergeBody);
    mergeBodyLayout->setContentsMargins(0, 0, 0, 0);
    mergeBodyLayout->setSpacing(1);
    mergeOverview_ = new DiffOverviewWidget(mergeBody);
    mergeOverview_->setObjectName(QStringLiteral("mergeDifferenceOverview"));
    mergeOverview_->setAccessibleName(text("三方合并差异概览"));
    mergeOverview_->setToolTip(text("全局差异与冲突概览：点击可直接跳转至对应合并区块"));
    mergeOverview_->setFixedWidth(34);
    mergeOverview_->setProperty("textOverviewLineBased", true);
    mergeOverview_->setDifferenceColors(QColor(220, 38, 38), QColor(37, 99, 235));
    mergeOverview_->showMarker(true);
    connect(mergeOverview_, &DiffOverviewWidget::differenceActivated, this, [this](int idx) {
        if (idx >= 0 && idx < overviewSectionBlocks_.size()) {
            const int blk = overviewSectionBlocks_.at(idx);
            const QTextBlock b = outputEdit_->document()->findBlockByNumber(blk);
            if (b.isValid()) {
                outputEdit_->setTextCursor(QTextCursor(b));
                outputEdit_->centerCursor();
                outputEdit_->setFocus();
            }
        }
    });
    connect(mergeOverview_, &DiffOverviewWidget::logicalOffsetActivated, this, [this](quint64 line0) {
        const int blk = qBound(0, static_cast<int>(line0), qMax(0, outputEdit_->document()->blockCount() - 1));
        const QTextBlock b = outputEdit_->document()->findBlockByNumber(blk);
        if (b.isValid()) {
            outputEdit_->setTextCursor(QTextCursor(b));
            outputEdit_->centerCursor();
        }
    });
    mergeBodyLayout->addWidget(mergeOverview_);
    mergeBodyLayout->addWidget(contentSplitter_, 1);
    sessionContentLayout->addWidget(mergeBody, 1);

    auto* sessionHeader = new workflowux::CompareShellHeader(options, paths, this);
    sessionHeader->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    sessionHeader->addExtension(sessionAdvancedRow);
    shell_ = new workflowux::CompareShell(sessionHeader, sessionContent, statusBar_, this);

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, mergeAction_}, {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, baseBrowseAction_}, {QString(), nullptr, leftBrowseAction_}, {QString(), nullptr, rightBrowseAction_}, {QString(), nullptr, saveAction_}};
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
    connect(findAction_, &QAction::triggered, this, [this]() { openFindBar(false); });
    connect(replaceAction_, &QAction::triggered, this, [this]() { openFindBar(true); });

    auto* findNextSc = new QShortcut(QKeySequence(Qt::Key_F3), this);
    findNextSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findNextSc, &QShortcut::activated, this, [this]() {
        if (findBar_->isVisible() && !findBar_->needle().isEmpty()) runFind(false);
        else openFindBar(false);
    });
    auto* findPrevSc = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F3), this);
    findPrevSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findPrevSc, &QShortcut::activated, this, [this]() {
        if (findBar_->isVisible() && !findBar_->needle().isEmpty()) runFind(true);
        else openFindBar(false);
    });

    shellCommands.edit = {{QString(), nullptr, buttonAction(text("采用基准"), useBaseButton_)},
                          {QString(), nullptr, buttonAction(text("采用左侧"), useLeftButton_)},
                          {QString(), nullptr, buttonAction(text("采用右侧"), useRightButton_)},
                          {QString(), nullptr, buttonAction(text("采用两侧（先左后右）"), useBothButton_)},
                          {QString(), nullptr, buttonAction(text("采用两侧（先右后左）"), useBothRightFirstButton_)},
                          {QString(), nullptr, pinLeftAction_},
                          {QString(), nullptr, pinRightAction_},
                          {QString(), nullptr, undoAlignAction_},
                          {QString(), nullptr, clearAlignAction_}};
    shellCommands.search = {{QString(), nullptr, findAction_},
                            {QString(), nullptr, replaceAction_},
                            {QString(), nullptr, buttonAction(text("上一冲突"), previousConflictButton_)},
                            {QString(), nullptr, buttonAction(text("下一冲突"), nextConflictButton_)}};
    shellCommands.tools = {{QString(), nullptr, buttonAction(text("合并规则"), rulesButton_)}};

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell_->layout()), shell_,
        text("三方文本合并"), shellCommands, menus);
    layout->addWidget(shell_, 1);
    statusLabel_->setWordWrap(false);
    statusLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    statusLabel_->setToolTip(statusLabel_->text());

    connect(baseEdit_, &QLineEdit::textChanged, this, [this]() {
        if (!restoring_ && !anchors_.isEmpty()) clearAnchors();
        notifyInputsChanged();
    });
    connect(leftEdit_, &QLineEdit::textChanged, this, [this]() {
        if (!restoring_ && !anchors_.isEmpty()) clearAnchors();
        notifyInputsChanged();
    });
    connect(rightEdit_, &QLineEdit::textChanged, this, [this]() {
        if (!restoring_ && !anchors_.isEmpty()) clearAnchors();
        notifyInputsChanged();
    });
    for (QLineEdit* edit : {baseEdit_, leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!leftEdit_->text().trimmed().isEmpty()
                && !rightEdit_->text().trimmed().isEmpty()) {
                startMerge();
            }
        });
    }
    const auto remergeOnRuleChange = [this]() {
        notifyInputsChanged();
        if (!restoring_ && !busy() && saveAction_->isEnabled()
            && !outputEdit_->document()->isModified() && !choicesModified_
            && !leftEdit_->text().trimmed().isEmpty()
            && !rightEdit_->text().trimmed().isEmpty()) {
            startMerge();
        }
    };
    connect(ignoreWhitespaceCheck_, &QCheckBox::toggled, this, remergeOnRuleChange);
    connect(ignoreCaseCheck_, &QCheckBox::toggled, this, remergeOnRuleChange);
    connect(ignoreCommentsCheck_, &QCheckBox::toggled, this, remergeOnRuleChange);
    syncAnchorActions();
    connect(lookaheadSpin_, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this, [this](int) { notifyInputsChanged(); });
    connect(baseButton_, &QPushButton::clicked, this, &TextMergeDialog::browseBase);
    connect(leftButton_, &QPushButton::clicked, this, &TextMergeDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &TextMergeDialog::browseRight);
    connect(mergeButton_, &QPushButton::clicked, this, &TextMergeDialog::startMerge);
    connect(cancelButton_, &QPushButton::clicked, this, &TextMergeDialog::cancelMerge);
    connect(saveButton_, &QPushButton::clicked, this, &TextMergeDialog::saveResult);
    connect(rulesButton_, &QToolButton::toggled, this,
            [this, sessionAdvancedRow](bool visible) {
        sessionAdvancedRow->setVisible(visible);
        rulesWidget_->setVisible(visible);
        rulesButton_->setArrowType(visible ? Qt::DownArrow : Qt::RightArrow);
    });
    connect(conflictTable_, &QTableWidget::cellClicked,
            this, &TextMergeDialog::jumpToConflict);
    connect(conflictTable_, &QTableWidget::cellDoubleClicked,
            this, &TextMergeDialog::jumpToConflict);
    outputEdit_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(outputEdit_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QMenu* menu = outputEdit_->createStandardContextMenu(pos);
        if (!menu) return;
        menu->addSeparator();
        if (useLeftButton_->isEnabled()) {
            menu->addAction(text("采用左侧 (Alt+L)"), this, &TextMergeDialog::useLeftConflict);
            if (useBaseButton_->isEnabled()) {
                menu->addAction(text("采用基准 (Alt+B)"), this, &TextMergeDialog::useBaseConflict);
            }
            menu->addAction(text("采用右侧 (Alt+R)"), this, &TextMergeDialog::useRightConflict);
            menu->addAction(text("采用两侧：先左后右 (Alt+Shift+B)"), this, &TextMergeDialog::useBothConflict);
            menu->addAction(text("采用两侧：先右后左 (Alt+Shift+R)"), this, &TextMergeDialog::useBothRightFirstConflict);
            menu->addSeparator();
        }
        menu->addAction(text("查找 (Ctrl+F)"), this, [this]() { openFindBar(false); });
        menu->addAction(text("替换 (Ctrl+H)"), this, [this]() { openFindBar(true); });
        menu->addSeparator();
        menu->addAction(text("上一冲突 (F7)"), this, &TextMergeDialog::previousConflict);
        menu->addAction(text("下一冲突 (F8)"), this, &TextMergeDialog::nextConflict);
        menu->exec(outputEdit_->mapToGlobal(pos));
        delete menu;
    });
    connect(findBar_, &TextFindBar::findRequested, this, &TextMergeDialog::runFind);
    connect(findBar_, &TextFindBar::replaceRequested, this, &TextMergeDialog::runReplace);
    connect(findBar_, &TextFindBar::criteriaChanged, this, &TextMergeDialog::updateFindSummary);
    connect(findBar_, &TextFindBar::closed, this, [this]() {
        clearSearchHighlights();
        outputEdit_->setFocus();
    });
    connect(outputEdit_, &MergeCodeEdit::gutterSourceClicked,
            this, &TextMergeDialog::handleOutputGutterClick);
    connect(outputEdit_, &MergeCodeEdit::gutterContextMenuRequested,
            this, &TextMergeDialog::showOutputGutterMenu);
    for (MergeCodeEdit* src : {basePreview_, leftPreview_, rightPreview_}) {
        connect(src->verticalScrollBar(), &QScrollBar::valueChanged, this, [this, src](int) {
            syncSourceScrollFrom(src);
        });
        connect(src->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this, src](int) {
            syncSourceHScrollFrom(src);
        });
    }
    connect(previousConflictButton_, &QPushButton::clicked,
            this, &TextMergeDialog::previousConflict);
    connect(nextConflictButton_, &QPushButton::clicked,
            this, &TextMergeDialog::nextConflict);
    connect(useBaseButton_, &QPushButton::clicked,
            this, &TextMergeDialog::useBaseConflict);
    connect(useLeftButton_, &QPushButton::clicked,
            this, &TextMergeDialog::useLeftConflict);
    connect(useRightButton_, &QPushButton::clicked,
            this, &TextMergeDialog::useRightConflict);
    connect(useBothButton_, &QPushButton::clicked,
            this, &TextMergeDialog::useBothConflict);
    connect(useBothRightFirstButton_, &QPushButton::clicked,
            this, &TextMergeDialog::useBothRightFirstConflict);
    connect(adoptLeftSelectionButton_, &QPushButton::clicked,
            this, [this]() { adoptSelectionFrom(false); });
    connect(adoptRightSelectionButton_, &QPushButton::clicked,
            this, [this]() { adoptSelectionFrom(true); });
    connect(outputEdit_->document(), &QTextDocument::contentsChange,
            this, &TextMergeDialog::onOutputContentsChange);
    connect(outputEdit_->document(), &QTextDocument::contentsChanged, this, [this]() {
        if (!updatingOutput_ && (!trackedConflicts_.isEmpty() || !trackedSections_.isEmpty())) {
            syncConflictsAfterEdit();
            syncSectionsAfterEdit();
        }
    });
    connect(outputEdit_->document(), &QTextDocument::modificationChanged,
            this, [this](bool) {
        notifyDirty();
    });
    workflowux::configureExport(saveButton_, text("将当前可编辑合并结果保存到目标文件"));
    workflowux::installStandardShortcuts(this, mergeButton_, cancelButton_,
                                         previousConflictButton_, nextConflictButton_);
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
    scheduleAutoMerge();
}

TextMergeDialog::~TextMergeDialog()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
    for (int i = 0; i < 3; ++i) {
        if (previewHosts_[i]) {
            previewHosts_[i]->cancelAndWait();
        }
    }
}

namespace {

bool buildMergeFindRegex(const QString& needle,
                         bool caseSensitive,
                         bool wholeWord,
                         bool useRegex,
                         QRegularExpression* outRegex,
                         QString* outError)
{
    QString pattern = useRegex ? needle : QRegularExpression::escape(needle);
    if (wholeWord) {
        pattern = QStringLiteral("\\b(?:") + pattern + QStringLiteral(")\\b");
    }
    QRegularExpression::PatternOptions opts = QRegularExpression::UseUnicodePropertiesOption;
    if (!caseSensitive) opts |= QRegularExpression::CaseInsensitiveOption;
    QRegularExpression re(pattern, opts);
    if (!re.isValid()) {
        if (outError) *outError = re.errorString();
        return false;
    }
    *outRegex = re;
    return true;
}

QString expandRegexReplacement(const QString& tmpl, const QRegularExpressionMatch& match)
{
    QString out;
    out.reserve(tmpl.size() + 16);
    for (int i = 0; i < tmpl.size(); ++i) {
        if (tmpl.at(i) == QLatin1Char('\\') && i + 1 < tmpl.size()) {
            const QChar next = tmpl.at(i + 1);
            if (next == QLatin1Char('\\')) {
                out.append(QLatin1Char('\\'));
                ++i;
                continue;
            }
            if (next.isDigit()) {
                const int grp = next.digitValue();
                if (grp >= 0 && grp <= match.lastCapturedIndex()) {
                    out.append(match.captured(grp));
                    ++i;
                    continue;
                }
            }
        }
        out.append(tmpl.at(i));
    }
    return out;
}

} // namespace

void TextMergeDialog::clearSearchHighlights()
{
    for (MergeCodeEdit* ed : {basePreview_, leftPreview_, rightPreview_, outputEdit_}) {
        if (ed) ed->clearSearchHighlight();
    }
    lastFindPane_ = nullptr;
    lastFindStart_ = -1;
    lastFindEnd_ = -1;
}

void TextMergeDialog::openFindBar(bool withReplace)
{
    if (!findBar_) return;
    QWidget* fw = QApplication::focusWidget();
    MergeCodeEdit* focused = nullptr;
    for (MergeCodeEdit* ed : {outputEdit_, leftPreview_, basePreview_, rightPreview_}) {
        if (ed && (fw == ed || ed->isAncestorOf(fw))) {
            focused = ed;
            break;
        }
    }
    if (focused) {
        const QString sel = focused->textCursor().selectedText();
        if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator)) {
            findBar_->setNeedle(sel);
        }
    }
    findBar_->open(withReplace);
    updateFindSummary();
}

void TextMergeDialog::updateFindSummary()
{
    if (!findBar_ || !findBar_->isVisible()) return;
    lastFindPane_ = nullptr;
    lastFindStart_ = -1;
    lastFindEnd_ = -1;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) {
        clearSearchHighlights();
        findBar_->clearStatus();
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildMergeFindRegex(needle, findBar_->caseSensitive(), findBar_->wholeWord(),
                             findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }
    const int scope = findBar_->scopeId();
    QVector<MergeCodeEdit*> targets;
    if (scope == 0) targets = {outputEdit_, leftPreview_, basePreview_, rightPreview_};
    else if (scope == 1) targets = {outputEdit_};
    else if (scope == 2) targets = {leftPreview_};
    else if (scope == 3) targets = {basePreview_};
    else targets = {rightPreview_};

    constexpr int kMaxSummaryHits = 10000;
    int total = 0;
    bool capped = false;
    for (MergeCodeEdit* ed : targets) {
        if (!ed || capped) continue;
        if (ed->document()->characterCount() > 2 * 1024 * 1024) {
            findBar_->setStatusText(text("按 Enter 查找"));
            return;
        }
        auto it = re.globalMatch(ed->toPlainText());
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            if (m.capturedLength() == 0) continue;
            if (++total > kMaxSummaryHits) {
                capped = true;
                break;
            }
        }
    }
    if (capped) {
        findBar_->setStatusText(text("共 10000+ 处匹配"));
    } else {
        findBar_->setStatusText(total > 0 ? text("共 %1 处匹配").arg(total) : text("未找到匹配项"));
    }
}

void TextMergeDialog::runFind(bool backwards)
{
    if (!findBar_) return;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) {
        clearSearchHighlights();
        findBar_->clearStatus();
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildMergeFindRegex(needle, findBar_->caseSensitive(), findBar_->wholeWord(),
                             findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }

    struct PaneEntry { MergeCodeEdit* edit; QString label; };
    const int scope = findBar_->scopeId();
    QVector<PaneEntry> panes;
    if (scope == 0) {
        panes = {{outputEdit_, text("输出")}, {leftPreview_, text("左侧")},
                 {basePreview_, text("基准")}, {rightPreview_, text("右侧")}};
    } else if (scope == 1) {
        panes = {{outputEdit_, text("输出")}};
    } else if (scope == 2) {
        panes = {{leftPreview_, text("左侧")}};
    } else if (scope == 3) {
        panes = {{basePreview_, text("基准")}};
    } else {
        panes = {{rightPreview_, text("右侧")}};
    }

    struct MatchHit { int paneIdx; int start; int len; };
    QVector<MatchHit> hits;
    for (int p = 0; p < panes.size(); ++p) {
        if (!panes.at(p).edit) continue;
        auto it = re.globalMatch(panes.at(p).edit->toPlainText());
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            if (m.capturedLength() == 0) continue;
            hits.append({p, static_cast<int>(m.capturedStart()), static_cast<int>(m.capturedLength())});
            if (hits.size() >= 10000) break;
        }
        if (hits.size() >= 10000) break;
    }
    if (hits.isEmpty()) {
        clearSearchHighlights();
        findBar_->setStatusText(text("未找到匹配项"));
        return;
    }

    int curPane = -1;
    int curPos = 0;
    if (lastFindPane_) {
        for (int p = 0; p < panes.size(); ++p) {
            if (panes.at(p).edit == lastFindPane_) {
                curPane = p;
                curPos = backwards ? lastFindStart_ : lastFindEnd_;
                break;
            }
        }
    }
    if (curPane < 0) {
        QWidget* fw = QApplication::focusWidget();
        for (int p = 0; p < panes.size(); ++p) {
            if (panes.at(p).edit && (fw == panes.at(p).edit || panes.at(p).edit->isAncestorOf(fw))) {
                curPane = p;
                curPos = backwards ? panes.at(p).edit->textCursor().selectionStart()
                                   : panes.at(p).edit->textCursor().selectionEnd();
                break;
            }
        }
    }

    int chosen = -1;
    if (curPane < 0) {
        chosen = backwards ? (hits.size() - 1) : 0;
    } else if (!backwards) {
        for (int i = 0; i < hits.size(); ++i) {
            if (hits.at(i).paneIdx > curPane
                || (hits.at(i).paneIdx == curPane && hits.at(i).start >= curPos)) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0) chosen = 0;
    } else {
        for (int i = hits.size() - 1; i >= 0; --i) {
            if (hits.at(i).paneIdx < curPane
                || (hits.at(i).paneIdx == curPane && hits.at(i).start + hits.at(i).len <= curPos)) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0) chosen = hits.size() - 1;
    }

    for (MergeCodeEdit* ed : {basePreview_, leftPreview_, rightPreview_, outputEdit_}) {
        if (ed) ed->clearSearchHighlight();
    }
    const MatchHit& hit = hits.at(chosen);
    MergeCodeEdit* target = panes.at(hit.paneIdx).edit;
    QTextCursor c(target->document());
    c.setPosition(hit.start);
    c.setPosition(hit.start + hit.len, QTextCursor::KeepAnchor);
    target->setTextCursor(c);
    target->centerCursor();
    target->setSearchHighlight(hit.start, hit.start + hit.len);
    lastFindPane_ = target;
    lastFindStart_ = hit.start;
    lastFindEnd_ = hit.start + hit.len;
    const int lineNum = target->document()->findBlock(hit.start).blockNumber() + 1;
    findBar_->setStatusText(text("%1 / %2 · %3第 %4 行")
                                .arg(chosen + 1).arg(hits.size())
                                .arg(panes.at(hit.paneIdx).label).arg(lineNum));
}

void TextMergeDialog::runReplace(bool replaceAll)
{
    if (!findBar_ || !outputEdit_ || busy()) return;
    const int scope = findBar_->scopeId();
    if (scope >= 2) {
        findBar_->setStatusText(text("源窗格为只读，请切至“合并结果”或“全部窗格”后替换"));
        return;
    }
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) {
        findBar_->setStatusText(text("请输入查找内容"));
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildMergeFindRegex(needle, findBar_->caseSensitive(), findBar_->wholeWord(),
                             findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }
    const QString replacement = findBar_->replacement();
    const bool useRegex = findBar_->useRegex();
    const QString docText = outputEdit_->toPlainText();

    if (replaceAll) {
        QVector<QRegularExpressionMatch> matches;
        auto it = re.globalMatch(docText);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            if (m.capturedLength() > 0) matches.append(m);
        }
        if (matches.isEmpty()) {
            findBar_->setStatusText(text("合并结果中未找到匹配项"));
            return;
        }
        QTextCursor edit(outputEdit_->document());
        edit.beginEditBlock();
        for (int i = matches.size() - 1; i >= 0; --i) {
            const auto& m = matches.at(i);
            const QString rep = useRegex ? expandRegexReplacement(replacement, m) : replacement;
            edit.setPosition(static_cast<int>(m.capturedStart()));
            edit.setPosition(static_cast<int>(m.capturedEnd()), QTextCursor::KeepAnchor);
            edit.insertText(rep);
        }
        edit.endEditBlock();
        outputEdit_->setTextCursor(edit);
        findBar_->setStatusText(text("已在合并结果中替换 %1 处").arg(matches.size()));
        return;
    }

    QTextCursor cur = outputEdit_->textCursor();
    QRegularExpressionMatch m = re.match(docText, cur.selectionStart());
    if (!m.hasMatch()) m = re.match(docText, 0);
    if (!m.hasMatch() || m.capturedLength() == 0) {
        findBar_->setStatusText(text("合并结果中未找到匹配项"));
        return;
    }
    const QString rep = useRegex ? expandRegexReplacement(replacement, m) : replacement;
    QTextCursor edit(outputEdit_->document());
    edit.beginEditBlock();
    edit.setPosition(static_cast<int>(m.capturedStart()));
    edit.setPosition(static_cast<int>(m.capturedEnd()), QTextCursor::KeepAnchor);
    edit.insertText(rep);
    edit.endEditBlock();
    outputEdit_->setTextCursor(edit);
    outputEdit_->centerCursor();
    findBar_->setStatusText(text("已在合并结果中替换 1 处"));
}
