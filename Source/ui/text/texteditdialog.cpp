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

const quint64 kMaximumTotalBytes = 64ull * 1024ull * 1024ull;
const int kAutoRecompareMax = 4 * 1024 * 1024;

bool insertLine(QPlainTextEdit* editor, quint64 beforeLine, const QString& value)
{
    QTextCursor cursor(editor->document());
    if (beforeLine > 0
        && beforeLine <= static_cast<quint64>(editor->document()->blockCount())) {
        const QTextBlock block = editor->document()->findBlockByNumber(
            static_cast<int>(beforeLine - 1));
        cursor.setPosition(block.position());
        cursor.insertText(value + QLatin1Char('\n'));
    } else {
        cursor.movePosition(QTextCursor::End);
        QTextDocument* doc = editor->document();
        const bool hasContent = doc->blockCount() > 1 || !doc->firstBlock().text().isEmpty();
        if (hasContent && !doc->lastBlock().text().isEmpty()) {
            cursor.insertText(QStringLiteral("\n") + value);
        } else if (hasContent) {
            cursor.insertText(value + QStringLiteral("\n"));
        } else {
            cursor.insertText(value);
        }
    }
    editor->setTextCursor(cursor);
    return true;
}

bool deleteLine(QPlainTextEdit* editor, quint64 line)
{
    if (line == 0 || line > static_cast<quint64>(editor->document()->blockCount())) return false;
    const QTextBlock block = editor->document()->findBlockByNumber(static_cast<int>(line - 1));
    QTextCursor cursor(editor->document());
    if (block.next().isValid()) {
        cursor.setPosition(block.position());
        cursor.setPosition(block.position() + block.length(), QTextCursor::KeepAnchor);
    } else if (block.previous().isValid()) {
        cursor.setPosition(block.previous().position() + block.previous().length() - 1);
        cursor.setPosition(block.position() + block.length() - 1, QTextCursor::KeepAnchor);
    } else {
        cursor.setPosition(block.position());
        cursor.setPosition(block.position() + block.length() - 1, QTextCursor::KeepAnchor);
    }
    cursor.removeSelectedText();
    editor->setTextCursor(cursor);
    return true;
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

bool TextEditDialog::loadFiles(bool confirmDiscard)
{
    recompareTimer_->stop();
    if (confirmDiscard && hasUnsavedChanges()) {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            this, text("重新加载"), text("重新加载会放弃未保存修改，是否继续？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) return false;
    }
    const QFileInfo leftInfo(leftPath_);
    const QFileInfo rightInfo(rightPath_);
    if (!leftInfo.exists() || !rightInfo.exists() || leftInfo.size() < 0 || rightInfo.size() < 0
        || static_cast<quint64>(leftInfo.size()) + static_cast<quint64>(rightInfo.size())
            > kMaximumTotalBytes) {
        loaded_ = false;
        setEditorsEnabled(false);
        statusLabel_->setText(text("双栏编辑要求两个 UTF-8 文件存在且总计不超过 64 MiB。"));
        return false;
    }
    textedit::TextDocumentSnapshot left;
    textedit::TextDocumentSnapshot right;
    QString error;
    if (!textedit::loadTextDocument(leftPath_, kMaximumTotalBytes, &left, &error)
        || !textedit::loadTextDocument(rightPath_, kMaximumTotalBytes, &right, &error)) {
        loaded_ = false;
        setEditorsEnabled(false);
        statusLabel_->setText(error);
        QMessageBox::critical(this, text("无法加载文本"), error);
        return false;
    }
    loaded_ = false;
    leftSnapshot_ = left;
    rightSnapshot_ = right;
    leftEditor_->setPlainText(left.text);
    rightEditor_->setPlainText(right.text);
    leftEditor_->document()->setModified(false);
    rightEditor_->document()->setModified(false);
    loaded_ = true;
    setEditorsEnabled(true);
    goToLineSpin_->setMaximum(qMax(1, searchEditor()->document()->blockCount()));
    updateCursorPosition();
    updateUndoRedo();
    updateModifiedLabels();
    if (confirmDiscard) {
        invalidateDifferences();
        scheduleDynamicRecompare();
    } else {
        applyDifferenceHighlights();
    }
    statusLabel_->setText(text("已加载；保存时会保留各自 UTF-8 BOM 和原换行风格，并拒绝覆盖外部修改。"));
    return true;
}

bool TextEditDialog::saveSide(textedit::TextDocumentSnapshot* snapshot,
                              QPlainTextEdit* editor,
                              const QString& sideName)
{
    if (!loaded_) return false;
    if (!editor->document()->isModified()) {
        statusLabel_->setText(sideName + text("没有未保存修改。"));
        return true;
    }
    QString error;
    if (!textedit::saveTextDocument(snapshot, editor->toPlainText(), &error)) {
        QMessageBox::critical(this, text("保存失败"), error);
        return false;
    }
    editor->document()->setModified(false);
    updateModifiedLabels();
    statusLabel_->setText(sideName + text("文本已保存。"));
    return true;
}

bool TextEditDialog::hasUnsavedChanges() const
{
    return leftEditor_->document()->isModified() || rightEditor_->document()->isModified();
}

void TextEditDialog::setEditorsEnabled(bool enabled)
{
    leftEditor_->setEnabled(enabled);
    rightEditor_->setEnabled(enabled);
    saveLeftButton_->setEnabled(enabled);
    saveRightButton_->setEnabled(enabled);
    saveBothButton_->setEnabled(enabled);
    previousDifferenceButton_->setEnabled(enabled && !differences_.isEmpty());
    nextDifferenceButton_->setEnabled(enabled && !differences_.isEmpty());
    copyLeftButton_->setEnabled(false);
    copyRightButton_->setEnabled(false);
    searchSideCombo_->setEnabled(enabled);
    goToLineSpin_->setEnabled(enabled);
    goToLineButton_->setEnabled(enabled);
    if (!enabled) {
        undoButton_->setEnabled(false);
        redoButton_->setEnabled(false);
    } else {
        updateUndoRedo();
    }
    searchEdit_->setEnabled(enabled);
    replaceEdit_->setEnabled(enabled);
    caseSensitiveCheck_->setEnabled(enabled);
    findPreviousButton_->setEnabled(enabled);
    findNextButton_->setEnabled(enabled);
    replaceButton_->setEnabled(enabled);
    replaceAllButton_->setEnabled(enabled);
}

QPlainTextEdit* TextEditDialog::searchEditor() const
{
    return searchSideCombo_->currentIndex() == 0 ? leftEditor_ : rightEditor_;
}

bool TextEditDialog::findText(bool backward)
{
    QPlainTextEdit* editor = searchEditor();
    const QString needle = searchEdit_->text();
    if (!loaded_ || needle.isEmpty()) {
        searchStatusLabel_->setText(text("请输入查找文本"));
        return false;
    }
    QTextDocument::FindFlags flags;
    if (backward) flags |= QTextDocument::FindBackward;
    if (caseSensitiveCheck_->isChecked()) flags |= QTextDocument::FindCaseSensitively;
    QTextCursor start = editor->textCursor();
    if (start.hasSelection()) {
        start.setPosition(backward ? start.selectionStart() : start.selectionEnd());
    }
    QTextCursor match = editor->document()->find(needle, start, flags);
    if (match.isNull()) {
        start = QTextCursor(editor->document());
        if (backward) start.movePosition(QTextCursor::End);
        match = editor->document()->find(needle, start, flags);
    }
    if (match.isNull()) {
        searchStatusLabel_->setText(text("未找到匹配文本"));
        return false;
    }
    editor->setTextCursor(match);
    editor->centerCursor();
    searchStatusLabel_->setText(text("%1匹配：第 %2 行")
        .arg(searchSideCombo_->currentText()).arg(match.blockNumber() + 1));
    return true;
}

void TextEditDialog::applyDifferenceHighlights()
{
    const bool dark = leftEditor_->palette().color(QPalette::Base).lightnessF() < 0.5;
    QList<QTextEdit::ExtraSelection> leftSelections;
    QList<QTextEdit::ExtraSelection> rightSelections;
    for (int i = 0; i < differences_.size(); ++i) {
        const textcompare::TextDifference& difference = differences_.at(i);
        const QColor color = difference.kind == textcompare::Modified
            ? (dark ? QColor(72, 32, 40) : QColor(255, 214, 214))
            : (dark ? QColor(68, 56, 24) : QColor(255, 239, 180));
        if (difference.lineA > 0
            && difference.lineA <= static_cast<quint64>(leftEditor_->document()->blockCount())) {
            QTextEdit::ExtraSelection selection;
            selection.cursor = QTextCursor(
                leftEditor_->document()->findBlockByNumber(static_cast<int>(difference.lineA - 1)));
            selection.cursor.select(QTextCursor::LineUnderCursor);
            selection.format.setBackground(color);
            leftSelections.append(selection);
        }
        if (difference.lineB > 0
            && difference.lineB <= static_cast<quint64>(rightEditor_->document()->blockCount())) {
            QTextEdit::ExtraSelection selection;
            selection.cursor = QTextCursor(
                rightEditor_->document()->findBlockByNumber(static_cast<int>(difference.lineB - 1)));
            selection.cursor.select(QTextCursor::LineUnderCursor);
            selection.format.setBackground(color);
            rightSelections.append(selection);
        }
    }
    leftEditor_->setExtraSelections(leftSelections);
    rightEditor_->setExtraSelections(rightSelections);
    previousDifferenceButton_->setEnabled(!differences_.isEmpty());
    nextDifferenceButton_->setEnabled(!differences_.isEmpty());
    copyLeftButton_->setEnabled(false);
    copyRightButton_->setEnabled(false);
    differenceLabel_->setText(differences_.isEmpty()
        ? text("没有可导航的已保留差异")
        : text("已高亮 %1 处已保留差异").arg(differences_.size()));
}

void TextEditDialog::navigateDifference(int delta)
{
    if (differences_.isEmpty()) return;
    currentDifference_ = (currentDifference_ + delta + differences_.size()) % differences_.size();
    const textcompare::TextDifference& difference = differences_.at(currentDifference_);
    if (difference.lineA > 0) {
        QTextCursor cursor(leftEditor_->document()->findBlockByNumber(
            static_cast<int>(difference.lineA - 1)));
        leftEditor_->setTextCursor(cursor);
        leftEditor_->centerCursor();
    }
    if (difference.lineB > 0) {
        QTextCursor cursor(rightEditor_->document()->findBlockByNumber(
            static_cast<int>(difference.lineB - 1)));
        rightEditor_->setTextCursor(cursor);
        rightEditor_->centerCursor();
    }
    differenceLabel_->setText(text("差异 %1 / %2").arg(currentDifference_ + 1).arg(differences_.size()));
    const bool canCopy = (difference.kind == textcompare::Modified
                          && difference.lineA > 0 && difference.lineB > 0)
        || (difference.kind == textcompare::LeftOnly && difference.lineA > 0)
        || (difference.kind == textcompare::RightOnly && difference.lineB > 0);
    copyLeftButton_->setEnabled(canCopy);
    copyRightButton_->setEnabled(canCopy);
}

bool TextEditDialog::copyCurrentDifference(bool leftToRight)
{
    if (currentDifference_ < 0 || currentDifference_ >= differences_.size()) return false;
    const textcompare::TextDifference difference = differences_.at(currentDifference_);
    if (difference.kind == textcompare::LeftOnly) {
        const QTextBlock source = leftEditor_->document()->findBlockByNumber(
            static_cast<int>(difference.lineA - 1));
        if (!source.isValid()) return false;
        applyingDifference_ = true;
        const bool changed = leftToRight
            ? insertLine(rightEditor_, difference.insertionLineB, source.text())
            : deleteLine(leftEditor_, difference.lineA);
        applyingDifference_ = false;
        if (changed) completeDifferenceMerge(!leftToRight,
            leftToRight ? difference.insertionLineB : difference.lineA,
            leftToRight ? 1 : -1);
        if (changed) statusLabel_->setText(leftToRight
            ? text("右侧已插入当前左侧独有行。") : text("左侧已删除当前独有行。"));
        return changed;
    }
    if (difference.kind == textcompare::RightOnly) {
        const QTextBlock source = rightEditor_->document()->findBlockByNumber(
            static_cast<int>(difference.lineB - 1));
        if (!source.isValid()) return false;
        applyingDifference_ = true;
        const bool changed = leftToRight
            ? deleteLine(rightEditor_, difference.lineB)
            : insertLine(leftEditor_, difference.insertionLineA, source.text());
        applyingDifference_ = false;
        if (changed) completeDifferenceMerge(!leftToRight,
            leftToRight ? difference.lineB : difference.insertionLineA,
            leftToRight ? -1 : 1);
        if (changed) statusLabel_->setText(leftToRight
            ? text("右侧已删除当前独有行。") : text("左侧已插入当前右侧独有行。"));
        return changed;
    }
    if (difference.kind != textcompare::Modified || difference.lineA == 0 || difference.lineB == 0) {
        return false;
    }
    QPlainTextEdit* sourceEditor = leftToRight ? leftEditor_ : rightEditor_;
    QPlainTextEdit* targetEditor = leftToRight ? rightEditor_ : leftEditor_;
    const quint64 sourceLine = leftToRight ? difference.lineA : difference.lineB;
    const quint64 targetLine = leftToRight ? difference.lineB : difference.lineA;
    const QTextBlock sourceBlock = sourceEditor->document()->findBlockByNumber(
        static_cast<int>(sourceLine - 1));
    const QTextBlock targetBlock = targetEditor->document()->findBlockByNumber(
        static_cast<int>(targetLine - 1));
    if (!sourceBlock.isValid() || !targetBlock.isValid()) return false;
    QTextCursor cursor(targetBlock);
    cursor.setPosition(targetBlock.position());
    cursor.setPosition(targetBlock.position() + targetBlock.length() - 1,
                       QTextCursor::KeepAnchor);
    applyingDifference_ = true;
    cursor.insertText(sourceBlock.text());
    applyingDifference_ = false;
    targetEditor->setTextCursor(cursor);
    completeDifferenceMerge(!leftToRight, targetLine, 0);
    statusLabel_->setText(leftToRight
        ? text("当前修改行已从左侧复制到右侧。")
        : text("当前修改行已从右侧复制到左侧。"));
    return true;
}

void TextEditDialog::completeDifferenceMerge(bool leftChanged, quint64 line, int lineDelta)
{
    if (currentDifference_ < 0 || currentDifference_ >= differences_.size()) return;
    differences_.removeAt(currentDifference_);
    if (line != 0 && lineDelta != 0) {
        for (int i = 0; i < differences_.size(); ++i) {
            textcompare::TextDifference& difference = differences_[i];
            quint64* differenceLine = leftChanged ? &difference.lineA : &difference.lineB;
            quint64* insertionLine = leftChanged
                ? &difference.insertionLineA : &difference.insertionLineB;
            const bool shiftDifference = lineDelta > 0
                ? *differenceLine >= line : *differenceLine > line;
            const bool shiftInsertion = lineDelta > 0
                ? *insertionLine >= line : *insertionLine > line;
            if (*differenceLine != 0 && shiftDifference) {
                *differenceLine = static_cast<quint64>(
                    static_cast<qint64>(*differenceLine) + lineDelta);
            }
            if (*insertionLine != 0 && shiftInsertion) {
                *insertionLine = static_cast<quint64>(
                    static_cast<qint64>(*insertionLine) + lineDelta);
            }
        }
    }
    currentDifference_ = -1;
    applyDifferenceHighlights();
    scheduleDynamicRecompare();
}

void TextEditDialog::scheduleDynamicRecompare()
{
    if (!loaded_) return;
    if (leftEditor_->document()->characterCount()
            + rightEditor_->document()->characterCount()
        > kAutoRecompareMax) {
        recompareTimer_->stop();
        statusLabel_->setText(text("当前编辑内容较大，为避免界面停顿已暂停自动重比较；按 F5 可手动重比较。"));
        return;
    }
    statusLabel_->setText(text("已检测到未保存修改，正在动态重新比较…"));
    recompareTimer_->start();
}

void TextEditDialog::recompareEditedText()
{
    if (!loaded_) return;
    recompareTimer_->stop();
    statusLabel_->setText(text("正在重新比较当前未保存内容…"));
    const textcompare::TextCompareResult result = textcompare::compareTextContents(
        leftEditor_->toPlainText(), rightEditor_->toPlainText(), compareOptions_);
    if (!result.ok) {
        differences_.clear();
        currentDifference_ = -1;
        applyDifferenceHighlights();
        statusLabel_->setText(text("动态重比较失败：") + result.error);
        return;
    }

    differences_ = result.differences;
    currentDifference_ = -1;
    applyDifferenceHighlights();
    if (result.equal) {
        statusLabel_->setText(text("动态重比较完成：两侧当前编辑内容相同。"));
    } else if (result.maxDifferencesReached) {
        statusLabel_->setText(text("动态重比较完成：至少发现 %1 处差异，当前保留前 %2 处。")
                              .arg(result.progress.differencesFound)
                              .arg(result.differences.size()));
    } else {
        statusLabel_->setText(text("动态重比较完成：当前编辑内容有 %1 处差异。")
                              .arg(result.progress.differencesFound));
    }
}

void TextEditDialog::invalidateDifferences()
{
    differences_.clear();
    currentDifference_ = -1;
    leftEditor_->setExtraSelections(QList<QTextEdit::ExtraSelection>());
    rightEditor_->setExtraSelections(QList<QTextEdit::ExtraSelection>());
    previousDifferenceButton_->setEnabled(false);
    nextDifferenceButton_->setEnabled(false);
    copyLeftButton_->setEnabled(false);
    copyRightButton_->setEnabled(false);
    differenceLabel_->setText(text("文本已修改，旧差异导航已失效"));
}
