#include "texteditcontroller.h"
#include "textaligncontroller.h"
#include "textfindbar.h"
#include "textpatch.h"
#include "textpreviewedit.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <climits>

namespace {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

bool buildFindMatcher(const QString& needle,
                      bool caseSensitive,
                      bool wholeWord,
                      bool useRegex,
                      QRegularExpression* regexOut,
                      QString* errorOut)
{
    QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
    if (!caseSensitive) opts |= QRegularExpression::CaseInsensitiveOption;
    if (useRegex) {
        const QString pattern = wholeWord ? QStringLiteral("\\b(?:%1)\\b").arg(needle) : needle;
        QRegularExpression re(pattern, opts);
        if (!re.isValid()) {
            if (errorOut) *errorOut = re.errorString();
            return false;
        }
        *regexOut = re;
        return true;
    }
    const QString escaped = QRegularExpression::escape(needle);
    *regexOut = QRegularExpression(wholeWord ? QStringLiteral("\\b%1\\b").arg(escaped) : escaped, opts);
    return true;
}

struct FindMatchHit {
    bool isRight = false;
    int start = 0;
    int end = 0;
};

bool rangeTouchesPlaceholder(TextPreviewEdit* editor, int start, int end)
{
    QTextDocument* doc = editor->document();
    const int sBlk = doc->findBlock(start).blockNumber();
    const int eBlk = doc->findBlock(end > start ? end - 1 : start).blockNumber();
    for (int b = sBlk; b <= eBlk; ++b) {
        if (editor->sourceLineAt(b) == 0) return true;
    }
    return false;
}

QVector<FindMatchHit> collectPaneMatches(TextPreviewEdit* editor,
                                         bool isRight,
                                         const QRegularExpression& re,
                                         int maxCount = 50000)
{
    QVector<FindMatchHit> hits;
    if (!editor || !editor->document()) return hits;
    const QString content = editor->toPlainText();
    if (content.isEmpty()) return hits;
    auto it = re.globalMatch(content);
    while (it.hasNext() && hits.size() < maxCount) {
        const QRegularExpressionMatch m = it.next();
        if (m.capturedLength() <= 0) continue;
        const int s = static_cast<int>(m.capturedStart());
        const int e = static_cast<int>(m.capturedEnd());
        if (rangeTouchesPlaceholder(editor, s, e)) continue;
        hits.append({isRight, s, e});
    }
    return hits;
}

} // namespace

TextEditController::TextEditController(TextPreviewEdit* leftPreview,
                                       TextPreviewEdit* rightPreview,
                                       TextAlignController* alignController)
    : leftPreview_(leftPreview),
      rightPreview_(rightPreview),
      alignController_(alignController)
{
}

bool TextEditController::hasInlineChanges() const
{
    return inlineEditing_
        && (leftPreview_->document()->isModified() || rightPreview_->document()->isModified());
}

void TextEditController::swapSides()
{
    std::swap(inlineLeftSnapshot_, inlineRightSnapshot_);
    std::swap(leftEncodingOverride_, rightEncodingOverride_);
}

TextPreviewEdit* TextEditController::focusedPreview() const
{
    QWidget* focus = QApplication::focusWidget();
    if (focus && (focus == rightPreview_ || rightPreview_->isAncestorOf(focus))) return rightPreview_;
    if (focus && (focus == leftPreview_ || leftPreview_->isAncestorOf(focus))) return leftPreview_;
    const bool leftSel = leftPreview_->textCursor().hasSelection();
    const bool rightSel = rightPreview_->textCursor().hasSelection();
    if (leftSel != rightSel) return leftSel ? leftPreview_ : rightPreview_;
    return lastFocusedRight_ ? rightPreview_ : leftPreview_;
}

QPair<quint64, quint64> TextEditController::selectedRange(TextPreviewEdit* preview,
                                                          bool previewLoaded) const
{
    if (!preview || !previewLoaded) return qMakePair(quint64(0), quint64(0));
    const QTextCursor cursor = preview->textCursor();
    const int firstPos = cursor.selectionStart();
    const int lastPos = cursor.selectionEnd() > firstPos ? cursor.selectionEnd() - 1 : firstPos;
    QTextBlock block = preview->document()->findBlock(firstPos);
    const QTextBlock lastBlock = preview->document()->findBlock(lastPos);
    if (!block.isValid() || !lastBlock.isValid()) return qMakePair(quint64(0), quint64(0));
    quint64 firstLine = 0, prevLine = 0;
    while (block.isValid()) {
        const quint64 srcLine = preview->sourceLineAt(block.blockNumber());
        if (srcLine == 0 || (prevLine != 0 && srcLine != prevLine + 1)) return qMakePair(quint64(0), quint64(0));
        if (firstLine == 0) firstLine = srcLine;
        prevLine = srcLine;
        if (block == lastBlock) break;
        block = block.next();
    }
    return qMakePair(firstLine, prevLine);
}

bool TextEditController::loadPreviewSide(const QString& path,
                                         const QString& overrideEnc,
                                         textedit::TextDocumentSnapshot* snap)
{
    QString err;
    if (textcompare::isDocumentTextPath(path)) {
        if (!textcompare::extractDocumentText(path, &snap->text, &err)) return false;
        snap->path = path;
        snap->encoding = textcodec::Encoding::Utf8;
        snap->lineEnding = QByteArray("\n");
        previewReadOnlyFallback_ = true;
        return true;
    }
    if (textedit::loadTextDocument(path, textsessioncodec::kMaximumPreviewBytes, snap, &err, overrideEnc)) {
        if (snap->encoding == textcodec::Encoding::Windows1252) previewReadOnlyFallback_ = true;
        return true;
    }
    if (overrideEnc.trimmed().isEmpty()
        && textedit::loadTextDocument(path, textsessioncodec::kMaximumPreviewBytes, snap, &err,
                                      QStringLiteral("windows-1252"))) {
        previewReadOnlyFallback_ = true;
        return true;
    }
    return false;
}

