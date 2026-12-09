#include "textmergedialog.h"
#include "textcodec.h"
#include "textsyntax.h"

#include "asynctaskhost.h"
#include "apptheme.h"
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
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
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

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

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
    workflowux::configurePathField(label, edit, button, toolTip + text("路径"));
    label->setMinimumWidth(18);
    label->setAlignment(Qt::AlignCenter);
    layout->addWidget(label);
    layout->addWidget(edit, 1);
    layout->addWidget(button);
    return container;
}

QWidget* sourcePane(const QString& title, QPlainTextEdit* editor, QWidget* parent)
{
    QFrame* pane = new QFrame(parent);
    pane->setProperty("surfacePane", true);
    QVBoxLayout* layout = new QVBoxLayout(pane);
    layout->setContentsMargins(8, 6, 8, 8);
    layout->setSpacing(4);
    QLabel* header = new QLabel(title, pane);
    header->setProperty("paneHeader", true);
    layout->addWidget(header);
    layout->addWidget(editor);
    return pane;
}

bool hasConflictMarker(const QByteArray& data)
{
    const QStringList lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        if (line.startsWith(QStringLiteral("<<<<<<< "))
            || line.startsWith(QStringLiteral("||||||| "))
            || line == QStringLiteral("=======")
            || line.startsWith(QStringLiteral(">>>>>>> "))) {
            return true;
        }
    }
    return false;
}

class MergeCodeEdit;

class MergeLineGutter : public QWidget {
public:
    explicit MergeLineGutter(MergeCodeEdit* editor);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    MergeCodeEdit* editor_;
};

class MergeCodeEdit : public QPlainTextEdit {
public:
    explicit MergeCodeEdit(QWidget* parent = nullptr)
        : QPlainTextEdit(parent),
          gutter_(new MergeLineGutter(this))
    {
        gutter_->setObjectName(QStringLiteral("mergeLineNumberArea"));
        connect(this, &QPlainTextEdit::blockCountChanged, this, [this](int) {
            updateGutterWidth();
        });
        connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect& rect, int dy) {
            if (dy != 0) gutter_->scroll(0, dy);
            else gutter_->update(0, rect.y(), gutter_->width(), rect.height());
            if (rect.contains(viewport()->rect())) updateGutterWidth();
        });
        updateGutterWidth();
    }

    int gutterWidth() const
    {
        int digits = 1;
        int maxLine = qMax(1, blockCount());
        while (maxLine >= 10) {
            maxLine /= 10;
            ++digits;
        }
        return 14 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
    }

    void paintGutter(QPaintEvent* event)
    {
        QPainter painter(gutter_);
        painter.fillRect(event->rect(), palette().color(QPalette::AlternateBase));
        painter.setPen(palette().color(QPalette::Mid));
        painter.drawLine(gutter_->width() - 1, event->rect().top(),
                         gutter_->width() - 1, event->rect().bottom());
        painter.setFont(font());

        QTextBlock block = firstVisibleBlock();
        int blockNumber = block.blockNumber();
        int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
        int bottom = top + qRound(blockBoundingRect(block).height());
        const QColor numColor = palette().color(QPalette::PlaceholderText);
        painter.setPen(numColor.isValid() ? numColor : palette().color(QPalette::Text));
        while (block.isValid() && top <= event->rect().bottom()) {
            if (block.isVisible() && bottom >= event->rect().top()) {
                painter.drawText(0, top, gutter_->width() - 6, fontMetrics().height(),
                                 Qt::AlignRight | Qt::AlignVCenter,
                                 QString::number(blockNumber + 1));
            }
            block = block.next();
            top = bottom;
            bottom = top + qRound(blockBoundingRect(block).height());
            ++blockNumber;
        }
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QPlainTextEdit::resizeEvent(event);
        const QRect cr = contentsRect();
        gutter_->setGeometry(QRect(cr.left(), cr.top(), gutterWidth(), cr.height()));
    }

    void changeEvent(QEvent* event) override
    {
        QPlainTextEdit::changeEvent(event);
        if (event && event->type() == QEvent::FontChange) {
            updateGutterWidth();
            gutter_->update();
        }
    }

private:
    void updateGutterWidth()
    {
        setViewportMargins(gutterWidth(), 0, 0, 0);
        const QRect cr = contentsRect();
        gutter_->setGeometry(QRect(cr.left(), cr.top(), gutterWidth(), cr.height()));
    }

    MergeLineGutter* gutter_;
};

MergeLineGutter::MergeLineGutter(MergeCodeEdit* editor)
    : QWidget(editor), editor_(editor)
{
}

QSize MergeLineGutter::sizeHint() const
{
    return QSize(editor_->gutterWidth(), 0);
}

void MergeLineGutter::paintEvent(QPaintEvent* event)
{
    editor_->paintGutter(event);
}

QString normalizeNewlinesToLf(const QByteArray& utf8)
{
    QString s = QString::fromUtf8(utf8);
    s.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    s.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return s;
}

bool rangeContainsConflictMarkers(QTextDocument* doc, int startPos, int endPos)
{
    if (!doc || startPos < 0 || endPos <= startPos || endPos > doc->characterCount()) {
        return false;
    }
    QTextCursor cur(doc);
    cur.setPosition(startPos);
    cur.setPosition(endPos, QTextCursor::KeepAnchor);
    const QString snippet = cur.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    const QStringList lines = snippet.split(QLatin1Char('\n'));
    bool hasStart = false;
    bool hasMid = false;
    bool hasEnd = false;
    for (const QString& ln : lines) {
        if (ln.startsWith(QStringLiteral("<<<<<<< "))) hasStart = true;
        else if (ln == QStringLiteral("=======")) hasMid = true;
        else if (ln.startsWith(QStringLiteral(">>>>>>> "))) hasEnd = true;
    }
    return hasStart && hasMid && hasEnd;
}

