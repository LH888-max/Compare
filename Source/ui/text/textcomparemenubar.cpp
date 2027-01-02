#include "textcomparemenubar.h"
#include "textcomparewidgets.h"
#include "textpreviewedit.h"

#include "apptheme.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAbstractButton>
#include <QAction>
#include <QKeySequence>
#include <QMenu>
#include <QPlainTextEdit>
#include <QShortcut>
#include <QTextOption>
#include <QToolButton>

TextCompareMenuBar::TextCompareMenuBar(QWidget* parent,
                                       bool embeddedMode,
                                       const workflowux::AppMenus& appMenus,
                                       const TextCompareMenuButtons& b)
    : QMenuBar(parent)
{
    Q_UNUSED(embeddedMode);
    setObjectName(QStringLiteral("sessionMenuBar"));
    a_.copyToRight = new QAction(parent); a_.copyToLeft = new QAction(parent);
    a_.prevDiff = new QAction(parent); a_.nextDiff = new QAction(parent);
    a_.hexDetails = new QAction(parent); a_.alignDetails = new QAction(parent);
    a_.clearBookmarks = new QAction(i18n::tr("清空全部文本书签"), parent);
    a_.alignWith = new QAction(i18n::tr("与另一侧对齐..."), parent);
    a_.isolateLines = new QAction(i18n::tr("隔离选中行"), parent);
    a_.undoManualAlign = new QAction(i18n::tr("撤销手工对齐"), parent);
    a_.redoManualAlign = new QAction(i18n::tr("重做手工对齐"), parent);
    a_.clearManualAligns = new QAction(i18n::tr("清空全部手工对齐"), parent);
    textcomparewidgets::configureCoreActions(
        parent, a_.copyToRight, a_.copyToLeft, a_.prevDiff, a_.nextDiff,
        a_.hexDetails, a_.alignDetails, a_.clearBookmarks,
        a_.alignWith, a_.isolateLines, a_.undoManualAlign,
        a_.redoManualAlign, a_.clearManualAligns);

    QMenu* sessionMenu = addMenu(i18n::tr("会话(&S)"));
    if (!appMenus.session.isEmpty()) {
        sessionMenu->addActions(appMenus.session);
        sessionMenu->addSeparator();
    }
    a_.recompare = new QAction(apptheme::icon(apptheme::IconId::Reload), i18n::tr("重新比较"), this);
    a_.recompare->setObjectName(QStringLiteral("textStartButtonMenuAction"));
    a_.cancel = new QAction(apptheme::icon(apptheme::IconId::Cancel), i18n::tr("取消"), this);
    a_.cancel->setObjectName(QStringLiteral("textCancelButtonMenuAction"));
    a_.swap = new QAction(apptheme::icon(apptheme::IconId::Swap), i18n::tr("交换"), this);
    a_.swap->setObjectName(QStringLiteral("textSwapAction"));
    sessionMenu->addAction(a_.recompare);
    sessionMenu->addAction(a_.cancel);
    sessionMenu->addAction(a_.swap);
    if (b.sessions) {
        b.sessions->setMenu(sessionMenu);
        b.sessions->setPopupMode(QToolButton::InstantPopup);
    }

    fileMenu_ = addMenu(i18n::tr("文件(&F)"));
    textcomparewidgets::addButtonAction(fileMenu_, i18n::tr("选择左侧文件..."), b.leftBrowse);
    textcomparewidgets::addButtonAction(fileMenu_, i18n::tr("选择右侧文件..."), b.rightBrowse);
    textcomparewidgets::addButtonAction(fileMenu_, i18n::tr("保存左侧文本"), b.leftSave);
    textcomparewidgets::addButtonAction(fileMenu_, i18n::tr("保存右侧文本"), b.rightSave);
    a_.saveLeftFormat = fileMenu_->addAction(i18n::tr("另存左侧（转换编码/换行）..."));
    a_.saveLeftFormat->setObjectName(QStringLiteral("textSaveLeftFormatAction"));
    a_.saveRightFormat = fileMenu_->addAction(i18n::tr("另存右侧（转换编码/换行）..."));
    a_.saveRightFormat->setObjectName(QStringLiteral("textSaveRightFormatAction"));
    textcomparewidgets::addButtonAction(fileMenu_, i18n::tr("导出报告..."), b.exportBtn);
    a_.exportNormalized = fileMenu_->addAction(i18n::tr("导出整理后文件..."));
    a_.exportNormalized->setObjectName(QStringLiteral("textExportNormalizedAction"));
    a_.exportNormalized->setEnabled(false);
    a_.mergeOutput = fileMenu_->addAction(i18n::tr("两方合并输出到新文件..."));
    a_.mergeOutput->setObjectName(QStringLiteral("textMergeOutputAction"));
    fileMenu_->addSeparator();
    a_.printPreview = fileMenu_->addAction(i18n::tr("打印预览..."));
    a_.printPreview->setObjectName(QStringLiteral("textPrintPreviewAction"));
    a_.printPreview->setEnabled(false);
    a_.exportPdf = fileMenu_->addAction(i18n::tr("导出 PDF..."));
    a_.exportPdf->setObjectName(QStringLiteral("textExportPdfAction"));
    a_.exportPdf->setEnabled(false);
    fileMenu_->addSeparator();
    a_.exportPatch = fileMenu_->addAction(i18n::tr("导出差异补丁 (.patch)..."));
    a_.exportPatch->setObjectName(QStringLiteral("textExportPatchAction"));
    a_.applyPatch = fileMenu_->addAction(i18n::tr("应用差异补丁 (.patch)..."));
    a_.applyPatch->setObjectName(QStringLiteral("textApplyPatchAction"));

    editMenu_ = addMenu(i18n::tr("编辑(&E)"));
    QMenu* editMenu = editMenu_;
    textcomparewidgets::addButtonAction(editMenu, i18n::tr("主窗格编辑"), b.editBtn);
    a_.undoEdit = editMenu->addAction(i18n::tr("撤销编辑 (Ctrl+Z)"));
    a_.undoEdit->setObjectName(QStringLiteral("textUndoEditAction"));
    a_.redoEdit = editMenu->addAction(i18n::tr("重做编辑 (Ctrl+Y)"));
    a_.redoEdit->setObjectName(QStringLiteral("textRedoEditAction"));
    editMenu->addSeparator();
    editMenu->addAction(a_.copyToRight);
    editMenu->addAction(a_.copyToLeft);
    a_.copySelectionToRight = editMenu->addAction(i18n::tr("复制当前行/选区到右侧"));
    a_.copySelectionToRight->setObjectName(QStringLiteral("textCopySelectionToRightAction"));
    a_.copySelectionToLeft = editMenu->addAction(i18n::tr("复制当前行/选区到左侧"));
    a_.copySelectionToLeft->setObjectName(QStringLiteral("textCopySelectionToLeftAction"));
    a_.findReplace = editMenu->addAction(i18n::tr("查找与替换 (Ctrl+H)..."));
    a_.findReplace->setObjectName(QStringLiteral("textFindReplaceAction"));
    editMenu->addSeparator();
    a_.pasteLeft = editMenu->addAction(apptheme::icon(apptheme::IconId::Clipboard), i18n::tr("粘贴剪贴板到左侧"));
    a_.pasteLeft->setObjectName(QStringLiteral("textPasteLeftAction"));
    a_.pasteLeft->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+L")));
    a_.pasteLeft->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    a_.pasteRight = editMenu->addAction(apptheme::icon(apptheme::IconId::Clipboard), i18n::tr("粘贴剪贴板到右侧"));
    a_.pasteRight->setObjectName(QStringLiteral("textPasteRightAction"));
    a_.pasteRight->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+R")));
    a_.pasteRight->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    a_.compareClip = editMenu->addAction(apptheme::icon(apptheme::IconId::Clipboard), i18n::tr("与剪贴板比较"));
    a_.compareClip->setObjectName(QStringLiteral("textCompareClipboardAction"));
    a_.compareClip->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+V")));
    a_.compareClip->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    a_.compareSelection = editMenu->addAction(apptheme::icon(apptheme::IconId::TextCompare), i18n::tr("比较选中片段（草稿对比）"));
    a_.compareSelection->setObjectName(QStringLiteral("textCompareSelectionAction"));
    a_.compareSelection->setEnabled(false);
    editMenu->addSeparator();
    editMenu->addAction(a_.alignWith);
    editMenu->addAction(a_.isolateLines);
    editMenu->addSeparator();
    editMenu->addAction(a_.undoManualAlign);
    editMenu->addAction(a_.redoManualAlign);
    editMenu->addAction(a_.clearManualAligns);
    editMenu->addSeparator();
    a_.rulePresets = editMenu->addAction(i18n::tr("不重要文本规则预设..."));
    a_.rulePresets->setObjectName(QStringLiteral("textRulePresetsAction"));

    QMenu* searchMenu = addMenu(i18n::tr("搜索(&R)"));
    searchMenu->addAction(a_.nextDiff);
    searchMenu->addAction(a_.prevDiff);
    a_.prevInlineDiff = searchMenu->addAction(i18n::tr("上一行内字符差异"));
    a_.prevInlineDiff->setObjectName(QStringLiteral("textPrevInlineDiffAction"));
    a_.prevInlineDiff->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+Left")));
    a_.prevInlineDiff->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    a_.prevInlineDiff->setEnabled(false);
    a_.nextInlineDiff = searchMenu->addAction(i18n::tr("下一行内字符差异"));
    a_.nextInlineDiff->setObjectName(QStringLiteral("textNextInlineDiffAction"));
    a_.nextInlineDiff->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+Right")));
    a_.nextInlineDiff->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    a_.nextInlineDiff->setEnabled(false);
    a_.prevSection = searchMenu->addAction(i18n::tr("上一差异区段"));
    a_.prevSection->setObjectName(b.prevDiffBtn->objectName() + QStringLiteral("MenuAction"));
    a_.nextSection = searchMenu->addAction(i18n::tr("下一差异区段"));
    a_.nextSection->setObjectName(b.nextDiffBtn->objectName() + QStringLiteral("MenuAction"));
    a_.toggleLineBookmark = searchMenu->addAction(i18n::tr("切换当前行书签"));
    a_.toggleLineBookmark->setObjectName(QStringLiteral("textToggleLineBookmarkAction"));
    a_.toggleLineBookmark->setShortcut(QKeySequence(QStringLiteral("Ctrl+F2")));
    a_.toggleLineBookmark->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    a_.toggleLineBookmark->setEnabled(false);
    if (parent) parent->addAction(a_.toggleLineBookmark);
    QMenu* tBm = searchMenu->addMenu(i18n::tr("切换编号书签"));
    QMenu* gBm = searchMenu->addMenu(i18n::tr("转到编号书签"));
    for (int n = 0; n <= 9; ++n) {
        QAction* ta = tBm->addAction(i18n::tr("书签 %1").arg(n));
        ta->setObjectName(QStringLiteral("textToggleBookmark%1Action").arg(n));
        ta->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+%1").arg(n)));
        ta->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        a_.toggleBookmarks.append(ta);
        QAction* ga = gBm->addAction(i18n::tr("书签 %1").arg(n));
        ga->setObjectName(QStringLiteral("textGoToBookmark%1Action").arg(n));
        ga->setShortcut(QKeySequence(QStringLiteral("Ctrl+%1").arg(n)));
        ga->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        a_.goToBookmarks.append(ga);
    }
    searchMenu->addAction(a_.clearBookmarks);
    a_.nextBookmark = searchMenu->addAction(i18n::tr("下一个书签"));
    a_.nextBookmark->setObjectName(QStringLiteral("textNextBookmarkAction"));
    a_.nextBookmark->setShortcut(QKeySequence(QStringLiteral("F2")));
    a_.nextBookmark->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    a_.nextBookmark->setEnabled(false);
    if (parent) parent->addAction(a_.nextBookmark);
    a_.prevBookmark = searchMenu->addAction(i18n::tr("上一个书签"));
    a_.prevBookmark->setObjectName(QStringLiteral("textPrevBookmarkAction"));
    a_.prevBookmark->setShortcut(QKeySequence(QStringLiteral("Shift+F2")));
    a_.prevBookmark->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    a_.prevBookmark->setEnabled(false);
    if (parent) parent->addAction(a_.prevBookmark);

    QMenu* viewMenu = addMenu(i18n::tr("视图(&V)"));
    viewMenu->setObjectName(QStringLiteral("viewMenu"));
    for (int i = 0; i < 4; ++i) {
        QToolButton* btn = b.filterBtns[i];
        QAction* act = viewMenu->addAction(btn->text());
        a_.filter[i] = act;
        act->setObjectName(btn->objectName() + QStringLiteral("MenuAction"));
        act->setCheckable(true);
        act->setChecked(i == 0);
        connect(act, &QAction::changed, btn, [act, btn]() {
            btn->setEnabled(act->isEnabled());
            btn->setChecked(act->isChecked());
        });
        connect(btn, &QToolButton::clicked, act, &QAction::trigger);
    }
    textcomparewidgets::addButtonAction(viewMenu, i18n::tr("差异列表"), b.diffListBtn);
    a_.structuredTreeToggle = viewMenu->addAction(i18n::tr("树形语义对比视图"));
    a_.structuredTreeToggle->setObjectName(QStringLiteral("textStructuredTreeViewAction"));
    a_.structuredTreeToggle->setCheckable(true);
    viewMenu->addSeparator();
    a_.visibleWhitespace = viewMenu->addAction(i18n::tr("可见空白字符"));
    a_.visibleWhitespace->setObjectName(QStringLiteral("textVisibleWhitespaceAction"));
    a_.visibleWhitespace->setCheckable(true);
    a_.showLineEndings = viewMenu->addAction(i18n::tr("显示换行符 (CRLF/LF/CR)"));
    a_.showLineEndings->setObjectName(QStringLiteral("textShowLineEndingsAction"));
    a_.showLineEndings->setCheckable(true);
    a_.lineNumbers = viewMenu->addAction(i18n::tr("行号"));
    a_.lineNumbers->setObjectName(QStringLiteral("textLineNumbersAction"));
    a_.lineNumbers->setCheckable(true);
    a_.lineNumbers->setChecked(true);
    a_.syntaxHighlighting = viewMenu->addAction(i18n::tr("语法高亮"));
    a_.syntaxHighlighting->setObjectName(QStringLiteral("textSyntaxHighlightingAction"));
    a_.syntaxHighlighting->setCheckable(true);
    a_.syntaxHighlighting->setChecked(true);
    a_.wordWrap = viewMenu->addAction(i18n::tr("自动换行"));
    a_.wordWrap->setObjectName(QStringLiteral("textWordWrapAction"));
    a_.wordWrap->setCheckable(true);
    a_.ruler = viewMenu->addAction(i18n::tr("标尺"));
    a_.ruler->setObjectName(QStringLiteral("textRulerAction"));
    a_.ruler->setCheckable(true);
    a_.ruler->setChecked(true);
    a_.thumbnail = viewMenu->addAction(i18n::tr("差异概览条"));
    a_.thumbnail->setObjectName(QStringLiteral("textThumbnailAction"));
    a_.thumbnail->setCheckable(true);
    a_.thumbnail->setChecked(true);
    a_.minimap = viewMenu->addAction(i18n::tr("代码缩略图"));
    a_.minimap->setObjectName(QStringLiteral("textMinimapAction"));
    a_.minimap->setCheckable(true);
    a_.minimap->setChecked(false);
    a_.details = viewMenu->addAction(i18n::tr("文本详情"));
    a_.details->setObjectName(QStringLiteral("textDetailsAction"));
    a_.details->setCheckable(true);
    a_.details->setChecked(!embeddedMode);
    viewMenu->addAction(a_.hexDetails);
    viewMenu->addAction(a_.alignDetails);
    a_.fileInfo = viewMenu->addAction(i18n::tr("文件信息"));
    a_.fileInfo->setObjectName(QStringLiteral("textFileInfoAction"));
    a_.fileInfo->setCheckable(true);
    a_.fileInfo->setChecked(!embeddedMode);
    a_.toolbar = viewMenu->addAction(i18n::tr("工具栏"));
    a_.toolbar->setObjectName(QStringLiteral("textToolbarAction"));
    a_.toolbar->setCheckable(true);
    a_.toolbar->setChecked(true);

    QMenu* toolsMenu = addMenu(i18n::tr("工具(&T)"));
    textcomparewidgets::addButtonAction(toolsMenu, i18n::tr("高级规则"), b.advancedBtn);
    a_.externalConverter = toolsMenu->addAction(i18n::tr("外部文件转换器..."));
    a_.externalConverter->setObjectName(QStringLiteral("textExternalConverterAction"));
    if (appMenus.settings) toolsMenu->addAction(appMenus.settings);
    QMenu* helpMenu = addMenu(i18n::tr("帮助(&H)"));
    helpMenu->addActions(appMenus.help);
}