bool TextEditController::loadInlineDocuments(QWidget* owner,
                                             const QString& leftPath,
                                             const QString& rightPath,
                                             QString* statusOut)
{
    const QFileInfo li(leftPath), ri(rightPath);
    if (!li.exists() || !ri.exists() || li.size() < 0 || ri.size() < 0
        || static_cast<quint64>(li.size()) + static_cast<quint64>(ri.size())
            > textsessioncodec::kMaximumPreviewBytes) {
        const QString err = text("主窗格编辑要求两个文本文件存在且总计不超过 64 MiB。");
        if (statusOut) *statusOut = err;
        QMessageBox::warning(owner, text("无法进入主窗格编辑"), err);
        return false;
    }
    if (textcompare::isDocumentTextPath(leftPath) || textcompare::isDocumentTextPath(rightPath)) {
        const QString err = text("Word / PDF 文档当前仅支持只读提取对比，不支持直接文本写回。");
        if (statusOut) *statusOut = err;
        QMessageBox::information(owner, text("只读文档"), err);
        return false;
    }
    if (previewReadOnlyFallback_) {
        const QString err = text("当前为只读预览模式（Windows-1252 编码或包含超长行），为避免损坏原文件暂不支持主窗格直接编辑。");
        if (statusOut) *statusOut = err;
        QMessageBox::information(owner, text("只读预览"), err);
        return false;
    }
    textedit::TextDocumentSnapshot left, right;
    QString err;
    if (!textedit::loadTextDocument(leftPath, textsessioncodec::kMaximumPreviewBytes, &left, &err, leftEncodingOverride_)
        || !textedit::loadTextDocument(rightPath, textsessioncodec::kMaximumPreviewBytes, &right, &err, rightEncodingOverride_)) {
        if (statusOut) *statusOut = err;
        QMessageBox::critical(owner, text("无法进入主窗格编辑"), err);
        return false;
    }
    if (left.encoding == textcodec::Encoding::Windows1252 || right.encoding == textcodec::Encoding::Windows1252) {
        const QString wErr = text("Windows-1252 编码文件当前仅支持只读预览，不支持直接写回以免丢失非拉丁字符。");
        if (statusOut) *statusOut = wErr;
        QMessageBox::information(owner, text("只读预览"), wErr);
        return false;
    }
    inlineLeftSnapshot_ = left;
    inlineRightSnapshot_ = right;
    return true;
}

void TextEditController::enterInlineBuffers(QWidget* propertyHost,
                                            QPushButton* editButton,
                                            QToolButton* startButton)
{
    leftPreview_->setEmptySide(false);
    rightPreview_->setEmptySide(false);
    leftPreview_->setReadOnly(false);
    rightPreview_->setReadOnly(false);
    inlineEditing_ = true;
    if (propertyHost) propertyHost->setProperty("textInlineEditing", true);
    leftPreview_->setProperty("textInlineEditing", true);
    rightPreview_->setProperty("textInlineEditing", true);
    if (editButton) {
        editButton->setText(text("主窗格编辑中"));
        editButton->setToolTip(text("主窗格正在直接编辑；F5 重新比较当前未保存内容。"));
    }
    if (startButton) startButton->setToolTip(text("重新比较当前未保存内容 (F5)"));
}

void TextEditController::leaveInlineBuffers(QWidget* propertyHost,
                                            QPushButton* editButton,
                                            QToolButton* startButton)
{
    inlineRecomparePending_ = false;
    if (alignController_) {
        alignController_->setActive(false);
        alignController_->reset();
    }
    if (!inlineEditing_) return;
    inlineEditing_ = false;
    applyingInlineDocument_ = true;
    leftPreview_->setReadOnly(true);
    rightPreview_->setReadOnly(true);
    leftPreview_->document()->setModified(false);
    rightPreview_->document()->setModified(false);
    applyingInlineDocument_ = false;
    if (propertyHost) propertyHost->setProperty("textInlineEditing", false);
    leftPreview_->setProperty("textInlineEditing", false);
    rightPreview_->setProperty("textInlineEditing", false);
    if (editButton) {
        editButton->setText(text("编辑"));
        editButton->setToolTip(text("在主窗格中直接编辑文本"));
    }
    if (startButton) startButton->setToolTip(text("重新比较 (F5)"));
}

bool TextEditController::saveInlineTo(bool rightSide, const QString& path, QString* statusOut)
{
    if (!inlineEditing_ || path.trimmed().isEmpty()) return false;
    textedit::TextDocumentSnapshot* snap = rightSide ? &inlineRightSnapshot_ : &inlineLeftSnapshot_;
    TextPreviewEdit* editor = rightSide ? rightPreview_ : leftPreview_;
    const QString sideName = rightSide ? text("右侧") : text("左侧");
    QString err;
    if (!textedit::saveTextDocumentAs(path, snap, alignController_->realText(rightSide), &err)) {
        if (statusOut) *statusOut = sideName + text("保存失败：") + err;
        return false;
    }
    editor->document()->setModified(false);
    alignController_->markSideSaved(rightSide);
    if (statusOut) *statusOut = sideName + text("文本已保存：") + path;
    return true;
}

bool TextEditController::saveInlineSide(QWidget* owner,
                                        bool rightSide,
                                        QString* targetPathOut,
                                        QString* statusOut)
{
    textedit::TextDocumentSnapshot* snap = rightSide ? &inlineRightSnapshot_ : &inlineLeftSnapshot_;
    TextPreviewEdit* editor = rightSide ? rightPreview_ : leftPreview_;
    const QString sideName = rightSide ? text("右侧") : text("左侧");
    if (!inlineEditing_ || !snap || !editor) return false;
    if (snap->path.isEmpty()) {
        const QString targetPath = QFileDialog::getSaveFileName(
            owner, text("另存") + sideName + text("文本"), QString(),
            text("文本文件 (*.txt *.md *.cpp *.h *.py *.json *.xml *.log);;所有文件 (*.*)"));
        if (targetPath.isEmpty()) return false;
        if (!saveInlineTo(rightSide, targetPath, statusOut)) {
            QMessageBox::critical(owner, text("保存失败"), statusOut ? *statusOut : QString());
            return false;
        }
        if (targetPathOut) *targetPathOut = targetPath;
        return true;
    }
    if (!editor->document()->isModified()) {
        if (statusOut) *statusOut = sideName + text("没有未保存修改。");
        return true;
    }
    QString err;
    if (!textedit::saveTextDocument(snap, alignController_->realText(rightSide), &err)) {
        if (statusOut) *statusOut = sideName + text("保存失败：") + err;
        QMessageBox::critical(owner, text("保存失败"), err);
        return false;
    }
    editor->document()->setModified(false);
    alignController_->markSideSaved(rightSide);
    if (statusOut) *statusOut = sideName + text("文本已保存。");
    return true;
}

