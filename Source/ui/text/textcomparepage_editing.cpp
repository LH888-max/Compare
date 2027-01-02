#include "textcomparepage.h"
#include "externalconverterdialog.h"
#include "structuredtreepanel.h"
#include "textaligncontroller.h"
#include "textbookmarkpopover.h"
#include "textcomparetaskrunner.h"
#include "textcomparewidgets.h"
#include "texteditcontroller.h"
#include "textfindbar.h"
#include "textlexer.h"
#include "textminimapwidget.h"
#include "textpreviewedit.h"
#include "textstructuredbridge.h"
#include "textvirtualcoordinator.h"
#include "textvisualhighlighter.h"
#include "textwraplayout.h"

#include "apptheme_tokens.h"
#include "diffoverviewwidget.h"
#include "responsivecommandbar.h"
#include "workflowux.h"
#include "i18n.h"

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
#include <QMetaMethod>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScopeGuard>
#include <QScrollBar>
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

bool TextComparePage::confirmDiscardInlineEdits(const QString& actionLabel)
{
    if (!hasUnsavedChanges()) return true;
    QMessageBox box(QMessageBox::Question, i18n::tr("存在未保存的编辑"), i18n::tr("当前有未保存的文本修改，%1将丢失这些修改。是否先保存？").arg(actionLabel), QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    const int c = box.exec(); if (c == QMessageBox::Cancel) return false; if (c == QMessageBox::Save) return saveDirty(); return true;
}

void TextComparePage::browseLeft()
{
    if (!confirmDiscardInlineEdits(i18n::tr("更换左侧文件"))) return;
    const QString p = workflowux::browseOpenFile(
        this, i18n::tr("选择左侧文本文件"), pathText(leftEdit_), pathText(rightEdit_), QStringLiteral("text"));
    if (!p.isEmpty()) { leaveInline(); setPathText(leftEdit_, p); setInputOrigin(false, texttask::TextInputOrigin::DirectPage); textsessioncodec::rememberPath(leftEdit_, p, QStringLiteral("text/leftPathHistory")); refreshEncodingLabels(); if (!pathText(rightEdit_).trimmed().isEmpty()) startCompare(); }
}
void TextComparePage::browseRight()
{
    if (!confirmDiscardInlineEdits(i18n::tr("更换右侧文件"))) return;
    const QString p = workflowux::browseOpenFile(
        this, i18n::tr("选择右侧文本文件"), pathText(rightEdit_), pathText(leftEdit_), QStringLiteral("text"));
    if (!p.isEmpty()) { leaveInline(); setPathText(rightEdit_, p); setInputOrigin(true, texttask::TextInputOrigin::DirectPage); textsessioncodec::rememberPath(rightEdit_, p, QStringLiteral("text/rightPathHistory")); refreshEncodingLabels(); if (!pathText(leftEdit_).trimmed().isEmpty()) startCompare(); }
}
void TextComparePage::openEditor()
{
    if (edit_->inlineEditing()) { statusLabel_->setText(i18n::tr("主窗格已处于编辑模式；F5 重新比较当前未保存内容。")); leftPreview_->setFocus(); return; }
    const QString lp = pathText(leftEdit_).trimmed(), rp = pathText(rightEdit_).trimmed();
    if (lp.isEmpty() || rp.isEmpty()) { QMessageBox::warning(this, i18n::tr("缺少文件"), i18n::tr("请选择左右两个文本文件。")); return; }
    if (isComparisonRunning()) { QMessageBox::warning(this, i18n::tr("正在比较"), i18n::tr("请等待当前文本比较结束后再进入主窗格编辑。")); return; }
    comparedLeftPath_ = lp; comparedRightPath_ = rp; comparedOptions_ = currentOptions();
    if (loadInlineDocumentsWithUi()) leftPreview_->setFocus();
}
bool TextComparePage::loadInlineDocumentsWithUi()
{
    QString st; if (!edit_->loadInlineDocuments(this, comparedLeftPath_, comparedRightPath_, &st)) { statusLabel_->setText(st); return false; }
    edit_->clearManualAlignmentState(); syncAlign(); inlineRecompareTimer_->stop(); alignController_->reset();
    const auto fullRes = textcompare::compareTextContents(edit_->leftSnapshot().text, edit_->rightSnapshot().text, comparedOptions_);
    if (!fullRes.ok) { statusLabel_->setText(fullRes.error); return false; }
    const bool allowPh = !fullRes.maxDifferencesReached
        && comparedOptions_.alignMode != textcompare::AlignMode::Unsorted;
    edit_->setApplyingInlineDocument(true);
    edit_->enterInlineBuffers(this, editButton_, startButton_);
    alignController_->setActive(true);
    const auto aligned = alignController_->applyCompareResultFromTexts(
        edit_->leftSnapshot().text, edit_->rightSnapshot().text, fullRes, allowPh, true, true);
    alignController_->syncIncrementalBaseline(alignController_->realText(false), alignController_->realText(true), comparedOptions_, fullRes);
    leftPreview_->document()->setModified(false); rightPreview_->document()->setModified(false);
    edit_->setApplyingInlineDocument(false);
    applyReadOnlyLockStates();
    differencesFound_ = fullRes.progress.differencesFound; maxDifferencesReached_ = fullRes.maxDifferencesReached;
    comparisonAvailable_ = true; previewDocumentsLoaded_ = true; currentDifference_ = -1;
    model_->setRows(fullRes.differences); differenceBlockA_ = aligned.diffBlocksA; differenceBlockB_ = aligned.diffBlocksB;
    updateInlineOverview(); gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    if (leftMinimap_) leftMinimap_->setDifferences(differences_, differenceBlockA_);
    if (rightMinimap_) rightMinimap_->setDifferences(differences_, differenceBlockB_);
    previewFilter_ = 0; applyPreviewFilter(0); visual_->syncLineEndings(edit_->leftSnapshot(), edit_->rightSnapshot());
    showDifferencePreview(differences_.isEmpty() ? -1 : 0, true); scheduleWrapHeightSync(); progressBar_->setValue(1000);
    visual_->updateInlineStatus(statusIconLabel_, statusLabel_, comparisonStateLabel_, loadTimeLabel_, fullRes.equal, fullRes.progress.differencesFound, fullRes.differences);
    setInlineDirty(); setRunning(false);
    return true;
}
void TextComparePage::leaveInline() { inlineRecompareTimer_->stop(); edit_->leaveInlineBuffers(this, editButton_, startButton_); setInlineDirty(); setRunning(false); }
void TextComparePage::openPair(const QString& lp, const QString& rp) { if (isComparisonRunning()) return; leaveInline(); leftPreview_->setEmptySide(false); rightPreview_->setEmptySide(false); setInputPath(false, lp); setInputPath(true, rp); startCompare(); }
void TextComparePage::exitVirtualView()
{
    if (virtualView_ && virtualView_->isActive()) {
        virtualView_->deactivate();
    }
    if (paneStack_ && paneStack_->currentIndex() != 0) {
        paneStack_->setCurrentIndex(0);
    }
}

void TextComparePage::previewSingleSide(bool rightSide, const QString& path)
{
    if (isComparisonRunning() || path.trimmed().isEmpty()) return;
    exitVirtualView();
    leaveInline();
    setInputPath(rightSide, path); setInputPath(!rightSide, QString());
    textedit::TextDocumentSnapshot loaded;
    if (!edit_->loadPreviewSide(path, edit_->encodingOverride(rightSide), &loaded)) { statusLabel_->setText(i18n::tr("无法加载单侧文本预览。")); return; }
    bool trunc = false; const QString disp = textsessioncodec::truncateLongLinesForPreview(loaded.text, &trunc);
    if (trunc) edit_->setPreviewReadOnlyFallback(true);
    edit_->clearManualAlignmentState(); syncAlign(); inlineRecompareTimer_->stop(); edit_->setApplyingInlineDocument(true);
    if (rightSide) { comparedLeftPath_.clear(); comparedRightPath_ = path; edit_->leftSnapshot() = {}; edit_->rightSnapshot() = loaded; leftPreview_->clear(); rightPreview_->setPlainText(disp); leftPreview_->setEmptySide(true); rightPreview_->setEmptySide(false); leftMetadataLabel_->setText(i18n::tr("左侧：空")); rightMetadataLabel_->setText(textsessioncodec::fileMetadataText(path, edit_->encodingOverride(true))); }
    else { comparedLeftPath_ = path; comparedRightPath_.clear(); edit_->leftSnapshot() = loaded; edit_->rightSnapshot() = {}; leftPreview_->setPlainText(disp); rightPreview_->clear(); leftPreview_->setEmptySide(false); rightPreview_->setEmptySide(true); leftMetadataLabel_->setText(textsessioncodec::fileMetadataText(path, edit_->encodingOverride(false))); rightMetadataLabel_->setText(i18n::tr("右侧：空")); }
    leftPreview_->document()->setModified(false); rightPreview_->document()->setModified(false); edit_->setApplyingInlineDocument(false);
    differences_.clear(); differenceBlockA_.clear(); differenceBlockB_.clear(); model_->setRows({}); overview_->clearDifferences();
    gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_); visual_->setSyntaxPaths(comparedLeftPath_, comparedRightPath_);
    refreshEncodingLabels(); comparisonAvailable_ = false; previewDocumentsLoaded_ = true; visual_->syncLineEndings(edit_->leftSnapshot(), edit_->rightSnapshot());
    statusLabel_->setText(i18n::tr("单侧内容预览：%1（另一侧为空）").arg(QFileInfo(path).fileName())); setRunning(false);
    applyPendingLineJump();
}
bool TextComparePage::canCompareSelection() const
{
    if (isComparisonRunning()) return false;
    const bool hasL = leftPreview_ && leftPreview_->textCursor().hasSelection();
    const bool hasR = rightPreview_ && rightPreview_->textCursor().hasSelection();
    return hasL || hasR;
}