QVector<QPair<int, int> > scanConflictMarkerRanges(QTextDocument* doc)
{
    QVector<QPair<int, int> > ranges;
    if (!doc) return ranges;
    int startPos = -1;
    bool sawEq = false;
    for (QTextBlock b = doc->firstBlock(); b.isValid(); b = b.next()) {
        const QString t = b.text();
        if (startPos < 0) {
            if (t.startsWith(QStringLiteral("<<<<<<< "))) {
                startPos = b.position();
                sawEq = false;
            }
        } else {
            if (t == QStringLiteral("=======")) {
                sawEq = true;
            } else if (sawEq && t.startsWith(QStringLiteral(">>>>>>> "))) {
                int endPos = b.position() + b.length();
                if (endPos > doc->characterCount() - 1) {
                    endPos = doc->characterCount() - 1;
                }
                if (endPos > startPos) {
                    ranges.append(qMakePair(startPos, endPos));
                }
                startPos = -1;
                sawEq = false;
            }
        }
    }
    return ranges;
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
      progressBar_(nullptr),
      statusLabel_(nullptr),
      conflictActionsWidget_(new QWidget(this)),
      previousConflictButton_(new QPushButton(text("上一冲突"), this)),
      nextConflictButton_(new QPushButton(text("下一冲突"), this)),
      conflictPositionLabel_(new QLabel(text("冲突 0 / 0"), this)),
      useBaseButton_(new QPushButton(text("采用基准"), this)),
      useLeftButton_(new QPushButton(text("采用左侧"), this)),
      useRightButton_(new QPushButton(text("采用右侧"), this)),
      useBothButton_(new QPushButton(text("采用两侧"), this)),
      adoptLeftSelectionButton_(new QPushButton(text("采用左侧选区"), this)),
      adoptRightSelectionButton_(new QPushButton(text("采用右侧选区"), this)),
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
        text("选择基准、左侧和右侧 UTF-8 文本文件。三个输入总计最多 64 MiB。"), this, false);
    progressBar_ = statusBar_->progressBar();
    statusLabel_ = statusBar_->messageLabel();
    connect(mergeAction_, &QAction::triggered, this, &TextMergeDialog::startMerge);
    connect(cancelAction_, &QAction::triggered, this, &TextMergeDialog::cancelMerge);
    connect(baseBrowseAction_, &QAction::triggered, this, &TextMergeDialog::browseBase);
    connect(leftBrowseAction_, &QAction::triggered, this, &TextMergeDialog::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &TextMergeDialog::browseRight);
    connect(saveAction_, &QAction::triggered, this, &TextMergeDialog::saveResult);
    saveAction_->setShortcut(QKeySequence::Save);
    saveAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    workflowux::bindCustomShortcut(saveAction_, QStringLiteral("save"), QKeySequence::Save);
    addAction(saveAction_);
    qRegisterMetaType<QVector<textmerge::TextMergeConflict> >(
        "QVector<textmerge::TextMergeConflict>");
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
    adoptLeftSelectionButton_->setObjectName(QStringLiteral("mergeAdoptLeftSelectionButton"));
    adoptRightSelectionButton_->setObjectName(QStringLiteral("mergeAdoptRightSelectionButton"));
    for (QPushButton* btn : {previousConflictButton_, nextConflictButton_,
                             useBaseButton_, useLeftButton_, useRightButton_,
                             useBothButton_, adoptLeftSelectionButton_, adoptRightSelectionButton_}) {
        btn->setProperty("compactAction", true);
    }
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
    outputEdit_->setPlaceholderText(text("合并结果将在这里显示；可以直接编辑后保存。"));
    outputEdit_->setLineWrapMode(QPlainTextEdit::NoWrap);
    const QFont fixedFont = apptheme::monoFont();
    const QList<QPlainTextEdit*> sourcePreviews = {basePreview_, leftPreview_, rightPreview_};
    for (QPlainTextEdit* preview : sourcePreviews) {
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
    useBothButton_->setToolTip(text("采用左侧内容，随后接右侧内容"));

    QHBoxLayout* conflictActionsLayout = new QHBoxLayout(conflictActionsWidget_);
    conflictActionsLayout->setContentsMargins(0, 0, 0, 0);
    conflictActionsLayout->setSpacing(4);
    conflictActionsLayout->addWidget(useLeftButton_);
    conflictActionsLayout->addWidget(useBaseButton_);
    conflictActionsLayout->addWidget(useRightButton_);
    conflictActionsLayout->addWidget(useBothButton_);
    conflictActionsLayout->addWidget(adoptLeftSelectionButton_);
    conflictActionsLayout->addWidget(adoptRightSelectionButton_);
    conflictActionsLayout->addStretch(1);
    conflictActionsLayout->addWidget(conflictPositionLabel_);
    conflictActionsLayout->addWidget(nextConflictButton_);
    conflictActionsLayout->addWidget(previousConflictButton_);
    conflictActionsWidget_->hide();

    QWidget* paths = new QWidget(this);
    paths->setObjectName(QStringLiteral("mergePathBar"));
    pathLayout_ = new QGridLayout(paths);
    pathLayout_->setContentsMargins(0, 0, 0, 0);
    pathLayout_->setHorizontalSpacing(6);
    pathLayout_->setVerticalSpacing(3);
    basePathField_ = pathField(text("基"), text("基准文件"), baseEdit_, baseButton_, paths);
    leftPathField_ = pathField(text("左"), text("左侧修改"), leftEdit_, leftButton_, paths);
    rightPathField_ = pathField(text("右"), text("右侧修改"), rightEdit_, rightButton_, paths);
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
        << text("冲突") << text("基准行范围") << text("结果行范围"));
    conflictTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
    conflictTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
    conflictTable_->setColumnWidth(0, 88);
    conflictTable_->setColumnWidth(1, 132);
    conflictTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    conflictTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    conflictTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    conflictTable_->setMaximumHeight(96);
    conflictTable_->hide();

    QSplitter* sourceSplitter = new QSplitter(Qt::Horizontal, this);
    sourceSplitter->setObjectName(QStringLiteral("mergeSourceSplitter"));
    sourceSplitter->addWidget(sourcePane(text("左侧修改"), leftPreview_, sourceSplitter));
    sourceSplitter->addWidget(sourcePane(text("基准（中心）"), basePreview_, sourceSplitter));
    sourceSplitter->addWidget(sourcePane(text("右侧修改"), rightPreview_, sourceSplitter));
    sourceSplitter->setStretchFactor(0, 1);
    sourceSplitter->setStretchFactor(1, 1);
    sourceSplitter->setStretchFactor(2, 1);

    contentSplitter_->setObjectName(QStringLiteral("mergeContentSplitter"));
    contentSplitter_->addWidget(sourceSplitter);
    QWidget* outputPane = sourcePane(text("合并结果（可编辑）"), outputEdit_, contentSplitter_);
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
    sessionContentLayout->setSpacing(4);
    sessionContentLayout->addWidget(conflictActionsWidget_);
    sessionContentLayout->addWidget(conflictTable_);
    sessionContentLayout->addWidget(contentSplitter_, 1);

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
    shellCommands.edit = {{QString(), nullptr, buttonAction(text("采用基准"), useBaseButton_)},
                          {QString(), nullptr, buttonAction(text("采用左侧"), useLeftButton_)},
                          {QString(), nullptr, buttonAction(text("采用右侧"), useRightButton_)},
                          {QString(), nullptr, buttonAction(text("采用两侧"), useBothButton_)},
                          {QString(), nullptr, pinLeftAction_},
                          {QString(), nullptr, pinRightAction_},
                          {QString(), nullptr, undoAlignAction_},
                          {QString(), nullptr, clearAlignAction_}};
    shellCommands.search = {{QString(), nullptr, buttonAction(text("上一冲突"), previousConflictButton_)},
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
            if (!baseEdit_->text().trimmed().isEmpty()
                && !leftEdit_->text().trimmed().isEmpty()
                && !rightEdit_->text().trimmed().isEmpty()) {
                startMerge();
            }
        });
    }
    connect(ignoreWhitespaceCheck_, &QCheckBox::toggled, this, &TextMergeDialog::notifyInputsChanged);
    connect(ignoreCaseCheck_, &QCheckBox::toggled, this, &TextMergeDialog::notifyInputsChanged);
    connect(ignoreCommentsCheck_, &QCheckBox::toggled, this, &TextMergeDialog::notifyInputsChanged);
    syncAnchorActions();
    connect(lookaheadSpin_, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this, &TextMergeDialog::notifyInputsChanged);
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
    connect(conflictTable_, &QTableWidget::cellDoubleClicked,
            this, &TextMergeDialog::jumpToConflict);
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
    connect(adoptLeftSelectionButton_, &QPushButton::clicked,
            this, [this]() { adoptSelectionFrom(false); });
    connect(adoptRightSelectionButton_, &QPushButton::clicked,
            this, [this]() { adoptSelectionFrom(true); });
    connect(outputEdit_->document(), &QTextDocument::contentsChanged, this, [this]() {
        if (!updatingOutput_ && !trackedConflicts_.isEmpty()) {
            syncConflictsAfterEdit();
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
    workflowux::setTabSequence({baseEdit_, baseButton_, leftEdit_, leftButton_,
                                rightEdit_, rightButton_, mergeButton_, cancelButton_,
                                rulesButton_, saveButton_, previousConflictButton_,
                                nextConflictButton_, outputEdit_});
    updateConflictControls();
    loadSourcePreview(basePath, basePreview_);
    loadSourcePreview(leftPath, leftPreview_);
    loadSourcePreview(rightPath, rightPreview_);
    setRunning(false);
}

TextMergeDialog::~TextMergeDialog()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
}

bool TextMergeDialog::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

void TextMergeDialog::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

QString TextMergeDialog::inputPath(int slot) const
{
    if (slot == 0) return baseEdit_->text().trimmed();
    if (slot == 1) return leftEdit_->text().trimmed();
    return rightEdit_->text().trimmed();
}

void TextMergeDialog::setInputPath(int slot, const QString& path)
{
    if (busy()) return;
    if (slot == 0) {
        baseEdit_->setText(path);
        loadSourcePreview(path, basePreview_);
    } else if (slot == 1) {
        leftEdit_->setText(path);
        loadSourcePreview(path, leftPreview_);
    } else {
        rightEdit_->setText(path);
        loadSourcePreview(path, rightPreview_);
    }
}

bool TextMergeDialog::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("三方合并正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void TextMergeDialog::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<int> TextMergeDialog::dropSlot(const QPoint& globalPos) const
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
    // Source splitter order is Left(1), Base(0), Right(2).
    if (third == 0) return 1;
    if (third == 1) return 0;
    return 2;
}

void TextMergeDialog::dropFiles(const QStringList& paths, std::optional<int> slot)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 3 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isFile();
        })) {
        setDropStatus(text("请拖入一个至三个本地文本文件。"));
        return;
    }
    if (paths.size() == 3) {
        setInputPath(1, paths.at(0));
        setInputPath(0, paths.at(1));
        setInputPath(2, paths.at(2));
        return;
    }
    if (paths.size() == 2) {
        setInputPath(1, paths.at(0));
        setInputPath(2, paths.at(1));
        return;
    }
    int targetSlot = slot.value_or(-1);
    if (targetSlot < 0) {
        if (inputPath(1).isEmpty()) targetSlot = 1;
        else if (inputPath(0).isEmpty()) targetSlot = 0;
        else targetSlot = 2;
    }
    setInputPath(targetSlot, paths.first());
}

