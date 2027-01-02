#include "textpagemenucontroller.h"

#include "diffoverviewwidget.h"
#include "externalconverterdialog.h"
#include "i18n.h"
#include "sessionrulesdialog.h"
#include "textaligncontroller.h"
#include "textcomparewidgets.h"
#include "texteditcontroller.h"
#include "textfindbar.h"
#include "textpreviewedit.h"
#include "textsessioncodec.h"
#include "textvirtualcoordinator.h"
#include "textvisualhighlighter.h"
#include "toastwidget.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QTextBlock>
#include <QTextCursor>
#include <QToolButton>
#include <utility>

TextPageMenuController::ManualAlignBannerUi TextPageMenuController::buildManualAlignBanner(
    QWidget* parent, QAction* clearAct, const std::function<void()>& onCancel)
{
    ManualAlignBannerUi ui;
    ui.banner = new QFrame(parent);
    ui.banner->setObjectName(QStringLiteral("textManualAlignBanner"));
    ui.banner->setProperty("unifiedGroup", true);
    ui.banner->setFrameShape(QFrame::NoFrame);
    ui.banner->setVisible(false);
    auto* lay = new QHBoxLayout(ui.banner);
    lay->setContentsMargins(12, 5, 12, 5);
    lay->setSpacing(8);
    ui.label = new QLabel(ui.banner);
    ui.label->setObjectName(QStringLiteral("textManualAlignBannerLabel"));
    lay->addWidget(ui.label, 1);
    ui.clearBtn = new QPushButton(i18n::tr("清空全部对齐"), ui.banner);
    ui.clearBtn->setObjectName(QStringLiteral("textManualAlignClearButton"));
    ui.clearBtn->setProperty("compactAction", true);
    if (clearAct) {
        QObject::connect(ui.clearBtn, &QPushButton::clicked, clearAct, &QAction::trigger);
    }
    lay->addWidget(ui.clearBtn);
    ui.cancelBtn = new QPushButton(i18n::tr("取消 (Esc)"), ui.banner);
    ui.cancelBtn->setObjectName(QStringLiteral("textManualAlignCancelButton"));
    ui.cancelBtn->setProperty("compactAction", true);
    if (onCancel) {
        QObject::connect(ui.cancelBtn, &QPushButton::clicked, ui.banner, onCancel);
    }
    lay->addWidget(ui.cancelBtn);
    return ui;
}

void TextPageMenuController::syncManualAlignUi(
    QWidget* owner, bool available, TextEditController* edit,
    TextPreviewEdit* leftPreview, TextPreviewEdit* rightPreview,
    const TextCompareMenuActions& acts, const ManualAlignBannerUi& ui)
{
    if (!edit || !leftPreview || !rightPreview) return;
    acts.alignWith->setEnabled(available);
    acts.isolateLines->setEnabled(available);
    acts.undoManualAlign->setEnabled(available && edit->canUndoManualAlignment());
    acts.redoManualAlign->setEnabled(available && edit->canRedoManualAlignment());
    acts.clearManualAligns->setEnabled(available && edit->manualAlignmentCount() > 0);
    if (owner) owner->setProperty("textManualAlignmentPending", edit->manualAlignmentPending());
    const bool pending = available && edit->manualAlignmentPending();
    if (pending) {
        const auto range = edit->pendingManualAlignmentRange();
        const bool srcLeft = edit->pendingManualAlignmentIsLeft();
        leftPreview->setPendingAlignSourceRange(srcLeft ? range.first : 0, srcLeft ? range.second : 0);
        rightPreview->setPendingAlignSourceRange(srcLeft ? 0 : range.first, srcLeft ? 0 : range.second);
        leftPreview->setPendingAlignTargetMode(!srcLeft);
        rightPreview->setPendingAlignTargetMode(srcLeft);
        if (ui.banner && ui.label) {
            const QString rangeText = (range.first == range.second)
                ? i18n::tr("第 %1 行").arg(range.first)
                : i18n::tr("第 %1–%2 行").arg(range.first).arg(range.second);
            ui.label->setText(
                i18n::tr("手工对齐模式 (F6)：已锚定%1 %2 — 请单击%3目标行完成对齐（按 Esc 取消）")
                    .arg(srcLeft ? i18n::tr("左侧") : i18n::tr("右侧"),
                         rangeText,
                         srcLeft ? i18n::tr("右侧") : i18n::tr("左侧")));
            if (ui.clearBtn) ui.clearBtn->setVisible(edit->manualAlignmentCount() > 0);
            ui.banner->setVisible(true);
        }
    } else {
        leftPreview->setPendingAlignSourceRange(0, 0);
        rightPreview->setPendingAlignSourceRange(0, 0);
        leftPreview->setPendingAlignTargetMode(false);
        rightPreview->setPendingAlignTargetMode(false);
        if (ui.banner) ui.banner->setVisible(false);
    }
}

