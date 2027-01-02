#include "textdraftclipboardcontroller.h"

#include "i18n.h"
#include "textaligncontroller.h"
#include "texteditcontroller.h"
#include "textpreviewedit.h"
#include "textsessioncodec.h"
#include "textvisualhighlighter.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>

namespace {

QString comboPathText(const QComboBox* c)
{
    return c ? c->currentText().trimmed() : QString();
}

void setComboPathText(QComboBox* c, const QString& p)
{
    if (!c) return;
    if (QLineEdit* le = c->lineEdit()) le->setText(p);
    else c->setCurrentText(p);
}

} // namespace

bool TextDraftClipboardController::canCompareSelection(const Context& ctx)
{
    if (ctx.isComparisonRunning && ctx.isComparisonRunning()) return false;
    const bool hasL = ctx.leftPreview && ctx.leftPreview->textCursor().hasSelection();
    const bool hasR = ctx.rightPreview && ctx.rightPreview->textCursor().hasSelection();
    return hasL || hasR;
}

bool TextDraftClipboardController::extractSelectionTexts(const Context& ctx,
                                                         QString* leftOut,
                                                         QString* rightOut)
{
    const auto normalizeSel = [](TextPreviewEdit* ed) {
        if (!ed) return QString();
        const QTextCursor c = ed->textCursor();
        if (!c.hasSelection()) return QString();
        return c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    };
    const QString l = normalizeSel(ctx.leftPreview);
    const QString r = normalizeSel(ctx.rightPreview);
    if (leftOut) *leftOut = l;
    if (rightOut) *rightOut = r;
    return !l.isEmpty() || !r.isEmpty();
}

bool TextDraftClipboardController::openDraftText(const Context& ctx,
                                                 const QString& leftText,
                                                 const QString& rightText,
                                                 const QString& titleHint)
{
    if (ctx.isComparisonRunning && ctx.isComparisonRunning()) return false;
    const quint64 bytesL = static_cast<quint64>(leftText.toUtf8().size());
    const quint64 bytesR = static_cast<quint64>(rightText.toUtf8().size());
    if (bytesL + bytesR > textsessioncodec::kMaximumPreviewBytes) {
        if (ctx.statusLabel) ctx.statusLabel->setText(i18n::tr("选区草稿内容合计超过 64 MiB 内存上限。"));
        return false;
    }
    bool truncL = false;
    bool truncR = false;
    const QString safeL = textsessioncodec::truncateLongLinesForPreview(leftText, &truncL);
    const QString safeR = textsessioncodec::truncateLongLinesForPreview(rightText, &truncR);

    if (ctx.exitVirtualView) ctx.exitVirtualView();
    ctx.edit->clearManualAlignmentState();
    if (ctx.syncAlign) ctx.syncAlign();
    ctx.inlineRecompareTimer->stop();
    ctx.align->cancelAsyncRecompare();
    ctx.edit->setApplyingInlineDocument(true);

    textedit::TextDocumentSnapshot snapL;
    snapL.text = safeL;
    snapL.lineEnding = "\n";
    snapL.size = static_cast<qint64>(bytesL);
    snapL.encoding = textcodec::Encoding::Utf8;

    textedit::TextDocumentSnapshot snapR;
    snapR.text = safeR;
    snapR.lineEnding = "\n";
    snapR.size = static_cast<qint64>(bytesR);
    snapR.encoding = textcodec::Encoding::Utf8;

    ctx.edit->leftSnapshot() = snapL;
    ctx.edit->rightSnapshot() = snapR;
    if (ctx.comparedLeftPath) ctx.comparedLeftPath->clear();
    if (ctx.comparedRightPath) ctx.comparedRightPath->clear();
    setComboPathText(ctx.leftEdit, {});
    setComboPathText(ctx.rightEdit, {});
    ctx.leftPreview->setEmptySide(false);
    ctx.rightPreview->setEmptySide(false);
    ctx.leftPreview->setPlainText(safeL);
    ctx.rightPreview->setPlainText(safeR);
    ctx.leftPreview->document()->setModified(false);
    ctx.rightPreview->document()->setModified(false);
    if (!ctx.edit->inlineEditing()) {
        ctx.edit->enterInlineBuffers(ctx.page, ctx.editButton, ctx.startButton);
    }
    ctx.leftMetadataLabel->setText(safeL.isEmpty() ? i18n::tr("左侧草稿：等待粘贴或输入")
                                                   : textsessioncodec::bufferMetaText(safeL, false));
    ctx.rightMetadataLabel->setText(safeR.isEmpty() ? i18n::tr("右侧草稿：等待粘贴或输入")
                                                    : textsessioncodec::bufferMetaText(safeR, false));
    ctx.align->setActive(true);
    ctx.align->syncLinearFromEditors(true);
    ctx.edit->setApplyingInlineDocument(false);

    ctx.visual->setSyntaxPaths(QString(), QString());
    ctx.visual->sniffSyntaxFromBuffers(safeL, safeR);
    if (ctx.refreshEncodingLabels) ctx.refreshEncodingLabels();
    if (ctx.page) {
        ctx.page->setProperty("textClipboardMode", true);
        if (!titleHint.isEmpty()) ctx.page->setWindowTitle(titleHint);
    }
    if (ctx.previewFilter) *ctx.previewFilter = 0;
    if (ctx.setInlineDirty) ctx.setInlineDirty();
    if (ctx.setRunning) ctx.setRunning(false);
    if (ctx.runInlineRecompare) ctx.runInlineRecompare(true, true, false);

    if (safeL.isEmpty() && !safeR.isEmpty()) {
        ctx.leftPreview->setFocus();
        ctx.statusLabel->setText(i18n::tr("选区草稿对比：右侧已载入选中片段，可在左侧直接粘贴（Ctrl+V）或输入对比内容。"));
    } else if (!safeL.isEmpty() && safeR.isEmpty()) {
        ctx.rightPreview->setFocus();
        ctx.statusLabel->setText(i18n::tr("选区草稿对比：左侧已载入选中片段，可在右侧直接粘贴（Ctrl+V）或输入对比内容。"));
    } else {
        ctx.leftPreview->setFocus();
        ctx.statusLabel->setText(i18n::tr("选区草稿对比完成（纯内存草稿，无需临时文件）。"));
    }
    return true;
}