QJsonObject TextMergeDialog::sessionState() const
{
    return {{QStringLiteral("basePathEdit"), baseEdit_->text()},
            {QStringLiteral("leftPathEdit"), leftEdit_->text()},
            {QStringLiteral("rightPathEdit"), rightEdit_->text()},
            {QStringLiteral("mergeIgnoreWhitespace"), ignoreWhitespaceCheck_->isChecked()},
            {QStringLiteral("mergeIgnoreCase"), ignoreCaseCheck_->isChecked()},
            {QStringLiteral("mergeIgnoreComments"), ignoreCommentsCheck_->isChecked()},
            {QStringLiteral("mergeLookahead"), lookaheadSpin_->value()}};
}

bool TextMergeDialog::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = text("三方合并任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    restoring_ = true;
    anchors_.clear();
    anchorUndo_.clear();
    const QString base = state.value(QStringLiteral("basePathEdit")).toString();
    const QString left = state.value(QStringLiteral("leftPathEdit")).toString();
    const QString right = state.value(QStringLiteral("rightPathEdit")).toString();
    baseEdit_->setText(base);
    leftEdit_->setText(left);
    rightEdit_->setText(right);
    ignoreWhitespaceCheck_->setChecked(state.value(QStringLiteral("mergeIgnoreWhitespace")).toBool());
    ignoreCaseCheck_->setChecked(state.value(QStringLiteral("mergeIgnoreCase")).toBool());
    ignoreCommentsCheck_->setChecked(state.value(QStringLiteral("mergeIgnoreComments")).toBool(false));
    lookaheadSpin_->setValue(state.value(QStringLiteral("mergeLookahead")).toInt(64));
    loadSourcePreview(base, basePreview_);
    loadSourcePreview(left, leftPreview_);
    loadSourcePreview(right, rightPreview_);
    updateAnchorMarks();
    syncAnchorActions();
    restoring_ = false;
    return true;
}

bool TextMergeDialog::addAnchor(bool rightSide,
                                quint64 baseLine,
                                quint64 sideLine,
                                QString* error)
{
    if (busy()) {
        if (error) *error = text("合并任务正在运行，请等待结束后再添加手工对齐。");
        return false;
    }
    const quint64 baseMax = static_cast<quint64>(basePreview_->document()->blockCount());
    const QPlainTextEdit* sideEdit = rightSide ? rightPreview_ : leftPreview_;
    const quint64 sideMax = static_cast<quint64>(sideEdit->document()->blockCount());
    if (baseLine == 0 || sideLine == 0
        || (baseMax > 0 && baseLine > baseMax)
        || (sideMax > 0 && sideLine > sideMax)) {
        if (error) *error = text("手工对齐行号超出当前预览范围。");
        return false;
    }
    for (const textmerge::MergeAnchor& existing : anchors_) {
        if (existing.rightSide != rightSide) continue;
        if (existing.baseLine == baseLine || existing.sideLine == sideLine) {
            if (error) *error = text("该行已存在手工对齐锚点，请先撤销或清空后重设。");
            return false;
        }
        if ((existing.baseLine < baseLine && existing.sideLine > sideLine)
            || (existing.baseLine > baseLine && existing.sideLine < sideLine)) {
            if (error) *error = text("新的手工对齐锚点与已有锚点交叉冲突，已拒绝。");
            return false;
        }
    }
    anchorUndo_.append(anchors_);
    textmerge::MergeAnchor anchor;
    anchor.rightSide = rightSide;
    anchor.baseLine = baseLine;
    anchor.sideLine = sideLine;
    anchors_.append(anchor);
    updateAnchorMarks();
    syncAnchorActions();
    const QString sideLabel = rightSide ? text("右侧") : text("左侧");
    statusLabel_->setText(
        text("已锚定%1第 %2 行 ↔ 基准第 %3 行（当前共 %4 处手工对齐），点击“开始合并”重算。")
            .arg(sideLabel).arg(sideLine).arg(baseLine).arg(anchors_.size()));
    return true;
}

bool TextMergeDialog::pinCurrentLine(bool rightSide)
{
    const quint64 baseLine = static_cast<quint64>(basePreview_->textCursor().blockNumber() + 1);
    const QPlainTextEdit* sideEdit = rightSide ? rightPreview_ : leftPreview_;
    const quint64 sideLine = static_cast<quint64>(sideEdit->textCursor().blockNumber() + 1);
    QString err;
    if (!addAnchor(rightSide, baseLine, sideLine, &err)) {
        statusLabel_->setText(err);
        return false;
    }
    return true;
}

void TextMergeDialog::undoAnchor()
{
    if (busy() || anchorUndo_.isEmpty()) return;
    anchors_ = anchorUndo_.takeLast();
    updateAnchorMarks();
    syncAnchorActions();
    statusLabel_->setText(text("已撤销上一步手工对齐，剩余 %1 处锚点。").arg(anchors_.size()));
}