bool TextPageMenuController::openRulePresetsDialog(
    QWidget* owner, const QString& leftPath, const QString& rightPath,
    const textcomparewidgets::OptionControls& opts)
{
    QString regex = opts.ignoreRegex->text();
    bool ic = opts.ignoreComments->isChecked();
    bool istr = opts.ignoreStrings->isChecked();
    bool inum = opts.ignoreNumbers->isChecked();
    bool iident = opts.ignoreIdentifiers->isChecked();
    bool ipre = opts.ignorePreprocessor->isChecked();
    if (!textsessioncodec::openRulePresetsDialog(owner, leftPath, rightPath,
                                                 &regex, &ic, &istr, &inum, &iident, &ipre)) {
        return false;
    }
    opts.ignoreRegex->setText(regex);
    const QSignalBlocker b1(opts.ignoreComments), b2(opts.ignoreStrings),
                         b3(opts.ignoreNumbers), b4(opts.ignoreIdentifiers),
                         b5(opts.ignorePreprocessor);
    opts.ignoreComments->setChecked(ic);
    opts.ignoreStrings->setChecked(istr);
    opts.ignoreNumbers->setChecked(inum);
    opts.ignoreIdentifiers->setChecked(iident);
    opts.ignorePreprocessor->setChecked(ipre);
    return true;
}

bool TextPageMenuController::addUnimportantLiteralRule(
    QWidget* owner, bool isRunning, const textcomparewidgets::OptionControls& opts,
    QLabel* statusLabel, const QString& literal)
{
    if (isRunning || !opts.ignoreRegex) return false;
    if (literal.isEmpty() || literal.contains(QLatin1Char('\n')) || literal.contains(QLatin1Char('\r'))
        || literal.contains(QChar(0x2029))) {
        return false;
    }
    const QString escaped = QRegularExpression::escape(literal);
    QStringList rules;
    for (const QString& token : opts.ignoreRegex->text().split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString trimmed = token.trimmed();
        if (!trimmed.isEmpty()) rules.append(trimmed);
    }
    bool exists = false;
    for (const QString& r : std::as_const(rules)) {
        if (r == escaped) { exists = true; break; }
    }
    if (!exists) {
        rules.append(escaped);
        opts.ignoreRegex->setText(rules.join(QLatin1Char(';')));
    }
    const QString clipped = literal.size() > 28
        ? literal.left(28) + QString(QChar(0x2026))
        : literal;
    const QString msg = i18n::tr("已将“%1”标为不重要差异（可在规则中随时移除）").arg(clipped);
    if (statusLabel) statusLabel->setText(msg);
    if (owner) ToastWidget::showToast(owner, msg);
    return true;
}