bool TextEditController::saveInlineWithFormatDialog(QWidget* owner,
                                                    bool rightSide,
                                                    QString* targetPathOut,
                                                    QString* statusOut)
{
    textedit::TextDocumentSnapshot* snap = rightSide ? &inlineRightSnapshot_ : &inlineLeftSnapshot_;
    const QString sideName = rightSide ? text("右侧") : text("左侧");
    QDialog dlg(owner);
    dlg.setWindowTitle(text("保存%1文本（编码与换行格式）").arg(sideName));
    auto* lay = new QVBoxLayout(&dlg);
    auto* form = new QFormLayout;
    auto* pathEdit = new QLineEdit(snap->path, &dlg);
    auto* browseBtn = new QPushButton(text("浏览..."), &dlg);
    auto* pathRow = new QHBoxLayout;
    pathRow->addWidget(pathEdit, 1);
    pathRow->addWidget(browseBtn);
    QObject::connect(browseBtn, &QPushButton::clicked, &dlg, [&dlg, pathEdit, sideName]() {
        const QString p = QFileDialog::getSaveFileName(&dlg, text("选择%1保存路径").arg(sideName), pathEdit->text());
        if (!p.isEmpty()) pathEdit->setText(p);
    });
    auto* encCombo = new QComboBox(&dlg);
    encCombo->addItem(text("UTF-8（无 BOM）"), static_cast<int>(textcodec::Encoding::Utf8));
    encCombo->addItem(text("UTF-8（带 BOM）"), static_cast<int>(textcodec::Encoding::Utf8Bom));
    encCombo->addItem(text("UTF-16 LE"), static_cast<int>(textcodec::Encoding::Utf16Le));
    encCombo->addItem(text("UTF-16 BE"), static_cast<int>(textcodec::Encoding::Utf16Be));
    encCombo->addItem(text("GB18030"), static_cast<int>(textcodec::Encoding::Gb18030));
    const int curEncIdx = encCombo->findData(static_cast<int>(snap->encoding));
    if (curEncIdx >= 0) encCombo->setCurrentIndex(curEncIdx);
    auto* eolCombo = new QComboBox(&dlg);
    eolCombo->addItem(text("CRLF (Windows \\r\\n)"), QByteArray("\r\n"));
    eolCombo->addItem(text("LF (Unix \\n)"), QByteArray("\n"));
    eolCombo->setCurrentIndex(snap->lineEnding == "\n" ? 1 : 0);
    form->addRow(text("目标文件"), pathRow);
    form->addRow(text("字符编码"), encCombo);
    form->addRow(text("换行格式"), eolCombo);
    lay->addLayout(form);
    auto* btnRow = new QHBoxLayout;
    btnRow->addStretch();
    auto* okBtn = new QPushButton(text("保存"), &dlg);
    auto* cancelBtn = new QPushButton(text("取消"), &dlg);
    okBtn->setDefault(true);
    QObject::connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    QObject::connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    btnRow->addWidget(okBtn);
    btnRow->addWidget(cancelBtn);
    lay->addLayout(btnRow);
    if (dlg.exec() != QDialog::Accepted) return false;
    const QString targetPath = pathEdit->text().trimmed();
    if (targetPath.isEmpty()) return false;
    const auto chosenEnc = static_cast<textcodec::Encoding>(encCombo->currentData().toInt());
    snap->encoding = chosenEnc;
    snap->hasBom = (chosenEnc == textcodec::Encoding::Utf8Bom
                    || chosenEnc == textcodec::Encoding::Utf16Le
                    || chosenEnc == textcodec::Encoding::Utf16Be);
    snap->utf8Bom = (chosenEnc == textcodec::Encoding::Utf8Bom);
    snap->lineEnding = eolCombo->currentData().toByteArray();
    if (!saveInlineTo(rightSide, targetPath, statusOut)) {
        QMessageBox::critical(owner, text("保存失败"), statusOut ? *statusOut : QString());
        return false;
    }
    if (targetPathOut) *targetPathOut = targetPath;
    return true;
}