void TextMergeDialog::clearAnchors()
{
    if (busy()) return;
    if (!anchors_.isEmpty()) {
        anchorUndo_.append(anchors_);
        anchors_.clear();
    }
    updateAnchorMarks();
    syncAnchorActions();
    statusLabel_->setText(text("已清空全部三方合并手工对齐锚点。"));
}

void TextMergeDialog::updateAnchorMarks()
{
    const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor anchorBg = dark ? QColor(20, 68, 82) : QColor(214, 244, 250);
    const QColor conflictBg = dark ? QColor(74, 58, 22) : QColor(254, 243, 199);
    const auto buildMarks = [&](QPlainTextEdit* editor,
                                const QVector<quint64>& anchorLines,
                                quint64 conflictStart,
                                quint64 conflictEnd) {
        QList<QTextEdit::ExtraSelection> selections;
        if (hasSourceConflictHighlight_ && conflictStart > 0) {
            const quint64 effectiveEnd = qMax(conflictStart, conflictEnd);
            for (quint64 ln = conflictStart; ln <= effectiveEnd; ++ln) {
                const QTextBlock block = editor->document()->findBlockByNumber(
                    static_cast<int>(ln - 1));
                if (!block.isValid()) break;
                QTextEdit::ExtraSelection sel;
                sel.cursor = QTextCursor(block);
                sel.format.setProperty(QTextFormat::FullWidthSelection, true);
                sel.format.setBackground(conflictBg);
                selections.append(sel);
            }
        }
        for (quint64 line : anchorLines) {
            if (line == 0) continue;
            const QTextBlock block = editor->document()->findBlockByNumber(
                static_cast<int>(line - 1));
            if (!block.isValid()) continue;
            QTextEdit::ExtraSelection sel;
            sel.cursor = QTextCursor(block);
            sel.format.setProperty(QTextFormat::FullWidthSelection, true);
            sel.format.setBackground(anchorBg);
            selections.append(sel);
        }
        editor->setExtraSelections(selections);
    };
    QVector<quint64> baseLines;
    QVector<quint64> leftLines;
    QVector<quint64> rightLines;
    for (const textmerge::MergeAnchor& a : anchors_) {
        baseLines.append(a.baseLine);
        if (a.rightSide) rightLines.append(a.sideLine);
        else leftLines.append(a.sideLine);
    }
    const bool hasBase = !baseEdit_->text().trimmed().isEmpty();
    buildMarks(basePreview_, baseLines,
               hasBase ? highlightedConflict_.baseStartLine : 0,
               hasBase ? highlightedConflict_.baseEndLine : 0);
    buildMarks(leftPreview_, leftLines,
               highlightedConflict_.leftStartLine > 0 ? highlightedConflict_.leftStartLine : highlightedConflict_.baseStartLine,
               highlightedConflict_.leftEndLine > 0 ? highlightedConflict_.leftEndLine : highlightedConflict_.baseEndLine);
    buildMarks(rightPreview_, rightLines,
               highlightedConflict_.rightStartLine > 0 ? highlightedConflict_.rightStartLine : highlightedConflict_.baseStartLine,
               highlightedConflict_.rightEndLine > 0 ? highlightedConflict_.rightEndLine : highlightedConflict_.baseEndLine);
    setProperty("mergeAnchorCount", anchors_.size());
}

void TextMergeDialog::syncAnchorActions()
{
    const bool enabled = !busy();
    pinLeftAction_->setEnabled(enabled);
    pinRightAction_->setEnabled(enabled);
    undoAlignAction_->setEnabled(enabled && !anchorUndo_.isEmpty());
    clearAlignAction_->setEnabled(enabled && !anchors_.isEmpty());
}

bool TextMergeDialog::hasUnsavedChanges() const
{
    return outputEdit_->document()->isModified() || choicesModified_;
}

void TextMergeDialog::notifyDirty()
{
    const bool dirty = hasUnsavedChanges();
    if (dirty == lastDirty_) return;
    lastDirty_ = dirty;
    emit dirtyChanged(dirty);
}

void TextMergeDialog::closeEvent(QCloseEvent* event)
{
    if (!isWindow() || !hasUnsavedChanges()) {
        if (taskHost_) taskHost_->requestCancel();
        QDialog::closeEvent(event);
        return;
    }
    QMessageBox prompt(QMessageBox::Question, text("合并结果尚未保存"),
                       text("当前合并结果仍有未保存修改。关闭前是否先保存？"),
                       QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    prompt.button(QMessageBox::Save)->setText(text("保存"));
    prompt.button(QMessageBox::Discard)->setText(text("放弃修改"));
    prompt.button(QMessageBox::Cancel)->setText(text("取消"));
    prompt.setDefaultButton(QMessageBox::Cancel);
    const int choice = prompt.exec();
    if (choice == QMessageBox::Cancel
        || (choice == QMessageBox::Save && !saveResult())) {
        event->ignore();
        return;
    }
    if (taskHost_) taskHost_->requestCancel();
    event->accept();
}

void TextMergeDialog::resizeEvent(QResizeEvent* event)
{
    QDialog::resizeEvent(event);
    if (isWindow() && shell_ && shell_->layout()) {
        const bool compact = height() < 640;
        shell_->layout()->setContentsMargins(8, compact ? 0 : 2, 8, compact ? 0 : 2);
        shell_->layout()->setSpacing(compact ? 0 : 4);
        if (statusBar_) {
            const int statusHeight = compact ? qMax(24, statusBar_->sizeHint().height()) : 28;
            statusBar_->setMinimumHeight(statusHeight);
        }
    }
    updatePathLayout();
}

void TextMergeDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event && event->type() == QEvent::PaletteChange) {
        if (baseSyntax_) baseSyntax_->rehighlight();
        if (leftSyntax_) leftSyntax_->rehighlight();
        if (rightSyntax_) rightSyntax_->rehighlight();
        if (outputSyntax_) outputSyntax_->rehighlight();
        if (conflictNavigationValid_ && currentConflict_ >= 0
            && currentConflict_ < conflicts_.size()) {
            selectConflict(currentConflict_);
        }
    }
}

void TextMergeDialog::browseBase()
{
    const QString path = QFileDialog::getOpenFileName(this, text("选择基准文本"), baseEdit_->text());
    if (!path.isEmpty()) {
        baseEdit_->setText(path);
        loadSourcePreview(path, basePreview_);
    }
}

void TextMergeDialog::browseLeft()
{
    const QString path = QFileDialog::getOpenFileName(this, text("选择左侧文本"), leftEdit_->text());
    if (!path.isEmpty()) {
        leftEdit_->setText(path);
        loadSourcePreview(path, leftPreview_);
    }
}

void TextMergeDialog::browseRight()
{
    const QString path = QFileDialog::getOpenFileName(this, text("选择右侧文本"), rightEdit_->text());
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        loadSourcePreview(path, rightPreview_);
    }
}