void TextCompareMenuBar::bindViewToggles(QWidget* owner,
                                         TextPreviewEdit* leftPreview,
                                         TextPreviewEdit* rightPreview,
                                         QWidget* overview,
                                         QWidget* detailArea,
                                         const std::function<void(bool)>& onSyntaxToggle,
                                         const std::function<void(bool)>& onWrapToggle,
                                         const std::function<void(bool)>& onRulerToggle)
{
    connect(a_.details, &QAction::toggled, detailArea, &QWidget::setVisible);
    connect(a_.visibleWhitespace, &QAction::toggled, owner, [leftPreview, rightPreview](bool vis) {
        for (TextPreviewEdit* p : {leftPreview, rightPreview}) {
            QTextOption o = p->document()->defaultTextOption();
            auto f = o.flags();
            f.setFlag(QTextOption::ShowTabsAndSpaces, vis);
            o.setFlags(f);
            p->document()->setDefaultTextOption(o);
            p->viewport()->update();
        }
    });
    connect(a_.showLineEndings, &QAction::toggled, owner, [leftPreview, rightPreview](bool vis) {
        leftPreview->setShowLineEndings(vis);
        rightPreview->setShowLineEndings(vis);
    });
    connect(a_.lineNumbers, &QAction::toggled, owner, [leftPreview, rightPreview](bool vis) {
        leftPreview->setLineNumbers(vis);
        rightPreview->setLineNumbers(vis);
    });
    connect(a_.syntaxHighlighting, &QAction::toggled, owner, onSyntaxToggle);
    connect(a_.wordWrap, &QAction::toggled, owner, onWrapToggle);
    connect(a_.ruler, &QAction::toggled, owner, onRulerToggle);
    connect(a_.thumbnail, &QAction::toggled, overview, &QWidget::setVisible);
}