bool TextEditController::copyCurrentInlineSegment(const textcompare::TextDifference& diff,
                                                  int blockA,
                                                  int blockB,
                                                  int currentInlineIndex,
                                                  const textcompare::TextCompareOptions& options,
                                                  bool leftToRight,
                                                  QString* statusOut)
{
    if (!inlineEditing_ || diff.lineA == 0 || diff.lineB == 0) return false;
    const QTextBlock bA = leftPreview_->document()->findBlockByNumber(blockA);
    const QTextBlock bB = rightPreview_->document()->findBlockByNumber(blockB);
    if (!bA.isValid() || !bB.isValid()) return false;
    const QString textA = bA.text(), textB = bB.text();
    const auto inl = textcompare::compareInlineText(textA, textB, options);
    const int total = qMax(inl.rangesA.size(), inl.rangesB.size());
    if (total <= 0) return false;
    const int segIdx = qBound(0, currentInlineIndex < 0 ? 0 : currentInlineIndex, total - 1);
    const bool hasA = segIdx < inl.rangesA.size();
    const bool hasB = segIdx < inl.rangesB.size();
    using RangeType = decltype(inl.rangesA)::value_type;
    const RangeType rA = hasA ? inl.rangesA.at(segIdx) : RangeType{};
    const RangeType rB = hasB ? inl.rangesB.at(segIdx) : RangeType{};
    TextPreviewEdit* targetEdit = leftToRight ? rightPreview_ : leftPreview_;
    const QTextBlock targetBlock = leftToRight ? bB : bA;
    const QString replacement = leftToRight
        ? (hasA ? textA.mid(rA.start, rA.length) : QString())
        : (hasB ? textB.mid(rB.start, rB.length) : QString());
    int dstStart = 0, dstLen = 0;
    if (leftToRight) {
        if (hasB) { dstStart = rB.start; dstLen = rB.length; }
        else if (hasA) {
            const int prevEndA = (segIdx > 0 && segIdx - 1 < inl.rangesA.size()) ? inl.rangesA.at(segIdx - 1).start + inl.rangesA.at(segIdx - 1).length : 0;
            const int prevEndB = (segIdx > 0 && segIdx - 1 < inl.rangesB.size()) ? inl.rangesB.at(segIdx - 1).start + inl.rangesB.at(segIdx - 1).length : 0;
            dstStart = qBound(0, prevEndB + qMax(0, rA.start - prevEndA), targetBlock.text().size());
        }
    } else {
        if (hasA) { dstStart = rA.start; dstLen = rA.length; }
        else if (hasB) {
            const int prevEndA = (segIdx > 0 && segIdx - 1 < inl.rangesA.size()) ? inl.rangesA.at(segIdx - 1).start + inl.rangesA.at(segIdx - 1).length : 0;
            const int prevEndB = (segIdx > 0 && segIdx - 1 < inl.rangesB.size()) ? inl.rangesB.at(segIdx - 1).start + inl.rangesB.at(segIdx - 1).length : 0;
            dstStart = qBound(0, prevEndA + qMax(0, rB.start - prevEndB), targetBlock.text().size());
        }
    }
    const int safeStart = qBound(0, dstStart, targetBlock.text().size());
    const int safeEnd = qBound(safeStart, safeStart + dstLen, targetBlock.text().size());
    QTextCursor cur(targetEdit->document());
    cur.beginEditBlock();
    cur.setPosition(targetBlock.position() + safeStart);
    cur.setPosition(targetBlock.position() + safeEnd, QTextCursor::KeepAnchor);
    cur.insertText(replacement);
    cur.endEditBlock();
    targetEdit->setTextCursor(cur);
    if (statusOut) {
        *statusOut = leftToRight
            ? text("已将当前行内差异片段采纳到右侧（可 Ctrl+Z 撤销）。")
            : text("已将当前行内差异片段采纳到左侧（可 Ctrl+Z 撤销）。");
    }
    return true;
}

bool TextEditController::editDetailLineDialog(QWidget* owner,
                                              const textcompare::TextDifference& diff,
                                              int blockA,
                                              int blockB,
                                              bool rightSide,
                                              QString* statusOut)
{
    if (!inlineEditing_) return false;
    const quint64 lineNo = rightSide ? diff.lineB : diff.lineA;
    if (lineNo == 0) return false;
    TextPreviewEdit* target = rightSide ? rightPreview_ : leftPreview_;
    const QTextBlock blk = target->document()->findBlockByNumber(rightSide ? blockB : blockA);
    if (!blk.isValid()) return false;
    const QString curText = blk.text();
    bool ok = false;
    const QString updated = QInputDialog::getText(
        owner, rightSide ? text("就地编辑右侧第 %1 行").arg(lineNo) : text("就地编辑左侧第 %1 行").arg(lineNo),
        text("完整行内容（确认后直接更新主窗格，支持 Ctrl+Z 撤销）："),
        QLineEdit::Normal, curText, &ok);
    if (!ok || updated == curText) return false;
    QTextCursor cur(target->document());
    cur.beginEditBlock();
    cur.setPosition(blk.position());
    cur.setPosition(blk.position() + curText.size(), QTextCursor::KeepAnchor);
    cur.insertText(updated);
    cur.endEditBlock();
    target->setTextCursor(cur);
    if (statusOut) {
        *statusOut = rightSide ? text("已更新右侧第 %1 行内容（可 Ctrl+Z 撤销）。").arg(lineNo)
                               : text("已更新左侧第 %1 行内容（可 Ctrl+Z 撤销）。").arg(lineNo);
    }
    return true;
}

void TextEditController::goToLinePrompt(QWidget* owner, bool previewLoaded, QString* statusOut)
{
    TextPreviewEdit* target = focusedPreview();
    if (!target) target = leftPreview_;
    const quint64 maxSrc = target->maximumSourceLine();
    const int maxLines = static_cast<int>(qBound(
        quint64(1), maxSrc > 0 ? maxSrc : static_cast<quint64>(qMax(1, target->document()->blockCount())), quint64(INT_MAX)));
    const quint64 curSrc = target->sourceLineAt(target->textCursor().blockNumber());
    const int curLine = qBound(1, curSrc > 0 ? static_cast<int>(qMin(curSrc, quint64(maxLines)))
                                             : qBound(1, target->textCursor().blockNumber() + 1, maxLines), maxLines);
    bool ok = false;
    const int chosen = QInputDialog::getInt(
        owner, text("跳转到行"), text("请输入目标文件行号（1 – %1）：").arg(maxLines),
        curLine, 1, maxLines, 1, &ok);
    if (!ok) return;
    int targetBlock = target->blockForSourceLine(static_cast<quint64>(chosen));
    if (targetBlock < 0) {
        if (!previewLoaded) {
            if (statusOut) *statusOut = text("第 %1 行位于当前大文件预览窗口之外，请在左侧概览条点击跳转。").arg(chosen);
            return;
        }
        targetBlock = qBound(0, chosen - 1, qMax(0, target->document()->blockCount() - 1));
    }
    const QTextBlock block = target->document()->findBlockByNumber(targetBlock);
    if (block.isValid()) {
        target->setTextCursor(QTextCursor(block));
        target->centerCursor();
        TextPreviewEdit* peer = (target == leftPreview_) ? rightPreview_ : leftPreview_;
        const QTextBlock peerBlock = peer->document()->findBlockByNumber(
            qBound(0, targetBlock, qMax(0, peer->document()->blockCount() - 1)));
        if (peerBlock.isValid()) {
            peer->setTextCursor(QTextCursor(peerBlock));
            peer->centerCursor();
        }
    }
}

