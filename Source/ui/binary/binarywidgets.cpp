#include "binarywidgets.h"
#include "apptheme.h"
#include "binarycomparerunner.h"
#include "binarysession.h"
#include "diffoverviewwidget.h"
#include "emptystateoverlay.h"
#include "formatutils.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "hexviewwidget_internal.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "toggleswitch.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAction>
#include <QCheckBox>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QProgressBar>
#include <QPushButton>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

#include <limits>

namespace {


QLineEdit* makeParamEdit(QWidget* parent, const QString& initial)
{
    auto* edit = new QLineEdit(initial, parent);
    edit->setMaximumWidth(84);
    edit->setMinimumHeight(24);
    return edit;
}

void describeAction(QAction* action, const QString& objectName, const QString& description)
{
    action->setObjectName(objectName);
    action->setToolTip(description);
    action->setStatusTip(description);
    action->setWhatsThis(description);
}

} // namespace

namespace binarywidgets {

void buildControls(QWidget* page, Controls* c)
{
    c->leftFileEdit = new QLineEdit(page);
    c->rightFileEdit = new QLineEdit(page);
    c->leftStartEdit = makeParamEdit(page, QStringLiteral("0"));
    c->rightStartEdit = makeParamEdit(page, QStringLiteral("0"));
    c->compareLengthEdit = makeParamEdit(page, QStringLiteral("0"));
    c->lineBytesEdit = makeParamEdit(page, QStringLiteral("16"));
    c->showAsciiCheck = new ToggleSwitch(i18n::tr("显示右侧 ASCII 字符列"), page);
    c->leftFileButton = new QPushButton(i18n::tr("浏览..."), page);
    c->rightFileButton = new QPushButton(i18n::tr("浏览..."), page);
    c->leftReadOnlyButton = workflowux::createReadOnlyLockButton(
        i18n::tr("左侧文件"), QStringLiteral("binaryLeftReadOnlyLock"), page);
    c->rightReadOnlyButton = workflowux::createReadOnlyLockButton(
        i18n::tr("右侧文件"), QStringLiteral("binaryRightReadOnlyLock"), page);
    c->startButton = new QPushButton(i18n::tr("重新比较"), page);
    c->cancelButton = new QPushButton(i18n::tr("取消"), page);
    c->leftPaneInfoLabel = new QLabel(page);
    c->rightPaneInfoLabel = new QLabel(page);
    c->diffOverview = new DiffOverviewWidget(page);
    c->leftHexEdit = new HexViewWidget(page);
    c->rightHexEdit = new HexViewWidget(page);
    c->searchBar = new HexSearchBar(page);
    c->inspectorBar = new HexInspectorBar(page);
    c->inspectorBar->bindViews(c->leftHexEdit, c->rightHexEdit);

    c->leftFileEdit->setPlaceholderText(i18n::tr("选择左侧文件 A"));
    c->rightFileEdit->setPlaceholderText(i18n::tr("选择右侧文件 B"));
    c->showAsciiCheck->setChecked(true);
    c->leftStartEdit->setObjectName(QStringLiteral("binaryStartOffsetA"));
    c->rightStartEdit->setObjectName(QStringLiteral("binaryStartOffsetB"));
    c->compareLengthEdit->setObjectName(QStringLiteral("binaryCompareLength"));
    c->lineBytesEdit->setObjectName(QStringLiteral("binaryLineBytes"));
    c->showAsciiCheck->setObjectName(QStringLiteral("binaryShowAscii"));

    c->startButton->setObjectName(QStringLiteral("primaryButton"));
    c->cancelButton->setObjectName(QStringLiteral("cancelButton"));
    c->cancelButton->setProperty("dangerAction", true);
}

void buildMenus(QWidget* page,
                const workflowux::AppMenus& menus,
                Controls* c,
                const ActionCallbacks& cb)
{
    c->openLeftAction = new QAction(i18n::tr("打开左侧"), page);
    c->openRightAction = new QAction(i18n::tr("打开右侧"), page);
    c->startAction = new QAction(i18n::tr("重新比较"), page);
    c->cancelAction = new QAction(i18n::tr("取消"), page);
    c->reloadAction = new QAction(i18n::tr("重新比较"), page);
    c->nextAction = new QAction(i18n::tr("下一处"), page);
    c->previousAction = new QAction(i18n::tr("上一处"), page);
    c->allAction = new QAction(i18n::tr("全部"), page);
    c->differencesOnlyAction = new QAction(i18n::tr("仅显示差异"), page);
    c->rulesAction = new QAction(i18n::tr("规则"), page);
    c->formatAction = new QAction(i18n::tr("格式"), page);
    c->swapAction = new QAction(i18n::tr("左右互换"), page);
    c->copyLeftToRightAction = new QAction(i18n::tr("复制到右侧 (L→R)"), page);
    c->copyRightToLeftAction = new QAction(i18n::tr("复制到左侧 (R→L)"), page);
    c->showAsciiAction = new QAction(i18n::tr("显示 ASCII 列"), page);
    c->jumpAction = new QAction(i18n::tr("跳转到偏移"), page);
    c->viewReportAction = new QAction(i18n::tr("查看差异报告"), page);
    c->exportAction = new QAction(i18n::tr("导出差异报告"), page);
    c->findAction = new QAction(i18n::tr("查找字节/文本"), page);
    c->findNextAction = new QAction(i18n::tr("查找下一个"), page);
    c->findPreviousAction = new QAction(i18n::tr("查找上一个"), page);
    c->replaceAction = new QAction(i18n::tr("替换当前匹配"), page);
    c->replaceAllAction = new QAction(i18n::tr("全部替换当前搜索"), page);
    c->toggleBookmarkAction = new QAction(i18n::tr("切换书签"), page);
    c->previousBookmarkAction = new QAction(i18n::tr("上一个书签"), page);
    c->nextBookmarkAction = new QAction(i18n::tr("下一个书签"), page);
    c->clearBookmarksAction = new QAction(i18n::tr("清空书签"), page);
    c->saveLeftEditsAction = new QAction(i18n::tr("保存左侧字节修改"), page);
    c->saveRightEditsAction = new QAction(i18n::tr("保存右侧字节修改"), page);
    c->insertByteAction = new QAction(i18n::tr("插入 00 字节"), page);
    c->deleteByteAction = new QAction(i18n::tr("删除当前字节"), page);
    c->undoEditAction = new QAction(i18n::tr("撤销字节修改"), page);
    c->redoEditAction = new QAction(i18n::tr("重做字节修改"), page);

    describeAction(c->openLeftAction, QStringLiteral("binaryOpenLeftAction"), i18n::tr("打开或替换左侧文件。"));
    describeAction(c->openRightAction, QStringLiteral("binaryOpenRightAction"), i18n::tr("打开或替换右侧文件。"));
    describeAction(c->startAction, QStringLiteral("binaryStartAction"), i18n::tr("按当前路径和规则重新比较；选择两个文件后会自动比较，也可按 F5。"));
    describeAction(c->cancelAction, QStringLiteral("binaryCancelAction"), i18n::tr("取消正在运行的后台比较；空闲时不会关闭窗口。"));
    describeAction(c->previousAction, QStringLiteral("binaryPreviousDifferenceAction"), i18n::tr("定位到上一处已保留差异；也可按 F7。"));
    describeAction(c->nextAction, QStringLiteral("binaryNextDifferenceAction"), i18n::tr("定位到下一处已保留差异；也可按 F8。"));
    describeAction(c->reloadAction, QStringLiteral("binaryRecompareAction"), i18n::tr("重新比较当前左右文件；也可按 F5。"));
    describeAction(c->allAction, QStringLiteral("binaryAllAction"), i18n::tr("显示全部已保留的二进制比较内容。"));
    describeAction(c->differencesOnlyAction, QStringLiteral("differencesOnlyAction"), i18n::tr("只显示当前保留的差异区域。"));
    describeAction(c->rulesAction, QStringLiteral("binaryRulesAction"), i18n::tr("二进制规则仅包括每行字节数、ASCII 列显示与可选比较范围；不提供内容转换或忽略规则。"));
    describeAction(c->formatAction, QStringLiteral("binaryFormatAction"), i18n::tr("设置每行显示 1–256 字节；不改变文件内容或比较语义。"));
    describeAction(c->swapAction, QStringLiteral("binarySwapAction"), i18n::tr("互换左右文件及起始偏移。"));
    describeAction(c->copyLeftToRightAction, QStringLiteral("binaryCopyLeftToRightAction"), i18n::tr("将左侧选区或当前差异块复制到右侧（支持 Ctrl+Z 撤销）。"));
    describeAction(c->copyRightToLeftAction, QStringLiteral("binaryCopyRightToLeftAction"), i18n::tr("将右侧选区或当前差异块复制到左侧（支持 Ctrl+Z 撤销）。"));
    describeAction(c->viewReportAction, QStringLiteral("viewReportAction"), i18n::tr("查看当前二进制比较报告。"));
    describeAction(c->exportAction, QStringLiteral("binaryExportAction"), i18n::tr("导出范围：当前已保留的二进制差异及完整性状态"));
    c->replaceAction->setObjectName(QStringLiteral("replaceAction"));
    c->replaceAllAction->setObjectName(QStringLiteral("replaceAllAction"));
    c->saveLeftEditsAction->setObjectName(QStringLiteral("saveLeftEditsAction"));
    c->saveRightEditsAction->setObjectName(QStringLiteral("saveRightEditsAction"));
    c->insertByteAction->setObjectName(QStringLiteral("insertByteAction"));
    c->deleteByteAction->setObjectName(QStringLiteral("deleteByteAction"));
    c->undoEditAction->setObjectName(QStringLiteral("undoEditAction"));
    c->redoEditAction->setObjectName(QStringLiteral("redoEditAction"));
    c->toggleBookmarkAction->setObjectName(QStringLiteral("binaryToggleBookmarkAction"));
    c->previousBookmarkAction->setObjectName(QStringLiteral("binaryPreviousBookmarkAction"));
    c->nextBookmarkAction->setObjectName(QStringLiteral("binaryNextBookmarkAction"));
    c->clearBookmarksAction->setObjectName(QStringLiteral("binaryClearBookmarksAction"));

    workflowux::bindCustomShortcut(c->previousAction, QStringLiteral("prevDiff"), QKeySequence(Qt::Key_F7));
    workflowux::bindCustomShortcut(c->nextAction, QStringLiteral("nextDiff"), QKeySequence(Qt::Key_F8));
    workflowux::bindCustomShortcut(c->jumpAction, QStringLiteral("goToLine"), QKeySequence(QStringLiteral("Ctrl+G")));
    workflowux::bindCustomShortcut(c->findAction, QStringLiteral("find"), QKeySequence(QStringLiteral("Ctrl+F")));
    workflowux::bindCustomShortcut(c->replaceAction, QStringLiteral("replace"), QKeySequence(QStringLiteral("Ctrl+H")));
    workflowux::bindCustomShortcut(c->copyLeftToRightAction, QStringLiteral("copyRight"), QKeySequence(QStringLiteral("Ctrl+Alt+Right")));
    workflowux::bindCustomShortcut(c->copyRightToLeftAction, QStringLiteral("copyLeft"), QKeySequence(QStringLiteral("Ctrl+Alt+Left")));
    c->swapAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+S")));
    c->viewReportAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+R")));
    c->exportAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+E")));
    c->findNextAction->setShortcut(QKeySequence(Qt::Key_F3));
    c->findPreviousAction->setShortcut(QKeySequence(QStringLiteral("Shift+F3")));
    c->replaceAllAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+H")));
    c->toggleBookmarkAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+B")));
    c->previousBookmarkAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Up")));
    c->nextBookmarkAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Down")));
    c->differencesOnlyAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    c->insertByteAction->setShortcut(QKeySequence(Qt::Key_Insert));
    c->deleteByteAction->setShortcut(QKeySequence(Qt::Key_Delete));
    c->undoEditAction->setShortcut(QKeySequence::Undo);
    c->redoEditAction->setShortcut(QKeySequence::Redo);

    c->allAction->setCheckable(true);
    c->allAction->setChecked(true);
    c->differencesOnlyAction->setCheckable(true);
    c->differencesOnlyAction->setEnabled(false);
    c->showAsciiAction->setCheckable(true);
    c->showAsciiAction->setChecked(true);

    c->openLeftAction->setIcon(apptheme::icon(apptheme::IconId::Open));
    c->openRightAction->setIcon(apptheme::icon(apptheme::IconId::Open));
    c->startAction->setIcon(apptheme::icon(apptheme::IconId::Play));
    c->cancelAction->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    c->previousAction->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    c->nextAction->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    c->reloadAction->setIcon(apptheme::icon(apptheme::IconId::Reload));
    c->allAction->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    c->differencesOnlyAction->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    c->rulesAction->setIcon(apptheme::icon(apptheme::IconId::Rules));
    c->formatAction->setIcon(apptheme::icon(apptheme::IconId::Format));
    c->swapAction->setIcon(apptheme::icon(apptheme::IconId::Swap));
    c->copyLeftToRightAction->setIcon(apptheme::icon(apptheme::IconId::CopyRight));
    c->copyRightToLeftAction->setIcon(apptheme::icon(apptheme::IconId::CopyLeft));

    for (QAction* hexAction : {c->insertByteAction, c->deleteByteAction, c->undoEditAction, c->redoEditAction}) {
        hexAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        c->leftHexEdit->addAction(hexAction);
        c->rightHexEdit->addAction(hexAction);
    }
    for (QAction* act : {c->startAction, c->cancelAction, c->previousAction, c->nextAction, c->reloadAction,
                         c->swapAction, c->copyLeftToRightAction, c->copyRightToLeftAction, c->jumpAction,
                         c->viewReportAction, c->exportAction, c->findAction, c->findNextAction, c->findPreviousAction,
                         c->replaceAction, c->replaceAllAction, c->toggleBookmarkAction, c->previousBookmarkAction,
                         c->nextBookmarkAction, c->clearBookmarksAction, c->differencesOnlyAction}) {
        act->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        page->addAction(act);
    }

    QObject::connect(c->startAction, &QAction::changed, c->startButton, [c]() {
        c->startButton->setEnabled(c->startAction->isEnabled());
    });
    QObject::connect(c->cancelAction, &QAction::changed, c->cancelButton, [c]() {
        c->cancelButton->setEnabled(c->cancelAction->isEnabled());
    });
    QObject::connect(c->startAction, &QAction::enabledChanged, c->reloadAction, &QAction::setEnabled);

    QObject::connect(c->openLeftAction, &QAction::triggered, page, [cb]() { cb.browseLeft(); });
    QObject::connect(c->openRightAction, &QAction::triggered, page, [cb]() { cb.browseRight(); });
    QObject::connect(c->startAction, &QAction::triggered, page, [cb]() { cb.startCompare(); });
    QObject::connect(c->cancelAction, &QAction::triggered, page, [cb]() { cb.cancelTask(); });
    QObject::connect(c->reloadAction, &QAction::triggered, page, [cb]() { cb.startCompare(); });
    QObject::connect(c->swapAction, &QAction::triggered, page, [cb]() { cb.swapSides(); });
    QObject::connect(c->copyLeftToRightAction, &QAction::triggered, page, [cb]() { cb.copyLeftToRight(); });
    QObject::connect(c->copyRightToLeftAction, &QAction::triggered, page, [cb]() { cb.copyRightToLeft(); });
    QObject::connect(c->jumpAction, &QAction::triggered, page, [cb]() { cb.jumpToOffset(); });
    QObject::connect(c->viewReportAction, &QAction::triggered, page, [cb]() { cb.showReport(); });
    QObject::connect(c->exportAction, &QAction::triggered, page, [cb]() { cb.exportReport(); });
    QObject::connect(c->findAction, &QAction::triggered, page, [cb]() { cb.openFindBar(false); });
    QObject::connect(c->findNextAction, &QAction::triggered, page, [cb]() { cb.findNext(); });
    QObject::connect(c->findPreviousAction, &QAction::triggered, page, [cb]() { cb.findPrevious(); });
    QObject::connect(c->replaceAction, &QAction::triggered, page, [c, cb]() {
        if (!c->searchBar->isVisible() || !c->searchBar->isReplaceVisible()) {
            cb.openFindBar(true);
        } else {
            cb.replaceCurrent();
        }
    });
    QObject::connect(c->replaceAllAction, &QAction::triggered, page, [cb]() { cb.replaceAll(); });
    QObject::connect(c->toggleBookmarkAction, &QAction::triggered, page, [cb]() { cb.toggleBookmark(); });
    QObject::connect(c->previousBookmarkAction, &QAction::triggered, page, [cb]() { cb.prevBookmark(); });
    QObject::connect(c->nextBookmarkAction, &QAction::triggered, page, [cb]() { cb.nextBookmark(); });
    QObject::connect(c->clearBookmarksAction, &QAction::triggered, page, [cb]() { cb.clearBookmarks(); });
    QObject::connect(c->saveLeftEditsAction, &QAction::triggered, page, [cb]() { cb.saveLeftEdits(); });
    QObject::connect(c->saveRightEditsAction, &QAction::triggered, page, [cb]() { cb.saveRightEdits(); });
    QObject::connect(c->insertByteAction, &QAction::triggered, page, [cb]() { cb.insertByte(); });
    QObject::connect(c->deleteByteAction, &QAction::triggered, page, [cb]() { cb.deleteByte(); });
    QObject::connect(c->undoEditAction, &QAction::triggered, page, [cb]() { cb.undoEdit(); });
    QObject::connect(c->redoEditAction, &QAction::triggered, page, [cb]() { cb.redoEdit(); });
    QObject::connect(c->allAction, &QAction::triggered, page, [c]() {
        c->differencesOnlyAction->setChecked(false);
    });
    QObject::connect(c->differencesOnlyAction, &QAction::toggled, page, [c](bool checked) {
        c->allAction->setChecked(!checked);
        c->leftHexEdit->setDifferencesOnly(checked);
        c->rightHexEdit->setDifferencesOnly(checked);
        if (c->viewModeLabel) {
            c->viewModeLabel->setText(checked ? i18n::tr("显示：仅差异") : i18n::tr("显示：全部内容"));
        }
        c->diffOverview->setViewport(c->leftHexEdit->firstOffset(), c->leftHexEdit->visibleByteCount());
    });
    QObject::connect(c->showAsciiAction, &QAction::toggled, page, [c](bool checked) {
        if (c->showAsciiCheck->isChecked() != checked) {
            c->showAsciiCheck->setChecked(checked);
        }
    });
    QObject::connect(c->rulesAction, &QAction::triggered, page, [c]() {
        if (c->rulesDialog) c->rulesDialog->setCurrentTab(0);
        c->parameterToggle->setChecked(true);
        if (c->rulesDialog) c->rulesDialog->openRules();
        c->leftStartEdit->setFocus();
        c->leftStartEdit->selectAll();
        c->statusLabel->setText(i18n::tr("二进制规则仅包括每行字节数、ASCII 列显示与可选比较范围；不提供内容转换或忽略规则。"));
    });
    QObject::connect(c->formatAction, &QAction::triggered, page, [c]() {
        if (c->rulesDialog) c->rulesDialog->setCurrentTab(0);
        c->parameterToggle->setChecked(true);
        if (c->rulesDialog) c->rulesDialog->openRules();
        c->lineBytesEdit->setFocus();
        c->lineBytesEdit->selectAll();
        c->statusLabel->setText(i18n::tr("二进制格式仅控制每行显示 1–256 字节；改变行宽不会修改文件内容、比较范围或差异语义。"));
    });
    QObject::connect(c->nextAction, &QAction::triggered, page, [c, cb]() {
        const int idx = c->diffOverview->selectedIndex() + 1;
        if (idx >= 0 && idx < c->diffOverview->differenceCount()) cb.showDifference(idx);
    });
    QObject::connect(c->previousAction, &QAction::triggered, page, [c, cb]() {
        const int idx = c->diffOverview->selectedIndex() - 1;
        if (idx >= 0 && idx < c->diffOverview->differenceCount()) cb.showDifference(idx);
    });

    c->menuBar = new QMenuBar(page);
    c->menuBar->setObjectName(QStringLiteral("sessionMenuBar"));
    QMenu* sessionMenu = c->menuBar->addMenu(i18n::tr("会话"));
    for (QAction* act : menus.session) {
        if (act) sessionMenu->addAction(act);
    }
    if (!menus.session.isEmpty()) sessionMenu->addSeparator();
    sessionMenu->addAction(c->startAction);

    QMenu* fileMenu = c->menuBar->addMenu(i18n::tr("文件"));
    fileMenu->addAction(c->openLeftAction);
    fileMenu->addAction(c->openRightAction);
    fileMenu->addSeparator();
    fileMenu->addAction(c->exportAction);
    fileMenu->addAction(c->saveLeftEditsAction);
    fileMenu->addAction(c->saveRightEditsAction);
    fileMenu->addSeparator();
    fileMenu->addAction(c->reloadAction);
    fileMenu->addSeparator();
    c->exportPatchAction = fileMenu->addAction(i18n::tr("导出二进制补丁 (.bfcpatch)..."));
    c->exportPatchAction->setObjectName(QStringLiteral("binaryExportPatchAction"));
    c->exportPatchAction->setToolTip(i18n::tr("将当前左右二进制文件差异导出为带校验的二进制补丁"));
    c->exportPatchAction->setEnabled(false);
    QObject::connect(c->exportPatchAction, &QAction::triggered, page, [cb]() { cb.exportPatch(); });
    c->applyPatchAction = fileMenu->addAction(i18n::tr("应用二进制补丁 (.bfcpatch)..."));
    c->applyPatchAction->setObjectName(QStringLiteral("binaryApplyPatchAction"));
    c->applyPatchAction->setToolTip(i18n::tr("校验并安全应用二进制补丁到左侧或右侧文件"));
    c->applyPatchAction->setEnabled(false);
    QObject::connect(c->applyPatchAction, &QAction::triggered, page, [cb]() { cb.applyPatch(); });

    QMenu* editMenu = c->menuBar->addMenu(i18n::tr("编辑"));
    editMenu->addAction(c->undoEditAction);
    editMenu->addAction(c->redoEditAction);
    editMenu->addSeparator();
    editMenu->addAction(c->copyLeftToRightAction);
    editMenu->addAction(c->copyRightToLeftAction);
    editMenu->addSeparator();
    editMenu->addAction(c->insertByteAction);
    editMenu->addAction(c->deleteByteAction);

    QMenu* searchMenu = c->menuBar->addMenu(i18n::tr("搜索"));
    searchMenu->addAction(c->nextAction);
    searchMenu->addAction(c->previousAction);
    searchMenu->addSeparator();
    searchMenu->addAction(c->findAction);
    searchMenu->addAction(c->findNextAction);
    searchMenu->addAction(c->findPreviousAction);
    searchMenu->addAction(c->replaceAction);
    searchMenu->addAction(c->replaceAllAction);
    searchMenu->addSeparator();
    searchMenu->addAction(c->jumpAction);
    searchMenu->addSeparator();
    searchMenu->addAction(c->toggleBookmarkAction);
    searchMenu->addAction(c->previousBookmarkAction);
    searchMenu->addAction(c->nextBookmarkAction);
    searchMenu->addAction(c->clearBookmarksAction);
    searchMenu->addSeparator();
    c->navBackAction = searchMenu->addAction(i18n::tr("后退到上一个偏移"));
    c->navBackAction->setObjectName(QStringLiteral("binaryNavBackAction"));
    c->navBackAction->setShortcut(QKeySequence(QStringLiteral("Alt+Left")));
    c->navBackAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    c->navBackAction->setEnabled(false);
    QObject::connect(c->navBackAction, &QAction::triggered, page, [cb]() { cb.navBack(); });
    c->navForwardAction = searchMenu->addAction(i18n::tr("前进到下一个偏移"));
    c->navForwardAction->setObjectName(QStringLiteral("binaryNavForwardAction"));
    c->navForwardAction->setShortcut(QKeySequence(QStringLiteral("Alt+Right")));
    c->navForwardAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    c->navForwardAction->setEnabled(false);
    QObject::connect(c->navForwardAction, &QAction::triggered, page, [cb]() { cb.navForward(); });

    QMenu* viewMenu = c->menuBar->addMenu(i18n::tr("视图"));
    viewMenu->setObjectName(QStringLiteral("viewMenu"));
    viewMenu->addAction(c->differencesOnlyAction);
    viewMenu->addAction(c->showAsciiAction);
    c->inspectorPanelAction = workflowux::registerOptionalPanel(
        page, c->inspectorBar, i18n::tr("数据解析面板"),
        QStringLiteral("binary/showInspectorPanel"), false);
    if (c->inspectorPanelAction) {
        viewMenu->addAction(c->inspectorPanelAction);
    }
    viewMenu->addSeparator();
    viewMenu->addAction(c->viewReportAction);

    QMenu* toolsMenu = c->menuBar->addMenu(i18n::tr("工具"));
    toolsMenu->addAction(c->swapAction);
    if (menus.settings) {
        toolsMenu->addSeparator();
        toolsMenu->addAction(menus.settings);
    }
    if (!menus.help.isEmpty()) {
        QMenu* helpMenu = c->menuBar->addMenu(i18n::tr("帮助"));
        for (QAction* act : menus.help) {
            if (act) helpMenu->addAction(act);
        }
    }
    c->menuBar->hide();
    c->menuBar->setMaximumHeight(0);
}

void buildLayout(QWidget* page, Controls* c)
{
    auto* binaryStatus = new workflowux::ShellStatus(i18n::tr("请选择左右两个二进制文件"), page);
    c->progressBar = binaryStatus->progressBar();
    c->statusLabel = binaryStatus->messageLabel();
    c->comparedLabel = binaryStatus->addMetric(i18n::tr("已比对"), i18n::tr("-"));
    c->speedLabel = binaryStatus->addMetric(i18n::tr("速度"), i18n::tr("-"));
    c->diffCountLabel = binaryStatus->addMetric(i18n::tr("差异"), i18n::tr("0"));
    c->elapsedLabel = binaryStatus->addMetric(i18n::tr("耗时"), i18n::tr("0 s"));
    c->progressBar->setRange(0, 1000);
    c->progressBar->setValue(0);
    c->progressBar->setTextVisible(true);
    c->progressBar->setMinimumWidth(120);
    c->progressBar->setMaximumWidth(180);
    c->progressBar->setFormat(i18n::tr("进度 0% · 等待比较"));
    c->progressBar->setObjectName(QStringLiteral("binaryProgressBar"));
    c->comparedLabel->setObjectName(QStringLiteral("binaryComparedLabel"));
    c->speedLabel->setObjectName(QStringLiteral("binarySpeedLabel"));
    c->diffCountLabel->setObjectName(QStringLiteral("binaryDiffCountLabel"));
    c->elapsedLabel->setObjectName(QStringLiteral("binaryElapsedLabel"));
    c->statusLabel->setObjectName(QStringLiteral("binaryStatusLabel"));
    c->statusLabel->setProperty("statusRole", true);

    auto* pathsWidget = new QWidget(page);
    auto* pathLayout = new QHBoxLayout(pathsWidget);
    pathLayout->setContentsMargins(0, 0, 0, 0);
    pathLayout->setSpacing(6);

    c->leftPathPane = new QFrame(page);
    c->leftPathPane->setObjectName(QStringLiteral("leftPathPane"));
    c->leftPathPane->setProperty("binaryInputSide", static_cast<int>(bincompare::BinaryInputSide::Left));
    auto* leftPathLayout = new QHBoxLayout(c->leftPathPane);
    leftPathLayout->setContentsMargins(4, 0, 4, 0);
    auto* leftBadge = new QLabel(QStringLiteral("A"), page);
    leftBadge->setObjectName(QStringLiteral("sideBadge"));
    leftBadge->setBuddy(c->leftFileEdit);
    c->leftFileEdit->setObjectName(QStringLiteral("binaryLeftPath"));
    c->leftFileButton->setObjectName(QStringLiteral("binaryLeftBrowse"));
    c->leftFileEdit->setMinimumHeight(24);
    workflowux::configurePathField(leftBadge, c->leftFileEdit, c->leftFileButton, i18n::tr("左侧二进制文件路径"));
    leftPathLayout->addWidget(leftBadge);
    leftPathLayout->addWidget(c->leftFileEdit, 1);
    leftPathLayout->addWidget(c->leftReadOnlyButton);
    leftPathLayout->addWidget(c->leftFileButton);

    c->rightPathPane = new QFrame(page);
    c->rightPathPane->setObjectName(QStringLiteral("rightPathPane"));
    c->rightPathPane->setProperty("binaryInputSide", static_cast<int>(bincompare::BinaryInputSide::Right));
    auto* rightPathLayout = new QHBoxLayout(c->rightPathPane);
    rightPathLayout->setContentsMargins(4, 0, 4, 0);
    auto* rightBadge = new QLabel(QStringLiteral("B"), page);
    rightBadge->setObjectName(QStringLiteral("sideBadgeRight"));
    rightBadge->setBuddy(c->rightFileEdit);
    c->rightFileEdit->setObjectName(QStringLiteral("binaryRightPath"));
    c->rightFileButton->setObjectName(QStringLiteral("binaryRightBrowse"));
    c->rightFileEdit->setMinimumHeight(24);
    workflowux::configurePathField(rightBadge, c->rightFileEdit, c->rightFileButton, i18n::tr("右侧二进制文件路径"));
    rightPathLayout->addWidget(rightBadge);
    rightPathLayout->addWidget(c->rightFileEdit, 1);
    rightPathLayout->addWidget(c->rightReadOnlyButton);
    rightPathLayout->addWidget(c->rightFileButton);
    pathLayout->addWidget(c->leftPathPane, 1);
    pathLayout->addWidget(c->rightPathPane, 1);

    auto* ruleFrame = new QFrame(page);
    ruleFrame->setObjectName(QStringLiteral("ruleFrame"));
    ruleFrame->setProperty("sessionSection", QStringLiteral("commandBar"));
    auto* ruleLayout = new QVBoxLayout(ruleFrame);
    ruleLayout->setContentsMargins(8, 3, 8, 3);
    ruleLayout->setSpacing(3);

    auto* commandLayout = new ResponsiveCommandBar(QStringLiteral("binaryCommandBar"), page);
    const auto makeBarButton = [page](const QString& objName, QAction* action, bool pill = false) {
        auto* btn = new QToolButton(page);
        btn->setObjectName(objName);
        btn->setDefaultAction(action);
        btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btn->setIconSize(QSize(15, 15));
        if (pill) btn->setProperty("filterPill", true);
        return btn;
    };
    c->parameterToggle = new QToolButton(page);
    c->parameterToggle->setObjectName(QStringLiteral("parameterToggle"));
    c->parameterToggle->setCheckable(true);
    workflowux::setDisclosureButton(c->parameterToggle, false, i18n::tr("参数与规则"));

    c->parameterSummary = new QLabel(i18n::tr("全文件 · 16 字节/行 · 显示 ASCII"), page);
    c->parameterSummary->setObjectName(QStringLiteral("parameterSummary"));
    c->parameterSummary->setMinimumWidth(0);
    c->parameterSummary->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    c->parameterSummary->setToolTip(c->parameterSummary->text());

    auto* filterSeg = new SegmentedGroup(page);
    filterSeg->setObjectName(QStringLiteral("binaryFilterSegment"));
    auto* allBtn = makeBarButton(QStringLiteral("binaryAllButton"), c->allAction, true);
    auto* diffBtn = makeBarButton(QStringLiteral("binaryDiffsButton"), c->differencesOnlyAction, true);
    filterSeg->setButtons({allBtn, diffBtn});
    commandLayout->addWidget(filterSeg);
    commandLayout->addSeparator(ResponsiveCommandBar::Secondary);
    commandLayout->addButton(c->parameterToggle, ResponsiveCommandBar::Essential, i18n::tr("规则"));
    commandLayout->addSeparator(ResponsiveCommandBar::Secondary);
    commandLayout->addButton(makeBarButton(QStringLiteral("binaryPrevButton"), c->previousAction), ResponsiveCommandBar::Essential, i18n::tr("上一处"));
    commandLayout->addButton(makeBarButton(QStringLiteral("binaryNextButton"), c->nextAction), ResponsiveCommandBar::Essential, i18n::tr("下一处"));
    commandLayout->addButton(makeBarButton(QStringLiteral("binaryCopyRightButton"), c->copyLeftToRightAction), ResponsiveCommandBar::Secondary, i18n::tr("复制到右"));
    commandLayout->addButton(makeBarButton(QStringLiteral("binaryCopyLeftButton"), c->copyRightToLeftAction), ResponsiveCommandBar::Secondary, i18n::tr("复制到左"));
    commandLayout->addSeparator(ResponsiveCommandBar::Secondary);
    c->cancelButton->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    c->cancelButton->setIconSize(QSize(14, 14));
    commandLayout->addButton(makeBarButton(QStringLiteral("binarySwapButton"), c->swapAction), ResponsiveCommandBar::Secondary, i18n::tr("互换"));
    c->reloadButton = makeBarButton(QStringLiteral("binaryReloadButton"), c->reloadAction);
    commandLayout->addButton(c->reloadButton, ResponsiveCommandBar::Essential, i18n::tr("重新比较"));
    commandLayout->addButton(c->cancelButton, ResponsiveCommandBar::Essential, i18n::tr("取消"));
    workflowux::bindReloadCancelSlot(c->reloadButton, c->cancelButton, false);
    commandLayout->addAuxiliaryWidget(c->parameterSummary, ResponsiveCommandBar::WideOnly);
    c->startButton->hide();
    ruleLayout->addWidget(commandLayout);

    auto* parameterFrame = new QFrame(page);
    parameterFrame->setObjectName(QStringLiteral("parameterFrame"));
    parameterFrame->setProperty("sessionSection", QStringLiteral("advancedArea"));
    auto* tab1Lay = new QVBoxLayout(parameterFrame);
    tab1Lay->setContentsMargins(0, 0, 0, 0);
    tab1Lay->setSpacing(10);
    const auto makeRow = [](const QList<QWidget*>& ws) {
        auto* w = new QWidget;
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(8);
        for (QWidget* x : ws) l->addWidget(x);
        l->addStretch(1);
        return w;
    };
    tab1Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("显示设置"), {
        makeRow({new QLabel(i18n::tr("每行字节数")), c->lineBytesEdit, c->showAsciiCheck})
    }, parameterFrame));
    tab1Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("比较范围（可选，0 表示全文件）"), {
        makeRow({new QLabel(i18n::tr("左侧起始偏移")), c->leftStartEdit, new QLabel(i18n::tr("右侧起始偏移")), c->rightStartEdit, new QLabel(i18n::tr("比较长度")), c->compareLengthEdit})
    }, parameterFrame));

    auto* legendFrame = new QFrame(parameterFrame);
    legendFrame->setObjectName(QStringLiteral("legendFrame"));
    legendFrame->setMaximumHeight(22);
    auto* legendLayout = new QHBoxLayout(legendFrame);
    legendLayout->setContentsMargins(0, 2, 0, 2);
    legendLayout->setSpacing(10);
    c->legendEqualLabel = new QLabel(legendFrame);
    c->legendDiffLabel = new QLabel(legendFrame);
    c->legendCurrentLabel = new QLabel(legendFrame);
    c->legendBookmarkLabel = new QLabel(legendFrame);
    legendLayout->addWidget(c->legendEqualLabel);
    legendLayout->addWidget(c->legendDiffLabel);
    legendLayout->addWidget(c->legendCurrentLabel);
    legendLayout->addWidget(c->legendBookmarkLabel);
    legendLayout->addStretch(1);
    c->viewModeLabel = new QLabel(i18n::tr("显示：全部内容"), legendFrame);
    c->viewModeLabel->setObjectName(QStringLiteral("viewModeLabel"));
    legendLayout->addWidget(c->viewModeLabel);
    tab1Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("颜色图例"), {legendFrame}, parameterFrame));

    c->rulesDialog = new SessionRulesDialog(i18n::tr("二进制比较规则"), page);
    c->rulesDialog->setObjectName(QStringLiteral("binaryRulesDialog"));
    c->rulesDialog->addTab(i18n::tr("显示与范围"), parameterFrame);

    auto* sessionAdvancedRow = new QWidget(page);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    ruleLayout->addWidget(sessionAdvancedRow);
    sessionAdvancedRow->hide();
    QObject::connect(c->parameterToggle, &QToolButton::toggled, page, [c](bool expanded) {
        workflowux::setDisclosureButton(c->parameterToggle, expanded);
        if (!c->rulesDialog) return;
        if (expanded) c->rulesDialog->openRules();
        else if (c->rulesDialog->isVisible()) c->rulesDialog->reject();
    });
    QObject::connect(c->rulesDialog, &QDialog::finished, page, [c](int) {
        if (c->parameterToggle && c->parameterToggle->isChecked()) {
            c->parameterToggle->setChecked(false);
        }
    });

    c->leftHexEdit->setObjectName(QStringLiteral("leftHexView"));
    c->rightHexEdit->setObjectName(QStringLiteral("rightHexView"));
    c->leftHexEdit->setProperty("binaryInputSide", static_cast<int>(bincompare::BinaryInputSide::Left));
    c->rightHexEdit->setProperty("binaryInputSide", static_cast<int>(bincompare::BinaryInputSide::Right));
    c->leftHexEdit->setAccessibleName(i18n::tr("左侧二进制十六进制结果"));
    c->rightHexEdit->setAccessibleName(i18n::tr("右侧二进制十六进制结果"));
    c->leftHexEdit->setPeerView(c->rightHexEdit);
    c->rightHexEdit->setPeerView(c->leftHexEdit);
    c->diffOverview->setObjectName(QStringLiteral("binaryDifferenceOverview"));

    c->leftPaneInfoLabel->setObjectName(QStringLiteral("paneInfoLabel"));
    c->rightPaneInfoLabel->setObjectName(QStringLiteral("paneInfoLabel"));
    c->leftPaneInfoLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    c->rightPaneInfoLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    c->leftPaneInfoLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    c->rightPaneInfoLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);

    auto* leftPane = new QWidget(page);
    leftPane->setObjectName(QStringLiteral("binaryLeftContentPane"));
    auto* leftLayout = new QVBoxLayout(leftPane);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->addWidget(c->leftPaneInfoLabel);
    leftLayout->addWidget(c->leftHexEdit, 1);

    auto* rightPane = new QWidget(page);
    rightPane->setObjectName(QStringLiteral("binaryRightContentPane"));
    auto* rightLayout = new QVBoxLayout(rightPane);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->addWidget(c->rightPaneInfoLabel);
    rightLayout->addWidget(c->rightHexEdit, 1);

    auto* hexSplitter = new QSplitter(Qt::Horizontal, page);
    hexSplitter->setObjectName(QStringLiteral("comparisonSplitter"));
    hexSplitter->setChildrenCollapsible(false);
    hexSplitter->addWidget(leftPane);
    hexSplitter->addWidget(rightPane);
    hexSplitter->setStretchFactor(0, 1);
    hexSplitter->setStretchFactor(1, 1);
    workflowux::persistSplitter(hexSplitter, QStringLiteral("binary_hex"));

    auto* mainSplitterHost = new QWidget(page);
    mainSplitterHost->setObjectName(QStringLiteral("binaryMainHost"));
    auto* mainHostLayout = new QVBoxLayout(mainSplitterHost);
    mainHostLayout->setContentsMargins(0, 0, 0, 0);
    mainHostLayout->setSpacing(0);

    auto* mainSplitter = new QSplitter(Qt::Horizontal, mainSplitterHost);
    mainSplitter->setObjectName(QStringLiteral("binaryMainSplitter"));
    mainSplitter->setChildrenCollapsible(false);
    mainSplitter->setProperty("sessionSection", QStringLiteral("content"));
    c->diffOverview->setFixedWidth(16);
    mainSplitter->addWidget(c->diffOverview);
    mainSplitter->addWidget(hexSplitter);
    mainSplitter->setStretchFactor(0, 0);
    mainSplitter->setStretchFactor(1, 1);
    mainSplitter->setCollapsible(0, false);
    mainSplitter->setCollapsible(1, false);
    mainSplitter->setHandleWidth(1);
    if (QSplitterHandle* h = mainSplitter->handle(1)) h->setEnabled(false);
    mainSplitter->setSizes(QList<int>() << 16 << 1200);
    mainHostLayout->addWidget(mainSplitter);

    c->emptyOverlay = new EmptyStateOverlay(mainSplitterHost);
    c->emptyOverlay->setIcon(apptheme::IconId::Binary);
    c->emptyOverlay->setTitle(i18n::tr("开始二进制比较"));
    c->emptyOverlay->setDescription(i18n::tr("拖入两个任意本地文件（支持 >100 GB 有界流式十六进制对比与字节编辑）"));
    c->emptyOverlay->setAction(i18n::tr("选择左侧文件"), [c]() {
        if (c->leftFileButton) c->leftFileButton->click();
    });
    c->emptyOverlay->attachTo(mainSplitterHost);

    auto* sessionContent = new QWidget(page);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    auto* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(c->searchBar);
    sessionContentLayout->addWidget(mainSplitterHost, 1);
    sessionContentLayout->addWidget(c->inspectorBar);

    auto* sessionHeader = new workflowux::CompareShellHeader(ruleFrame, pathsWidget, page);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, binaryStatus, page);
    auto* rootLayout = new QVBoxLayout(page);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    rootLayout->setMenuBar(c->menuBar);
    rootLayout->addWidget(shell, 1);
}

} // namespace binarywidgets
