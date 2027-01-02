#include "textbookmarklockcontroller.h"

#include "i18n.h"
#include "textbookmarkpopover.h"
#include "textcomparemenubar.h"
#include "texteditcontroller.h"
#include "textpreviewedit.h"

#include <QAction>
#include <QLabel>
#include <QTextBlock>
#include <QTextCursor>
#include <QToolButton>
#include <utility>

void TextBookmarkLockController::setTextBookmarks(const Context& ctx, const QVector<QPair<int, quint64>>& bms)
{
    if (!ctx.edit) return;
    if (ctx.edit->setTextBookmarks(bms)) {
        syncBookmarks(ctx);
        if (ctx.onBookmarksChanged) ctx.onBookmarksChanged();
    }
}

bool TextBookmarkLockController::toggleQuickBookmarkAtLine(const Context& ctx, quint64 line1Based)
{
    if (!ctx.edit || (ctx.isRunning && ctx.isRunning())) return false;
    QString st;
    const bool loaded = ctx.previewDocumentsLoaded && *ctx.previewDocumentsLoaded;
    const bool ok = ctx.edit->toggleQuickBookmark(loaded, &st, line1Based);
    if (ok) {
        syncBookmarks(ctx);
        if (ctx.onBookmarksChanged) ctx.onBookmarksChanged();
    }
    if (!st.isEmpty() && ctx.statusLabel) ctx.statusLabel->setText(st);
    return ok;
}

void TextBookmarkLockController::stepBookmark(const Context& ctx, int delta)
{
    if (!ctx.edit) return;
    const bool loaded = ctx.previewDocumentsLoaded && *ctx.previewDocumentsLoaded;
    const int n = ctx.edit->stepBookmarkNumber(delta, loaded);
    if (n >= 0 && !(ctx.isRunning && ctx.isRunning())) {
        goToBookmark(ctx, n);
    } else if (ctx.statusLabel) {
        ctx.statusLabel->setText(i18n::tr("当前没有已设置的文本书签。"));
    }
}

void TextBookmarkLockController::goToBookmark(const Context& ctx, int number)
{
    if (!ctx.edit || !ctx.leftPreview || !ctx.rightPreview) return;
    if (!ctx.edit->bookmarkMap().contains(number)) {
        if (ctx.statusLabel) ctx.statusLabel->setText(i18n::tr("文本书签 %1 不存在。").arg(number));
        return;
    }
    if (ctx.previewFilter && *ctx.previewFilter != 0 && ctx.applyPreviewFilter) {
        ctx.applyPreviewFilter(0);
    }
    const quint64 line = ctx.edit->bookmarkMap().value(number);
    TextPreviewEdit* pri = ctx.edit->focusedPreview();
    TextPreviewEdit* peer = (pri == ctx.leftPreview) ? ctx.rightPreview : ctx.leftPreview;
    int tb = pri->blockForSourceLine(line);
    if (tb < 0) tb = peer->blockForSourceLine(line);
    if (tb < 0) {
        if (ctx.statusLabel) {
            ctx.statusLabel->setText(i18n::tr("文本书签 %1 的第 %2 行已超出当前文本范围。").arg(number).arg(line));
        }
        return;
    }
    for (TextPreviewEdit* p : {pri, peer}) {
        p->setTextCursor(QTextCursor(p->document()->findBlockByNumber(qBound(0, tb, qMax(0, p->document()->blockCount() - 1)))));
        p->centerCursor();
    }
    if (ctx.statusLabel) {
        ctx.statusLabel->setText(i18n::tr("文本书签 %1：第 %2 行。").arg(number).arg(line));
    }
    syncBookmarks(ctx);
}

void TextBookmarkLockController::clearTextBookmarks(const Context& ctx, bool showStatus)
{
    if (!ctx.edit) return;
    if (ctx.edit->clearBookmarks()) {
        syncBookmarks(ctx);
        if (showStatus && ctx.statusLabel) ctx.statusLabel->setText(i18n::tr("已清空全部文本书签。"));
        if (ctx.onBookmarksChanged) ctx.onBookmarksChanged();
    }
}