bool TextComparePage::triggerCompareSelection()
{
    if (!canCompareSelection()) {
        statusLabel_->setText(i18n::tr("请先在左侧或右侧编辑器中选中一段文本。"));
        return false;
    }
    const auto normalizeSel = [](TextPreviewEdit* ed) {
        if (!ed) return QString();
        const QTextCursor c = ed->textCursor();
        if (!c.hasSelection()) return QString();
        return c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    };
    const QString leftSel = normalizeSel(leftPreview_);
    const QString rightSel = normalizeSel(rightPreview_);
    if (leftSel.isEmpty() && rightSel.isEmpty()) return false;
    const QString titleHint = i18n::tr("选区草稿对比");
    if (isSignalConnected(QMetaMethod::fromSignal(&TextComparePage::openDraftCompareRequested))) {
        emit openDraftCompareRequested(leftSel, rightSel, titleHint);
    } else {
        auto* draft = new TextComparePage(QString(), QString(), nullptr);
        draft->setAttribute(Qt::WA_DeleteOnClose);
        draft->openWorkflowDraftText(leftSel, rightSel, titleHint);
        draft->show();
        draft->raise();
        draft->activateWindow();
    }
    statusLabel_->setText(i18n::tr("已拉起局部选区轻量草稿对比（无需另存临时文件）。"));
    return true;
}

bool TextComparePage::openWorkflowDraftText(const QString& leftText,
                                            const QString& rightText,
                                            const QString& titleHint)
{
    if (isComparisonRunning()) return false;
    const quint64 bytesL = static_cast<quint64>(leftText.toUtf8().size());
    const quint64 bytesR = static_cast<quint64>(rightText.toUtf8().size());
    if (bytesL + bytesR > textsessioncodec::kMaximumPreviewBytes) {
        statusLabel_->setText(i18n::tr("选区草稿内容合计超过 64 MiB 内存上限。"));
        return false;
    }
    bool truncL = false;
    bool truncR = false;
    const QString safeL = textsessioncodec::truncateLongLinesForPreview(leftText, &truncL);
    const QString safeR = textsessioncodec::truncateLongLinesForPreview(rightText, &truncR);

    exitVirtualView();
    edit_->clearManualAlignmentState();
    syncAlign();
    inlineRecompareTimer_->stop();
    alignController_->cancelAsyncRecompare();
    edit_->setApplyingInlineDocument(true);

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

    edit_->leftSnapshot() = snapL;
    edit_->rightSnapshot() = snapR;
    comparedLeftPath_.clear();
    comparedRightPath_.clear();
    setPathText(leftEdit_, {});
    setPathText(rightEdit_, {});
    leftPreview_->setEmptySide(false);
    rightPreview_->setEmptySide(false);
    leftPreview_->setPlainText(safeL);
    rightPreview_->setPlainText(safeR);
    leftPreview_->document()->setModified(false);
    rightPreview_->document()->setModified(false);
    if (!edit_->inlineEditing()) {
        edit_->enterInlineBuffers(this, editButton_, startButton_);
    }
    leftMetadataLabel_->setText(safeL.isEmpty() ? i18n::tr("左侧草稿：等待粘贴或输入")
                                                : textsessioncodec::bufferMetaText(safeL, false));
    rightMetadataLabel_->setText(safeR.isEmpty() ? i18n::tr("右侧草稿：等待粘贴或输入")
                                                 : textsessioncodec::bufferMetaText(safeR, false));
    alignController_->setActive(true);
    alignController_->syncLinearFromEditors(true);
    edit_->setApplyingInlineDocument(false);

    visual_->setSyntaxPaths(QString(), QString());
    visual_->sniffSyntaxFromBuffers(safeL, safeR);
    refreshEncodingLabels();
    setProperty("textClipboardMode", true);
    if (!titleHint.isEmpty()) setWindowTitle(titleHint);
    previewFilter_ = 0;
    setInlineDirty();
    setRunning(false);
    runInlineRecompare(true, true, false);

    if (safeL.isEmpty() && !safeR.isEmpty()) {
        leftPreview_->setFocus();
        statusLabel_->setText(i18n::tr("选区草稿对比：右侧已载入选中片段，可在左侧直接粘贴（Ctrl+V）或输入对比内容。"));
    } else if (!safeL.isEmpty() && safeR.isEmpty()) {
        rightPreview_->setFocus();
        statusLabel_->setText(i18n::tr("选区草稿对比：左侧已载入选中片段，可在右侧直接粘贴（Ctrl+V）或输入对比内容。"));
    } else {
        leftPreview_->setFocus();
        statusLabel_->setText(i18n::tr("选区草稿对比完成（纯内存草稿，无需临时文件）。"));
    }
    return true;
}