void TextPageMenuController::populateEditorContextMenu(
    QWidget* owner, TextPreviewEdit* editor,
    TextPreviewEdit* leftPreview, TextPreviewEdit* rightPreview,
    QMenu* menu, int blk, bool canCopy,
    const QVector<int>& diffBlocks,
    const QVector<textcompare::TextDifference>& diffs,
    const TextCompareMenuActions& acts,
    QLabel* statusLabel, int previewFilter,
    const std::function<void(int)>& onApplyFilter,
    const std::function<void(int, bool)>& onCopySection,
    const std::function<void(bool)>& onShowFindBar,
    const std::function<void()>& onGoToLine,
    const std::function<void(const QString&)>& onAddUnimportant,
    const std::function<void()>& onCompareSelection)
{
    if (!editor) return;
    const bool isR = (editor == rightPreview);
    const QString sel = editor->textCursor().selectedText();
    const bool hasAnySelection = !sel.isEmpty();
    const bool validSel = hasAnySelection && !sel.contains(QChar(0x2029)) && sel.size() <= 200;
    textcomparewidgets::populateEditorContextMenu(
        owner, menu, isR, blk, canCopy, diffBlocks, diffs, acts.alignWith, acts.isolateLines,
        [onCopySection, isR](int i) { if (onCopySection) onCopySection(i, !isR); },
        [previewFilter, onApplyFilter, leftPreview, rightPreview, statusLabel](quint64 pl, bool tr) {
            if (previewFilter != 0 && onApplyFilter) onApplyFilter(0);
            TextPreviewEdit* d = tr ? rightPreview : leftPreview;
            if (const int tb = d ? d->blockForSourceLine(pl) : -1; tb >= 0) {
                d->setTextCursor(QTextCursor(d->document()->findBlockByNumber(tb)));
                d->centerCursor();
                if (statusLabel) statusLabel->setText(i18n::tr("已跳转到移动配对行：第 %1 行。").arg(pl));
            }
        },
        onShowFindBar,
        onGoToLine,
        validSel ? sel : QString(),
        validSel ? std::function<void()>([onAddUnimportant, sel]() { if (onAddUnimportant) onAddUnimportant(sel); }) : std::function<void()>{},
        hasAnySelection ? onCompareSelection : std::function<void()>{},
        acts.toggleLineBookmark, acts.nextBookmark, acts.prevBookmark);
}

TextCompareMenuBar::MenuActionCallbacks TextPageMenuController::buildMenuActionCallbacks(
    const MenuWiringContext& ctx)
{
    TextCompareMenuBar::MenuActionCallbacks mcb;
    mcb.saveFormat = ctx.saveFormat;
    mcb.exportNormalized = ctx.exportNormalized;
    mcb.mergeOutput = [ctx]() {
        const QString lp = ctx.inputPath(false), rp = ctx.inputPath(true);
        if (!lp.isEmpty() && !rp.isEmpty()) {
            if (ctx.openTextMerge) ctx.openTextMerge(lp, rp);
        } else {
            QMessageBox::information(ctx.owner, i18n::tr("两方合并输出"), i18n::tr("请先选择左侧和右侧文本文件。"));
        }
    };
    mcb.printPreview = ctx.printPreview;
    mcb.exportPdf = ctx.exportPdf;
    mcb.exportPatch = [ctx]() {
        if (ctx.isRunning()) return;
        QString l, r, err;
        if (!ctx.edit->currentTextPairForPatch(ctx.inputPath(false), ctx.inputPath(true), &l, &r, &err)) {
            QMessageBox::warning(ctx.owner, i18n::tr("导出补丁失败"), err);
            return;
        }
        textsessioncodec::openExportPatchDialog(ctx.owner, ctx.inputPath(false), ctx.inputPath(true), l, r);
    };
    mcb.applyPatch = [ctx]() {
        if (ctx.isRunning()) return;
        if (ctx.hasUnsavedChanges()) {
            QMessageBox::information(ctx.owner, i18n::tr("应用差异补丁"), i18n::tr("当前存在未保存的编辑内容，请先保存后再应用补丁。"));
            return;
        }
        const QString lp = ctx.isSideReadOnly(false) ? QString() : ctx.inputPath(false);
        const QString rp = ctx.isSideReadOnly(true) ? QString() : ctx.inputPath(true);
        if (lp.isEmpty() && rp.isEmpty()) {
            if (ctx.statusLabel) ctx.statusLabel->setText(i18n::tr("目标侧已设为只读锁定，无法应用补丁。"));
            return;
        }
        QString ap;
        if (textsessioncodec::openApplyPatchDialog(ctx.owner, lp, rp, &ap)) {
            if (ctx.statusLabel) ctx.statusLabel->setText(i18n::tr("补丁已安全写入：%1").arg(ap));
            if (ctx.canRecompare()) ctx.recompare();
        }
    };
    mcb.undoEdit = [ctx]() {
        if (ctx.virtualView && ctx.virtualView->isActive()) {
            const bool pref = ctx.virtualView->isLastFocusedRight();
            const bool target = ctx.virtualView->canUndo(pref) ? pref : !pref;
            QString st;
            if (ctx.virtualView->undoSide(target, &st) && !st.isEmpty() && ctx.statusLabel) {
                ctx.statusLabel->setText(st);
            }
            return;
        }
        if (ctx.edit->inlineEditing()) ctx.alignController->undo(ctx.edit->focusedPreview() == ctx.rightPreview);
    };
    mcb.redoEdit = [ctx]() {
        if (ctx.virtualView && ctx.virtualView->isActive()) {
            const bool pref = ctx.virtualView->isLastFocusedRight();
            const bool target = ctx.virtualView->canRedo(pref) ? pref : !pref;
            QString st;
            if (ctx.virtualView->redoSide(target, &st) && !st.isEmpty() && ctx.statusLabel) {
                ctx.statusLabel->setText(st);
            }
            return;
        }
        if (ctx.edit->inlineEditing()) ctx.alignController->redo(ctx.edit->focusedPreview() == ctx.rightPreview);
    };
    mcb.queryEditMenu = [ctx](bool* u, bool* r, bool* c) {
        if (ctx.virtualView && ctx.virtualView->isActive()) {
            *u = ctx.virtualView->canUndo(false) || ctx.virtualView->canUndo(true);
            *r = ctx.virtualView->canRedo(false) || ctx.virtualView->canRedo(true);
            *c = false;
            return;
        }
        const bool isR = ctx.edit->focusedPreview() == ctx.rightPreview;
        *u = ctx.edit->inlineEditing() && ctx.alignController->canUndo(isR);
        *r = ctx.edit->inlineEditing() && ctx.alignController->canRedo(isR);
        *c = !ctx.isRunning() && ctx.previewDocumentsLoaded && *ctx.previewDocumentsLoaded;
    };
    mcb.copySelection = ctx.copySelection;
    mcb.findReplace = [ctx]() { ctx.edit->showFindBar(true); };
    mcb.pasteClipboard = ctx.pasteClipboard;
    mcb.compareClipboard = ctx.compareClipboard;
    mcb.compareSelection = ctx.compareSelection;
    mcb.canCompareSelection = ctx.canCompareSelection;
    mcb.rulePresets = ctx.openRulePresets;
    mcb.stepInlineDiff = ctx.stepInlineDiff;
    mcb.toggleBookmark = ctx.toggleBookmark;
    mcb.toggleQuickBookmark = ctx.toggleQuickBookmark;
    mcb.goToBookmark = ctx.goToBookmark;
    mcb.clearBookmarks = ctx.clearBookmarks;
    mcb.stepBookmark = ctx.stepBookmark;
    mcb.applyFilter = ctx.applyFilter;
    mcb.toggleTree = ctx.toggleTree;
    mcb.externalConverter = [ctx]() {
        if (!ctx.isRunning()) {
            ExternalConverterDialog d(ctx.owner);
            if (d.exec() == QDialog::Accepted && ctx.canRecompare()) ctx.recompare();
        }
    };
    return mcb;
}