void TextCompareMenuBar::installFindShortcuts(QWidget* owner,
                                              const std::function<void(bool)>& onShowFind,
                                              const std::function<void(bool)>& onStepFind,
                                              const std::function<void()>& onGoToLine)
{
    auto* fSc = new QShortcut(QKeySequence::Find, owner);
    workflowux::bindCustomShortcut(fSc, QStringLiteral("find"), QKeySequence::Find);
    fSc->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(fSc, &QShortcut::activated, owner, [onShowFind]() { onShowFind(false); });
    auto* rSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+H")), owner);
    workflowux::bindCustomShortcut(rSc, QStringLiteral("replace"), QKeySequence(QStringLiteral("Ctrl+H")));
    rSc->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(rSc, &QShortcut::activated, owner, [onShowFind]() { onShowFind(true); });
    auto* fnSc = new QShortcut(QKeySequence(Qt::Key_F3), owner);
    fnSc->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(fnSc, &QShortcut::activated, owner, [onStepFind]() { onStepFind(false); });
    auto* fpSc = new QShortcut(QKeySequence(QStringLiteral("Shift+F3")), owner);
    fpSc->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(fpSc, &QShortcut::activated, owner, [onStepFind]() { onStepFind(true); });
    auto* gSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+G")), owner);
    workflowux::bindCustomShortcut(gSc, QStringLiteral("goToLine"), QKeySequence(QStringLiteral("Ctrl+G")));
    gSc->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(gSc, &QShortcut::activated, owner, onGoToLine);
}