void TextComparePage::enterClipboardMode()
{
    if (isComparisonRunning()) return;
    exitVirtualView();
    const QString clip = QApplication::clipboard() ? QApplication::clipboard()->text() : QString();
    if (!clip.isEmpty() && setBufferText(false, clip, true)) { rightPreview_->setFocus(); return; }
    if (!edit_->inlineEditing()) {
        edit_->clearManualAlignmentState(); syncAlign(); inlineRecompareTimer_->stop(); edit_->setApplyingInlineDocument(true);
        edit_->leftSnapshot() = {}; edit_->rightSnapshot() = {}; edit_->leftSnapshot().lineEnding = "\n"; edit_->rightSnapshot().lineEnding = "\n";
        comparedLeftPath_.clear(); comparedRightPath_.clear(); setPathText(leftEdit_, {}); setPathText(rightEdit_, {});
        leftPreview_->clear(); rightPreview_->clear(); leftPreview_->document()->setModified(false); rightPreview_->document()->setModified(false);
        edit_->enterInlineBuffers(this, editButton_, startButton_); alignController_->setActive(true); alignController_->syncLinearFromEditors(true);
        edit_->setApplyingInlineDocument(false);
    }
    setProperty("textClipboardMode", true); applyPreviewFilter(0); setInlineDirty(); setRunning(false); leftPreview_->setFocus();
}
bool TextComparePage::pasteClipboard(bool rightSide)
{
    const QString clip = QApplication::clipboard() ? QApplication::clipboard()->text() : QString();
    if (clip.isEmpty()) { statusLabel_->setText(i18n::tr("剪贴板中没有可比较的文本内容。")); return false; }
    return setBufferText(rightSide, clip, true);
}
void TextComparePage::compareClipboard()
{
    if (isComparisonRunning()) return;
    const bool le = pathText(leftEdit_).trimmed().isEmpty() && alignController_->realText(false).isEmpty();
    const bool re = pathText(rightEdit_).trimmed().isEmpty() && alignController_->realText(true).isEmpty();
    pasteClipboard(le ? false : (re ? true : (edit_->focusedPreview() == rightPreview_)));
}
bool TextComparePage::setBufferText(bool rightSide, const QString& content, bool fromClipboard)
{
    if (isComparisonRunning()) return false;
    const quint64 nb = static_cast<quint64>(content.toUtf8().size());
    const QString op = rightSide ? pathText(leftEdit_).trimmed() : pathText(rightEdit_).trimmed();
    quint64 ob = edit_->inlineEditing() ? static_cast<quint64>(alignController_->realText(!rightSide).toUtf8().size()) : (op.isEmpty() ? 0 : static_cast<quint64>(QFileInfo(op).size()));
    if (nb + ob > textsessioncodec::kMaximumPreviewBytes) { statusLabel_->setText(i18n::tr("剪贴板文本与另一侧内容合计超过 64 MiB 内存上限。")); return false; }
    textedit::TextDocumentSnapshot otherLoaded; bool loadDisk = !edit_->inlineEditing() && !op.isEmpty();
    if (loadDisk) {
        QString err; if (!textedit::loadTextDocument(op, textsessioncodec::kMaximumPreviewBytes, &otherLoaded, &err)) { statusLabel_->setText(err); return false; }
        bool otherTrunc = false;
        const QString safeOther = textsessioncodec::truncateLongLinesForPreview(otherLoaded.text, &otherTrunc);
        if (otherTrunc) { otherLoaded.text = safeOther; otherLoaded.path.clear(); }
    }
    bool clipTrunc = false;
    const QString safeContent = textsessioncodec::truncateLongLinesForPreview(content, &clipTrunc);
    exitVirtualView();
    edit_->clearManualAlignmentState(); syncAlign(); inlineRecompareTimer_->stop(); alignController_->cancelAsyncRecompare();
    const QString preservedReal = edit_->inlineEditing() ? alignController_->realText(!rightSide) : QString();
    const bool preservedMod = edit_->inlineEditing() && (rightSide ? leftPreview_ : rightPreview_)->document()->isModified();
    edit_->setApplyingInlineDocument(true);
    if (!edit_->inlineEditing()) {
        if (loadDisk) { (rightSide ? edit_->leftSnapshot() : edit_->rightSnapshot()) = otherLoaded; (rightSide ? comparedLeftPath_ : comparedRightPath_) = otherLoaded.path; (rightSide ? leftPreview_ : rightPreview_)->setPlainText(otherLoaded.text); (rightSide ? leftPreview_ : rightPreview_)->document()->setModified(false); }
        else { (rightSide ? edit_->leftSnapshot() : edit_->rightSnapshot()) = {}; (rightSide ? edit_->leftSnapshot() : edit_->rightSnapshot()).lineEnding = "\n"; (rightSide ? comparedLeftPath_ : comparedRightPath_).clear(); (rightSide ? leftPreview_ : rightPreview_)->clear(); (rightSide ? leftPreview_ : rightPreview_)->document()->setModified(false); }
        edit_->enterInlineBuffers(this, editButton_, startButton_);
    } else { (rightSide ? leftPreview_ : rightPreview_)->setPlainText(preservedReal); (rightSide ? leftPreview_ : rightPreview_)->document()->setModified(preservedMod); }
    textedit::TextDocumentSnapshot snap; snap.text = safeContent; snap.lineEnding = "\n"; snap.size = static_cast<qint64>(nb); snap.encoding = textcodec::Encoding::Utf8;
    (rightSide ? edit_->rightSnapshot() : edit_->leftSnapshot()) = snap; (rightSide ? comparedRightPath_ : comparedLeftPath_).clear();
    setPathText(rightSide ? rightEdit_ : leftEdit_, {}); (rightSide ? rightPreview_ : leftPreview_)->setPlainText(safeContent); (rightSide ? rightPreview_ : leftPreview_)->document()->setModified(false);
    (rightSide ? rightMetadataLabel_ : leftMetadataLabel_)->setText(textsessioncodec::bufferMetaText(safeContent, fromClipboard));
    alignController_->setActive(true); alignController_->syncLinearFromEditors(true); edit_->setApplyingInlineDocument(false);
    visual_->setSyntaxPaths(comparedLeftPath_, comparedRightPath_);
    visual_->sniffSyntaxFromBuffers(alignController_->realText(false), alignController_->realText(true));
    refreshEncodingLabels();
    setProperty("textClipboardMode", true); previewFilter_ = 0; setInlineDirty(); setRunning(false);
    runInlineRecompare(true, !preservedMod, false); return true;
}
bool TextComparePage::saveInlineTo(bool rightSide, const QString& path)
{
    QString st; if (!edit_->saveInlineTo(rightSide, path, &st)) { statusLabel_->setText(st); return false; }
    (rightSide ? comparedRightPath_ : comparedLeftPath_) = path; setPathText(rightSide ? rightEdit_ : leftEdit_, path);
    textsessioncodec::rememberPath(rightSide ? rightEdit_ : leftEdit_, path, rightSide ? QStringLiteral("text/rightPathHistory") : QStringLiteral("text/leftPathHistory"));
    refreshEncodingLabels(); setInlineDirty(); emit documentSaved(); statusLabel_->setText(st); return true;
}
void TextComparePage::saveInlineSideWithUi(bool rightSide)
{
    if (rejectIfSideReadOnly(rightSide, i18n::tr("保存覆盖"))) return;
    if (virtualView_ && virtualView_->isActive()) {
        virtualView_->saveSideAsync(rightSide);
        setInlineDirty();
        return;
    }
    QString t, st; if (edit_->saveInlineSide(this, rightSide, &t, &st)) { if (!t.isEmpty()) { (rightSide ? comparedRightPath_ : comparedLeftPath_) = t; setPathText(rightSide ? rightEdit_ : leftEdit_, t); textsessioncodec::rememberPath(rightSide ? rightEdit_ : leftEdit_, t, rightSide ? QStringLiteral("text/rightPathHistory") : QStringLiteral("text/leftPathHistory")); } refreshEncodingLabels(); setInlineDirty(); emit documentSaved(); } statusLabel_->setText(st);
}
void TextComparePage::saveInlineWithFormat(bool rightSide)
{
    if (rejectIfSideReadOnly(rightSide, i18n::tr("保存覆盖"))) return;
    if (!edit_->inlineEditing()) { openEditor(); if (!edit_->inlineEditing()) return; }
    QString t, st; if (edit_->saveInlineWithFormatDialog(this, rightSide, &t, &st)) { (rightSide ? comparedRightPath_ : comparedLeftPath_) = t; setPathText(rightSide ? rightEdit_ : leftEdit_, t); textsessioncodec::rememberPath(rightSide ? rightEdit_ : leftEdit_, t, rightSide ? QStringLiteral("text/rightPathHistory") : QStringLiteral("text/leftPathHistory")); refreshEncodingLabels(); setInlineDirty(); emit documentSaved(); } if (!st.isEmpty()) statusLabel_->setText(st);
}
bool TextComparePage::saveDirty()
{
    if (!hasUnsavedChanges()) return true;
    bool ok = true;
    bool savedAny = false;
    if (edit_->inlineEditing()) {
        if (leftPreview_->document()->isModified()) { if (rejectIfSideReadOnly(false, i18n::tr("保存覆盖"))) ok = false; else { QString t, s; const bool r = edit_->saveInlineSide(this, false, &t, &s); ok = r && ok; savedAny = savedAny || r; } }
        if (rightPreview_->document()->isModified()) { if (rejectIfSideReadOnly(true, i18n::tr("保存覆盖"))) ok = false; else { QString t, s; const bool r = edit_->saveInlineSide(this, true, &t, &s); ok = r && ok; savedAny = savedAny || r; } }
    }
    bool virtualSaved = false;
    if (virtualView_ && virtualView_->isActive()) {
        if (virtualView_->isSideDirty(false)) { if (rejectIfSideReadOnly(false, i18n::tr("保存覆盖"))) ok = false; else { QString st, err; const bool r = virtualView_->saveSide(false, &st, &err); ok = r && ok; virtualSaved = virtualSaved || r; if (!st.isEmpty()) statusLabel_->setText(st); if (!r && !err.isEmpty()) QMessageBox::warning(this, i18n::tr("保存失败"), err); } }
        if (virtualView_->isSideDirty(true)) { if (rejectIfSideReadOnly(true, i18n::tr("保存覆盖"))) ok = false; else { QString st, err; const bool r = virtualView_->saveSide(true, &st, &err); ok = r && ok; virtualSaved = virtualSaved || r; if (!st.isEmpty()) statusLabel_->setText(st); if (!r && !err.isEmpty()) QMessageBox::warning(this, i18n::tr("保存失败"), err); } }
    }
    if (structured_->hasDirtySide(false)) { const bool r = saveStructuredTreeSide(false); ok = r && ok; savedAny = savedAny || r; }
    if (structured_->hasDirtySide(true)) { const bool r = saveStructuredTreeSide(true); ok = r && ok; savedAny = savedAny || r; }
    setInlineDirty(); if (savedAny && !virtualSaved) emit documentSaved(); return ok && !hasUnsavedChanges();
}
void TextComparePage::setInlineDirty()
{
    if (virtualView_ && virtualView_->isActive()) {
        const bool ld = virtualView_->isSideDirty(false), rd = virtualView_->isSideDirty(true);
        const bool was = property("textInlineUnsaved").toBool(), dirty = ld || rd;
        leftSaveButton_->setEnabled(!isComparisonRunning() && !virtualView_->isSaving() && !isSideReadOnly(false) && ld);
        rightSaveButton_->setEnabled(!isComparisonRunning() && !virtualView_->isSaving() && !isSideReadOnly(true) && rd);
        setProperty("textInlineUnsaved", dirty);
        if (was != dirty) emit inlineDirtyChanged(dirty);
        editModeLabel_->setText((ld && rd) ? i18n::tr("虚拟补丁 · 左右未保存") : (ld ? i18n::tr("虚拟补丁 · 左未保存") : (rd ? i18n::tr("虚拟补丁 · 右未保存") : i18n::tr("虚拟补丁编辑"))));
        return;
    }
    if (!edit_->inlineEditing()) {
        leftSaveButton_->setEnabled(false);
        rightSaveButton_->setEnabled(false);
        const bool was = property("textInlineUnsaved").toBool();
        const bool dirty = hasUnsavedChanges();
        setProperty("textInlineUnsaved", dirty);
        if (was != dirty) emit inlineDirtyChanged(dirty);
        return;
    }
    const bool lm = leftPreview_->document()->isModified(), rm = rightPreview_->document()->isModified();
    const bool lc = edit_->leftSnapshot().path.isEmpty() && !alignController_->realText(false).isEmpty();
    const bool rc = edit_->rightSnapshot().path.isEmpty() && !alignController_->realText(true).isEmpty();
    const bool was = property("textInlineUnsaved").toBool(), dirty = edit_->hasInlineChanges();
    leftSaveButton_->setEnabled(!isComparisonRunning() && !isSideReadOnly(false) && (lm || lc));
    rightSaveButton_->setEnabled(!isComparisonRunning() && !isSideReadOnly(true) && (rm || rc));
    setProperty("textInlineUnsaved", dirty); if (was != dirty) emit inlineDirtyChanged(dirty);
    const bool realLeftDirty = !edit_->leftSnapshot().path.isEmpty() && lm;
    const bool realRightDirty = !edit_->rightSnapshot().path.isEmpty() && rm;
    editModeLabel_->setText((realLeftDirty && realRightDirty) ? i18n::tr("编辑 · 左右未保存") : (realLeftDirty ? i18n::tr("编辑 · 左未保存") : (realRightDirty ? i18n::tr("编辑 · 右未保存") : (edit_->leftSnapshot().path.isEmpty() || edit_->rightSnapshot().path.isEmpty() ? i18n::tr("编辑 · 草稿/剪贴板") : i18n::tr("实时编辑")))));
}
void TextComparePage::invalidateInlineDifferences()
{
    edit_->setInlineRecomparePending(false); visual_->invalidateInlineDiffCache(); model_->setRows({}); differenceBlockA_.clear(); differenceBlockB_.clear();
    differencesFound_ = 0; maxDifferencesReached_ = false; comparisonAvailable_ = false; currentDifference_ = -1;
    overview_->clearDifferences(); gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_); showDifferencePreview(-1);
    if (leftMinimap_) leftMinimap_->clearDifferences();
    if (rightMinimap_) rightMinimap_->clearDifferences();
    comparisonStateLabel_->setText(i18n::tr("待重比")); updateCopyActions(); setRunning(false);
}
void TextComparePage::scheduleInlineRecompare()
{
    if (!edit_->inlineEditing() || edit_->applyingInlineDocument() || alignController_->isSuppressingTracking()) return;
    inlineRecompareTimer_->stop(); alignController_->cancelAsyncRecompare(); setInlineDirty();
    if (leftPreview_->document()->characterCount() + rightPreview_->document()->characterCount() > textsessioncodec::kAutoRecompareMax) {
        invalidateInlineDifferences(); statusLabel_->setText(i18n::tr("当前编辑内容较大，已暂停自动重比较；按 F5 可手动重比较。")); return;
    }
    setInlineNavigationPending(true); statusLabel_->setText(i18n::tr("文本已修改，旧差异导航已失效；正在动态重新比较…")); inlineRecompareTimer_->start();
}
void TextComparePage::runInlineRecompare(bool forceRebuildDocs, bool resetUndo, bool preserveCursor)
{
    if (!edit_->inlineEditing()) return; inlineRecompareTimer_->stop(); alignController_->cancelAsyncRecompare();
    comparedOptions_ = currentOptions();
    const QString rl = alignController_->realText(false), rr = alignController_->realText(true);
    if (edit_->leftSnapshot().path.isEmpty()) leftMetadataLabel_->setText(textsessioncodec::bufferMetaText(rl, true));
    if (edit_->rightSnapshot().path.isEmpty()) rightMetadataLabel_->setText(textsessioncodec::bufferMetaText(rr, true));
    textcompare::IncrementalUpdateResult inc;
    if (!forceRebuildDocs && alignController_->tryIncrementalRecompare(rl, rr, comparedOptions_, &inc)) {
        const bool keepCache = !comparedOptions_.detectMovedBlocks;
        if (keepCache) visual_->invalidateInlineDiffRange(inc.affectedDiffStart, inc.affectedDiffOldEnd, inc.affectedDiffNewEnd);
        applyInlineCompareResult(inc.result, false, false, preserveCursor, keepCache); return;
    }
    if (rl.size() + rr.size() > 256 * 1024 && !forceRebuildDocs) {
        alignController_->requestAsyncRecompare(rl, rr, comparedOptions_, [this, rl, rr, preserveCursor](const textcompare::TextCompareResult& res) {
            if (!edit_->inlineEditing()) return;
            alignController_->syncIncrementalBaseline(rl, rr, comparedOptions_, res);
            applyInlineCompareResult(res, false, false, preserveCursor);
        });
        return;
    }
    const auto fullRes = textcompare::compareTextContents(rl, rr, comparedOptions_);
    alignController_->syncIncrementalBaseline(rl, rr, comparedOptions_, fullRes);
    applyInlineCompareResult(fullRes, forceRebuildDocs, resetUndo, preserveCursor);
}
void TextComparePage::applyInlineCompareResult(const textcompare::TextCompareResult& result, bool forceRebuildDocs, bool resetUndo, bool preserveCursor, bool keepInlineCache)
{
    if (!result.ok) { invalidateInlineDifferences(); statusLabel_->setText(i18n::tr("动态重比较失败：") + result.error); return; }
    edit_->setInlineRecomparePending(false); if (!keepInlineCache) visual_->invalidateInlineDiffCache();
    const bool allowPh = !result.maxDifferencesReached
        && comparedOptions_.alignMode != textcompare::AlignMode::Unsorted
        && (!alignController_->realText(false).isEmpty() || !edit_->leftSnapshot().path.isEmpty())
        && (!alignController_->realText(true).isEmpty() || !edit_->rightSnapshot().path.isEmpty());
    const bool pl = leftPreview_->viewport()->updatesEnabled(), pr = rightPreview_->viewport()->updatesEnabled();
    leftPreview_->viewport()->setUpdatesEnabled(false); rightPreview_->viewport()->setUpdatesEnabled(false);
    const auto g = qScopeGuard([this, pl, pr]() { leftPreview_->viewport()->setUpdatesEnabled(pl); rightPreview_->viewport()->setUpdatesEnabled(pr); leftPreview_->viewport()->update(); rightPreview_->viewport()->update(); });
    edit_->setApplyingInlineDocument(true);
    const auto aligned = alignController_->applyCompareResult(result, allowPh, forceRebuildDocs, resetUndo);
    edit_->setApplyingInlineDocument(false);
    differencesFound_ = result.progress.differencesFound; maxDifferencesReached_ = result.maxDifferencesReached;
    comparisonAvailable_ = true; previewDocumentsLoaded_ = true; currentDifference_ = -1;
    model_->setRows(result.differences); differenceBlockA_ = aligned.diffBlocksA; differenceBlockB_ = aligned.diffBlocksB;
    updateInlineOverview(); gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
    if (leftMinimap_) leftMinimap_->setDifferences(differences_, differenceBlockA_);
    if (rightMinimap_) rightMinimap_->setDifferences(differences_, differenceBlockB_);
    applyPreviewFilter(previewFilter_); visual_->syncLineEndings(edit_->leftSnapshot(), edit_->rightSnapshot());
    int targetRow = differences_.isEmpty() ? -1 : 0;
    if (preserveCursor && !differences_.isEmpty()) {
        TextPreviewEdit* f = edit_->focusedPreview(); const int cb = f ? f->textCursor().blockNumber() : 0;
        const auto& bs = (f == rightPreview_) ? differenceBlockB_ : differenceBlockA_; int bd = INT_MAX;
        for (int i = 0; i < bs.size(); ++i) if (qAbs(bs.at(i) - cb) < bd) { bd = qAbs(bs.at(i) - cb); targetRow = i; }
    }
    showDifferencePreview(targetRow, !preserveCursor); scheduleWrapHeightSync(); progressBar_->setValue(1000);
    visual_->updateInlineStatus(statusIconLabel_, statusLabel_, comparisonStateLabel_, loadTimeLabel_, result.equal, result.progress.differencesFound, result.differences);
    setInlineDirty(); setRunning(false);
}
void TextComparePage::updateInlineOverview() { visual_->updateOverviewFromDifferences(differences_, differenceBlockA_, differenceBlockB_, true, comparedLeftPath_, comparedRightPath_); }
void TextComparePage::attachAutoLiveEdit(bool equal)
{
    textcompare::TextCompareResult res; res.ok = true; res.equal = equal; res.maxDifferencesReached = maxDifferencesReached_; res.differences = differences_; res.progress.differencesFound = differencesFound_;
    edit_->setApplyingInlineDocument(true);
    edit_->enterInlineBuffers(this, editButton_, startButton_); alignController_->reset(); alignController_->setActive(true);
    const bool allowPh = comparedOptions_.alignMode != textcompare::AlignMode::Unsorted;
    const auto al = alignController_->applyCompareResultFromTexts(edit_->leftSnapshot().text, edit_->rightSnapshot().text, res, allowPh, true, true);
    differenceBlockA_ = al.diffBlocksA; differenceBlockB_ = al.diffBlocksB;
    alignController_->syncIncrementalBaseline(alignController_->realText(false), alignController_->realText(true), comparedOptions_, res);
    leftPreview_->document()->setModified(false); rightPreview_->document()->setModified(false); edit_->setApplyingInlineDocument(false); applyReadOnlyLockStates(); setInlineDirty();
}
void TextComparePage::applyCurrentSectionCopy(bool l2r)
{
    if (isComparisonRunning() || edit_->inlineRecomparePending() || currentDifference_ < 0 || currentDifference_ >= differences_.size()) return;
    if (rejectIfSideReadOnly(l2r, i18n::tr("复制写入"))) return;
    if (virtualView_ && virtualView_->isActive()) {
        QString st;
        virtualView_->adoptDifferenceSection(currentDifference_, l2r, &st);
        if (!st.isEmpty()) statusLabel_->setText(st);
        return;
    }
    if (!edit_->inlineEditing() && !loadInlineDocumentsWithUi()) return;
    applyHunkInline(qBound(0, currentDifference_, differences_.size() - 1), l2r);
}
void TextComparePage::applyHunkInline(int row, bool l2r)
{
    if (isComparisonRunning() || edit_->inlineRecomparePending() || maxDifferencesReached_ || !previewDocumentsLoaded_ || row < 0 || row >= differences_.size()) return;
    if (rejectIfSideReadOnly(l2r, i18n::tr("复制写入"))) return;
    if (!edit_->inlineEditing()) { openEditor(); if (!edit_->inlineEditing() || differences_.isEmpty()) return; row = qBound(0, row, differences_.size() - 1); }
    currentDifference_ = row; const auto sec = currentDifferenceSection();
    if (sec.first >= 0 && sec.second > 0 && alignController_->adoptHunk(sec.first, sec.first + sec.second - 1, differences_, differenceBlockA_, differenceBlockB_, l2r)) {
        setInlineDirty(); runInlineRecompare(false, false, true);
        statusLabel_->setText(l2r ? i18n::tr("已就地采纳差异段到右侧（Ctrl+Z 撤销，Ctrl+S 保存）。") : i18n::tr("已就地采纳差异段到左侧（Ctrl+Z 撤销，Ctrl+S 保存）。"));
    }
}
void TextComparePage::copySelectedLinesInline(bool l2r)
{
    if (isComparisonRunning() || !previewDocumentsLoaded_ || rejectIfSideReadOnly(l2r, i18n::tr("复制写入"))) return;
    TextPreviewEdit* src = l2r ? leftPreview_ : rightPreview_; const QTextCursor s = src->textCursor(); const int a = s.anchor(), p = s.position();
    if (!edit_->inlineEditing()) { openEditor(); if (!edit_->inlineEditing()) return; QTextCursor r(src->document()); const int mp = (std::max)(0, src->document()->characterCount() - 1); r.setPosition(qBound(0, a, mp)); r.setPosition(qBound(0, p, mp), QTextCursor::KeepAnchor); src->setTextCursor(r); }
    const int n = alignController_->copySelectedLines(l2r);
    if (n >= 0) { setInlineDirty(); runInlineRecompare(false, false, true); statusLabel_->setText(l2r ? i18n::tr("已复制所选 %1 行到右侧。").arg(n) : i18n::tr("已复制所选 %1 行到左侧。").arg(n)); }
}
void TextComparePage::copyCurrentInlineSegment(bool l2r)
{
    if (!edit_->inlineEditing() || !previewDocumentsLoaded_ || isComparisonRunning() || currentDifference_ < 0 || currentDifference_ >= differences_.size() || rejectIfSideReadOnly(l2r, i18n::tr("写入"))) return;
    QString st; if (edit_->copyCurrentInlineSegment(differences_.at(currentDifference_), differenceBlockA_.value(currentDifference_, -1), differenceBlockB_.value(currentDifference_, -1), visual_->currentInlineIndex(), comparedOptions_, l2r, &st)) statusLabel_->setText(st);
}
void TextComparePage::editCurrentDetailLine(bool rightSide)
{
    if (!edit_->inlineEditing() || !previewDocumentsLoaded_ || isComparisonRunning() || currentDifference_ < 0 || currentDifference_ >= differences_.size() || rejectIfSideReadOnly(rightSide, i18n::tr("编辑"))) return;
    QString st; if (edit_->editDetailLineDialog(this, differences_.at(currentDifference_), differenceBlockA_.value(currentDifference_, -1), differenceBlockB_.value(currentDifference_, -1), rightSide, &st)) statusLabel_->setText(st);
}
void TextComparePage::stepInlineDifference(int delta)
{
    const int tot = visual_->inlineSegmentCount(); if (tot <= 0 || currentDifference_ < 0 || currentDifference_ >= differences_.size()) return;
    const int cur = visual_->currentInlineIndex(); visual_->setCurrentInlineIndex(cur < 0 ? 0 : (cur + delta + tot) % tot);
    setLineDetails(currentDifference_); applyDifferenceHighlights(currentDifference_);
    visual_->focusCurrentInlineSegment(currentDifference_, differences_, differenceBlockA_, differenceBlockB_, previewDocumentsLoaded_, edit_->inlineEditing(), isComparisonRunning(), taskRunner_->largeWindowTargetBlockA(), taskRunner_->largeWindowTargetBlockB());
}
void TextComparePage::setTextBookmarks(const QVector<QPair<int, quint64>>& bms) { if (edit_->setTextBookmarks(bms)) { syncBookmarks(); emit textBookmarksChanged(); emit sessionStateChanged(); } }
bool TextComparePage::toggleQuickBookmarkAtLine(quint64 line1Based)
{
    if (isComparisonRunning()) return false;
    QString st;
    const bool ok = edit_->toggleQuickBookmark(previewDocumentsLoaded_, &st, line1Based);
    if (ok) {
        syncBookmarks();
        emit textBookmarksChanged();
        emit sessionStateChanged();
    }
    if (!st.isEmpty()) statusLabel_->setText(st);
    return ok;
}
void TextComparePage::stepBookmark(int delta) { const int n = edit_->stepBookmarkNumber(delta, previewDocumentsLoaded_); if (n >= 0 && !isComparisonRunning()) goToBookmark(n); else statusLabel_->setText(i18n::tr("当前没有已设置的文本书签。")); }
void TextComparePage::goToBookmark(int number)
{
    if (!edit_->bookmarkMap().contains(number)) { statusLabel_->setText(i18n::tr("文本书签 %1 不存在。").arg(number)); return; }
    if (previewFilter_ != 0) applyPreviewFilter(0);
    const quint64 line = edit_->bookmarkMap().value(number);
    TextPreviewEdit* pri = edit_->focusedPreview(); TextPreviewEdit* peer = (pri == leftPreview_) ? rightPreview_ : leftPreview_;
    int tb = pri->blockForSourceLine(line); if (tb < 0) tb = peer->blockForSourceLine(line);
    if (tb < 0) { statusLabel_->setText(i18n::tr("文本书签 %1 的第 %2 行已超出当前文本范围。").arg(number).arg(line)); return; }
    for (TextPreviewEdit* p : {pri, peer}) { p->setTextCursor(QTextCursor(p->document()->findBlockByNumber(qBound(0, tb, qMax(0, p->document()->blockCount() - 1))))); p->centerCursor(); }
    statusLabel_->setText(i18n::tr("文本书签 %1：第 %2 行。").arg(number).arg(line)); syncBookmarks();
}
void TextComparePage::clearTextBookmarks(bool showStatus) { if (edit_->clearBookmarks()) { syncBookmarks(); if (showStatus) statusLabel_->setText(i18n::tr("已清空全部文本书签。")); emit textBookmarksChanged(); emit sessionStateChanged(); } }
void TextComparePage::syncBookmarks()
{
    const bool idle = !isComparisonRunning(), canT = idle && edit_->currentBookmarkLine(previewDocumentsLoaded_) != 0;
    if (acts_.toggleLineBookmark) acts_.toggleLineBookmark->setEnabled(canT);
    for (QAction* a : std::as_const(acts_.toggleBookmarks)) a->setEnabled(canT);
    for (int i = 0; i < acts_.goToBookmarks.size(); ++i) acts_.goToBookmarks.at(i)->setEnabled(idle && edit_->bookmarkMap().contains(i));
    const int bmCount = edit_->bookmarkMap().size();
    const bool any = idle && bmCount > 0;
    acts_.clearBookmarks->setEnabled(any); if (acts_.nextBookmark) acts_.nextBookmark->setEnabled(any); if (acts_.prevBookmark) acts_.prevBookmark->setEnabled(any);
    if (bookmarksButton_) {
        bookmarksButton_->setText(bmCount > 0 ? i18n::tr("书签 (%1)").arg(bmCount) : i18n::tr("书签"));
        bookmarksButton_->setEnabled(idle && previewDocumentsLoaded_);
    }
}