QVector<QPair<int, quint64>> TextEditController::textBookmarks() const
{
    QVector<QPair<int, quint64>> result;
    for (auto it = textBookmarks_.cbegin(); it != textBookmarks_.cend(); ++it) {
        result.append(qMakePair(it.key(), it.value()));
    }
    return result;
}

bool TextEditController::setTextBookmarks(const QVector<QPair<int, quint64>>& bookmarks)
{
    QMap<int, quint64> validated;
    for (const auto& bm : bookmarks) {
        if (bm.first < 0 || bm.first > 9 || bm.second == 0
            || validated.contains(bm.first) || validated.values().contains(bm.second)) {
            continue;
        }
        validated.insert(bm.first, bm.second);
    }
    if (textBookmarks_ == validated) return false;
    textBookmarks_ = validated;
    markBookmarks();
    return true;
}

quint64 TextEditController::currentBookmarkLine(bool previewLoaded) const
{
    if (!previewLoaded) return 0;
    TextPreviewEdit* preview = focusedPreview();
    if (!preview) preview = leftPreview_;
    const int blk = preview->textCursor().blockNumber();
    if (blk < 0) return 0;
    const quint64 line = preview->sourceLineAt(blk);
    if (line > 0) return line;
    return ((preview == leftPreview_) ? rightPreview_ : leftPreview_)->sourceLineAt(blk);
}

bool TextEditController::toggleBookmark(int number, bool previewLoaded, QString* statusOut)
{
    if (number < 0 || number > 9) {
        if (statusOut) *statusOut = text("文本书签编号必须在 0 到 9 之间。");
        return false;
    }
    const quint64 line = currentBookmarkLine(previewLoaded);
    if (line == 0) {
        if (statusOut) *statusOut = text("当前没有可添加文本书签的比较行。");
        return false;
    }
    if (textBookmarks_.value(number, 0) == line) {
        textBookmarks_.remove(number);
        if (statusOut) *statusOut = text("已删除文本书签 %1（第 %2 行）。").arg(number).arg(line);
    } else {
        for (auto it = textBookmarks_.cbegin(); it != textBookmarks_.cend(); ++it) {
            if (it.value() == line) { textBookmarks_.remove(it.key()); break; }
        }
        textBookmarks_.insert(number, line);
        if (statusOut) *statusOut = text("已添加文本书签 %1：第 %2 行。").arg(number).arg(line);
    }
    markBookmarks();
    return true;
}

int TextEditController::stepBookmarkNumber(int delta, bool previewLoaded) const
{
    if (textBookmarks_.isEmpty()) return -1;
    struct Entry { quint64 line; int number; };
    QVector<Entry> ordered;
    for (auto it = textBookmarks_.cbegin(); it != textBookmarks_.cend(); ++it) ordered.append({it.value(), it.key()});
    std::sort(ordered.begin(), ordered.end(), [](const Entry& a, const Entry& b) {
        return a.line != b.line ? a.line < b.line : a.number < b.number;
    });
    const quint64 curLine = currentBookmarkLine(previewLoaded);
    int targetIdx = -1;
    if (delta >= 0) {
        for (int i = 0; i < ordered.size(); ++i) if (ordered.at(i).line > curLine) { targetIdx = i; break; }
        if (targetIdx < 0) targetIdx = 0;
    } else {
        for (int i = ordered.size() - 1; i >= 0; --i) if (ordered.at(i).line < curLine) { targetIdx = i; break; }
        if (targetIdx < 0) targetIdx = ordered.size() - 1;
    }
    return ordered.at(targetIdx).number;
}

bool TextEditController::clearBookmarks()
{
    if (textBookmarks_.isEmpty()) return false;
    textBookmarks_.clear();
    markBookmarks();
    return true;
}

void TextEditController::markBookmarks() const
{
    leftPreview_->setBookmarks(textBookmarks_);
    rightPreview_->setBookmarks(textBookmarks_);
}

void TextEditController::setManualAlignments(const QVector<TextManualAlignment>& alignments)
{
    manualAlignments_ = alignments;
    manualAlignmentUndo_.clear();
    manualAlignmentRedo_.clear();
    manualAlignmentPending_ = false;
    preserveManualAlignmentsOnNextCompare_ = !manualAlignments_.isEmpty();
}

bool TextEditController::beginManualAlignment(bool previewLoaded, QString* statusOut)
{
    TextPreviewEdit* source = focusedPreview();
    const auto range = selectedRange(source, previewLoaded);
    if (range.first == 0) {
        if (statusOut) *statusOut = text("请选择当前侧连续的实际源文件行，不能包含对齐占位行。");
        return false;
    }
    pendingManualAlignmentRange_ = range;
    pendingAlignLeft_ = (source == leftPreview_);
    manualAlignmentPending_ = true;
    if (statusOut) {
        *statusOut = text("已选择%1第 %2–%3 行；请单击%4目标行完成手工对齐。")
                         .arg(pendingAlignLeft_ ? text("左侧") : text("右侧"))
                         .arg(range.first).arg(range.second)
                         .arg(pendingAlignLeft_ ? text("右侧") : text("左侧"));
    }
    return true;
}