void TextPageMenuController::wireOptionsAndRules(const OptionsWiringContext& ctx)
{
    QObject::connect(ctx.advancedButton, &QToolButton::toggled, ctx.owner, [ctx](bool vis) {
        if (!ctx.rulesDialog) return;
        if (vis) ctx.rulesDialog->openRules();
        else if (ctx.rulesDialog->isVisible()) ctx.rulesDialog->reject();
    });
    if (ctx.rulesDialog) {
        QObject::connect(ctx.rulesDialog, &QDialog::finished, ctx.owner, [ctx](int) {
            if (ctx.advancedButton && ctx.advancedButton->isChecked()) {
                QSignalBlocker b(ctx.advancedButton);
                ctx.advancedButton->setChecked(false);
            }
        });
        ctx.rulesDialog->setApplyHandler([ctx]() {
            if (ctx.opts.alignMode) {
                const auto m = static_cast<textcompare::AlignMode>(ctx.opts.alignMode->currentData().toInt());
                if (ctx.opts.closeness) ctx.opts.closeness->setEnabled(!ctx.isRunning() && m == textcompare::AlignMode::Standard);
                if (ctx.opts.detectMoved) ctx.opts.detectMoved->setEnabled(!ctx.isRunning() && m != textcompare::AlignMode::Unsorted);
            }
            ctx.emitSessionStateChanged();
            if (!ctx.isRunning() && ctx.isTreeActive && ctx.isTreeActive() && ctx.reloadStructuredTree) {
                ctx.reloadStructuredTree();
            }
            ctx.recompareIfReady();
        });
    }
    for (QComboBox* c : {ctx.leftEdit, ctx.rightEdit}) {
        const QString key = (c == ctx.leftEdit) ? QStringLiteral("text/leftPathHistory") : QStringLiteral("text/rightPathHistory");
        const auto commit = [ctx, c, key]() {
            textsessioncodec::rememberPath(c, c ? c->currentText() : QString(), key);
            if (ctx.onPathCommitted) ctx.onPathCommitted();
        };
        QObject::connect(c->lineEdit(), &QLineEdit::editingFinished, ctx.owner, commit);
        QObject::connect(c, &QComboBox::activated, ctx.owner, [commit](int) { commit(); });
        QObject::connect(c, &QComboBox::currentTextChanged, ctx.owner, [ctx](const QString&) {
            if (ctx.onPathEdited) ctx.onPathEdited();
        });
    }
    for (QCheckBox* ck : {ctx.opts.ignoreWhitespace, ctx.opts.ignoreCase, ctx.opts.ignoreLeadWs,
                          ctx.opts.ignoreInnerWs, ctx.opts.ignoreTrailWs, ctx.opts.compareEol,
                          ctx.opts.ignoreComments, ctx.opts.ignoreStrings, ctx.opts.ignoreNumbers,
                          ctx.opts.ignoreIdentifiers, ctx.opts.ignorePreprocessor, ctx.opts.orphansImportant,
                          ctx.opts.detectMoved, ctx.opts.closeness, ctx.opts.neverAlign}) {
        QObject::connect(ck, &QCheckBox::toggled, ctx.owner, [ctx](bool) {
            if (ctx.rulesDialog && ctx.rulesDialog->isEditing()) return;
            ctx.emitSessionStateChanged();
            ctx.recompareIfReady();
        });
    }
    QObject::connect(ctx.opts.structuredFormat, QOverload<int>::of(&QComboBox::currentIndexChanged), ctx.owner, [ctx](int) {
        if (ctx.rulesDialog && ctx.rulesDialog->isEditing()) return;
        ctx.emitSessionStateChanged();
        if (!ctx.isRunning()) {
            if (ctx.isTreeActive && ctx.isTreeActive() && ctx.reloadStructuredTree) ctx.reloadStructuredTree();
            ctx.recompareIfReady();
        }
    });
    QObject::connect(ctx.opts.alignMode, QOverload<int>::of(&QComboBox::currentIndexChanged), ctx.owner, [ctx](int) {
        const auto m = static_cast<textcompare::AlignMode>(ctx.opts.alignMode->currentData().toInt());
        ctx.opts.closeness->setEnabled(!ctx.isRunning() && m == textcompare::AlignMode::Standard);
        ctx.opts.detectMoved->setEnabled(!ctx.isRunning() && m != textcompare::AlignMode::Unsorted);
        if (ctx.rulesDialog && ctx.rulesDialog->isEditing()) return;
        ctx.emitSessionStateChanged();
        ctx.recompareIfReady();
    });
    QObject::connect(ctx.opts.ignoreRegex, &QLineEdit::editingFinished, ctx.owner, [ctx]() {
        if (ctx.rulesDialog && ctx.rulesDialog->isEditing()) return;
        ctx.emitSessionStateChanged();
        ctx.recompareIfReady();
    });
    QObject::connect(ctx.opts.replacementRules, &QLineEdit::editingFinished, ctx.owner, [ctx]() {
        if (ctx.rulesDialog && ctx.rulesDialog->isEditing()) return;
        ctx.emitSessionStateChanged();
        ctx.recompareIfReady();
    });
    QObject::connect(ctx.minorDifferencesButton, &QToolButton::toggled, ctx.owner, [ctx](bool) {
        ctx.emitSessionStateChanged();
        ctx.recompareIfReady();
    });
}