void TextComparePage::setSideReadOnly(bool rightSide, bool readOnly)
{
    QToolButton* btn = rightSide ? rightReadOnlyButton_ : leftReadOnlyButton_;
    if (btn && btn->isChecked() != readOnly) btn->setChecked(readOnly);
    else applyReadOnlyLockStates();
}
bool TextComparePage::isSideReadOnly(bool rightSide) const
{
    QToolButton* btn = rightSide ? rightReadOnlyButton_ : leftReadOnlyButton_;
    return btn && btn->isChecked();
}
bool TextComparePage::rejectIfSideReadOnly(bool rightSide, const QString& action)
{
    if (!isSideReadOnly(rightSide)) return false;
    statusLabel_->setText(i18n::tr("%1已设为只读锁定，无法%2。请先解除只读锁。").arg(rightSide ? i18n::tr("右侧文本") : i18n::tr("左侧文本"), action));
    return true;
}
void TextComparePage::applyReadOnlyLockStates()
{
    const bool inlineOn = edit_ && edit_->inlineEditing();
    if (leftPreview_) leftPreview_->setReadOnly(!inlineOn || isSideReadOnly(false));
    if (rightPreview_) rightPreview_->setReadOnly(!inlineOn || isSideReadOnly(true));
    updateCopyActions();
    setInlineDirty();
}
void TextComparePage::showBookmarkListPopover()
{
    if (isComparisonRunning()) return;
    TextBookmarkPopover::showForPage(
        this, bookmarksButton_, edit_->bookmarkMap(), leftPreview_, rightPreview_,
        edit_->currentBookmarkLine(previewDocumentsLoaded_) != 0,
        [this](int num) { goToBookmark(num); },
        [this]() { toggleQuickBookmarkAtLine(0); showBookmarkListPopover(); },
        [this](int num) {
            QVector<QPair<int, quint64>> kept;
            for (auto it = edit_->bookmarkMap().cbegin(); it != edit_->bookmarkMap().cend(); ++it)
                if (it.key() != num) kept.append({it.key(), it.value()});
            setTextBookmarks(kept);
            showBookmarkListPopover();
        },
        [this]() { clearTextBookmarks(true); });
}
void TextComparePage::setManualAlignments(const QVector<TextManualAlignment>& aligns) { edit_->setManualAlignments(aligns); if (previewDocumentsLoaded_) { buildAlignPreview(); applyDifferenceHighlights(currentDifference_, false); } syncAlign(); emit sessionStateChanged(); }
void TextComparePage::syncAlign()
{
    const bool av = !isComparisonRunning() && comparisonAvailable_ && previewDocumentsLoaded_
        && comparedOptions_.alignMode != textcompare::AlignMode::Unsorted;
    acts_.alignWith->setEnabled(av); acts_.isolateLines->setEnabled(av); acts_.undoManualAlign->setEnabled(av && edit_->canUndoManualAlignment()); acts_.redoManualAlign->setEnabled(av && edit_->canRedoManualAlignment()); acts_.clearManualAligns->setEnabled(av && edit_->manualAlignmentCount() > 0);
    setProperty("textManualAlignmentPending", edit_->manualAlignmentPending());
    const bool pending = av && edit_->manualAlignmentPending();
    if (pending) {
        const auto range = edit_->pendingManualAlignmentRange();
        const bool srcLeft = edit_->pendingManualAlignmentIsLeft();
        leftPreview_->setPendingAlignSourceRange(srcLeft ? range.first : 0, srcLeft ? range.second : 0);
        rightPreview_->setPendingAlignSourceRange(srcLeft ? 0 : range.first, srcLeft ? 0 : range.second);
        leftPreview_->setPendingAlignTargetMode(!srcLeft);
        rightPreview_->setPendingAlignTargetMode(srcLeft);
        if (manualAlignBanner_ && manualAlignBannerLabel_) {
            const QString rangeText = (range.first == range.second)
                ? i18n::tr("第 %1 行").arg(range.first)
                : i18n::tr("第 %1–%2 行").arg(range.first).arg(range.second);
            manualAlignBannerLabel_->setText(
                i18n::tr("手工对齐模式 (F6)：已锚定%1 %2 — 请单击%3目标行完成对齐（按 Esc 取消）")
                    .arg(srcLeft ? i18n::tr("左侧") : i18n::tr("右侧"),
                         rangeText,
                         srcLeft ? i18n::tr("右侧") : i18n::tr("左侧")));
            if (manualAlignClearBtn_) manualAlignClearBtn_->setVisible(edit_->manualAlignmentCount() > 0);
            manualAlignBanner_->setVisible(true);
        }
    } else {
        leftPreview_->setPendingAlignSourceRange(0, 0);
        rightPreview_->setPendingAlignSourceRange(0, 0);
        leftPreview_->setPendingAlignTargetMode(false);
        rightPreview_->setPendingAlignTargetMode(false);
        if (manualAlignBanner_) manualAlignBanner_->setVisible(false);
    }
}
void TextComparePage::buildAlignPreview()
{
    inlineRecompareTimer_->stop(); alignController_->cancelAsyncRecompare(); const QString keptStatus = statusLabel_->text(); comparedOptions_ = currentOptions();
    if (edit_->inlineEditing()) applyInlineCompareResult(textcompare::compareTextContents(alignController_->realText(false), alignController_->realText(true), comparedOptions_), true, false, false);
    else {
        QString lt = edit_->leftSnapshot().text, rt = edit_->rightSnapshot().text; textcompare::TextCompareOptions eff = comparedOptions_;
        if (eff.structuredFormat != textcompare::StructuredFormat::None) { structured_->preprocessPair(comparedLeftPath_, comparedRightPath_, eff.structuredFormat, &lt, &rt); eff.structuredFormat = textcompare::StructuredFormat::None; }
        if (const auto res = textcompare::compareTextContents(lt, rt, eff); res.ok) { differencesFound_ = res.progress.differencesFound; maxDifferencesReached_ = res.maxDifferencesReached; model_->setRows(res.differences); }
        previewDocumentsLoaded_ = loadPreviewDocuments(); if (previewDocumentsLoaded_) updateInlineOverview();
        gutter_->setRows(differences_, differenceBlockA_, differenceBlockB_);
        if (leftMinimap_) leftMinimap_->setDifferences(differences_, differenceBlockA_);
        if (rightMinimap_) rightMinimap_->setDifferences(differences_, differenceBlockB_);
        applyPreviewFilter(0); showDifferencePreview(differences_.isEmpty() ? -1 : 0);
    }
    if (!keptStatus.isEmpty()) statusLabel_->setText(keptStatus); edit_->markAlign(); syncAlign();
}
void TextComparePage::toggleStructuredTreeMode(bool enabled)
{
    if (!enabled && !structured_->beginExitTreeMode(this, structuredTreeToggle_, acts_.structuredTreeToggle, [this](bool rs) { return saveStructuredTreeSide(rs); }, [this]() { emit inlineDirtyChanged(hasUnsavedChanges()); })) return;
    bool shouldRecompare = false;
    if (!structured_->setTreeMode(enabled, structuredTreeToggle_, acts_.structuredTreeToggle, &shouldRecompare)) return;
    if (enabled) reloadStructuredTree(); else if (shouldRecompare && comparisonAvailable_ && !isComparisonRunning()) recompare();
}
bool TextComparePage::reloadStructuredTree()
{
    const QString lp = !comparedLeftPath_.isEmpty() ? comparedLeftPath_ : inputPath(false), rp = !comparedRightPath_.isEmpty() ? comparedRightPath_ : inputPath(true);
    QString lr, rr;
    if (edit_->inlineEditing()) { lr = alignController_->realText(false); rr = alignController_->realText(true); }
    else if (!edit_->leftSnapshot().text.isEmpty() && edit_->leftSnapshot().path == lp && edit_->rightSnapshot().path == rp) { lr = edit_->leftSnapshot().text; rr = edit_->rightSnapshot().text; }
    else if (!lp.isEmpty() && !rp.isEmpty()) { QString err; if (!textedit::loadTextDocument(lp, textsessioncodec::kMaximumPreviewBytes, &edit_->leftSnapshot(), &err, edit_->encodingOverride(false)) || !textedit::loadTextDocument(rp, textsessioncodec::kMaximumPreviewBytes, &edit_->rightSnapshot(), &err, edit_->encodingOverride(true))) { statusLabel_->setText(i18n::tr("无法加载结构化树视图：") + err); return false; } lr = edit_->leftSnapshot().text; rr = edit_->rightSnapshot().text; }
    QString st; const bool ok = structured_->reloadTree(this, lr, rr, static_cast<textcompare::StructuredFormat>(opts_.structuredFormat->currentData().toInt()), lp, rp, &st);
    if (ok && !st.isEmpty()) statusLabel_->setText(st); return ok;
}
bool TextComparePage::saveStructuredTreeSide(bool rightSide)
{
    if (rejectIfSideReadOnly(rightSide, i18n::tr("保存覆盖"))) return false;
    QString p = inputPath(rightSide), st; QString& cp = rightSide ? comparedRightPath_ : comparedLeftPath_;
    const bool ok = structured_->saveTreeSide(this, rightSide, rightSide ? &edit_->rightSnapshot() : &edit_->leftSnapshot(), &p, &cp, &st);
    if (ok) { setInputPath(rightSide, p); (rightSide ? rightPreview_ : leftPreview_)->document()->setModified(false); refreshEncodingLabels(); emit inlineDirtyChanged(hasUnsavedChanges()); emit documentSaved(); }
    if (!st.isEmpty()) statusLabel_->setText(st); return ok;
}
bool TextComparePage::exportNormalizedFiles(const QString& l, const QString& r, QString* e) const { return structured_->exportNormalizedFiles(l, r, e); }
void TextComparePage::promptExportNormalized() { QString st; structured_->promptExportNormalized(this, comparedLeftPath_, &st); if (!st.isEmpty()) statusLabel_->setText(st); }
bool TextComparePage::exportUnifiedPatchTo(const QString& pp, int ctx, QString* e) const { return edit_->exportUnifiedPatchTo(pp, inputPath(false), inputPath(true), ctx, e); }
bool TextComparePage::applyUnifiedPatchFromText(const QString& pt, bool tr, bool rev, QString* e)
{
    if (isComparisonRunning()) { if (e) *e = i18n::tr("当前正在比较中。"); return false; }
    if (isSideReadOnly(tr)) { if (e) *e = i18n::tr("目标侧已设为只读锁定，无法应用补丁。"); return false; }
    QString st; if (!edit_->applyUnifiedPatchFromText(pt, inputPath(tr), tr, rev, &st, e)) return false;
    statusLabel_->setText(st); if (canRecompare()) recompare(); return true;
}
void TextComparePage::exportReport() { if (!comparisonAvailable_) return; QString p; if (textsessioncodec::exportComparisonReport(this, comparedLeftPath_, comparedRightPath_, comparedOptions_, differencesFound_, maxDifferencesReached_, differences_, &p)) statusLabel_->setText(i18n::tr("文本比较报告已导出：") + p); }
bool TextComparePage::exportPdfReport(const QString& p, QString* e) const { if (!canPrint()) { if (e) *e = i18n::tr("当前没有可导出的文本比较结果。"); return false; } return textsessioncodec::exportPdfReport(p, comparedLeftPath_, comparedRightPath_, comparedOptions_, differencesFound_, maxDifferencesReached_, differences_, e); }
void TextComparePage::printPreview() { if (canPrint()) textsessioncodec::printPreviewReport(this, comparedLeftPath_, comparedRightPath_, comparedOptions_, differencesFound_, maxDifferencesReached_, differences_); }
void TextComparePage::promptExportPdf() { QString p; if (canPrint() && textsessioncodec::promptExportPdfReport(this, comparedLeftPath_, comparedRightPath_, comparedOptions_, differencesFound_, maxDifferencesReached_, differences_, &p)) statusLabel_->setText(i18n::tr("文本比较 PDF 已保存：") + p); }
void TextComparePage::openSelectedOffset(int row, int col) { Q_UNUSED(col); if (row < 0 || row >= differences_.size()) return; const auto& d = differences_.at(row); emit openOffsetsRequested(comparedLeftPath_, comparedRightPath_, d.lineA != 0 ? d.offsetA : d.offsetB, d.lineB != 0 ? d.offsetB : d.offsetA); }
void TextComparePage::refreshEncodingLabels()
{
    if (!edit_ || !visual_) return;
    const QString lp = pathText(leftEdit_).trimmed(), rp = pathText(rightEdit_).trimmed();
    leftMetadataLabel_->setText(textsessioncodec::fileMetadataText(lp, edit_->encodingOverride(false)));
    rightMetadataLabel_->setText(textsessioncodec::fileMetadataText(rp, edit_->encodingOverride(true)));
    encodingLabel_->setText(textsessioncodec::encodingCapsuleText(lp, rp, edit_->encodingOverride(false), edit_->encodingOverride(true)));
    visual_->setRulerFormats(textsessioncodec::rulerFormatText(lp, edit_->encodingOverride(false)),
                             textsessioncodec::rulerFormatText(rp, edit_->encodingOverride(true)));
    textcomparewidgets::refreshMetaBarChips(
        metaChips_, lp, rp,
        textlexer::languageName(visual_->syntaxLanguage(false)),
        textlexer::languageName(visual_->syntaxLanguage(true)),
        edit_->encodingOverride(false), edit_->encodingOverride(true));
}
void TextComparePage::setEncodingOverride(int mask, const QString& key)
{
    if (isComparisonRunning() || (hasUnsavedChanges() && !confirmDiscardInlineEdits(i18n::tr("切换文本编码")))) return;
    if (mask & 1) edit_->setEncodingOverride(false, key); if (mask & 2) edit_->setEncodingOverride(true, key);
    refreshEncodingLabels(); emit sessionStateChanged();
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) { if (edit_->inlineEditing()) leaveInline(); startCompare(); }
    else if (!inputPath(false).isEmpty()) previewSingleSide(false, inputPath(false));
    else if (!inputPath(true).isEmpty()) previewSingleSide(true, inputPath(true));
}
QString TextComparePage::pathText(const QComboBox* combo) const { return combo ? combo->currentText() : QString(); }
void TextComparePage::setPathText(QComboBox* combo, const QString& path) { textsessioncodec::setPathText(combo, path); if (combo == leftEdit_) updateWindowTitle(); }
void TextComparePage::updateWindowTitle() { QString fn = QFileInfo(pathText(leftEdit_).trimmed()).fileName(); setWindowTitle((fn.isEmpty() ? i18n::tr("未命名") : fn) + i18n::tr(" - 文本比较")); titleBar_->setTitle(windowTitle()); }
void TextComparePage::rememberCurrentPaths() { textsessioncodec::rememberPath(leftEdit_, pathText(leftEdit_), QStringLiteral("text/leftPathHistory")); textsessioncodec::rememberPath(rightEdit_, pathText(rightEdit_), QStringLiteral("text/rightPathHistory")); updateWindowTitle(); }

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
    if (state.options.maxDifferences == 0 || state.options.maxDifferences > 1000000) { if (error) *error = i18n::tr("文本会话的最大差异数超出有效范围。"); return false; }
    if (state.bookmarks.size() > 10) { if (error) *error = i18n::tr("文本会话书签数量超出上限。"); return false; }
    setInputPath(false, state.leftPath); setInputPath(true, state.rightPath);
    textcomparewidgets::applyOptionsToControls(opts_, minorDifferencesButton_, state.options);
    comparedOptions_ = state.options;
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
void TextComparePage::closeEvent(QCloseEvent* event) { if (!hasUnsavedChanges()) { requestCancel(); QWidget::closeEvent(event); return; } if (QMessageBox::question(this, i18n::tr("放弃未保存修改"), i18n::tr("文本主窗格仍有未保存修改，确定关闭吗？"), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) { requestCancel(); event->accept(); } else event->ignore(); }
void TextComparePage::changeEvent(QEvent* event) { QWidget::changeEvent(event); if (visual_ && event && (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)) { visual_->scheduleThemeRehighlight(); } }
void TextComparePage::showEvent(QShowEvent* event) { QWidget::showEvent(event); if (isWindow()) { titleBar_->updateMaximizeButton(); textsessioncodec::applyDwmCaption(this); } }