bool TextEditController::completeManualAlignment(bool targetIsLeft,
                                                 quint64 targetLine,
                                                 bool* outApplied,
                                                 QString* statusOut)
{
    if (outApplied) *outApplied = false;
    if (!manualAlignmentPending_) return false;
    if (targetIsLeft == pendingAlignLeft_) {
        if (statusOut) *statusOut = text("手工对齐目标必须位于另一侧；请单击另一侧实际源文件行。");
        return true;
    }
    if (targetLine == 0) {
        if (statusOut) *statusOut = text("对齐占位行不能作为手工对齐目标，请选择实际源文件行。");
        return true;
    }
    const quint64 count = pendingManualAlignmentRange_.second - pendingManualAlignmentRange_.first + 1;
    const quint64 maxTarget = (targetIsLeft ? leftPreview_ : rightPreview_)->maximumSourceLine();
    if (targetLine > maxTarget) {
        if (statusOut) *statusOut = text("手工对齐目标行已超出当前文本范围。");
        return true;
    }
    TextManualAlignment a;
    a.kind = TextManualAlignment::AlignLines;
    if (pendingAlignLeft_) {
        a.firstLineA = pendingManualAlignmentRange_.first;
        a.lastLineA = pendingManualAlignmentRange_.second;
        a.firstLineB = targetLine;
        a.lastLineB = (std::min)(maxTarget, targetLine + count - 1);
    } else {
        a.firstLineB = pendingManualAlignmentRange_.first;
        a.lastLineB = pendingManualAlignmentRange_.second;
        a.firstLineA = targetLine;
        a.lastLineA = (std::min)(maxTarget, targetLine + count - 1);
    }
    if (textsessioncodec::manualAlignmentConflicts(manualAlignments_, a)) {
        if (statusOut) *statusOut = text("新的手工对齐与现有规则交叉或重叠；请先撤销或清除冲突规则。");
        return true;
    }
    manualAlignmentUndo_.append(manualAlignments_);
    manualAlignmentRedo_.clear();
    manualAlignments_.append(a);
    manualAlignmentPending_ = false;
    if (outApplied) *outApplied = true;
    if (statusOut) {
        *statusOut = text("已手工对齐：左侧第 %1–%2 行 ↔ 右侧第 %3–%4 行；文件内容未修改。")
                         .arg(a.firstLineA).arg(a.lastLineA).arg(a.firstLineB).arg(a.lastLineB);
    }
    return true;
}

bool TextEditController::isolateSelectedLines(bool previewLoaded, QString* statusOut)
{
    TextPreviewEdit* preview = focusedPreview();
    const auto range = selectedRange(preview, previewLoaded);
    if (range.first == 0) {
        if (statusOut) *statusOut = text("请选择当前侧连续的实际源文件行，不能包含对齐占位行。");
        return false;
    }
    TextManualAlignment a;
    if (preview == leftPreview_) {
        a.kind = TextManualAlignment::IsolateLeftLines;
        a.firstLineA = range.first;
        a.lastLineA = range.second;
    } else {
        a.kind = TextManualAlignment::IsolateRightLines;
        a.firstLineB = range.first;
        a.lastLineB = range.second;
    }
    if (textsessioncodec::manualAlignmentConflicts(manualAlignments_, a)) {
        if (statusOut) *statusOut = text("选中行与现有手工对齐规则重叠；请先撤销或清除冲突规则。");
        return false;
    }
    manualAlignmentUndo_.append(manualAlignments_);
    manualAlignmentRedo_.clear();
    manualAlignments_.append(a);
    manualAlignmentPending_ = false;
    if (statusOut) {
        *statusOut = text("已隔离%1第 %2–%3 行；文件内容未修改。")
                         .arg(preview == leftPreview_ ? text("左侧") : text("右侧"))
                         .arg(range.first).arg(range.second);
    }
    return true;
}

bool TextEditController::undoManualAlignment(QString* statusOut)
{
    if (manualAlignmentUndo_.isEmpty()) return false;
    manualAlignmentRedo_.append(manualAlignments_);
    manualAlignments_ = manualAlignmentUndo_.takeLast();
    manualAlignmentPending_ = false;
    if (statusOut) *statusOut = text("已撤销上一次手工对齐显示调整。");
    return true;
}

bool TextEditController::redoManualAlignment(QString* statusOut)
{
    if (manualAlignmentRedo_.isEmpty()) return false;
    manualAlignmentUndo_.append(manualAlignments_);
    manualAlignments_ = manualAlignmentRedo_.takeLast();
    manualAlignmentPending_ = false;
    if (statusOut) *statusOut = text("已重做手工对齐显示调整。");
    return true;
}

bool TextEditController::clearManualAlignments(QString* statusOut)
{
    if (manualAlignments_.isEmpty()) {
        manualAlignmentPending_ = false;
        return false;
    }
    manualAlignmentUndo_.append(manualAlignments_);
    manualAlignmentRedo_.clear();
    manualAlignments_.clear();
    manualAlignmentPending_ = false;
    if (statusOut) *statusOut = text("已清空全部手工对齐；文件内容未修改。");
    return true;
}

void TextEditController::clearManualAlignmentState()
{
    manualAlignments_.clear();
    manualAlignmentUndo_.clear();
    manualAlignmentRedo_.clear();
    manualAlignmentPending_ = false;
    pendingManualAlignmentRange_ = qMakePair(quint64(0), quint64(0));
    markAlign();
}

void TextEditController::maybeClearAlignForCompare()
{
    if (!preserveManualAlignmentsOnNextCompare_) clearManualAlignmentState();
    preserveManualAlignmentsOnNextCompare_ = false;
}

bool TextEditController::shiftManualAlignmentsForEdit(bool rightSide, quint64 startLine, int lineDelta)
{
    if (manualAlignments_.isEmpty() || lineDelta == 0 || startLine == 0) return false;
    const auto shiftSpan = [startLine, lineDelta](quint64& first, quint64& last) -> bool {
        if (first == 0 || last == 0) return true;
        if (lineDelta > 0) {
            const quint64 d = static_cast<quint64>(lineDelta);
            if (startLine <= first) { first += d; last += d; }
            else if (startLine <= last) { last += d; }
            return true;
        }
        const quint64 removed = static_cast<quint64>(-lineDelta);
        const quint64 delStart = startLine;
        const quint64 delEnd = startLine + removed - 1;
        if (delEnd < first) {
            first -= removed;
            last -= removed;
            return true;
        }
        if (delStart > last) return true;
        if (delStart <= first && delEnd >= last) return false;
        const quint64 newFirst = (delStart < first) ? delStart : first;
        const quint64 overlapStart = (std::max)(delStart, first);
        const quint64 overlapEnd = (std::min)(delEnd, last);
        const quint64 overlapLen = overlapEnd - overlapStart + 1;
        const quint64 newLen = (last - first + 1) - overlapLen;
        if (newLen == 0) return false;
        first = newFirst;
        last = newFirst + newLen - 1;
        return true;
    };
    QVector<TextManualAlignment> updated;
    updated.reserve(manualAlignments_.size());
    bool changed = false;
    for (TextManualAlignment a : manualAlignments_) {
        const TextManualAlignment orig = a;
        bool keep = true;
        if (!rightSide && a.firstLineA != 0) keep = shiftSpan(a.firstLineA, a.lastLineA);
        if (keep && rightSide && a.firstLineB != 0) keep = shiftSpan(a.firstLineB, a.lastLineB);
        if (keep) {
            if (!(a == orig)) changed = true;
            updated.append(a);
        } else {
            changed = true;
        }
    }
    if (!changed) return false;
    manualAlignments_ = updated;
    markAlign();
    return true;
}

