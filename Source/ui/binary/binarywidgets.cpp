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

inline QString text(const char* utf8)
{
    return QString::fromUtf8(utf8);
}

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
    c->blockSizeEdit = makeParamEdit(page, QStringLiteral("64"));
    c->maxDiffEdit = makeParamEdit(page, QStringLiteral("2000"));
    c->showAllDiffCheck = new ToggleSwitch(text("显示全部差异段"), page);
    c->stopAtMaxCheck = new ToggleSwitch(text("达到差异上限后停止扫描"), page);
    c->showAsciiCheck = new ToggleSwitch(text("ASCII 列"), page);
    c->leftFileButton = new QPushButton(text("浏览..."), page);
    c->rightFileButton = new QPushButton(text("浏览..."), page);
    c->startButton = new QPushButton(text("重新比较"), page);
    c->cancelButton = new QPushButton(text("取消"), page);
    c->leftPaneInfoLabel = new QLabel(page);
    c->rightPaneInfoLabel = new QLabel(page);
    c->diffOverview = new DiffOverviewWidget(page);
    c->leftHexEdit = new HexViewWidget(page);
    c->rightHexEdit = new HexViewWidget(page);
    c->searchBar = new HexSearchBar(page);
    c->inspectorBar = new HexInspectorBar(page);

    c->leftFileEdit->setPlaceholderText(text("选择左侧文件 A"));
    c->rightFileEdit->setPlaceholderText(text("选择右侧文件 B"));
    c->stopAtMaxCheck->setChecked(false);
    c->showAllDiffCheck->setChecked(false);
    c->showAsciiCheck->setChecked(true);
    c->leftStartEdit->setObjectName(QStringLiteral("binaryStartOffsetA"));
    c->rightStartEdit->setObjectName(QStringLiteral("binaryStartOffsetB"));
    c->compareLengthEdit->setObjectName(QStringLiteral("binaryCompareLength"));
    c->lineBytesEdit->setObjectName(QStringLiteral("binaryLineBytes"));
    c->blockSizeEdit->setObjectName(QStringLiteral("binaryBlockSizeMb"));
    c->maxDiffEdit->setObjectName(QStringLiteral("maxDifferences"));
    c->showAllDiffCheck->setObjectName(QStringLiteral("showAllDifferences"));
    c->stopAtMaxCheck->setObjectName(QStringLiteral("stopAtMaxDifferences"));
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
    c->openLeftAction = new QAction(text("打开左侧"), page);
    c->openRightAction = new QAction(text("打开右侧"), page);
    c->startAction = new QAction(text("重新比较"), page);
    c->cancelAction = new QAction(text("取消"), page);
    c->reloadAction = new QAction(text("重新比较"), page);
    c->nextAction = new QAction(text("下一处"), page);
    c->previousAction = new QAction(text("上一处"), page);
    c->allAction = new QAction(text("全部"), page);
    c->differencesOnlyAction = new QAction(text("仅显示差异"), page);
    c->rulesAction = new QAction(text("规则"), page);
    c->formatAction = new QAction(text("格式"), page);
    c->swapAction = new QAction(text("左右互换"), page);
    c->copyLeftToRightAction = new QAction(text("复制到右侧 (L→R)"), page);
    c->copyRightToLeftAction = new QAction(text("复制到左侧 (R→L)"), page);
    c->showAsciiAction = new QAction(text("显示 ASCII 列"), page);
    c->jumpAction = new QAction(text("跳转到偏移"), page);
    c->viewReportAction = new QAction(text("查看差异报告"), page);
    c->exportAction = new QAction(text("导出差异报告"), page);
    c->findAction = new QAction(text("查找字节/文本"), page);
    c->findNextAction = new QAction(text("查找下一个"), page);
    c->findPreviousAction = new QAction(text("查找上一个"), page);
    c->replaceAction = new QAction(text("替换当前匹配"), page);
    c->replaceAllAction = new QAction(text("全部替换当前搜索"), page);
    c->toggleBookmarkAction = new QAction(text("切换书签"), page);
    c->previousBookmarkAction = new QAction(text("上一个书签"), page);
    c->nextBookmarkAction = new QAction(text("下一个书签"), page);
    c->clearBookmarksAction = new QAction(text("清空书签"), page);
    c->saveLeftEditsAction = new QAction(text("保存左侧字节修改"), page);
    c->saveRightEditsAction = new QAction(text("保存右侧字节修改"), page);
    c->insertByteAction = new QAction(text("插入 00 字节"), page);
    c->deleteByteAction = new QAction(text("删除当前字节"), page);
    c->undoEditAction = new QAction(text("撤销字节修改"), page);
    c->redoEditAction = new QAction(text("重做字节修改"), page);

    describeAction(c->openLeftAction, QStringLiteral("binaryOpenLeftAction"), text("打开或替换左侧文件。"));
    describeAction(c->openRightAction, QStringLiteral("binaryOpenRightAction"), text("打开或替换右侧文件。"));
    describeAction(c->startAction, QStringLiteral("binaryStartAction"), text("按当前路径和规则重新比较；选择两个文件后会自动比较，也可按 F5。"));
    describeAction(c->cancelAction, QStringLiteral("binaryCancelAction"), text("取消正在运行的后台比较；空闲时不会关闭窗口。"));
    describeAction(c->previousAction, QStringLiteral("binaryPreviousDifferenceAction"), text("定位到上一处已保留差异；也可按 F7。"));
    describeAction(c->nextAction, QStringLiteral("binaryNextDifferenceAction"), text("定位到下一处已保留差异；也可按 F8。"));
    describeAction(c->reloadAction, QStringLiteral("binaryRecompareAction"), text("重新比较当前左右文件；也可按 F5。"));
    describeAction(c->allAction, QStringLiteral("binaryAllAction"), text("显示全部已保留的二进制比较内容。"));
    describeAction(c->differencesOnlyAction, QStringLiteral("differencesOnlyAction"), text("只显示当前保留的差异区域。"));
    describeAction(c->rulesAction, QStringLiteral("binaryRulesAction"), text("规则仅包括比较范围、读取块和差异保留策略；不提供内容转换或完整文件格式表达式。"));
    describeAction(c->formatAction, QStringLiteral("binaryFormatAction"), text("设置每行显示 1–256 字节；不改变文件内容或比较语义。"));
    describeAction(c->swapAction, QStringLiteral("binarySwapAction"), text("互换左右文件及起始偏移。"));
    describeAction(c->copyLeftToRightAction, QStringLiteral("binaryCopyLeftToRightAction"), text("将左侧选区或当前差异块复制到右侧（支持 Ctrl+Z 撤销）。"));
    describeAction(c->copyRightToLeftAction, QStringLiteral("binaryCopyRightToLeftAction"), text("将右侧选区或当前差异块复制到左侧（支持 Ctrl+Z 撤销）。"));
    describeAction(c->viewReportAction, QStringLiteral("viewReportAction"), text("查看当前二进制比较报告。"));
    describeAction(c->exportAction, QStringLiteral("binaryExportAction"), text("导出范围：当前已保留的二进制差异及完整性状态"));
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

    workflowux::bindCustomShortcut(c->startAction, QStringLiteral("recompare"), QKeySequence(Qt::Key_F5));
    workflowux::bindCustomShortcut(c->cancelAction, QStringLiteral("cancelTask"), QKeySequence(Qt::Key_Escape));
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
            c->viewModeLabel->setText(checked ? text("显示：仅差异") : text("显示：全部内容"));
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
        c->statusLabel->setText(text("二进制规则仅包括起始偏移、比较长度、读取块和差异保留策略；当前不提供内容转换或完整文件格式表达式。"));
    });
    QObject::connect(c->formatAction, &QAction::triggered, page, [c]() {
        if (c->rulesDialog) c->rulesDialog->setCurrentTab(0);
        c->parameterToggle->setChecked(true);
        if (c->rulesDialog) c->rulesDialog->openRules();
        c->lineBytesEdit->setFocus();
        c->lineBytesEdit->selectAll();
        c->statusLabel->setText(text("二进制格式仅控制每行显示 1–256 字节；改变行宽不会修改文件内容、比较范围或差异语义。"));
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
    QMenu* sessionMenu = c->menuBar->addMenu(text("会话"));
    for (QAction* act : menus.session) {
        if (act) sessionMenu->addAction(act);
    }
    if (!menus.session.isEmpty()) sessionMenu->addSeparator();
    sessionMenu->addAction(c->startAction);

    QMenu* fileMenu = c->menuBar->addMenu(text("文件"));
    fileMenu->addAction(c->openLeftAction);
    fileMenu->addAction(c->openRightAction);
    fileMenu->addSeparator();
    fileMenu->addAction(c->exportAction);
    fileMenu->addAction(c->saveLeftEditsAction);
    fileMenu->addAction(c->saveRightEditsAction);
    fileMenu->addSeparator();
    fileMenu->addAction(c->reloadAction);
    fileMenu->addSeparator();
    c->exportPatchAction = fileMenu->addAction(text("导出二进制补丁 (.bfcpatch)..."));
    c->exportPatchAction->setObjectName(QStringLiteral("binaryExportPatchAction"));
    c->exportPatchAction->setToolTip(text("将当前左右二进制文件差异导出为带校验的二进制补丁"));
    c->exportPatchAction->setEnabled(false);
    QObject::connect(c->exportPatchAction, &QAction::triggered, page, [cb]() { cb.exportPatch(); });
    c->applyPatchAction = fileMenu->addAction(text("应用二进制补丁 (.bfcpatch)..."));
    c->applyPatchAction->setObjectName(QStringLiteral("binaryApplyPatchAction"));
    c->applyPatchAction->setToolTip(text("校验并安全应用二进制补丁到左侧或右侧文件"));
    c->applyPatchAction->setEnabled(false);
    QObject::connect(c->applyPatchAction, &QAction::triggered, page, [cb]() { cb.applyPatch(); });

    QMenu* editMenu = c->menuBar->addMenu(text("编辑"));
    editMenu->addAction(c->undoEditAction);
    editMenu->addAction(c->redoEditAction);
    editMenu->addSeparator();
    editMenu->addAction(c->copyLeftToRightAction);
    editMenu->addAction(c->copyRightToLeftAction);
    editMenu->addSeparator();
    editMenu->addAction(c->insertByteAction);
    editMenu->addAction(c->deleteByteAction);

    QMenu* searchMenu = c->menuBar->addMenu(text("搜索"));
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
    c->navBackAction = searchMenu->addAction(text("后退到上一个偏移"));
    c->navBackAction->setObjectName(QStringLiteral("binaryNavBackAction"));
    c->navBackAction->setShortcut(QKeySequence(QStringLiteral("Alt+Left")));
    c->navBackAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    c->navBackAction->setEnabled(false);
    QObject::connect(c->navBackAction, &QAction::triggered, page, [cb]() { cb.navBack(); });
    c->navForwardAction = searchMenu->addAction(text("前进到下一个偏移"));
    c->navForwardAction->setObjectName(QStringLiteral("binaryNavForwardAction"));
    c->navForwardAction->setShortcut(QKeySequence(QStringLiteral("Alt+Right")));
    c->navForwardAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    c->navForwardAction->setEnabled(false);
    QObject::connect(c->navForwardAction, &QAction::triggered, page, [cb]() { cb.navForward(); });

    QMenu* viewMenu = c->menuBar->addMenu(text("视图"));
    viewMenu->addAction(c->differencesOnlyAction);
    viewMenu->addAction(c->showAsciiAction);
    viewMenu->addAction(c->viewReportAction);

    QMenu* toolsMenu = c->menuBar->addMenu(text("工具"));
    toolsMenu->addAction(c->swapAction);
    if (menus.settings) {
        toolsMenu->addSeparator();
        toolsMenu->addAction(menus.settings);
    }
    if (!menus.help.isEmpty()) {
        QMenu* helpMenu = c->menuBar->addMenu(text("帮助"));
        for (QAction* act : menus.help) {
            if (act) helpMenu->addAction(act);
        }
    }
    c->menuBar->hide();
    c->menuBar->setMaximumHeight(0);
}

void buildLayout(QWidget* page, Controls* c)
{
    auto* binaryStatus = new workflowux::ShellStatus(text("请选择左右两个二进制文件"), page);
    c->progressBar = binaryStatus->progressBar();
    c->statusLabel = binaryStatus->messageLabel();
    c->comparedLabel = binaryStatus->addMetric(text("已比对"), text("-"));
    c->speedLabel = binaryStatus->addMetric(text("速度"), text("-"));
    c->diffCountLabel = binaryStatus->addMetric(text("差异"), text("0"));
    c->elapsedLabel = binaryStatus->addMetric(text("耗时"), text("0 s"));
    c->progressBar->setRange(0, 1000);
    c->progressBar->setValue(0);
    c->progressBar->setTextVisible(true);
    c->progressBar->setMinimumHeight(22);
    c->progressBar->setMinimumWidth(120);
    c->progressBar->setMaximumWidth(180);
    c->progressBar->setFormat(text("进度 0% · 等待比较"));
    c->progressBar->setObjectName(QStringLiteral("binaryProgressBar"));
    c->comparedLabel->setObjectName(QStringLiteral("binaryComparedLabel"));
    c->speedLabel->setObjectName(QStringLiteral("binarySpeedLabel"));
    c->diffCountLabel->setObjectName(QStringLiteral("binaryDiffCountLabel"));
    c->elapsedLabel->setObjectName(QStringLiteral("binaryElapsedLabel"));
    c->statusLabel->setObjectName(QStringLiteral("binaryStatusLabel"));
    c->statusLabel->setProperty("statusRole", true);
    binaryStatus->addProgressAction(c->cancelButton);

    auto* pathFrame = new QFrame(page);
    pathFrame->setObjectName(QStringLiteral("pathFrame"));
    pathFrame->setProperty("sessionSection", QStringLiteral("pathBar"));
    pathFrame->setFixedHeight(34);
    auto* pathLayout = new QHBoxLayout(pathFrame);
    pathLayout->setContentsMargins(4, 2, 4, 2);
    pathLayout->setSpacing(8);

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
    workflowux::configurePathField(leftBadge, c->leftFileEdit, c->leftFileButton, text("左侧二进制文件路径"));
    leftPathLayout->addWidget(leftBadge);
    leftPathLayout->addWidget(c->leftFileEdit, 1);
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
    workflowux::configurePathField(rightBadge, c->rightFileEdit, c->rightFileButton, text("右侧二进制文件路径"));
    rightPathLayout->addWidget(rightBadge);
    rightPathLayout->addWidget(c->rightFileEdit, 1);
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
    workflowux::setDisclosureButton(c->parameterToggle, false, text("参数与规则"));

    c->parameterSummary = new QLabel(text("全文件 · 16 字节/行 · 64 MB · 自动显示差异"), page);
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
    commandLayout->addButton(c->parameterToggle, ResponsiveCommandBar::Essential, text("规则"));
    commandLayout->addSeparator(ResponsiveCommandBar::Secondary);
    commandLayout->addButton(makeBarButton(QStringLiteral("binaryPrevButton"), c->previousAction), ResponsiveCommandBar::Essential, text("上一处"));
    commandLayout->addButton(makeBarButton(QStringLiteral("binaryNextButton"), c->nextAction), ResponsiveCommandBar::Essential, text("下一处"));
    commandLayout->addButton(makeBarButton(QStringLiteral("binaryCopyRightButton"), c->copyLeftToRightAction), ResponsiveCommandBar::Secondary, text("复制到右"));
    commandLayout->addButton(makeBarButton(QStringLiteral("binaryCopyLeftButton"), c->copyRightToLeftAction), ResponsiveCommandBar::Secondary, text("复制到左"));
    commandLayout->addSeparator(ResponsiveCommandBar::Secondary);
    commandLayout->addButton(makeBarButton(QStringLiteral("binarySwapButton"), c->swapAction), ResponsiveCommandBar::Secondary, text("互换"));
    commandLayout->addButton(makeBarButton(QStringLiteral("binaryReloadButton"), c->reloadAction), ResponsiveCommandBar::Essential, text("重新比较"));
    commandLayout->addAuxiliaryWidget(c->parameterSummary, ResponsiveCommandBar::WideOnly);
    c->startButton->hide();
    c->cancelButton->hide();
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
    tab1Lay->addWidget(SessionRulesDialog::createGroupCard(text("偏移范围与长度"), {
        makeRow({new QLabel(text("A 起始")), c->leftStartEdit, new QLabel(text("B 起始")), c->rightStartEdit, new QLabel(text("长度")), c->compareLengthEdit})
    }, parameterFrame));
    tab1Lay->addWidget(SessionRulesDialog::createGroupCard(text("分块与行宽"), {
        makeRow({new QLabel(text("行宽")), c->lineBytesEdit, new QLabel(text("块 MB")), c->blockSizeEdit})
    }, parameterFrame));

    auto* tab2 = new QWidget(page);
    auto* tab2Lay = new QVBoxLayout(tab2);
    tab2Lay->setContentsMargins(0, 0, 0, 0);
    tab2Lay->setSpacing(10);
    tab2Lay->addWidget(SessionRulesDialog::createGroupCard(text("差异上限与视图"), {
        makeRow({new QLabel(text("差异上限")), c->maxDiffEdit, c->showAllDiffCheck, c->stopAtMaxCheck}),
        makeRow({c->showAsciiCheck})
    }, tab2));

    auto* legendFrame = new QFrame(tab2);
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
    c->viewModeLabel = new QLabel(text("显示：全部内容"), legendFrame);
    c->viewModeLabel->setObjectName(QStringLiteral("viewModeLabel"));
    legendLayout->addWidget(c->viewModeLabel);
    tab2Lay->addWidget(SessionRulesDialog::createGroupCard(text("图例说明"), {legendFrame}, tab2));

    c->rulesDialog = new SessionRulesDialog(text("二进制比较参数与规则"), page);
    c->rulesDialog->setObjectName(QStringLiteral("binaryRulesDialog"));
    c->rulesDialog->addTab(text("范围与分块"), parameterFrame);
    c->rulesDialog->addTab(text("显示与上限"), tab2);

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
    c->leftHexEdit->setAccessibleName(text("左侧二进制十六进制结果"));
    c->rightHexEdit->setAccessibleName(text("右侧二进制十六进制结果"));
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
    c->emptyOverlay->setTitle(text("开始二进制比较"));
    c->emptyOverlay->setDescription(text("拖入两个任意本地文件（支持 >100 GB 有界流式十六进制对比与字节编辑）"));
    c->emptyOverlay->setAction(text("选择左侧文件"), [c]() {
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

    auto* sessionHeader = new workflowux::CompareShellHeader(ruleFrame, pathFrame, page);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, binaryStatus, page);
    auto* rootLayout = new QVBoxLayout(page);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    rootLayout->setMenuBar(c->menuBar);
    rootLayout->addWidget(shell, 1);
}

void updateParameterSummary(const Controls& c, bool autoLineBytes, int effectiveLineBytes)
{
    if (!c.parameterSummary) return;
    const QString range = c.compareLengthEdit->text().trimmed() == QLatin1String("0")
        ? text("全文件")
        : text("长度 ") + c.compareLengthEdit->text().trimmed();
    const QString limit = c.showAllDiffCheck->isChecked()
        ? text("保留全部差异")
        : (c.stopAtMaxCheck->isChecked()
               ? text("快速扫描，保留前 ") + c.maxDiffEdit->text().trimmed()
               : text("自动显示差异"));
    const QString lineLabel = autoLineBytes
        ? text("%1 字节/行（自动）").arg(effectiveLineBytes)
        : c.lineBytesEdit->text().trimmed() + text(" 字节/行");
    const QString summary = range
        + text(" · ") + lineLabel
        + text(" · ") + c.blockSizeEdit->text().trimmed()
        + text(" MB · ") + limit;
    c.parameterSummary->setText(summary);
    c.parameterSummary->setToolTip(summary);
}

void updateBinaryInfo(const Controls& c, int effectiveLineBytes)
{
    const auto describeFile = [effectiveLineBytes](const QString& path, const QString& emptyText) {
        const QString trimmed = path.trimmed();
        if (trimmed.isEmpty()) return emptyText;
        const QFileInfo info(trimmed);
        if (!info.exists() || !info.isFile()) return emptyText + text(" · 文件不存在");
        return info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
            + text("   ") + formatutils::formatBytes(static_cast<quint64>(info.size()), formatutils::ByteUnitStyle::Short)
            + text("（") + QLocale().toString(info.size()) + text(" B）")
            + text("   二进制   ") + QString::number(effectiveLineBytes) + text(" 字节/行");
    };
    const auto describeTooltip = [](const QString& path, const QString& summary) {
        const QFileInfo info(path.trimmed());
        if (!info.exists() || !info.isFile()) return summary;
        return summary + text("（精确 %1 字节）").arg(QLocale().toString(info.size()));
    };
    const QString leftDesc = describeFile(c.leftFileEdit->text(), text("A：选择文件后显示时间、大小和行宽"));
    const QString rightDesc = describeFile(c.rightFileEdit->text(), text("B：选择文件后显示时间、大小和行宽"));
    c.leftPaneInfoLabel->setText(leftDesc);
    c.rightPaneInfoLabel->setText(rightDesc);
    c.leftPaneInfoLabel->setToolTip(describeTooltip(c.leftFileEdit->text(), leftDesc));
    c.rightPaneInfoLabel->setToolTip(describeTooltip(c.rightFileEdit->text(), rightDesc));
}

void applyThemeAndFont(Controls* c, int hexFontSizeOverride)
{
    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    QPalette overviewPalette = c->diffOverview->palette();
    overviewPalette.setColor(QPalette::Base, tk.surface);
    overviewPalette.setColor(QPalette::AlternateBase, tk.elevated);
    overviewPalette.setColor(QPalette::Mid, tk.border);
    overviewPalette.setColor(QPalette::Highlight, tk.accent);
    c->diffOverview->setPalette(overviewPalette);
    const QColor diffSwatch = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor diffMarker = dark ? diffSwatch.lighter(155) : diffSwatch.darker(145);
    const QColor currentMarker = tk.accent;
    c->diffOverview->setDifferenceColors(diffMarker, currentMarker);
    c->diffOverview->update();

    if (c->legendEqualLabel) {
        c->legendEqualLabel->setText(QStringLiteral("<span style='color:%1;'>■</span> ").arg(tk.textSecondary.name()) + text("相同"));
    }
    if (c->legendDiffLabel) {
        c->legendDiffLabel->setText(QStringLiteral("<span style='color:%1;'>■</span> ").arg(diffMarker.name()) + text("差异"));
    }
    if (c->legendCurrentLabel) {
        c->legendCurrentLabel->setText(QStringLiteral("<span style='color:%1;'>■</span> ").arg(currentMarker.name()) + text("当前差异"));
    }
    if (c->legendBookmarkLabel) {
        const QColor bmColor = apptheme::bookmarkColor(apptheme::isDark());
        c->legendBookmarkLabel->setText(QStringLiteral("<span style='color:%1;'>◆</span> ").arg(bmColor.name()) + text("书签"));
    }
    const QFont f = hexFontSizeOverride >= 8 ? apptheme::monoFont(hexFontSizeOverride) : apptheme::monoFont();
    c->leftHexEdit->setFont(f);
    c->rightHexEdit->setFont(f);
    c->leftHexEdit->viewport()->update();
    c->rightHexEdit->viewport()->update();
    c->inspectorBar->applyPreferences();
}

int recommendedLineBytes(HexViewWidget* leftHex, bool showAscii)
{
    if (!leftHex || !leftHex->viewport()) return 16;
    const int vpWidth = leftHex->viewport()->width();
    if (vpWidth <= 0) return 16;
    const int charW = hexview_detail::hexCellStep(leftHex->font());
    const int bytePitch = hexview_detail::hexBytePitch(charW);
    const int baseFixed = 6 + hexview_detail::hexBookmarkMargin(charW)
        + 8 * charW + hexview_detail::hexAddressGap(charW) + 18;
    for (int candidate : {32, 24, 16}) {
        const int groupGap = hexview_detail::hexGroupGap(candidate, charW);
        const int asciiPart = showAscii ? (hexview_detail::asciiSeparatorGap(charW) + candidate * charW) : 0;
        if (vpWidth >= baseFixed + candidate * bytePitch + groupGap + asciiPart) {
            return candidate;
        }
    }
    return 16;
}

bool parseU64(const QLineEdit* edit, const QString& name, quint64* value, QString* error)
{
    bool ok = false;
    *value = edit->text().trimmed().toULongLong(&ok, 10);
    if (!ok) {
        if (error) *error = name + text("必须是非负整数。");
        return false;
    }
    return true;
}

bool buildCompareOptions(const Controls& c, bincompare::CompareOptions* options, QString* error)
{
    quint64 value = 0;
    if (!parseU64(c.leftStartEdit, text("A 起始位置"), &value, error)) return false;
    options->startOffsetA = value;
    if (!parseU64(c.rightStartEdit, text("B 起始位置"), &value, error)) return false;
    options->startOffsetB = value;
    if (!parseU64(c.compareLengthEdit, text("比对长度"), &value, error)) return false;
    options->compareLength = value;
    if (!parseU64(c.lineBytesEdit, text("每行字节数"), &value, error)) return false;
    if (value == 0 || value > 256) {
        if (error) *error = text("每行字节数必须在 1 到 256 之间。");
        return false;
    }
    if (!parseU64(c.blockSizeEdit, text("读取块大小 MB"), &value, error)) return false;
    if (value == 0 || value > 1024) {
        if (error) *error = text("读取块大小必须在 1 到 1024 MB 之间。");
        return false;
    }
    options->bufferSize = static_cast<std::size_t>(value * 1024ull * 1024ull);
    options->progressIntervalBytes = static_cast<std::uint64_t>(options->bufferSize);
    if (c.showAllDiffCheck->isChecked()) {
        options->maxDifferences = 0;
        options->stopAfterMaxDifferences = false;
    } else {
        if (!parseU64(c.maxDiffEdit, text("最大差异段"), &value, error)) return false;
        if (value == 0) {
            if (error) *error = text("最大差异段必须大于 0，或勾选“显示全部差异段”。");
            return false;
        }
        if (value > static_cast<quint64>((std::numeric_limits<std::size_t>::max)())) {
            if (error) *error = text("最大差异段过大。");
            return false;
        }
        options->maxDifferences = static_cast<std::size_t>(value);
        options->stopAfterMaxDifferences = c.stopAtMaxCheck->isChecked();
    }
    options->sampleBytes = 64;
    options->buildFullOverview = true;
    return true;
}

void updateProgressLabels(const Controls& c,
                          binaryreport::Status status,
                          const bincompare::CompareOptions& lastOptions,
                          quint64 lastSizeA,
                          quint64 lastSizeB,
                          bool lastMaxDiffReached,
                          qint64 elapsedMs,
                          quint64 totalBytes,
                          quint64 bytesCompared,
                          quint64 differencesFound)
{
    if (totalBytes > 0) {
        const quint64 value = qMin<quint64>(status == binaryreport::Running ? 999 : 1000,
                                            bytesCompared * 1000 / totalBytes);
        c.progressBar->setValue(static_cast<int>(value));
        c.comparedLabel->setText(formatutils::formatBytes(bytesCompared, formatutils::ByteUnitStyle::Short)
                                 + text(" / ") + formatutils::formatBytes(totalBytes, formatutils::ByteUnitStyle::Short));
        c.comparedLabel->setToolTip(text("已比对 %1 / %2 字节")
                                        .arg(QLocale().toString(bytesCompared),
                                             QLocale().toString(totalBytes)));
    } else {
        c.progressBar->setValue(0);
        c.comparedLabel->setText(formatutils::formatBytes(bytesCompared, formatutils::ByteUnitStyle::Short));
        c.comparedLabel->setToolTip(text("已比对 %1 字节").arg(QLocale().toString(bytesCompared)));
    }
    if (status == binaryreport::CompletedEqual || status == binaryreport::CompletedDifferent) {
        c.progressBar->setValue(c.progressBar->maximum());
    }
    const double seconds = qMax(0.001, static_cast<double>(elapsedMs) / 1000.0);
    const double mbPerSecond = (bytesCompared / 1024.0 / 1024.0) / seconds;
    c.speedLabel->setText(QString::number(mbPerSecond, 'f', 2) + text(" MB/s"));
    c.diffCountLabel->setText(lastMaxDiffReached && !lastOptions.stopAfterMaxDifferences
                                  ? (QString::number(differencesFound) + QLatin1Char('+'))
                                  : QString::number(differencesFound));
    c.diffCountLabel->setToolTip(
        lastMaxDiffReached && !lastOptions.stopAfterMaxDifferences
            ? text("已保留前 %1 处详细差异；左侧概览条已展示全文件 0%–100% 差异分布").arg(differencesFound)
            : text("共 %1 处差异段").arg(differencesFound));
    c.elapsedLabel->setText(QString::number(seconds, 'f', 1) + text(" s"));
    QString lengthDiffText;
    if (lastOptions.compareLength == 0 && status == binaryreport::Running) {
        const quint64 remainA = lastOptions.startOffsetA <= lastSizeA ? lastSizeA - lastOptions.startOffsetA : 0;
        const quint64 remainB = lastOptions.startOffsetB <= lastSizeB ? lastSizeB - lastOptions.startOffsetB : 0;
        const quint64 shorter = qMin(remainA, remainB);
        const quint64 longer = qMax(remainA, remainB);
        if (longer > shorter) {
            lengthDiffText = text("，长度差异 ") + formatutils::formatBytes(longer - shorter, formatutils::ByteUnitStyle::Short)
                + text(" 将在完成时标记");
        }
    }
    const int percent = c.progressBar->maximum() > 0 ? c.progressBar->value() * 100 / c.progressBar->maximum() : 0;
    QString fmt;
    switch (status) {
    case binaryreport::Running: fmt = text("比较中 %p%"); break;
    case binaryreport::CompletedEqual:
    case binaryreport::CompletedDifferent: fmt = text("已完成 %p%"); break;
    case binaryreport::StoppedAtLimit: fmt = text("已提前停止 %p%"); break;
    case binaryreport::Canceled: fmt = text("已取消 %p%"); break;
    case binaryreport::Failed: fmt = text("比较失败 %p%"); break;
    }
    c.progressBar->setFormat(fmt);
    c.progressBar->setToolTip(totalBytes > 0
        ? text("进度 %1% · 已比对 %2，速度 %3，差异 %4，耗时 %5%6")
              .arg(percent).arg(c.comparedLabel->text(), c.speedLabel->text(),
                                c.diffCountLabel->text(), c.elapsedLabel->text(), lengthDiffText)
        : text("进度 %1% · 已比对 %2，速度 %3，差异 %4，耗时 %5")
              .arg(percent).arg(formatutils::formatBytes(bytesCompared, formatutils::ByteUnitStyle::Short), c.speedLabel->text(),
                                c.diffCountLabel->text(), c.elapsedLabel->text()));
}

void applyRunningState(Controls* c,
                       const BinaryCompareRunner* runner,
                       bool running,
                       bool hasUnsavedEdits)
{
    c->leftHexEdit->setEditingEnabled(!running);
    c->rightHexEdit->setEditingEnabled(!running);
    for (QWidget* w : {static_cast<QWidget*>(c->leftFileEdit), static_cast<QWidget*>(c->rightFileEdit),
                       static_cast<QWidget*>(c->leftFileButton), static_cast<QWidget*>(c->rightFileButton),
                       static_cast<QWidget*>(c->leftStartEdit), static_cast<QWidget*>(c->rightStartEdit),
                       static_cast<QWidget*>(c->compareLengthEdit), static_cast<QWidget*>(c->lineBytesEdit),
                       static_cast<QWidget*>(c->blockSizeEdit), static_cast<QWidget*>(c->showAllDiffCheck),
                       static_cast<QWidget*>(c->showAsciiCheck)}) {
        w->setEnabled(!running);
    }
    c->maxDiffEdit->setEnabled(!running && !c->showAllDiffCheck->isChecked());
    c->stopAtMaxCheck->setEnabled(!running && !c->showAllDiffCheck->isChecked());
    c->differencesOnlyAction->setEnabled(!running && !runner->differences().isEmpty());
    c->saveLeftEditsAction->setEnabled(!running && c->leftHexEdit->hasEdits());
    c->saveRightEditsAction->setEnabled(!running && c->rightHexEdit->hasEdits());
    const bool hasLoaded = !runner->lastLeftPath().isEmpty()
        || c->leftHexEdit->hasLoadedFile() || c->rightHexEdit->hasLoadedFile();
    if (c->emptyOverlay) {
        c->emptyOverlay->setVisible(!running && !hasLoaded);
    }
    c->insertByteAction->setEnabled(!running && hasLoaded);
    c->deleteByteAction->setEnabled(!running && hasLoaded);
    c->undoEditAction->setEnabled(!running && (c->leftHexEdit->canUndoEdit() || c->rightHexEdit->canUndoEdit()));
    c->redoEditAction->setEnabled(!running && (c->leftHexEdit->canRedoEdit() || c->rightHexEdit->canRedoEdit()));
    const bool canCopy = !running && c->leftHexEdit->hasLoadedFile() && c->rightHexEdit->hasLoadedFile();
    c->copyLeftToRightAction->setEnabled(canCopy);
    c->copyRightToLeftAction->setEnabled(canCopy);
    c->startAction->setEnabled(!running);
    c->cancelButton->setVisible(running);
    c->cancelAction->setEnabled(running);
    c->swapAction->setEnabled(!running);
    c->jumpAction->setEnabled(!running && !runner->lastLeftPath().isEmpty());
    const bool hasCurrentResult = !runner->binaryResultStale() && runner->lastReportStatus() != binaryreport::Running;
    c->viewReportAction->setEnabled(!running && hasCurrentResult && !runner->lastLeftPath().isEmpty());
    c->exportAction->setEnabled(!running && hasCurrentResult && !runner->lastLeftPath().isEmpty());
    const bool canSearchSavedFiles = !running && !runner->binaryResultStale()
        && !hasUnsavedEdits && !runner->lastLeftPath().isEmpty();
    const bool hasHit = runner->hasSearchResult() && !runner->searchPattern().isEmpty();
    c->findAction->setEnabled(!running && hasLoaded);
    c->findNextAction->setEnabled(!running && hasHit);
    c->findPreviousAction->setEnabled(!running && hasHit);
    c->replaceAction->setEnabled(!running && hasLoaded);
    c->replaceAllAction->setEnabled(canSearchSavedFiles && hasHit);
    c->searchBar->setBusy(running);
    c->searchBar->setReplaceActionsEnabled(hasHit, running);
    c->toggleBookmarkAction->setEnabled(!running && runner->hasCurrentLogicalOffset());
    c->previousBookmarkAction->setEnabled(!running && !runner->bookmarks().isEmpty());
    c->nextBookmarkAction->setEnabled(!running && !runner->bookmarks().isEmpty());
    c->clearBookmarksAction->setEnabled(!running && !runner->bookmarks().isEmpty());
    const bool hasBoth = !c->leftFileEdit->text().trimmed().isEmpty() && !c->rightFileEdit->text().trimmed().isEmpty();
    const bool hasAny = !c->leftFileEdit->text().trimmed().isEmpty() || !c->rightFileEdit->text().trimmed().isEmpty();
    if (c->exportPatchAction) c->exportPatchAction->setEnabled(!running && hasBoth && !hasUnsavedEdits);
    if (c->applyPatchAction) c->applyPatchAction->setEnabled(!running && hasAny && !hasUnsavedEdits);
    if (c->navBackAction) c->navBackAction->setEnabled(!running && runner->canNavigateBack());
    if (c->navForwardAction) c->navForwardAction->setEnabled(!running && runner->canNavigateForward());
}

QJsonObject buildSessionState(const Controls& c, const BinaryCompareRunner* runner)
{
    QJsonObject state;
    state.insert(QStringLiteral("binaryLeftPath"), c.leftFileEdit->text());
    state.insert(QStringLiteral("binaryRightPath"), c.rightFileEdit->text());
    state.insert(QStringLiteral("binaryStartOffsetA"), c.leftStartEdit->text());
    state.insert(QStringLiteral("binaryStartOffsetB"), c.rightStartEdit->text());
    state.insert(QStringLiteral("binaryCompareLength"), c.compareLengthEdit->text());
    state.insert(QStringLiteral("binaryLineBytes"), c.lineBytesEdit->text());
    state.insert(QStringLiteral("binaryBlockSizeMb"), c.blockSizeEdit->text());
    state.insert(QStringLiteral("maxDifferences"), c.maxDiffEdit->text());
    state.insert(QStringLiteral("showAllDifferences"), c.showAllDiffCheck->isChecked());
    state.insert(QStringLiteral("stopAtMaxDifferences"), c.stopAtMaxCheck->isChecked());
    QJsonArray bookmarks;
    for (quint64 b : runner->bookmarks()) bookmarks.append(QString::number(b));
    state.insert(QStringLiteral("binaryBookmarks"), bookmarks);
    return state;
}

void restoreSessionState(Controls* c,
                         BinaryCompareRunner* runner,
                         const QJsonObject& state,
                         bool* autoLineBytes)
{
    c->leftFileEdit->setText(state.value(QStringLiteral("binaryLeftPath")).toString());
    c->rightFileEdit->setText(state.value(QStringLiteral("binaryRightPath")).toString());
    if (state.contains(QStringLiteral("binaryStartOffsetA"))) c->leftStartEdit->setText(state.value(QStringLiteral("binaryStartOffsetA")).toString());
    if (state.contains(QStringLiteral("binaryStartOffsetB"))) c->rightStartEdit->setText(state.value(QStringLiteral("binaryStartOffsetB")).toString());
    if (state.contains(QStringLiteral("binaryCompareLength"))) c->compareLengthEdit->setText(state.value(QStringLiteral("binaryCompareLength")).toString());
    if (state.contains(QStringLiteral("binaryLineBytes"))) {
        const QString saved = state.value(QStringLiteral("binaryLineBytes")).toString();
        c->lineBytesEdit->setText(saved);
        bool ok = false;
        const int parsed = saved.trimmed().toInt(&ok);
        if (autoLineBytes) *autoLineBytes = (!ok || parsed == 16);
    }
    if (state.contains(QStringLiteral("binaryBlockSizeMb"))) c->blockSizeEdit->setText(state.value(QStringLiteral("binaryBlockSizeMb")).toString());
    if (state.contains(QStringLiteral("maxDifferences"))) c->maxDiffEdit->setText(state.value(QStringLiteral("maxDifferences")).toString());
    if (state.contains(QStringLiteral("showAllDifferences"))) c->showAllDiffCheck->setChecked(state.value(QStringLiteral("showAllDifferences")).toBool());
    if (state.contains(QStringLiteral("stopAtMaxDifferences"))) c->stopAtMaxCheck->setChecked(state.value(QStringLiteral("stopAtMaxDifferences")).toBool());
    QVector<quint64> marks;
    for (const QJsonValue& v : state.value(QStringLiteral("binaryBookmarks")).toArray()) marks.append(v.toString().toULongLong());
    runner->setBookmarks(marks);
    runner->setRestoreBookmarks(!marks.isEmpty());
}

} // namespace binarywidgets