void TextMergeDialog::startMerge()
{
    if (busy()) return;
    const QString basePath = baseEdit_->text().trimmed();
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, text("缺少文件"), text("请至少选择左侧和右侧文本文件（基准留空将按两方合并）。"));
        return;
    }
    textmerge::TextMergeOptions options;
    options.ignoreWhitespace = ignoreWhitespaceCheck_->isChecked();
    options.ignoreCase = ignoreCaseCheck_->isChecked();
    options.ignoreComments = ignoreCommentsCheck_->isChecked();
    options.lookaheadLines = lookaheadSpin_->value();
    options.anchors = anchors_;
    if (outputEdit_->document()->isModified() || choicesModified_) {
        QMessageBox prompt(QMessageBox::Question, text("合并结果尚未保存"),
                           text("重新合并会替换当前编辑结果。是否先保存？"),
                           QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
        prompt.button(QMessageBox::Save)->setText(text("保存"));
        prompt.button(QMessageBox::Discard)->setText(text("放弃修改"));
        prompt.button(QMessageBox::Cancel)->setText(text("取消"));
        prompt.setDefaultButton(QMessageBox::Cancel);
        const int choice = prompt.exec();
        if (choice != QMessageBox::Discard && (choice != QMessageBox::Save || !saveResult())) {
            return;
        }
    }
    workflowux::setRetryState(mergeButton_, text("开始合并"), false);
    auto resultBox = std::make_shared<textmerge::TextMergeResult>();
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在读取并合并…"));
    taskHost_->start(
        [basePath, leftPath, rightPath, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            *resultBox = textmerge::mergeTextFiles(
                basePath, leftPath, rightPath, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [&report](const textmerge::TextMergeProgress& progress) {
                    const int pct = progress.totalInputBytes == 0 ? 1000
                        : static_cast<int>(qMin<quint64>(1000, progress.inputBytesRead * 1000 / progress.totalInputBytes));
                    report(pct, 1000,
                           text("已读取 %1 / %2 字节，已发现 %3 个冲突。")
                               .arg(QString::number(progress.inputBytesRead))
                               .arg(QString::number(progress.totalInputBytes))
                               .arg(QString::number(progress.conflictsFound)));
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("无法完成三方文本合并。") : resultBox->error;
            return out;
        },
        [this, resultBox](const comparetask::AsyncTaskOutcome& out) {
            detectedEncoding_ = resultBox->detectedEncoding;
            detectedBom_ = resultBox->detectedBom;
            detectedLineEnding_ = resultBox->detectedLineEnding.isEmpty()
                ? QByteArray("\n") : resultBox->detectedLineEnding;
            setRunning(false);
            if (out.canceled || resultBox->canceled) mergeCanceled();
            else if (!out.ok || !resultBox->ok) mergeFailed(out.error);
            else mergeCompleted(resultBox->clean, resultBox->mergedText, resultBox->conflicts);
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
}

void TextMergeDialog::cancelMerge()
{
    if (!busy()) return;
    taskHost_->requestCancel();
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(text("正在取消三方合并..."));
}

void TextMergeDialog::updateProgress(quint64 totalInputBytes,
                                     quint64 inputBytesRead,
                                     quint64 conflictsFound)
{
    const int value = totalInputBytes == 0 ? 1000
        : static_cast<int>(qMin<quint64>(1000, inputBytesRead * 1000 / totalInputBytes));
    progressBar_->setValue(value);
    statusLabel_->setText(text("已读取 %1 / %2 字节，已发现 %3 个冲突。")
        .arg(QString::number(inputBytesRead))
        .arg(QString::number(totalInputBytes))
        .arg(QString::number(conflictsFound)));
}

void TextMergeDialog::mergeCompleted(
    bool clean,
    const QByteArray& mergedText,
    const QVector<textmerge::TextMergeConflict>& conflicts)
{
    originalMergedText_ = mergedText.isNull() ? QByteArray("") : mergedText;
    choicesModified_ = false;
    conflicts_ = conflicts;
    trackedConflicts_.clear();
    activeConflictIndices_.clear();
    currentConflict_ = conflicts.isEmpty() ? -1 : 0;
    conflictNavigationValid_ = !conflicts.isEmpty();
    updatingOutput_ = true;
    outputEdit_->setExtraSelections({});
    clearSourceConflictHighlights();
    if (outputSyntax_) {
        const QString langPath = !baseEdit_->text().trimmed().isEmpty()
            ? baseEdit_->text().trimmed()
            : (!leftEdit_->text().trimmed().isEmpty()
                ? leftEdit_->text().trimmed() : rightEdit_->text().trimmed());
        outputSyntax_->setFilePath(langPath);
    }
    outputEdit_->setPlainText(QString::fromUtf8(mergedText));
    outputEdit_->document()->clearUndoRedoStacks();

    const int maxPos = qMax(0, outputEdit_->document()->characterCount() - 1);
    trackedConflicts_.reserve(conflicts.size());
    for (int i = 0; i < conflicts.size(); ++i) {
        const textmerge::TextMergeConflict& conflict = conflicts.at(i);
        const int byteOffset = static_cast<int>(qMin<quint64>(
            conflict.outputOffset, static_cast<quint64>(originalMergedText_.size())));
        const int byteEnd = static_cast<int>(qMin<quint64>(
            conflict.outputOffset + conflict.outputLength,
            static_cast<quint64>(originalMergedText_.size())));
        const int charStart = qMin(normalizeNewlinesToLf(originalMergedText_.left(byteOffset)).size(), maxPos);
        const int charEnd = qMin(normalizeNewlinesToLf(originalMergedText_.left(byteEnd)).size(), maxPos);
        TrackedConflict tc;
        tc.data = conflict;
        tc.startCursor = QTextCursor(outputEdit_->document());
        tc.startCursor.setKeepPositionOnInsert(false);
        tc.startCursor.setPosition(charStart);
        tc.endCursor = QTextCursor(outputEdit_->document());
        tc.endCursor.setKeepPositionOnInsert(true);
        tc.endCursor.setPosition(charEnd);
        tc.active = rangeContainsConflictMarkers(outputEdit_->document(), charStart, charEnd);
        if (tc.active) activeConflictIndices_.append(i);
        trackedConflicts_.append(tc);
    }
    updatingOutput_ = false;
    outputEdit_->document()->setModified(false);
    notifyDirty();
    conflictNavigationValid_ = !activeConflictIndices_.isEmpty();
    currentConflict_ = activeConflictIndices_.isEmpty() ? -1 : 0;
    rebuildConflictTable();
    updateConflictControls();
    if (!activeConflictIndices_.isEmpty()) selectConflict(0);
    progressBar_->setValue(1000);
    saveButton_->setEnabled(true);
    saveAction_->setEnabled(true);
    statusLabel_->setText(clean
        ? text("自动合并完成，没有冲突；可自由编辑、采用选区并保存结果。")
        : text("合并完成，存在 %1 个冲突；可导航采用基准/左/右/两侧，支持手工编辑并保留 Ctrl+Z 撤销。")
              .arg(activeConflictIndices_.size()));
}

void TextMergeDialog::startTwoWayMerge(const QString& leftPath, const QString& rightPath)
{
    setInputPath(0, QString());
    setInputPath(1, leftPath);
    setInputPath(2, rightPath);
    startMerge();
}

bool TextMergeDialog::adoptSelectionFrom(bool rightSide)
{
    if (busy()) return false;
    QPlainTextEdit* source = rightSide ? rightPreview_ : leftPreview_;
    if (!source) return false;
    QTextCursor srcCursor = source->textCursor();
    QString snippet;
    if (srcCursor.hasSelection()) {
        snippet = srcCursor.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    } else {
        snippet = srcCursor.block().text();
        if (!snippet.isEmpty()) snippet.append(QLatin1Char('\n'));
    }
    if (snippet.isEmpty()) {
        statusLabel_->setText(text("请先在左侧或右侧预览中选中内容或将光标置于目标行。"));
        return false;
    }
    const QString sideLabel = rightSide ? text("右侧") : text("左侧");
    if (conflictNavigationValid_ && currentConflict_ >= 0
        && currentConflict_ < activeConflictIndices_.size()
        && !outputEdit_->textCursor().hasSelection()) {
        const int idx = activeConflictIndices_.at(currentConflict_);
        TrackedConflict& tc = trackedConflicts_[idx];
        const int startPos = tc.startCursor.position();
        const int endPos = tc.endCursor.position();
        if (startPos < endPos && rangeContainsConflictMarkers(outputEdit_->document(), startPos, endPos)) {
            updatingOutput_ = true;
            QTextCursor edit(outputEdit_->document());
            edit.beginEditBlock();
            edit.setPosition(startPos);
            edit.setPosition(endPos, QTextCursor::KeepAnchor);
            edit.insertText(snippet);
            edit.endEditBlock();
            outputEdit_->setTextCursor(edit);
            updatingOutput_ = false;
            choicesModified_ = true;
            syncConflictsAfterEdit();
            notifyDirty();
            if (activeConflictIndices_.isEmpty()) {
                statusLabel_->setText(text("已采用%1选区解决全部冲突（Ctrl+Z 可撤销）；可检查结果并保存。").arg(sideLabel));
            } else {
                statusLabel_->setText(text("已采用%1选区，剩余 %2 个冲突（Ctrl+Z 可撤销）。")
                                          .arg(sideLabel)
                                          .arg(activeConflictIndices_.size()));
            }
            return true;
        }
    }
    QTextCursor outCursor = outputEdit_->textCursor();
    outCursor.beginEditBlock();
    outCursor.insertText(snippet);
    outCursor.endEditBlock();
    outputEdit_->setTextCursor(outCursor);
    outputEdit_->setFocus();
    statusLabel_->setText(text("已将%1选区插入合并结果光标处。").arg(sideLabel));
    return true;
}

void TextMergeDialog::mergeCanceled()
{
    statusLabel_->setText(text("合并已取消。"));
}

void TextMergeDialog::mergeFailed(const QString& error)
{
    statusLabel_->setText(error);
    workflowux::setRetryState(mergeButton_, text("开始合并"), true);
    QMessageBox::critical(this, text("合并失败"), error);
}

void TextMergeDialog::setOutputPath(const QString& path)
{
    outputPath_ = path.trimmed();
    outputSnapshot_ = atomicwriter::FileSnapshot();
    if (!outputPath_.isEmpty()) {
        if (QFileInfo::exists(outputPath_)) {
            atomicwriter::captureSnapshot(outputPath_, &outputSnapshot_);
        }
        statusLabel_->setText(text("已绑定输出路径（Ctrl+S 直接保存）：")
                              + QDir::toNativeSeparators(outputPath_));
    }
}

bool TextMergeDialog::saveResult()
{
    const QString textToSave = outputEdit_->toPlainText();
    const QByteArray utf8Check = textToSave.toUtf8();
    if (hasConflictMarker(utf8Check)
        && QMessageBox::question(
               this, text("仍有冲突标记"),
               text("合并结果中仍有冲突标记。确定仍要保存吗？"),
               QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel)
            != QMessageBox::Save) {
        return false;
    }
    QString path = outputPath_;
    if (path.isEmpty()) {
        path = QFileDialog::getSaveFileName(this, text("保存合并结果"));
    } else {
        const QString parentDir = QFileInfo(path).absolutePath();
        if (!parentDir.isEmpty()) {
            QDir().mkpath(parentDir);
        }
    }
    if (path.isEmpty()) return false;
    const QByteArray encoded = textcodec::encodeText(
        textToSave, detectedEncoding_, detectedBom_, detectedLineEnding_);
    const QString absTarget = QFileInfo(path).absoluteFilePath();
    const atomicwriter::FileSnapshot* expectedSnap =
        (outputSnapshot_.valid && outputSnapshot_.path.compare(absTarget, Qt::CaseInsensitive) == 0)
            ? &outputSnapshot_
            : nullptr;
    atomicwriter::FileSnapshot refreshedSnap;
    QString error;
    if (!textmerge::saveMergedText(path, encoded, &error, expectedSnap, &refreshedSnap)) {
        QMessageBox::critical(this, text("保存失败"), error);
        return false;
    }
    outputSnapshot_ = refreshedSnap;
    outputEdit_->document()->setModified(false);
    originalMergedText_ = utf8Check;
    choicesModified_ = false;
    notifyDirty();
    statusLabel_->setText(text("已保存合并结果：") + path);
    emit mergedFileSaved(path);
    return true;
}

void TextMergeDialog::jumpToConflict(int row, int)
{
    if (!conflictNavigationValid_) return;
    selectConflict(row);
}

void TextMergeDialog::previousConflict()
{
    if (!conflictNavigationValid_ || activeConflictIndices_.isEmpty()) return;
    selectConflict((currentConflict_ + activeConflictIndices_.size() - 1)
                   % activeConflictIndices_.size());
}

void TextMergeDialog::nextConflict()
{
    if (!conflictNavigationValid_ || activeConflictIndices_.isEmpty()) return;
    selectConflict((currentConflict_ + 1) % activeConflictIndices_.size());
}

void TextMergeDialog::useBaseConflict()
{
    applyConflictChoice(UseBase);
}

void TextMergeDialog::useLeftConflict()
{
    applyConflictChoice(UseLeft);
}

void TextMergeDialog::useRightConflict()
{
    applyConflictChoice(UseRight);
}

void TextMergeDialog::useBothConflict()
{
    applyConflictChoice(UseBoth);
}

void TextMergeDialog::rebuildConflictTable()
{
    conflictTable_->setRowCount(activeConflictIndices_.size());
    for (int row = 0; row < activeConflictIndices_.size(); ++row) {
        const TrackedConflict& tc = trackedConflicts_.at(activeConflictIndices_.at(row));
        const int startLine = tc.startCursor.blockNumber() + 1;
        const int endPos = qMax(tc.startCursor.position(), tc.endCursor.position() - 1);
        const int endLine = outputEdit_->document()->findBlock(endPos).blockNumber() + 1;
        conflictTable_->setItem(row, 0, new QTableWidgetItem(QString::number(row + 1)));
        conflictTable_->setItem(row, 1, new QTableWidgetItem(
            QStringLiteral("%1-%2").arg(tc.data.baseStartLine).arg(tc.data.baseEndLine)));
        conflictTable_->setItem(row, 2, new QTableWidgetItem(
            text("第 %1-%2 行").arg(startLine).arg(qMax(startLine, endLine))));
    }
    conflictTable_->setVisible(!activeConflictIndices_.isEmpty());
}

void TextMergeDialog::updateConflictControls()
{
    const int count = activeConflictIndices_.size();
    const bool enabled = conflictNavigationValid_ && count > 0;
    const bool hasBase = !baseEdit_->text().trimmed().isEmpty();
    previousConflictButton_->setEnabled(enabled && count > 1);
    nextConflictButton_->setEnabled(enabled && count > 1);
    useBaseButton_->setEnabled(enabled && hasBase);
    useLeftButton_->setEnabled(enabled);
    useRightButton_->setEnabled(enabled);
    useBothButton_->setEnabled(enabled);
    adoptLeftSelectionButton_->setEnabled(!busy() && !leftPreview_->toPlainText().isEmpty());
    adoptRightSelectionButton_->setEnabled(!busy() && !rightPreview_->toPlainText().isEmpty());
    conflictActionsWidget_->setVisible(count > 0);
    conflictPositionLabel_->setText(count == 0
        ? text("冲突 0 / 0")
        : text("冲突 %1 / %2").arg(qBound(1, currentConflict_ + 1, count)).arg(count));
}

void TextMergeDialog::highlightSourceConflict(const textmerge::TextMergeConflict& conflict)
{
    hasSourceConflictHighlight_ = true;
    highlightedConflict_ = conflict;
    updateAnchorMarks();

    const auto scrollToLine = [](QPlainTextEdit* editor, quint64 line1Based) {
        if (!editor || line1Based == 0 || editor->document()->blockCount() <= 0) return;
        const int blkNum = qBound(0, static_cast<int>(line1Based - 1),
                                  editor->document()->blockCount() - 1);
        QTextCursor c(editor->document()->findBlockByNumber(blkNum));
        editor->setTextCursor(c);
        editor->centerCursor();
    };
    if (!baseEdit_->text().trimmed().isEmpty()) {
        scrollToLine(basePreview_, conflict.baseStartLine);
    }
    scrollToLine(leftPreview_, conflict.leftStartLine > 0 ? conflict.leftStartLine : conflict.baseStartLine);
    scrollToLine(rightPreview_, conflict.rightStartLine > 0 ? conflict.rightStartLine : conflict.baseStartLine);
}

void TextMergeDialog::clearSourceConflictHighlights()
{
    if (!hasSourceConflictHighlight_) return;
    hasSourceConflictHighlight_ = false;
    updateAnchorMarks();
}

void TextMergeDialog::selectConflict(int index)
{
    if (!conflictNavigationValid_ || index < 0 || index >= activeConflictIndices_.size()) return;
    currentConflict_ = index;
    const TrackedConflict& tc = trackedConflicts_.at(activeConflictIndices_.at(index));
    const int startPos = tc.startCursor.position();
    const int endPos = tc.endCursor.position();
    QTextCursor cursor(outputEdit_->document());
    cursor.setPosition(qMin(startPos, qMax(0, outputEdit_->document()->characterCount() - 1)));
    outputEdit_->setTextCursor(cursor);
    outputEdit_->centerCursor();
    QTextEdit::ExtraSelection selection;
    selection.cursor = cursor;
    selection.cursor.setPosition(
        qMin(endPos, qMax(0, outputEdit_->document()->characterCount() - 1)),
        QTextCursor::KeepAnchor);
    const bool darkOutput = outputEdit_->palette().color(QPalette::Base).lightnessF() < 0.5;
    selection.format.setBackground(darkOutput ? QColor(74, 58, 22) : QColor(254, 243, 199));
    selection.format.setForeground(darkOutput ? QColor(248, 250, 252) : QColor(30, 41, 59));
    outputEdit_->setExtraSelections(QList<QTextEdit::ExtraSelection>() << selection);
    highlightSourceConflict(tc.data);
    conflictTable_->selectRow(index);
    updateConflictControls();
    outputEdit_->setFocus();
}

void TextMergeDialog::applyConflictChoice(ConflictChoice choice)
{
    if (!conflictNavigationValid_ || currentConflict_ < 0
        || currentConflict_ >= activeConflictIndices_.size()) return;
    const int idx = activeConflictIndices_.at(currentConflict_);
    TrackedConflict& tc = trackedConflicts_[idx];
    const int startPos = tc.startCursor.position();
    const int endPos = tc.endCursor.position();
    if (startPos >= endPos
        || !rangeContainsConflictMarkers(outputEdit_->document(), startPos, endPos)) {
        syncConflictsAfterEdit();
        return;
    }

    QByteArray replacement;
    if (choice == UseBase) replacement = tc.data.baseText;
    else if (choice == UseLeft) replacement = tc.data.leftText;
    else if (choice == UseRight) replacement = tc.data.rightText;
    else {
        replacement = tc.data.leftText;
        if (!replacement.isEmpty() && !tc.data.rightText.isEmpty()
            && !replacement.endsWith('\n') && !replacement.endsWith('\r')) {
            replacement += detectedLineEnding_;
        }
        replacement += tc.data.rightText;
    }
    const QString replacementText = normalizeNewlinesToLf(replacement);

    updatingOutput_ = true;
    QTextCursor edit(outputEdit_->document());
    edit.beginEditBlock();
    edit.setPosition(startPos);
    edit.setPosition(endPos, QTextCursor::KeepAnchor);
    edit.insertText(replacementText);
    edit.endEditBlock();
    outputEdit_->setTextCursor(edit);
    updatingOutput_ = false;
    choicesModified_ = true;
    syncConflictsAfterEdit();
    notifyDirty();
    if (activeConflictIndices_.isEmpty()) {
        outputEdit_->setExtraSelections(QList<QTextEdit::ExtraSelection>());
        clearSourceConflictHighlights();
        statusLabel_->setText(text("所有冲突均已处理（Ctrl+Z 可撤销）；可检查结果并保存。"));
    } else {
        selectConflict(currentConflict_);
        statusLabel_->setText(text("已采用当前选择，剩余 %1 个冲突（Ctrl+Z 可撤销）。")
                                  .arg(activeConflictIndices_.size()));
    }
}

void TextMergeDialog::syncConflictsAfterEdit()
{
    QTextDocument* doc = outputEdit_->document();
    QVector<QPair<int, int> > ownedRanges;
    activeConflictIndices_.clear();

    for (int i = 0; i < trackedConflicts_.size(); ++i) {
        TrackedConflict& tc = trackedConflicts_[i];
        const int s = tc.startCursor.position();
        const int e = tc.endCursor.position();
        if (tc.active && s < e && rangeContainsConflictMarkers(doc, s, e)) {
            ownedRanges.append(qMakePair(s, e));
            activeConflictIndices_.append(i);
        } else {
            tc.active = false;
        }
    }

    // Re-attach any conflict block restored via Ctrl+Z undo.
    const QVector<QPair<int, int> > docMarkers = scanConflictMarkerRanges(doc);
    if (docMarkers.size() > ownedRanges.size()) {
        for (const auto& range : docMarkers) {
            bool alreadyOwned = false;
            for (const auto& owned : ownedRanges) {
                if (qAbs(owned.first - range.first) <= 1 && qAbs(owned.second - range.second) <= 1) {
                    alreadyOwned = true;
                    break;
                }
            }
            if (alreadyOwned) continue;
            QTextCursor c(doc);
            c.setPosition(range.first);
            c.setPosition(range.second, QTextCursor::KeepAnchor);
            const QString blockText = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
            int matched = -1;
            for (int i = 0; i < trackedConflicts_.size(); ++i) {
                if (trackedConflicts_.at(i).active) continue;
                const QString leftNeed = normalizeNewlinesToLf(trackedConflicts_.at(i).data.leftText).trimmed();
                const QString rightNeed = normalizeNewlinesToLf(trackedConflicts_.at(i).data.rightText).trimmed();
                if ((leftNeed.isEmpty() || blockText.contains(leftNeed))
                    && (rightNeed.isEmpty() || blockText.contains(rightNeed))) {
                    matched = i;
                    break;
                }
            }
            if (matched < 0) {
                for (int i = 0; i < trackedConflicts_.size(); ++i) {
                    if (!trackedConflicts_.at(i).active) {
                        matched = i;
                        break;
                    }
                }
            }
            if (matched >= 0) {
                TrackedConflict& tc = trackedConflicts_[matched];
                tc.startCursor = QTextCursor(doc);
                tc.startCursor.setKeepPositionOnInsert(false);
                tc.startCursor.setPosition(range.first);
                tc.endCursor = QTextCursor(doc);
                tc.endCursor.setKeepPositionOnInsert(true);
                tc.endCursor.setPosition(range.second);
                tc.active = true;
                ownedRanges.append(range);
            }
        }
        activeConflictIndices_.clear();
        for (int i = 0; i < trackedConflicts_.size(); ++i) {
            if (trackedConflicts_.at(i).active) activeConflictIndices_.append(i);
        }
    }

    conflictNavigationValid_ = !activeConflictIndices_.isEmpty();
    if (activeConflictIndices_.isEmpty()) {
        currentConflict_ = -1;
        outputEdit_->setExtraSelections({});
        clearSourceConflictHighlights();
    } else {
        if (currentConflict_ < 0 || currentConflict_ >= activeConflictIndices_.size()) {
            currentConflict_ = activeConflictIndices_.size() - 1;
        }
        const TrackedConflict& cur = trackedConflicts_.at(activeConflictIndices_.at(currentConflict_));
        QTextEdit::ExtraSelection selection;
        selection.cursor = QTextCursor(doc);
        selection.cursor.setPosition(cur.startCursor.position());
        selection.cursor.setPosition(cur.endCursor.position(), QTextCursor::KeepAnchor);
        const bool darkOutput = outputEdit_->palette().color(QPalette::Base).lightnessF() < 0.5;
        selection.format.setBackground(darkOutput ? QColor(74, 58, 22) : QColor(254, 243, 199));
        selection.format.setForeground(darkOutput ? QColor(248, 250, 252) : QColor(30, 41, 59));
        outputEdit_->setExtraSelections({selection});
    }
    rebuildConflictTable();
    if (currentConflict_ >= 0 && currentConflict_ < conflictTable_->rowCount()) {
        conflictTable_->selectRow(currentConflict_);
    }
    updateConflictControls();
}

void TextMergeDialog::setRunning(bool running)
{
    baseEdit_->setEnabled(!running);
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    baseButton_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    ignoreWhitespaceCheck_->setEnabled(!running);
    ignoreCaseCheck_->setEnabled(!running);
    ignoreCommentsCheck_->setEnabled(!running);
    lookaheadSpin_->setEnabled(!running);
    syncAnchorActions();
    rulesButton_->setEnabled(!running);
    mergeButton_->setEnabled(!running);
    cancelButton_->setEnabled(running);
    mergeAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    baseBrowseAction_->setEnabled(!running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    outputEdit_->setReadOnly(running);
    conflictActionsWidget_->setEnabled(!running);
    conflictTable_->setEnabled(!running);
    saveButton_->setEnabled(!running
        && (!originalMergedText_.isNull() || outputEdit_->document()->isModified()));
    saveAction_->setEnabled(saveButton_->isEnabled());
    emit busyChanged();
}

void TextMergeDialog::loadSourcePreview(const QString& path, QPlainTextEdit* preview)
{
    if (preview == basePreview_ && baseSyntax_) baseSyntax_->setFilePath(path);
    else if (preview == leftPreview_ && leftSyntax_) leftSyntax_->setFilePath(path);
    else if (preview == rightPreview_ && rightSyntax_) rightSyntax_->setFilePath(path);
    preview->clear();
    if (path.trimmed().isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        preview->setPlainText(text("无法读取预览"));
        return;
    }
    const qint64 previewLimit = 1024ll * 1024ll;
    QByteArray bytes = file.read(previewLimit + 1);
    const bool truncated = bytes.size() > previewLimit;
    if (truncated) {
        bytes.truncate(previewLimit);
    }
    QString content = textcodec::decodePreview(bytes, truncated);
    if (truncated) {
        content += text("\n\n—— 预览仅显示前 1 MiB ——");
    }
    preview->setPlainText(content);
}

void TextMergeDialog::updatePathLayout()
{
    if (!pathLayout_ || !basePathField_) return;
    pathLayout_->removeWidget(basePathField_);
    pathLayout_->removeWidget(leftPathField_);
    pathLayout_->removeWidget(rightPathField_);
    if (width() >= 760) {
        pathLayout_->addWidget(basePathField_, 0, 0);
        pathLayout_->addWidget(leftPathField_, 0, 1);
        pathLayout_->addWidget(rightPathField_, 0, 2);
        pathLayout_->setColumnStretch(0, 1);
        pathLayout_->setColumnStretch(1, 1);
        pathLayout_->setColumnStretch(2, 1);
    } else {
        pathLayout_->addWidget(basePathField_, 0, 0, 1, 2);
        pathLayout_->addWidget(leftPathField_, 1, 0);
        pathLayout_->addWidget(rightPathField_, 1, 1);
        pathLayout_->setColumnStretch(0, 1);
        pathLayout_->setColumnStretch(1, 1);
        pathLayout_->setColumnStretch(2, 0);
    }
    pathLayout_->invalidate();
}

bool TextMergeDialog::canPrint() const
{
    return outputEdit_ && !outputEdit_->toPlainText().isEmpty();
}

bool TextMergeDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的三方合并结果。");
        return false;
    }
    QVector<QStringList> rows;
    const QStringList lines = outputEdit_->toPlainText().split(QLatin1Char('\n'));
    const int limit = qMin(lines.size(), 1500);
    for (int i = 0; i < limit; ++i) {
        rows.append(QStringList{QString::number(i + 1), lines.at(i)});
    }
    printbus::PrintJob job;
    job.title = text("三方文本合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("基准文件"), baseEdit_->text()}, {text("左侧文件"), leftEdit_->text()},
         {text("右侧文件"), rightEdit_->text()}, {text("冲突数"), QString::number(conflicts_.size())}},
        {text("行号"), text("合并输出内容")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_TextMerge_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void TextMergeDialog::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("打印预览"), text("请先执行三方文本合并。"));
        return;
    }
    QVector<QStringList> rows;
    const QStringList lines = outputEdit_->toPlainText().split(QLatin1Char('\n'));
    for (int i = 0; i < qMin(lines.size(), 1500); ++i) {
        rows.append(QStringList{QString::number(i + 1), lines.at(i)});
    }
    printbus::PrintJob job;
    job.title = text("三方文本合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("基准文件"), baseEdit_->text()}, {text("左侧文件"), leftEdit_->text()},
         {text("右侧文件"), rightEdit_->text()}},
        {text("行号"), text("合并输出内容")},
        rows);
    printbus::preview(this, job);
}

void TextMergeDialog::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("导出 PDF"), text("请先执行三方文本合并。"));
        return;
    }
    QVector<QStringList> rows;
    const QStringList lines = outputEdit_->toPlainText().split(QLatin1Char('\n'));
    for (int i = 0; i < qMin(lines.size(), 1500); ++i) {
        rows.append(QStringList{QString::number(i + 1), lines.at(i)});
    }
    printbus::PrintJob job;
    job.title = text("三方文本合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("基准文件"), baseEdit_->text()}, {text("左侧文件"), leftEdit_->text()},
         {text("右侧文件"), rightEdit_->text()}},
        {text("行号"), text("合并输出内容")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_TextMerge_Report.pdf");
    printbus::promptExportPdf(this, job);
}