void TextCompareMenuBar::bindMenuActions(QWidget* owner, const MenuActionCallbacks& cb)
{
    connect(a_.saveLeftFormat, &QAction::triggered, owner, [cb]() { cb.saveFormat(false); });
    connect(a_.saveRightFormat, &QAction::triggered, owner, [cb]() { cb.saveFormat(true); });
    connect(a_.exportNormalized, &QAction::triggered, owner, cb.exportNormalized);
    connect(a_.mergeOutput, &QAction::triggered, owner, cb.mergeOutput);
    connect(a_.printPreview, &QAction::triggered, owner, cb.printPreview);
    connect(a_.exportPdf, &QAction::triggered, owner, cb.exportPdf);
    connect(a_.exportPatch, &QAction::triggered, owner, cb.exportPatch);
    connect(a_.applyPatch, &QAction::triggered, owner, cb.applyPatch);
    connect(a_.undoEdit, &QAction::triggered, owner, cb.undoEdit);
    connect(a_.redoEdit, &QAction::triggered, owner, cb.redoEdit);
    connect(editMenu_, &QMenu::aboutToShow, owner, [this, cb]() {
        bool canUndo = false, canRedo = false, canCopy = false;
        cb.queryEditMenu(&canUndo, &canRedo, &canCopy);
        a_.undoEdit->setEnabled(canUndo);
        a_.redoEdit->setEnabled(canRedo);
        a_.copySelectionToRight->setEnabled(canCopy);
        a_.copySelectionToLeft->setEnabled(canCopy);
        if (a_.compareSelection) {
            a_.compareSelection->setEnabled(cb.canCompareSelection && cb.canCompareSelection());
        }
    });
    connect(a_.copySelectionToRight, &QAction::triggered, owner, [cb]() { cb.copySelection(true); });
    connect(a_.copySelectionToLeft, &QAction::triggered, owner, [cb]() { cb.copySelection(false); });
    connect(a_.findReplace, &QAction::triggered, owner, cb.findReplace);
    connect(a_.pasteLeft, &QAction::triggered, owner, [cb]() { cb.pasteClipboard(false); });
    connect(a_.pasteRight, &QAction::triggered, owner, [cb]() { cb.pasteClipboard(true); });
    connect(a_.compareClip, &QAction::triggered, owner, cb.compareClipboard);
    if (a_.compareSelection) {
        connect(a_.compareSelection, &QAction::triggered, owner, [cb]() {
            if (cb.compareSelection) cb.compareSelection();
        });
    }
    connect(a_.rulePresets, &QAction::triggered, owner, cb.rulePresets);
    connect(a_.prevInlineDiff, &QAction::triggered, owner, [cb]() { cb.stepInlineDiff(-1); });
    connect(a_.nextInlineDiff, &QAction::triggered, owner, [cb]() { cb.stepInlineDiff(1); });
    if (a_.toggleLineBookmark) {
        connect(a_.toggleLineBookmark, &QAction::triggered, owner, [cb]() {
            if (cb.toggleQuickBookmark) cb.toggleQuickBookmark();
        });
    }
    for (int n = 0; n < a_.toggleBookmarks.size(); ++n) {
        connect(a_.toggleBookmarks.at(n), &QAction::triggered, owner, [cb, n]() { cb.toggleBookmark(n); });
        connect(a_.goToBookmarks.at(n), &QAction::triggered, owner, [cb, n]() { cb.goToBookmark(n); });
    }
    connect(a_.clearBookmarks, &QAction::triggered, owner, cb.clearBookmarks);
    connect(a_.nextBookmark, &QAction::triggered, owner, [cb]() { cb.stepBookmark(1); });
    connect(a_.prevBookmark, &QAction::triggered, owner, [cb]() { cb.stepBookmark(-1); });
    for (int i = 0; i < 4; ++i) {
        connect(a_.filter[i], &QAction::triggered, owner, [cb, i]() { cb.applyFilter(i); });
    }
    connect(a_.structuredTreeToggle, &QAction::toggled, owner, cb.toggleTree);
    connect(a_.externalConverter, &QAction::triggered, owner, cb.externalConverter);
}

void TextCompareMenuBar::bindButtonSync(QAbstractButton* swapBtn,
                                        QAbstractButton* startBtn,
                                        QAbstractButton* cancelBtn,
                                        QAbstractButton* prevBtn,
                                        QAbstractButton* nextBtn)
{
    auto sync = [](QAction* act, QAbstractButton* btn) {
        QObject::connect(act, &QAction::changed, btn, [act, btn]() { btn->setEnabled(act->isEnabled()); });
        QObject::connect(btn, &QAbstractButton::clicked, act, &QAction::trigger);
    };
    sync(a_.swap, swapBtn);
    sync(a_.recompare, startBtn);
    sync(a_.cancel, cancelBtn);
    sync(a_.prevSection, prevBtn);
    sync(a_.nextSection, nextBtn);
}