void TextEditController::markAlign() const
{
    QSet<quint64> leftLines, rightLines;
    for (const auto& a : manualAlignments_) {
        for (quint64 l = a.firstLineA; l != 0 && l <= a.lastLineA; ++l) leftLines.insert(l);
        for (quint64 l = a.firstLineB; l != 0 && l <= a.lastLineB; ++l) rightLines.insert(l);
    }
    leftPreview_->setAlignLines(leftLines);
    rightPreview_->setAlignLines(rightLines);
}

void TextEditController::showFindBar(bool withReplace)
{
    if (!findBar_) return;
    QWidget* focus = QApplication::focusWidget();
    if (focus && (focus == rightPreview_ || rightPreview_->isAncestorOf(focus))) lastFocusedRight_ = true;
    else if (focus && (focus == leftPreview_ || leftPreview_->isAncestorOf(focus))) lastFocusedRight_ = false;
    TextPreviewEdit* focused = lastFocusedRight_ ? rightPreview_ : leftPreview_;
    const QString sel = focused ? focused->textCursor().selectedText() : QString();
    if (!sel.isEmpty() && !sel.contains(QChar(0x2029)) && sel.size() <= 200) findBar_->setNeedle(sel);
    findBar_->open(withReplace);
    updateFindMatchSummary();
}

void TextEditController::updateFindMatchSummary()
{
    if (!findBar_ || !findBar_->isVisible()) return;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) { findBar_->clearStatus(); return; }
    QRegularExpression re;
    QString err;
    if (!buildFindMatcher(needle, findBar_->caseSensitive(), findBar_->wholeWord(), findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }
    int total = 0;
    const auto scope = findBar_->scope();
    if (scope == TextFindBar::Scope::BothPanes) total = collectPaneMatches(leftPreview_, false, re).size() + collectPaneMatches(rightPreview_, true, re).size();
    else if (scope == TextFindBar::Scope::LeftOnly) total = collectPaneMatches(leftPreview_, false, re).size();
    else if (scope == TextFindBar::Scope::RightOnly) total = collectPaneMatches(rightPreview_, true, re).size();
    else {
        TextPreviewEdit* active = lastFocusedRight_ ? rightPreview_ : leftPreview_;
        total = collectPaneMatches(active, active == rightPreview_, re).size();
    }
    findBar_->setStatusText(total > 0 ? text("共 %1 处匹配").arg(total) : text("未找到匹配项"));
}

void TextEditController::runFind(bool backwards)
{
    if (!findBar_) return;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) { findBar_->clearStatus(); return; }
    QRegularExpression re;
    QString err;
    if (!buildFindMatcher(needle, findBar_->caseSensitive(), findBar_->wholeWord(), findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }
    const auto scope = findBar_->scope();
    QVector<FindMatchHit> hits;
    if (scope == TextFindBar::Scope::BothPanes) {
        hits = collectPaneMatches(leftPreview_, false, re);
        hits += collectPaneMatches(rightPreview_, true, re);
    } else if (scope == TextFindBar::Scope::LeftOnly) hits = collectPaneMatches(leftPreview_, false, re);
    else if (scope == TextFindBar::Scope::RightOnly) hits = collectPaneMatches(rightPreview_, true, re);
    else {
        TextPreviewEdit* active = lastFocusedRight_ ? rightPreview_ : leftPreview_;
        hits = collectPaneMatches(active, active == rightPreview_, re);
    }
    if (hits.isEmpty()) { findBar_->setStatusText(text("未找到匹配项")); return; }
    const bool curIsRight = scope == TextFindBar::Scope::RightOnly ? true : (scope == TextFindBar::Scope::LeftOnly ? false : lastFocusedRight_);
    const QTextCursor cur = (curIsRight ? rightPreview_ : leftPreview_)->textCursor();
    const int curStart = cur.selectionStart(), curEnd = cur.selectionEnd();
    int chosen = -1;
    if (!backwards) {
        for (int i = 0; i < hits.size(); ++i) {
            const auto& h = hits.at(i);
            if ((scope == TextFindBar::Scope::BothPanes && ((h.isRight && !curIsRight) || (h.isRight == curIsRight && h.start >= curEnd)))
                || (scope != TextFindBar::Scope::BothPanes && h.start >= curEnd)) { chosen = i; break; }
        }
        if (chosen < 0) chosen = 0;
    } else {
        for (int i = hits.size() - 1; i >= 0; --i) {
            const auto& h = hits.at(i);
            if ((scope == TextFindBar::Scope::BothPanes && ((!h.isRight && curIsRight) || (h.isRight == curIsRight && h.end <= curStart)))
                || (scope != TextFindBar::Scope::BothPanes && h.end <= curStart)) { chosen = i; break; }
        }
        if (chosen < 0) chosen = hits.size() - 1;
    }
    const auto& hit = hits.at(chosen);
    TextPreviewEdit* target = hit.isRight ? rightPreview_ : leftPreview_;
    lastFocusedRight_ = hit.isRight;
    QTextCursor sel(target->document());
    sel.setPosition(hit.start);
    sel.setPosition(hit.end, QTextCursor::KeepAnchor);
    target->setTextCursor(sel);
    target->centerCursor();
    const int blk = target->document()->findBlock(hit.start).blockNumber();
    const quint64 fileLine = target->sourceLineAt(blk);
    findBar_->setStatusText(text("%1 / %2 · %3第 %4 行")
                                .arg(chosen + 1).arg(hits.size())
                                .arg(hit.isRight ? text("右 ") : text("左 "))
                                .arg(fileLine > 0 ? fileLine : static_cast<quint64>(blk + 1)));
}

