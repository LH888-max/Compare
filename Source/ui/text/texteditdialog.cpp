#include "texteditdialog.h"
#include "workflowux.h"
#include "apptheme.h"
#include "workflowux.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QColor>
#include <QComboBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QSpinBox>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextBlock>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

} // namespace

TextEditDialog::TextEditDialog(const QString& leftPath,
                               const QString& rightPath,
                               const QVector<textcompare::TextDifference>& differences,
                               QWidget* parent)
    : QDialog(parent),
      leftPath_(leftPath),
      rightPath_(rightPath),
      leftLabel_(new QLabel(this)),
      rightLabel_(new QLabel(this)),
      leftEditor_(new QPlainTextEdit(this)),
      rightEditor_(new QPlainTextEdit(this)),
      syncScrollCheck_(new QCheckBox(text("同步垂直滚动"), this)),
      reloadButton_(new QPushButton(text("重新加载"), this)),
      saveLeftButton_(new QPushButton(text("保存左侧"), this)),
      saveRightButton_(new QPushButton(text("保存右侧"), this)),
      saveBothButton_(new QPushButton(text("保存两侧"), this)),
      previousDifferenceButton_(new QPushButton(text("上一处差异"), this)),
      nextDifferenceButton_(new QPushButton(text("下一处差异"), this)),
      copyLeftButton_(new QPushButton(text("右侧采用左侧"), this)),
      copyRightButton_(new QPushButton(text("左侧采用右侧"), this)),
      differenceLabel_(new QLabel(this)),
      searchSideCombo_(new QComboBox(this)),
      goToLineSpin_(new QSpinBox(this)),
      goToLineButton_(new QPushButton(text("跳转到行"), this)),
      undoButton_(new QPushButton(text("撤销"), this)),
      redoButton_(new QPushButton(text("重做"), this)),
      cursorPositionLabel_(new QLabel(this)),
      searchEdit_(new QLineEdit(this)),
      replaceEdit_(new QLineEdit(this)),
      caseSensitiveCheck_(new QCheckBox(text("区分大小写"), this)),
      findPreviousButton_(new QPushButton(text("上一个匹配"), this)),
      findNextButton_(new QPushButton(text("下一个匹配"), this)),
      replaceButton_(new QPushButton(text("替换当前"), this)),
      replaceAllButton_(new QPushButton(text("全部替换"), this)),
      searchStatusLabel_(new QLabel(this)),
      statusLabel_(new QLabel(this)),
      recompareTimer_(new QTimer(this)),
      loaded_(false),
      syncingScroll_(false),
      applyingDifference_(false),
      differences_(differences),
      currentDifference_(-1)
{
    setWindowTitle(text("双栏文本编辑"));
    resize(1200, 780);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);
    leftEditor_->setObjectName(QStringLiteral("leftTextEditor"));
    rightEditor_->setObjectName(QStringLiteral("rightTextEditor"));
    leftLabel_->setObjectName(QStringLiteral("leftTextFileInfo"));
    rightLabel_->setObjectName(QStringLiteral("rightTextFileInfo"));
    saveLeftButton_->setObjectName(QStringLiteral("saveLeftTextButton"));
    saveRightButton_->setObjectName(QStringLiteral("saveRightTextButton"));
    saveBothButton_->setObjectName(QStringLiteral("saveBothTextButton"));
    previousDifferenceButton_->setObjectName(QStringLiteral("previousTextDifferenceButton"));
    nextDifferenceButton_->setObjectName(QStringLiteral("nextTextDifferenceButton"));
    copyLeftButton_->setObjectName(QStringLiteral("copyTextDifferenceLeftToRightButton"));
    copyRightButton_->setObjectName(QStringLiteral("copyTextDifferenceRightToLeftButton"));
    searchSideCombo_->setObjectName(QStringLiteral("textSearchSide"));
    goToLineSpin_->setObjectName(QStringLiteral("textGoToLine"));
    goToLineButton_->setObjectName(QStringLiteral("goToTextLineButton"));
    undoButton_->setObjectName(QStringLiteral("undoSelectedTextButton"));
    redoButton_->setObjectName(QStringLiteral("redoSelectedTextButton"));
    cursorPositionLabel_->setObjectName(QStringLiteral("textCursorPosition"));
    searchEdit_->setObjectName(QStringLiteral("textSearchInput"));
    replaceEdit_->setObjectName(QStringLiteral("textReplaceInput"));
    caseSensitiveCheck_->setObjectName(QStringLiteral("textSearchCaseSensitive"));
    findPreviousButton_->setObjectName(QStringLiteral("previousTextMatchButton"));
    findNextButton_->setObjectName(QStringLiteral("nextTextMatchButton"));
    replaceButton_->setObjectName(QStringLiteral("replaceCurrentTextButton"));
    replaceAllButton_->setObjectName(QStringLiteral("replaceAllTextButton"));
    searchStatusLabel_->setObjectName(QStringLiteral("textSearchStatus"));
    differenceLabel_->setObjectName(QStringLiteral("textDifferenceStatus"));
    statusLabel_->setObjectName(QStringLiteral("textEditStatus"));
    recompareTimer_->setObjectName(QStringLiteral("textDynamicRecompareTimer"));
    recompareTimer_->setSingleShot(true);
    recompareTimer_->setInterval(350);
    leftEditor_->setLineWrapMode(QPlainTextEdit::NoWrap);
    rightEditor_->setLineWrapMode(QPlainTextEdit::NoWrap);
    const QFont mono = apptheme::monoFont();
    leftEditor_->setFont(mono);
    rightEditor_->setFont(mono);
    workflowux::installLinkedFontZoom(this, {leftEditor_, rightEditor_});
    syncScrollCheck_->setChecked(true);
    searchSideCombo_->addItem(text("左侧"));
    searchSideCombo_->addItem(text("右侧"));
    goToLineSpin_->setRange(1, 1);
    searchEdit_->setPlaceholderText(text("查找文本"));
    replaceEdit_->setPlaceholderText(text("替换为"));
    findPreviousButton_->setShortcut(QKeySequence(text("Shift+F3")));
    findNextButton_->setShortcut(QKeySequence(Qt::Key_F3));

    QWidget* leftPanel = new QWidget(this);
    QVBoxLayout* leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->addWidget(leftLabel_);
    leftLayout->addWidget(leftEditor_, 1);
    QWidget* rightPanel = new QWidget(this);
    QVBoxLayout* rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->addWidget(rightLabel_);
    rightLayout->addWidget(rightEditor_, 1);
    QSplitter* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setObjectName(QStringLiteral("textEditContentSplitter"));
    splitter->addWidget(leftPanel);
    splitter->addWidget(rightPanel);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);

    QWidget* commandRow = new QWidget(this);
    commandRow->setObjectName(QStringLiteral("textEditCommandRow"));
    QHBoxLayout* controls = new QHBoxLayout(commandRow);
    controls->setContentsMargins(0, 0, 0, 0);
    controls->addWidget(syncScrollCheck_);
    controls->addWidget(previousDifferenceButton_);
    controls->addWidget(nextDifferenceButton_);
    controls->addWidget(copyLeftButton_);
    controls->addWidget(copyRightButton_);
    controls->addWidget(differenceLabel_);
    controls->addStretch(1);
    controls->addWidget(reloadButton_);
    controls->addWidget(saveLeftButton_);
    controls->addWidget(saveRightButton_);
    controls->addWidget(saveBothButton_);
    QWidget* searchRow = new QWidget(this);
    searchRow->setObjectName(QStringLiteral("textEditSearchRow"));
    QHBoxLayout* searchControls = new QHBoxLayout(searchRow);
    searchControls->setContentsMargins(0, 0, 0, 0);
    searchControls->addWidget(searchSideCombo_);
    searchControls->addWidget(goToLineSpin_);
    searchControls->addWidget(goToLineButton_);
    searchControls->addWidget(undoButton_);
    searchControls->addWidget(redoButton_);
    searchControls->addWidget(cursorPositionLabel_);
    searchControls->addWidget(searchEdit_, 1);
    searchControls->addWidget(replaceEdit_, 1);
    searchControls->addWidget(caseSensitiveCheck_);
    searchControls->addWidget(findPreviousButton_);
    searchControls->addWidget(findNextButton_);
    searchControls->addWidget(replaceButton_);
    searchControls->addWidget(replaceAllButton_);
    searchControls->addWidget(searchStatusLabel_);
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 4);
    layout->setSpacing(4);
    layout->addWidget(commandRow);
    layout->addWidget(searchRow);
    layout->addWidget(splitter, 1);
    layout->addWidget(statusLabel_);

    connect(reloadButton_, &QPushButton::clicked, this, &TextEditDialog::reloadFiles);
    connect(saveLeftButton_, &QPushButton::clicked, this, &TextEditDialog::saveLeft);
    connect(saveRightButton_, &QPushButton::clicked, this, &TextEditDialog::saveRight);
    connect(saveBothButton_, &QPushButton::clicked, this, &TextEditDialog::saveBoth);
    connect(previousDifferenceButton_, &QPushButton::clicked,
            this, &TextEditDialog::previousDifference);
    connect(nextDifferenceButton_, &QPushButton::clicked,
            this, &TextEditDialog::nextDifference);
    connect(copyLeftButton_, &QPushButton::clicked,
            this, &TextEditDialog::copyLeftSide);
    connect(copyRightButton_, &QPushButton::clicked,
            this, &TextEditDialog::copyRightSide);
    connect(findPreviousButton_, &QPushButton::clicked, this, &TextEditDialog::findPrevious);
    connect(findNextButton_, &QPushButton::clicked, this, &TextEditDialog::findNext);
    connect(replaceButton_, &QPushButton::clicked, this, &TextEditDialog::replaceCurrent);
    connect(replaceAllButton_, &QPushButton::clicked, this, &TextEditDialog::replaceAll);
    connect(goToLineButton_, &QPushButton::clicked, this, &TextEditDialog::goToLine);
    connect(undoButton_, &QPushButton::clicked, this, &TextEditDialog::undoSelected);
    connect(redoButton_, &QPushButton::clicked, this, &TextEditDialog::redoSelected);
    connect(leftEditor_->document(), &QTextDocument::undoAvailable,
            this, &TextEditDialog::updateUndoRedo);
    connect(leftEditor_->document(), &QTextDocument::redoAvailable,
            this, &TextEditDialog::updateUndoRedo);
    connect(rightEditor_->document(), &QTextDocument::undoAvailable,
            this, &TextEditDialog::updateUndoRedo);
    connect(rightEditor_->document(), &QTextDocument::redoAvailable,
            this, &TextEditDialog::updateUndoRedo);
    connect(leftEditor_, &QPlainTextEdit::cursorPositionChanged,
            this, &TextEditDialog::updateCursorPosition);
    connect(rightEditor_, &QPlainTextEdit::cursorPositionChanged,
            this, &TextEditDialog::updateCursorPosition);
    connect(searchSideCombo_, static_cast<void (QComboBox::*)(int)>(
                &QComboBox::currentIndexChanged), this, [this](int) {
        goToLineSpin_->setMaximum(qMax(1, searchEditor()->document()->blockCount()));
        updateUndoRedo();
    });
    connect(searchEdit_, &QLineEdit::returnPressed, this, &TextEditDialog::findNext);
    QShortcut* findShortcut = new QShortcut(QKeySequence::Find, this);
    workflowux::bindCustomShortcut(findShortcut, QStringLiteral("find"), QKeySequence::Find);
    connect(findShortcut, &QShortcut::activated, this, [this]() {
        searchEdit_->setFocus();
        searchEdit_->selectAll();
    });
    QShortcut* recompareShortcut = new QShortcut(QKeySequence(Qt::Key_F5), this);
    workflowux::bindCustomShortcut(recompareShortcut, QStringLiteral("recompare"), QKeySequence(Qt::Key_F5));
    connect(recompareShortcut, &QShortcut::activated,
            this, &TextEditDialog::recompareEditedText);
    connect(leftEditor_->document(), &QTextDocument::modificationChanged,
            this, &TextEditDialog::updateModifiedLabels);
    connect(rightEditor_->document(), &QTextDocument::modificationChanged,
            this, &TextEditDialog::updateModifiedLabels);
    connect(leftEditor_->document(), &QTextDocument::contentsChanged, this, [this]() {
        if (loaded_ && !applyingDifference_) {
            invalidateDifferences();
            scheduleDynamicRecompare();
        }
    });
    connect(rightEditor_->document(), &QTextDocument::contentsChanged, this, [this]() {
        if (loaded_ && !applyingDifference_) {
            invalidateDifferences();
            scheduleDynamicRecompare();
        }
    });
    connect(recompareTimer_, &QTimer::timeout,
            this, &TextEditDialog::recompareEditedText);
    connect(leftEditor_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
        if (!syncScrollCheck_->isChecked() || syncingScroll_) return;
        syncingScroll_ = true;
        const int sourceMaximum = leftEditor_->verticalScrollBar()->maximum();
        const int targetMaximum = rightEditor_->verticalScrollBar()->maximum();
        rightEditor_->verticalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        syncingScroll_ = false;
    });
    connect(rightEditor_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
        if (!syncScrollCheck_->isChecked() || syncingScroll_) return;
        syncingScroll_ = true;
        const int sourceMaximum = rightEditor_->verticalScrollBar()->maximum();
        const int targetMaximum = leftEditor_->verticalScrollBar()->maximum();
        leftEditor_->verticalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        syncingScroll_ = false;
    });

    loadFiles(false);
}