void TextPageMenuController::wireFindBar(
    QWidget* owner,
    TextFindBar* findBar,
    TextEditController* edit,
    TextVirtualCoordinator* virtualView,
    const std::function<void()>& openEditor,
    const std::function<void()>& onInlineChanged)
{
    QObject::connect(findBar, &TextFindBar::findRequested, owner, [findBar, edit, virtualView](bool back) {
        if (virtualView && virtualView->isActive()) virtualView->runStreamingFind(findBar, back);
        else edit->runFind(back);
    });
    QObject::connect(findBar, &TextFindBar::replaceRequested, owner, [findBar, edit, virtualView, openEditor, onInlineChanged](bool all) {
        if (virtualView && virtualView->isActive()) {
            findBar->setStatusText(i18n::tr("大文件分页视图支持逐块左↔右采纳与保存，暂不支持全文就地替换。"));
            return;
        }
        bool needOpen = false;
        int n = edit->runReplace(all, &needOpen);
        if (needOpen && openEditor) {
            openEditor();
            if (edit->inlineEditing()) n = edit->runReplace(all, &needOpen);
        }
        if (n > 0 && onInlineChanged) onInlineChanged();
    });
    QObject::connect(findBar, &TextFindBar::criteriaChanged, owner, [findBar, edit, virtualView]() {
        if (virtualView && virtualView->isActive()) {
            if (findBar->needle().isEmpty()) findBar->clearStatus();
            else findBar->setStatusText(i18n::tr("按回车执行查找"));
        } else {
            edit->updateFindMatchSummary();
        }
    });
    QObject::connect(findBar, &TextFindBar::closed, owner, [edit, virtualView]() {
        if (virtualView && virtualView->isActive()) virtualView->focusActivePane();
        else edit->focusedPreview()->setFocus();
    });
}