void TextBookmarkLockController::syncBookmarks(const Context& ctx)
{
    if (!ctx.edit || !ctx.acts) return;
    const bool idle = !(ctx.isRunning && ctx.isRunning());
    const bool loaded = ctx.previewDocumentsLoaded && *ctx.previewDocumentsLoaded;
    const bool canT = idle && ctx.edit->currentBookmarkLine(loaded) != 0;
    if (ctx.acts->toggleLineBookmark) ctx.acts->toggleLineBookmark->setEnabled(canT);
    for (QAction* a : std::as_const(ctx.acts->toggleBookmarks)) a->setEnabled(canT);
    for (int i = 0; i < ctx.acts->goToBookmarks.size(); ++i) {
        ctx.acts->goToBookmarks.at(i)->setEnabled(idle && ctx.edit->bookmarkMap().contains(i));
    }
    const int bmCount = ctx.edit->bookmarkMap().size();
    const bool any = idle && bmCount > 0;
    if (ctx.acts->clearBookmarks) ctx.acts->clearBookmarks->setEnabled(any);
    if (ctx.acts->nextBookmark) ctx.acts->nextBookmark->setEnabled(any);
    if (ctx.acts->prevBookmark) ctx.acts->prevBookmark->setEnabled(any);
    if (ctx.bookmarksButton) {
        ctx.bookmarksButton->setText(bmCount > 0 ? i18n::tr("书签 (%1)").arg(bmCount) : i18n::tr("书签"));
        ctx.bookmarksButton->setEnabled(idle && loaded);
    }
}

void TextBookmarkLockController::showBookmarkListPopover(const Context& ctx)
{
    if (!ctx.edit || (ctx.isRunning && ctx.isRunning())) return;
    const bool loaded = ctx.previewDocumentsLoaded && *ctx.previewDocumentsLoaded;
    TextBookmarkPopover::showForPage(
        ctx.owner, ctx.bookmarksButton, ctx.edit->bookmarkMap(), ctx.leftPreview, ctx.rightPreview,
        ctx.edit->currentBookmarkLine(loaded) != 0,
        [ctx](int num) { goToBookmark(ctx, num); },
        [ctx]() { toggleQuickBookmarkAtLine(ctx, 0); showBookmarkListPopover(ctx); },
        [ctx](int num) {
            QVector<QPair<int, quint64>> kept;
            for (auto it = ctx.edit->bookmarkMap().cbegin(); it != ctx.edit->bookmarkMap().cend(); ++it) {
                if (it.key() != num) kept.append({it.key(), it.value()});
            }
            setTextBookmarks(ctx, kept);
            showBookmarkListPopover(ctx);
        },
        [ctx]() { clearTextBookmarks(ctx, true); });
}

void TextBookmarkLockController::setSideReadOnly(const Context& ctx, bool rightSide, bool readOnly)
{
    QToolButton* btn = rightSide ? ctx.rightReadOnlyButton : ctx.leftReadOnlyButton;
    if (btn && btn->isChecked() != readOnly) btn->setChecked(readOnly);
    else applyReadOnlyLockStates(ctx);
}

bool TextBookmarkLockController::isSideReadOnly(const Context& ctx, bool rightSide)
{
    QToolButton* btn = rightSide ? ctx.rightReadOnlyButton : ctx.leftReadOnlyButton;
    return btn && btn->isChecked();
}

bool TextBookmarkLockController::rejectIfSideReadOnly(const Context& ctx, bool rightSide, const QString& action)
{
    if (!isSideReadOnly(ctx, rightSide)) return false;
    if (ctx.statusLabel) {
        ctx.statusLabel->setText(i18n::tr("%1已设为只读锁定，无法%2。请先解除只读锁。")
                                     .arg(rightSide ? i18n::tr("右侧文本") : i18n::tr("左侧文本"), action));
    }
    return true;
}

void TextBookmarkLockController::applyReadOnlyLockStates(const Context& ctx)
{
    const bool inlineOn = ctx.edit && ctx.edit->inlineEditing();
    if (ctx.leftPreview) ctx.leftPreview->setReadOnly(!inlineOn || isSideReadOnly(ctx, false));
    if (ctx.rightPreview) ctx.rightPreview->setReadOnly(!inlineOn || isSideReadOnly(ctx, true));
    if (ctx.onUpdateCopyActions) ctx.onUpdateCopyActions();
    if (ctx.onSetInlineDirty) ctx.onSetInlineDirty();
}