void TextDraftClipboardController::enterClipboardMode(const Context& ctx)
{
    if (ctx.isComparisonRunning && ctx.isComparisonRunning()) return;
    if (ctx.exitVirtualView) ctx.exitVirtualView();
    const QString clip = QApplication::clipboard() ? QApplication::clipboard()->text() : QString();
    if (!clip.isEmpty() && setBufferText(ctx, false, clip, true)) {
        ctx.rightPreview->setFocus();
        return;
    }
    if (!ctx.edit->inlineEditing()) {
        ctx.edit->clearManualAlignmentState();
        if (ctx.syncAlign) ctx.syncAlign();
        ctx.inlineRecompareTimer->stop();
        ctx.edit->setApplyingInlineDocument(true);
        ctx.edit->leftSnapshot() = {};
        ctx.edit->rightSnapshot() = {};
        ctx.edit->leftSnapshot().lineEnding = "\n";
        ctx.edit->rightSnapshot().lineEnding = "\n";
        if (ctx.comparedLeftPath) ctx.comparedLeftPath->clear();
        if (ctx.comparedRightPath) ctx.comparedRightPath->clear();
        setComboPathText(ctx.leftEdit, {});
        setComboPathText(ctx.rightEdit, {});
        ctx.leftPreview->clear();
        ctx.rightPreview->clear();
        ctx.leftPreview->document()->setModified(false);
        ctx.rightPreview->document()->setModified(false);
        ctx.edit->enterInlineBuffers(ctx.page, ctx.editButton, ctx.startButton);
        ctx.align->setActive(true);
        ctx.align->syncLinearFromEditors(true);
        ctx.edit->setApplyingInlineDocument(false);
    }
    if (ctx.page) ctx.page->setProperty("textClipboardMode", true);
    if (ctx.applyPreviewFilter) ctx.applyPreviewFilter(0);
    if (ctx.setInlineDirty) ctx.setInlineDirty();
    if (ctx.setRunning) ctx.setRunning(false);
    ctx.leftPreview->setFocus();
}

bool TextDraftClipboardController::pasteClipboard(const Context& ctx, bool rightSide)
{
    const QString clip = QApplication::clipboard() ? QApplication::clipboard()->text() : QString();
    if (clip.isEmpty()) {
        if (ctx.statusLabel) ctx.statusLabel->setText(i18n::tr("剪贴板中没有可比较的文本内容。"));
        return false;
    }
    return setBufferText(ctx, rightSide, clip, true);
}

void TextDraftClipboardController::compareClipboard(const Context& ctx)
{
    if (ctx.isComparisonRunning && ctx.isComparisonRunning()) return;
    const bool le = comboPathText(ctx.leftEdit).isEmpty() && ctx.align->realText(false).isEmpty();
    const bool re = comboPathText(ctx.rightEdit).isEmpty() && ctx.align->realText(true).isEmpty();
    pasteClipboard(ctx, le ? false : (re ? true : (ctx.edit->focusedPreview() == ctx.rightPreview)));
}