void TextEditDialog::setCompareOptions(const textcompare::TextCompareOptions& options)
{
    compareOptions_ = options;
}

void TextEditDialog::closeEvent(QCloseEvent* event)
{
    if (!hasUnsavedChanges()) {
        event->accept();
        return;
    }
    const QMessageBox::StandardButton answer = QMessageBox::question(
        this, text("放弃未保存修改"), text("左右文本仍有未保存修改，确定关闭吗？"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    answer == QMessageBox::Yes ? event->accept() : event->ignore();
}

void TextEditDialog::reloadFiles()
{
    loadFiles(true);
}

void TextEditDialog::saveLeft()
{
    if (saveSide(&leftSnapshot_, leftEditor_, text("左侧"))) emit filesSaved();
}

void TextEditDialog::saveRight()
{
    if (saveSide(&rightSnapshot_, rightEditor_, text("右侧"))) emit filesSaved();
}

void TextEditDialog::saveBoth()
{
    if (!loaded_) return;
    QString error;
    if (!textedit::documentMatchesSnapshot(leftSnapshot_, &error)
        || !textedit::documentMatchesSnapshot(rightSnapshot_, &error)) {
        QMessageBox::critical(this, text("无法保存"), error);
        return;
    }
    const bool leftNeeded = leftEditor_->document()->isModified();
    const bool rightNeeded = rightEditor_->document()->isModified();
    if ((!leftNeeded || saveSide(&leftSnapshot_, leftEditor_, text("左侧")))
        && (!rightNeeded || saveSide(&rightSnapshot_, rightEditor_, text("右侧")))) {
        statusLabel_->setText(text("两侧修改已逐文件保存。"));
        emit filesSaved();
    }
}

void TextEditDialog::updateModifiedLabels()
{
    leftLabel_->setText(text("左侧：") + leftPath_
                        + (leftEditor_->document()->isModified() ? text("  *未保存") : QString()));
    rightLabel_->setText(text("右侧：") + rightPath_
                         + (rightEditor_->document()->isModified() ? text("  *未保存") : QString()));
}

void TextEditDialog::previousDifference()
{
    navigateDifference(-1);
}

void TextEditDialog::nextDifference()
{
    navigateDifference(1);
}

void TextEditDialog::copyLeftSide()
{
    copyCurrentDifference(true);
}

void TextEditDialog::copyRightSide()
{
    copyCurrentDifference(false);
}

bool TextEditDialog::copyDifferenceSection(int firstDifference,
                                           int differenceCount,
                                           bool leftToRight)
{
    if (!loaded_ || firstDifference < 0 || differenceCount <= 0
        || firstDifference + differenceCount > differences_.size()) {
        return false;
    }
    for (int index = 0; index < differenceCount; ++index) {
        currentDifference_ = firstDifference;
        if (!copyCurrentDifference(leftToRight)) return false;
    }
    statusLabel_->setText(leftToRight
        ? text("当前差异段（%1 行）已复制到右侧，请检查后保存。")
              .arg(differenceCount)
        : text("当前差异段（%1 行）已复制到左侧，请检查后保存。")
              .arg(differenceCount));
    return true;
}

void TextEditDialog::findPrevious()
{
    findText(true);
}

void TextEditDialog::findNext()
{
    findText(false);
}

void TextEditDialog::replaceCurrent()
{
    QPlainTextEdit* editor = searchEditor();
    const QString needle = searchEdit_->text();
    if (!loaded_ || needle.isEmpty()) return;
    QTextCursor cursor = editor->textCursor();
    const Qt::CaseSensitivity sensitivity = caseSensitiveCheck_->isChecked()
        ? Qt::CaseSensitive : Qt::CaseInsensitive;
    if (!cursor.hasSelection() || cursor.selectedText().compare(needle, sensitivity) != 0) {
        if (!findText(false)) return;
        cursor = editor->textCursor();
    }
    cursor.insertText(replaceEdit_->text());
    editor->setTextCursor(cursor);
    searchStatusLabel_->setText(text("已替换 1 处"));
}

void TextEditDialog::replaceAll()
{
    QPlainTextEdit* editor = searchEditor();
    const QString needle = searchEdit_->text();
    if (!loaded_ || needle.isEmpty()) return;
    QTextDocument::FindFlags flags;
    if (caseSensitiveCheck_->isChecked()) flags |= QTextDocument::FindCaseSensitively;
    QTextCursor cursor(editor->document());
    int replacements = 0;
    cursor.beginEditBlock();
    QTextCursor match = editor->document()->find(needle, cursor, flags);
    while (!match.isNull()) {
        match.insertText(replaceEdit_->text());
        cursor = match;
        ++replacements;
        match = editor->document()->find(needle, cursor, flags);
    }
    cursor.endEditBlock();
    searchStatusLabel_->setText(text("已替换 %1 处").arg(replacements));
}

void TextEditDialog::goToLine()
{
    if (!loaded_) return;
    QPlainTextEdit* editor = searchEditor();
    const QTextBlock block = editor->document()->findBlockByNumber(goToLineSpin_->value() - 1);
    if (!block.isValid()) return;
    editor->setTextCursor(QTextCursor(block));
    editor->centerCursor();
    editor->setFocus();
    updateCursorPosition();
}

void TextEditDialog::updateCursorPosition()
{
    const QTextCursor left = leftEditor_->textCursor();
    const QTextCursor right = rightEditor_->textCursor();
    cursorPositionLabel_->setText(text("左 %1:%2  右 %3:%4")
        .arg(left.blockNumber() + 1).arg(left.positionInBlock() + 1)
        .arg(right.blockNumber() + 1).arg(right.positionInBlock() + 1));
}

void TextEditDialog::undoSelected()
{
    if (!loaded_) return;
    searchEditor()->undo();
    updateUndoRedo();
}

void TextEditDialog::redoSelected()
{
    if (!loaded_) return;
    searchEditor()->redo();
    updateUndoRedo();
}

void TextEditDialog::updateUndoRedo()
{
    QPlainTextEdit* editor = searchEditor();
    undoButton_->setEnabled(loaded_ && editor->document()->isUndoAvailable());
    redoButton_->setEnabled(loaded_ && editor->document()->isRedoAvailable());
}