void TextPageMenuController::wireVirtualView(const VirtualViewWiringContext& ctx)
{
    if (!ctx.virtualView || !ctx.owner) return;
    QObject::connect(ctx.virtualView, &TextVirtualCoordinator::statusMessage, ctx.statusLabel, &QLabel::setText);
    QObject::connect(ctx.virtualView, &TextVirtualCoordinator::cursorPositionChanged, ctx.owner, [v = ctx.visual](bool r, quint64 ln, int col) {
        if (v) v->setRulerCursor(r, ln, col);
    });
    QObject::connect(ctx.virtualView, &TextVirtualCoordinator::overviewViewportChanged, ctx.overview, &DiffOverviewWidget::setViewport);
    QObject::connect(ctx.virtualView, &TextVirtualCoordinator::differenceSelected, ctx.owner, [cb = ctx.onSelectDifference](int r) {
        if (cb) cb(r);
    });
    QObject::connect(ctx.virtualView, &TextVirtualCoordinator::findRequested, ctx.owner, [e = ctx.edit]() {
        if (e) e->showFindBar(false);
    });
    QObject::connect(ctx.virtualView, &TextVirtualCoordinator::goToLineRequested, ctx.owner, [owner = ctx.owner, vv = ctx.virtualView, stLbl = ctx.statusLabel]() {
        QString st;
        vv->goToLinePrompt(owner, &st);
        if (!st.isEmpty() && stLbl) stLbl->setText(st);
    });
    QObject::connect(ctx.virtualView, &TextVirtualCoordinator::openBinaryOffsetsRequested, ctx.owner, [cb = ctx.onOpenOffsets](quint64 lo, quint64 ro) {
        if (cb) cb(lo, ro);
    });
    QObject::connect(ctx.virtualView, &TextVirtualCoordinator::dirtyChanged, ctx.owner, [cb = ctx.onDirtyChanged](bool) {
        if (cb) cb();
    });
    QObject::connect(ctx.virtualView, &TextVirtualCoordinator::indexReadyChanged, ctx.owner, [cb = ctx.onIndexReadyChanged](bool) {
        if (cb) cb();
    });
    QObject::connect(ctx.virtualView, &TextVirtualCoordinator::adoptDifferenceRequested, ctx.owner, [cb = ctx.onAdoptDiff](bool l2r) {
        if (cb) cb(l2r);
    });
    QObject::connect(ctx.virtualView, &TextVirtualCoordinator::saveSideRequested, ctx.owner, [cb = ctx.onSaveSide](bool r) {
        if (cb) cb(r);
    });
    QObject::connect(ctx.virtualView, &TextVirtualCoordinator::sideSaved, ctx.owner, [cb = ctx.onSideSaved](bool) {
        if (cb) cb();
    });
    QObject::connect(ctx.virtualView, &TextVirtualCoordinator::saveFailed, ctx.owner, [cb = ctx.onSaveFailed](bool, const QString& err) {
        if (cb) cb(err);
    });
}