bool TextDraftClipboardController::setBufferText(const Context& ctx,
                                                 bool rightSide,
                                                 const QString& content,
                                                 bool fromClipboard)
{
    if (ctx.isComparisonRunning && ctx.isComparisonRunning()) return false;
    const quint64 nb = static_cast<quint64>(content.toUtf8().size());
    const QString op = rightSide ? comboPathText(ctx.leftEdit) : comboPathText(ctx.rightEdit);
    const quint64 ob = ctx.edit->inlineEditing()
        ? static_cast<quint64>(ctx.align->realText(!rightSide).toUtf8().size())
        : (op.isEmpty() ? 0 : static_cast<quint64>(QFileInfo(op).size()));
    if (nb + ob > textsessioncodec::kMaximumPreviewBytes) {
        if (ctx.statusLabel) ctx.statusLabel->setText(i18n::tr("剪贴板文本与另一侧内容合计超过 64 MiB 内存上限。"));
        return false;
    }
    textedit::TextDocumentSnapshot otherLoaded;
    const bool loadDisk = !ctx.edit->inlineEditing() && !op.isEmpty();
    if (loadDisk) {
        QString err;
        if (!textedit::loadTextDocument(op, textsessioncodec::kMaximumPreviewBytes, &otherLoaded, &err)) {
            if (ctx.statusLabel) ctx.statusLabel->setText(err);
            return false;
        }
        bool otherTrunc = false;
        const QString safeOther = textsessioncodec::truncateLongLinesForPreview(otherLoaded.text, &otherTrunc);
        if (otherTrunc) {
            otherLoaded.text = safeOther;
            otherLoaded.path.clear();
        }
    }
    bool clipTrunc = false;
    const QString safeContent = textsessioncodec::truncateLongLinesForPreview(content, &clipTrunc);
    if (ctx.exitVirtualView) ctx.exitVirtualView();
    ctx.edit->clearManualAlignmentState();
    if (ctx.syncAlign) ctx.syncAlign();
    ctx.inlineRecompareTimer->stop();
    ctx.align->cancelAsyncRecompare();
    const QString preservedReal = ctx.edit->inlineEditing() ? ctx.align->realText(!rightSide) : QString();
    const bool preservedMod = ctx.edit->inlineEditing()
        && (rightSide ? ctx.leftPreview : ctx.rightPreview)->document()->isModified();
    ctx.edit->setApplyingInlineDocument(true);
    if (!ctx.edit->inlineEditing()) {
        if (loadDisk) {
            (rightSide ? ctx.edit->leftSnapshot() : ctx.edit->rightSnapshot()) = otherLoaded;
            if (rightSide ? ctx.comparedLeftPath : ctx.comparedRightPath) {
                *(rightSide ? ctx.comparedLeftPath : ctx.comparedRightPath) = otherLoaded.path;
            }
            (rightSide ? ctx.leftPreview : ctx.rightPreview)->setPlainText(otherLoaded.text);
            (rightSide ? ctx.leftPreview : ctx.rightPreview)->document()->setModified(false);
        } else {
            (rightSide ? ctx.edit->leftSnapshot() : ctx.edit->rightSnapshot()) = {};
            (rightSide ? ctx.edit->leftSnapshot() : ctx.edit->rightSnapshot()).lineEnding = "\n";
            if (rightSide ? ctx.comparedLeftPath : ctx.comparedRightPath) {
                (rightSide ? ctx.comparedLeftPath : ctx.comparedRightPath)->clear();
            }
            (rightSide ? ctx.leftPreview : ctx.rightPreview)->clear();
            (rightSide ? ctx.leftPreview : ctx.rightPreview)->document()->setModified(false);
        }
        ctx.edit->enterInlineBuffers(ctx.page, ctx.editButton, ctx.startButton);
    } else {
        (rightSide ? ctx.leftPreview : ctx.rightPreview)->setPlainText(preservedReal);
        (rightSide ? ctx.leftPreview : ctx.rightPreview)->document()->setModified(preservedMod);
    }
    textedit::TextDocumentSnapshot snap;
    snap.text = safeContent;
    snap.lineEnding = "\n";
    snap.size = static_cast<qint64>(nb);
    snap.encoding = textcodec::Encoding::Utf8;
    (rightSide ? ctx.edit->rightSnapshot() : ctx.edit->leftSnapshot()) = snap;
    if (rightSide ? ctx.comparedRightPath : ctx.comparedLeftPath) {
        (rightSide ? ctx.comparedRightPath : ctx.comparedLeftPath)->clear();
    }
    setComboPathText(rightSide ? ctx.rightEdit : ctx.leftEdit, {});
    (rightSide ? ctx.rightPreview : ctx.leftPreview)->setPlainText(safeContent);
    (rightSide ? ctx.rightPreview : ctx.leftPreview)->document()->setModified(false);
    (rightSide ? ctx.rightMetadataLabel : ctx.leftMetadataLabel)
        ->setText(textsessioncodec::bufferMetaText(safeContent, fromClipboard));
    ctx.align->setActive(true);
    ctx.align->syncLinearFromEditors(true);
    ctx.edit->setApplyingInlineDocument(false);
    ctx.visual->setSyntaxPaths(ctx.comparedLeftPath ? *ctx.comparedLeftPath : QString(),
                               ctx.comparedRightPath ? *ctx.comparedRightPath : QString());
    ctx.visual->sniffSyntaxFromBuffers(ctx.align->realText(false), ctx.align->realText(true));
    if (ctx.refreshEncodingLabels) ctx.refreshEncodingLabels();
    if (ctx.page) ctx.page->setProperty("textClipboardMode", true);
    if (ctx.previewFilter) *ctx.previewFilter = 0;
    if (ctx.setInlineDirty) ctx.setInlineDirty();
    if (ctx.setRunning) ctx.setRunning(false);
    if (ctx.runInlineRecompare) ctx.runInlineRecompare(true, !preservedMod, false);
    return true;
}