int TextEditController::runReplace(bool replaceAll, bool* outNeedsOpenEditor)
{
    if (outNeedsOpenEditor) *outNeedsOpenEditor = false;
    if (!findBar_) return 0;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) { findBar_->setStatusText(text("请输入查找内容")); return 0; }
    if (!inlineEditing_) {
        if (outNeedsOpenEditor) *outNeedsOpenEditor = true;
        return 0;
    }
    QRegularExpression re;
    QString err;
    if (!buildFindMatcher(needle, findBar_->caseSensitive(), findBar_->wholeWord(), findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return 0;
    }
    const QString replacement = findBar_->replacement();
    const bool useRegex = findBar_->useRegex();
    const auto scope = findBar_->scope();
    QVector<TextPreviewEdit*> targets;
    if (scope == TextFindBar::Scope::LeftOnly) targets.append(leftPreview_);
    else if (scope == TextFindBar::Scope::RightOnly) targets.append(rightPreview_);
    else if (scope == TextFindBar::Scope::BothPanes && replaceAll) { targets.append(leftPreview_); targets.append(rightPreview_); }
    else targets.append(lastFocusedRight_ ? rightPreview_ : leftPreview_);
    int replaced = 0;
    if (!replaceAll) {
        TextPreviewEdit* target = targets.first();
        QTextCursor cur = target->textCursor();
        if (cur.hasSelection() && !rangeTouchesPlaceholder(target, cur.selectionStart(), cur.selectionEnd())) {
            const QString sel = cur.selectedText();
            const QRegularExpressionMatch m = re.match(sel);
            if (m.hasMatch() && m.capturedLength() == sel.size()) {
                cur.beginEditBlock();
                cur.insertText(useRegex ? TextFindBar::expandRegexReplacement(replacement, m) : replacement);
                cur.endEditBlock();
                target->setTextCursor(cur);
                replaced = 1;
            }
        }
        runFind(false);
    } else {
        for (TextPreviewEdit* target : targets) {
            const auto hits = collectPaneMatches(target, target == rightPreview_, re);
            if (hits.isEmpty()) continue;
            QTextCursor editCur(target->document());
            editCur.beginEditBlock();
            for (int i = hits.size() - 1; i >= 0; --i) {
                const auto& h = hits.at(i);
                editCur.setPosition(h.start);
                editCur.setPosition(h.end, QTextCursor::KeepAnchor);
                const QString rep = useRegex ? TextFindBar::expandRegexReplacement(replacement, re.match(editCur.selectedText())) : replacement;
                editCur.insertText(rep);
                ++replaced;
            }
            editCur.endEditBlock();
        }
    }
    if (replaced > 0) findBar_->setStatusText(text("已替换 %1 处").arg(replaced));
    else if (replaceAll) findBar_->setStatusText(text("未找到匹配项"));
    return replaced;
}

bool TextEditController::currentTextPairForPatch(const QString& leftPath,
                                                 const QString& rightPath,
                                                 QString* leftTextOut,
                                                 QString* rightTextOut,
                                                 QString* error) const
{
    if (!leftTextOut || !rightTextOut) return false;
    if (inlineEditing_ && alignController_) {
        *leftTextOut = alignController_->realText(false);
        *rightTextOut = alignController_->realText(true);
        return true;
    }
    if (!leftPath.isEmpty() || !rightPath.isEmpty()) {
        textedit::TextDocumentSnapshot lSnap, rSnap;
        QString ioErr;
        if (!leftPath.isEmpty() && !textedit::loadTextDocument(leftPath, 32ull * 1024ull * 1024ull, &lSnap, &ioErr)) {
            if (error) *error = text("无法读取左侧文件：") + ioErr;
            return false;
        }
        if (!rightPath.isEmpty() && !textedit::loadTextDocument(rightPath, 32ull * 1024ull * 1024ull, &rSnap, &ioErr)) {
            if (error) *error = text("无法读取右侧文件：") + ioErr;
            return false;
        }
        *leftTextOut = lSnap.text;
        *rightTextOut = rSnap.text;
        return true;
    }
    *leftTextOut = leftPreview_->toPlainText();
    *rightTextOut = rightPreview_->toPlainText();
    return true;
}

bool TextEditController::exportUnifiedPatchTo(const QString& patchPath,
                                              const QString& leftPath,
                                              const QString& rightPath,
                                              int contextLines,
                                              QString* error) const
{
    QString leftText, rightText;
    if (!currentTextPairForPatch(leftPath, rightPath, &leftText, &rightText, error)) return false;
    textpatch::PatchOptions opts;
    opts.contextLines = contextLines;
    opts.leftLabel = leftPath.isEmpty() ? QStringLiteral("a/left.txt") : (QStringLiteral("a/") + QFileInfo(leftPath).fileName());
    opts.rightLabel = rightPath.isEmpty() ? QStringLiteral("b/right.txt") : (QStringLiteral("b/") + QFileInfo(rightPath).fileName());
    const QString patch = textpatch::buildUnifiedPatchFromText(leftText, rightText, opts);
    if (patch.isEmpty()) {
        if (error) *error = text("左右文本完全一致，没有可导出的差异补丁。");
        return false;
    }
    return textpatch::saveUnifiedPatch(patchPath, patch, error);
}

bool TextEditController::applyUnifiedPatchFromText(const QString& patchText,
                                                   const QString& targetPath,
                                                   bool targetRightSide,
                                                   bool reverse,
                                                   QString* statusOut,
                                                   QString* error)
{
    const auto parsed = textpatch::parseUnifiedPatch(patchText);
    if (!parsed.ok || parsed.files.isEmpty()) {
        if (error) *error = parsed.error;
        return false;
    }
    if (targetPath.isEmpty()) {
        if (error) *error = text("目标侧尚未指定文件路径。");
        return false;
    }
    const auto res = textpatch::applyPatchToFile(targetPath, parsed.files.first(), reverse, false);
    if (!res.ok) {
        if (error) *error = res.error;
        return false;
    }
    if (statusOut) {
        *statusOut = text("已应用补丁到%1（%2 个区段）。")
                         .arg(targetRightSide ? text("右侧文件") : text("左侧文件"))
                         .arg(res.appliedHunks);
    }
    return true;
}
