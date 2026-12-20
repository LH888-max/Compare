#include "binarycomparepage.h"
#include "apptheme.h"
#include "asynctaskhost.h"
#include "binarysession.h"
#include "comparesession.h"
#include "diffoverviewwidget.h"
#include "filecomparer.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "hexviewwidget_internal.h"
#include <QResizeEvent>
#include "responsivecommandbar.h"

#include <QAction>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include "settingsstore.h"
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyle>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace {

inline QString text(const char* utf8)
{
    return QString::fromUtf8(utf8);
}

} // namespace

void BinaryComparePage::buildMenus(const workflowux::AppMenus& menus)
{
    openLeftAction_ = new QAction(text("打开左侧"), this);
    openRightAction_ = new QAction(text("打开右侧"), this);
    startAction_ = new QAction(text("重新比较"), this);
    cancelAction_ = new QAction(text("取消"), this);
    reloadAction_ = new QAction(text("重新比较"), this);
    nextAction_ = new QAction(text("下一处"), this);
    previousAction_ = new QAction(text("上一处"), this);
    allAction_ = new QAction(text("全部"), this);
    differencesOnlyAction_ = new QAction(text("仅显示差异"), this);
    rulesAction_ = new QAction(text("规则"), this);
    formatAction_ = new QAction(text("格式"), this);
    swapAction_ = new QAction(text("左右互换"), this);
    copyLeftToRightAction_ = new QAction(text("复制到右侧 (L→R)"), this);
    copyRightToLeftAction_ = new QAction(text("复制到左侧 (R→L)"), this);
    showAsciiAction_ = new QAction(text("显示 ASCII 列"), this);
    jumpAction_ = new QAction(text("跳转到偏移"), this);
    viewReportAction_ = new QAction(text("查看差异报告"), this);
    exportAction_ = new QAction(text("导出差异报告"), this);
    findAction_ = new QAction(text("查找字节/文本"), this);
    findNextAction_ = new QAction(text("查找下一个"), this);
    findPreviousAction_ = new QAction(text("查找上一个"), this);
    replaceAction_ = new QAction(text("替换当前匹配"), this);
    replaceAllAction_ = new QAction(text("全部替换当前搜索"), this);
    toggleBookmarkAction_ = new QAction(text("切换书签"), this);
    previousBookmarkAction_ = new QAction(text("上一个书签"), this);
    nextBookmarkAction_ = new QAction(text("下一个书签"), this);
    clearBookmarksAction_ = new QAction(text("清空书签"), this);
    saveLeftEditsAction_ = new QAction(text("保存左侧字节修改"), this);
    saveRightEditsAction_ = new QAction(text("保存右侧字节修改"), this);
    insertByteAction_ = new QAction(text("插入 00 字节"), this);
    deleteByteAction_ = new QAction(text("删除当前字节"), this);
    undoEditAction_ = new QAction(text("撤销字节修改"), this);
    redoEditAction_ = new QAction(text("重做字节修改"), this);

    const auto describeAction = [](QAction* action, const QString& objectName,
                                   const QString& description) {
        action->setObjectName(objectName);
        action->setToolTip(description);
        action->setStatusTip(description);
        action->setWhatsThis(description);
    };
    describeAction(openLeftAction_, QStringLiteral("binaryOpenLeftAction"),
                   text("打开或替换左侧文件。"));
    describeAction(openRightAction_, QStringLiteral("binaryOpenRightAction"),
                   text("打开或替换右侧文件。"));
    describeAction(startAction_, QStringLiteral("binaryStartAction"),
                   text("按当前路径和规则重新比较；选择两个文件后会自动比较，也可按 F5。"));
    describeAction(cancelAction_, QStringLiteral("binaryCancelAction"),
                   text("取消正在运行的后台比较；空闲时不会关闭窗口。"));
    describeAction(previousAction_, QStringLiteral("binaryPreviousDifferenceAction"),
                   text("定位到上一处已保留差异；也可按 F7。"));
    describeAction(nextAction_, QStringLiteral("binaryNextDifferenceAction"),
                   text("定位到下一处已保留差异；也可按 F8。"));
    describeAction(reloadAction_, QStringLiteral("binaryRecompareAction"),
                   text("重新比较当前左右文件；也可按 F5。"));
    describeAction(allAction_, QStringLiteral("binaryAllAction"),
                   text("显示全部已保留的二进制比较内容。"));
    describeAction(differencesOnlyAction_, QStringLiteral("differencesOnlyAction"),
                   text("只显示当前保留的差异区域。"));
    describeAction(rulesAction_, QStringLiteral("binaryRulesAction"),
                   text("规则仅包括比较范围、读取块和差异保留策略；不提供内容转换或完整文件格式表达式。"));
    describeAction(formatAction_, QStringLiteral("binaryFormatAction"),
                   text("设置每行显示 1–256 字节；不改变文件内容或比较语义。"));
    describeAction(swapAction_, QStringLiteral("binarySwapAction"),
                   text("互换左右文件及起始偏移。"));
    describeAction(copyLeftToRightAction_, QStringLiteral("binaryCopyLeftToRightAction"),
                   text("将左侧选区或当前差异块复制到右侧（支持 Ctrl+Z 撤销）。"));
    describeAction(copyRightToLeftAction_, QStringLiteral("binaryCopyRightToLeftAction"),
                   text("将右侧选区或当前差异块复制到左侧（支持 Ctrl+Z 撤销）。"));
    describeAction(viewReportAction_, QStringLiteral("viewReportAction"),
                   text("查看当前二进制比较报告。"));
    describeAction(exportAction_, QStringLiteral("binaryExportAction"),
                   text("导出范围：当前已保留的二进制差异及完整性状态"));
    replaceAction_->setObjectName(QStringLiteral("replaceAction"));
    replaceAllAction_->setObjectName(QStringLiteral("replaceAllAction"));
    saveLeftEditsAction_->setObjectName(QStringLiteral("saveLeftEditsAction"));
    saveRightEditsAction_->setObjectName(QStringLiteral("saveRightEditsAction"));
    insertByteAction_->setObjectName(QStringLiteral("insertByteAction"));
    deleteByteAction_->setObjectName(QStringLiteral("deleteByteAction"));
    undoEditAction_->setObjectName(QStringLiteral("undoEditAction"));
    redoEditAction_->setObjectName(QStringLiteral("redoEditAction"));
    toggleBookmarkAction_->setObjectName(QStringLiteral("binaryToggleBookmarkAction"));
    previousBookmarkAction_->setObjectName(QStringLiteral("binaryPreviousBookmarkAction"));
    nextBookmarkAction_->setObjectName(QStringLiteral("binaryNextBookmarkAction"));
    clearBookmarksAction_->setObjectName(QStringLiteral("binaryClearBookmarksAction"));

    workflowux::bindCustomShortcut(startAction_, QStringLiteral("recompare"), QKeySequence(Qt::Key_F5));
    workflowux::bindCustomShortcut(cancelAction_, QStringLiteral("cancelTask"), QKeySequence(Qt::Key_Escape));
    workflowux::bindCustomShortcut(previousAction_, QStringLiteral("prevDiff"), QKeySequence(Qt::Key_F7));
    workflowux::bindCustomShortcut(nextAction_, QStringLiteral("nextDiff"), QKeySequence(Qt::Key_F8));
    workflowux::bindCustomShortcut(jumpAction_, QStringLiteral("goToLine"), QKeySequence(QStringLiteral("Ctrl+G")));
    workflowux::bindCustomShortcut(findAction_, QStringLiteral("find"), QKeySequence(QStringLiteral("Ctrl+F")));
    workflowux::bindCustomShortcut(replaceAction_, QStringLiteral("replace"), QKeySequence(QStringLiteral("Ctrl+H")));
    workflowux::bindCustomShortcut(copyLeftToRightAction_, QStringLiteral("copyRight"), QKeySequence(QStringLiteral("Ctrl+Alt+Right")));
    workflowux::bindCustomShortcut(copyRightToLeftAction_, QStringLiteral("copyLeft"), QKeySequence(QStringLiteral("Ctrl+Alt+Left")));
    swapAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+S")));
    viewReportAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+R")));
    exportAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+E")));
    findNextAction_->setShortcut(QKeySequence(Qt::Key_F3));
    findPreviousAction_->setShortcut(QKeySequence(QStringLiteral("Shift+F3")));
    replaceAllAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+H")));
    toggleBookmarkAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+B")));
    previousBookmarkAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Up")));
    nextBookmarkAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Down")));
    differencesOnlyAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    insertByteAction_->setShortcut(QKeySequence(Qt::Key_Insert));
    deleteByteAction_->setShortcut(QKeySequence(Qt::Key_Delete));
    undoEditAction_->setShortcut(QKeySequence::Undo);
    redoEditAction_->setShortcut(QKeySequence::Redo);

    allAction_->setCheckable(true);
    allAction_->setChecked(true);
    differencesOnlyAction_->setCheckable(true);
    differencesOnlyAction_->setEnabled(false);
    showAsciiAction_->setCheckable(true);
    showAsciiAction_->setChecked(true);

    openLeftAction_->setIcon(apptheme::icon(apptheme::IconId::Open));
    openRightAction_->setIcon(apptheme::icon(apptheme::IconId::Open));
    startAction_->setIcon(apptheme::icon(apptheme::IconId::Play));
    cancelAction_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    previousAction_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    nextAction_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    reloadAction_->setIcon(apptheme::icon(apptheme::IconId::Reload));
    allAction_->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    differencesOnlyAction_->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    rulesAction_->setIcon(apptheme::icon(apptheme::IconId::Rules));
    formatAction_->setIcon(apptheme::icon(apptheme::IconId::Format));
    swapAction_->setIcon(apptheme::icon(apptheme::IconId::Swap));
    copyLeftToRightAction_->setIcon(apptheme::icon(apptheme::IconId::CopyRight));
    copyRightToLeftAction_->setIcon(apptheme::icon(apptheme::IconId::CopyLeft));

    for (QAction* hexAction : {insertByteAction_, deleteByteAction_, undoEditAction_, redoEditAction_}) {
        hexAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        leftHexEdit_->addAction(hexAction);
        rightHexEdit_->addAction(hexAction);
    }

    const QList<QAction*> pageActions = {
        startAction_, cancelAction_, previousAction_, nextAction_, reloadAction_,
        swapAction_, copyLeftToRightAction_, copyRightToLeftAction_, jumpAction_,
        viewReportAction_, exportAction_, findAction_, findNextAction_, findPreviousAction_,
        replaceAction_, replaceAllAction_, toggleBookmarkAction_, previousBookmarkAction_,
        nextBookmarkAction_, clearBookmarksAction_, differencesOnlyAction_
    };
    for (QAction* act : pageActions) {
        act->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        addAction(act);
    }

    connect(startAction_, &QAction::changed, startButton_, [this]() {
        startButton_->setEnabled(startAction_->isEnabled());
    });
    connect(cancelAction_, &QAction::changed, cancelButton_, [this]() {
        cancelButton_->setEnabled(cancelAction_->isEnabled());
    });
    connect(startAction_, &QAction::enabledChanged, reloadAction_, &QAction::setEnabled);

    connect(openLeftAction_, &QAction::triggered, this, &BinaryComparePage::browseLeftFile);
    connect(openRightAction_, &QAction::triggered, this, &BinaryComparePage::browseRightFile);
    connect(startAction_, &QAction::triggered, this, &BinaryComparePage::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &BinaryComparePage::cancelTask);
    connect(reloadAction_, &QAction::triggered, this, &BinaryComparePage::startCompare);
    connect(swapAction_, &QAction::triggered, this, &BinaryComparePage::swapSides);
    connect(copyLeftToRightAction_, &QAction::triggered, this, &BinaryComparePage::copyLeftToRight);
    connect(copyRightToLeftAction_, &QAction::triggered, this, &BinaryComparePage::copyRightToLeft);
    connect(jumpAction_, &QAction::triggered, this, &BinaryComparePage::jumpToOffset);
    connect(viewReportAction_, &QAction::triggered, this, &BinaryComparePage::showReport);
    connect(exportAction_, &QAction::triggered, this, &BinaryComparePage::exportReport);
    connect(findAction_, &QAction::triggered, this, [this]() { openFindBar(false); });
    connect(findNextAction_, &QAction::triggered, this, &BinaryComparePage::findNext);
    connect(findPreviousAction_, &QAction::triggered, this, &BinaryComparePage::findPrevious);
    connect(replaceAction_, &QAction::triggered, this, [this]() {
        if (!searchBar_->isVisible() || !searchBar_->isReplaceVisible()) {
            openFindBar(true);
        } else {
            replaceSearchResult();
        }
    });
    connect(replaceAllAction_, &QAction::triggered, this, &BinaryComparePage::replaceAllSearch);
    connect(toggleBookmarkAction_, &QAction::triggered, this, &BinaryComparePage::toggleBookmark);
    connect(previousBookmarkAction_, &QAction::triggered, this, &BinaryComparePage::previousBookmark);
    connect(nextBookmarkAction_, &QAction::triggered, this, &BinaryComparePage::nextBookmark);
    connect(clearBookmarksAction_, &QAction::triggered, this, &BinaryComparePage::clearBookmarks);
    connect(saveLeftEditsAction_, &QAction::triggered, this, &BinaryComparePage::saveLeftEdits);
    connect(saveRightEditsAction_, &QAction::triggered, this, &BinaryComparePage::saveRightEdits);
    connect(insertByteAction_, &QAction::triggered, this, &BinaryComparePage::insertSelectedByte);
    connect(deleteByteAction_, &QAction::triggered, this, &BinaryComparePage::deleteSelectedByte);
    connect(undoEditAction_, &QAction::triggered, this, &BinaryComparePage::undoActiveEdit);
    connect(redoEditAction_, &QAction::triggered, this, &BinaryComparePage::redoActiveEdit);
    connect(allAction_, &QAction::triggered, this, [this]() {
        differencesOnlyAction_->setChecked(false);
    });
    connect(differencesOnlyAction_, &QAction::toggled, this, [this](bool checked) {
        allAction_->setChecked(!checked);
        leftHexEdit_->setDifferencesOnly(checked);
        rightHexEdit_->setDifferencesOnly(checked);
        if (viewModeLabel_) {
            viewModeLabel_->setText(checked ? text("显示：仅差异") : text("显示：全部内容"));
        }
        diffOverview_->setViewport(leftHexEdit_->firstOffset(),
                                   leftHexEdit_->visibleByteCount());
    });
    connect(showAsciiAction_, &QAction::toggled, this, [this](bool checked) {
        if (showAsciiCheck_->isChecked() != checked) {
            showAsciiCheck_->setChecked(checked);
        }
    });
    connect(rulesAction_, &QAction::triggered, this, [this]() {
        parameterToggle_->setChecked(true);
        leftStartEdit_->setFocus();
        leftStartEdit_->selectAll();
        statusLabel_->setText(text("二进制规则仅包括起始偏移、比较长度、读取块和差异保留策略；当前不提供内容转换或完整文件格式表达式。"));
    });
    connect(formatAction_, &QAction::triggered, this, [this]() {
        parameterToggle_->setChecked(true);
        lineBytesEdit_->setFocus();
        lineBytesEdit_->selectAll();
        statusLabel_->setText(text("二进制格式仅控制每行显示 1–256 字节；改变行宽不会修改文件内容、比较范围或差异语义。"));
    });
    connect(nextAction_, &QAction::triggered, this, [this]() {
        const int index = diffOverview_->selectedIndex() + 1;
        if (index >= 0 && index < diffOverview_->differenceCount()) {
            showDifference(index);
        }
    });
    connect(previousAction_, &QAction::triggered, this, [this]() {
        const int index = diffOverview_->selectedIndex() - 1;
        if (index >= 0 && index < diffOverview_->differenceCount()) {
            showDifference(index);
        }
    });

    menuBar_ = new QMenuBar(this);
    menuBar_->setObjectName(QStringLiteral("sessionMenuBar"));
    QMenu* sessionMenu = menuBar_->addMenu(text("会话(S)"));
    for (QAction* act : menus.session) {
        if (act) sessionMenu->addAction(act);
    }
    if (!menus.session.isEmpty()) sessionMenu->addSeparator();
    sessionMenu->addAction(startAction_);

    QMenu* fileMenu = menuBar_->addMenu(text("文件(F)"));
    fileMenu->addAction(openLeftAction_);
    fileMenu->addAction(openRightAction_);
    fileMenu->addSeparator();
    fileMenu->addAction(exportAction_);
    fileMenu->addAction(saveLeftEditsAction_);
    fileMenu->addAction(saveRightEditsAction_);
    fileMenu->addSeparator();
    fileMenu->addAction(reloadAction_);

    QMenu* editMenu = menuBar_->addMenu(text("编辑(E)"));
    editMenu->addAction(undoEditAction_);
    editMenu->addAction(redoEditAction_);
    editMenu->addSeparator();
    editMenu->addAction(copyLeftToRightAction_);
    editMenu->addAction(copyRightToLeftAction_);
    editMenu->addSeparator();
    editMenu->addAction(insertByteAction_);
    editMenu->addAction(deleteByteAction_);

    QMenu* searchMenu = menuBar_->addMenu(text("搜索(R)"));
    searchMenu->addAction(nextAction_);
    searchMenu->addAction(previousAction_);
    searchMenu->addSeparator();
    searchMenu->addAction(findAction_);
    searchMenu->addAction(findNextAction_);
    searchMenu->addAction(findPreviousAction_);
    searchMenu->addAction(replaceAction_);
    searchMenu->addAction(replaceAllAction_);
    searchMenu->addSeparator();
    searchMenu->addAction(jumpAction_);
    searchMenu->addSeparator();
    searchMenu->addAction(toggleBookmarkAction_); searchMenu->addAction(previousBookmarkAction_);
    searchMenu->addAction(nextBookmarkAction_); searchMenu->addAction(clearBookmarksAction_);
    setupV63BinaryActions(fileMenu, searchMenu);

    QMenu* viewMenu = menuBar_->addMenu(text("视图(V)"));
    viewMenu->addAction(differencesOnlyAction_);
    viewMenu->addAction(showAsciiAction_);
    viewMenu->addAction(viewReportAction_);

    QMenu* toolsMenu = menuBar_->addMenu(text("工具(T)"));
    toolsMenu->addAction(swapAction_);
    if (menus.settings) {
        toolsMenu->addSeparator();
        toolsMenu->addAction(menus.settings);
    }

    if (!menus.help.isEmpty()) {
        QMenu* helpMenu = menuBar_->addMenu(text("帮助(H)"));
        for (QAction* act : menus.help) {
            if (act) helpMenu->addAction(act);
        }
    }
    menuBar_->hide();
    menuBar_->setMaximumHeight(0);
}

void BinaryComparePage::wireHexViews()
{
    auto zoomPair = [this](int delta) {
        if (delta == 0) {
            hexFontSizeOverride_ = 0;
            saveHexFontSizePreference(0);
            applyHexFont();
            return;
        }
        const int cur = leftHexEdit_->font().pointSize() > 0
            ? leftHexEdit_->font().pointSize()
            : apptheme::monoFontSize();
        const int nextSize = qBound(8, cur + delta, 24);
        hexFontSizeOverride_ = nextSize;
        saveHexFontSizePreference(nextSize);
        applyHexFont();
    };
    connect(leftHexEdit_, &HexViewWidget::fontZoomRequested, this, zoomPair);
    connect(rightHexEdit_, &HexViewWidget::fontZoomRequested, this, zoomPair);

    connect(leftHexEdit_, &HexViewWidget::contentsEdited, this, [this]() {
        binaryContentEdited();
        inspectorBar_->updateFromView(leftHexEdit_, false);
    });
    connect(rightHexEdit_, &HexViewWidget::contentsEdited, this, [this]() {
        binaryContentEdited();
        inspectorBar_->updateFromView(rightHexEdit_, true);
    });
    connect(leftHexEdit_, &HexViewWidget::copyToOtherRequested,
            this, &BinaryComparePage::copyLeftToRight);
    connect(rightHexEdit_, &HexViewWidget::copyToOtherRequested,
            this, &BinaryComparePage::copyRightToLeft);

    const auto syncEditActions = [this]() {
        const bool isRunning = busy();
        saveLeftEditsAction_->setEnabled(!isRunning && leftHexEdit_->hasEdits());
        saveRightEditsAction_->setEnabled(!isRunning && rightHexEdit_->hasEdits());
        undoEditAction_->setEnabled(!isRunning
                                    && (leftHexEdit_->canUndoEdit() || rightHexEdit_->canUndoEdit()));
        redoEditAction_->setEnabled(!isRunning
                                    && (leftHexEdit_->canRedoEdit() || rightHexEdit_->canRedoEdit()));
        emit dirtyChanged(hasUnsavedEdits());
    };
    connect(leftHexEdit_, &HexViewWidget::editStateChanged, this, [syncEditActions](bool) {
        syncEditActions();
    });
    connect(rightHexEdit_, &HexViewWidget::editStateChanged, this, [syncEditActions](bool) {
        syncEditActions();
    });

    connect(leftHexEdit_, &HexViewWidget::firstOffsetChanged, this, [this](quint64 logicalOffset) {
        if (synchronizingScroll_) return;
        synchronizingScroll_ = true;
        if (leftHexEdit_->hasAlignmentGaps()) {
            rightHexEdit_->setFirstVisualLine(leftHexEdit_->firstVisualLine());
        } else {
            rightHexEdit_->setFirstOffset(mapAtoB(logicalOffset));
        }
        synchronizingScroll_ = false;
        diffOverview_->setViewport(logicalOffset, leftHexEdit_->visibleByteCount());
        currentLogicalOffset_ = logicalOffset;
        hasCurrentLogicalOffset_ = true;
        toggleBookmarkAction_->setEnabled(!busy());
    });
    connect(rightHexEdit_, &HexViewWidget::firstOffsetChanged, this, [this](quint64 logicalOffset) {
        if (synchronizingScroll_) return;
        const quint64 leftLogicalOffset = mapBtoA(logicalOffset);
        synchronizingScroll_ = true;
        if (rightHexEdit_->hasAlignmentGaps()) {
            leftHexEdit_->setFirstVisualLine(rightHexEdit_->firstVisualLine());
        } else {
            leftHexEdit_->setFirstOffset(leftLogicalOffset);
        }
        synchronizingScroll_ = false;
        diffOverview_->setViewport(leftHexEdit_->firstOffset(), rightHexEdit_->visibleByteCount());
        currentLogicalOffset_ = leftHexEdit_->firstOffset();
        hasCurrentLogicalOffset_ = true;
        toggleBookmarkAction_->setEnabled(!busy());
    });
    connect(leftHexEdit_, &HexViewWidget::selectionChanged, this, [this](quint64 logicalOffset, quint64) {
        currentLogicalOffset_ = logicalOffset;
        hasCurrentLogicalOffset_ = true;
        toggleBookmarkAction_->setEnabled(!busy());
        inspectorBar_->updateFromView(leftHexEdit_, false);
    });
    connect(rightHexEdit_, &HexViewWidget::selectionChanged, this, [this](quint64 logicalOffset, quint64) {
        currentLogicalOffset_ = mapBtoA(logicalOffset);
        hasCurrentLogicalOffset_ = true;
        toggleBookmarkAction_->setEnabled(!busy());
        inspectorBar_->updateFromView(rightHexEdit_, true);
    });
    if (leftHexEdit_->viewport()) {
        leftHexEdit_->viewport()->installEventFilter(this);
    }
}

void BinaryComparePage::loadHexPreferences()
{
    const settingsstore::BinaryHexPreferences prefs = settingsstore::readBinaryHexPreferences();
    hexFontSizeOverride_ = prefs.fontSize;
    const int bpl = prefs.bytesPerLine;
    const bool showAscii = prefs.showAsciiColumn;

    restoringState_ = true;
    lineBytesEdit_->setText(QString::number(bpl));
    showAsciiCheck_->setChecked(showAscii);
    if (showAsciiAction_) {
        showAsciiAction_->setChecked(showAscii);
    }
    autoLineBytes_ = (bpl == 16);
    leftHexEdit_->setLineBytes(bpl);
    rightHexEdit_->setLineBytes(bpl);
    leftHexEdit_->setShowAsciiColumn(showAscii);
    rightHexEdit_->setShowAsciiColumn(showAscii);
    restoringState_ = false;
    applyHexFont();
}

void BinaryComparePage::saveHexFontSizePreference(int pointSize)
{
    settingsstore::writeBinaryHexFontSize(pointSize);
}

void BinaryComparePage::saveBytesPerLinePreference(int bytesPerLine)
{
    settingsstore::writeBinaryBytesPerLine(bytesPerLine);
}

void BinaryComparePage::saveShowAsciiPreference(bool visible)
{
    settingsstore::writeBinaryShowAsciiColumn(visible);
}

void BinaryComparePage::applyHexFont()
{
    const QFont f = hexFontSizeOverride_ >= 8
        ? apptheme::monoFont(hexFontSizeOverride_)
        : apptheme::monoFont();
    leftHexEdit_->setFont(f);
    rightHexEdit_->setFont(f);
    leftHexEdit_->viewport()->update();
    rightHexEdit_->viewport()->update();
}

void BinaryComparePage::applyPreferences()
{
    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    QPalette overviewPalette = diffOverview_->palette();
    overviewPalette.setColor(QPalette::Base, tk.surface);
    overviewPalette.setColor(QPalette::AlternateBase, tk.elevated);
    overviewPalette.setColor(QPalette::Mid, tk.border);
    overviewPalette.setColor(QPalette::Highlight, tk.accent);
    diffOverview_->setPalette(overviewPalette);
    const QColor diffSwatch = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor diffMarker = dark ? diffSwatch.lighter(155) : diffSwatch.darker(145);
    const QColor currentMarker = tk.accent;
    diffOverview_->setDifferenceColors(diffMarker, currentMarker);
    diffOverview_->update();

    if (legendEqualLabel_) {
        legendEqualLabel_->setText(
            QStringLiteral("<span style='color:%1;'>■</span> ")
                .arg(tk.textSecondary.name()) + text("相同"));
    }
    if (legendDiffLabel_) {
        legendDiffLabel_->setText(
            QStringLiteral("<span style='color:%1;'>■</span> ")
                .arg(diffMarker.name()) + text("差异"));
    }
    if (legendCurrentLabel_) {
        legendCurrentLabel_->setText(
            QStringLiteral("<span style='color:%1;'>■</span> ")
                .arg(currentMarker.name()) + text("当前差异"));
    }
    if (legendBookmarkLabel_) {
        legendBookmarkLabel_->setText(
            QStringLiteral("<span style='color:#7d5bd6;'>◆</span> ") + text("书签"));
    }

    applyHexFont();
    inspectorBar_->applyPreferences();
    workflowux::refreshCustomShortcuts(this);
}

bool BinaryComparePage::busy() const
{
    return (compareTaskHost_ && compareTaskHost_->isRunning())
        || (searchTaskHost_ && searchTaskHost_->isRunning())
        || (replaceTaskHost_ && replaceTaskHost_->isRunning());
}

bool BinaryComparePage::hasUnsavedEdits() const
{
    return (leftHexEdit_ && leftHexEdit_->hasEdits())
        || (rightHexEdit_ && rightHexEdit_->hasEdits());
}

bool BinaryComparePage::saveAllEdits()
{
    if (leftHexEdit_->hasEdits()) {
        saveLeftEdits();
    }
    if (rightHexEdit_->hasEdits()) {
        saveRightEdits();
    }
    return !hasUnsavedEdits();
}

void BinaryComparePage::discardEdits()
{
    recompareTimer_->stop();
    leftHexEdit_->clearView();
    rightHexEdit_->clearView();
    emit dirtyChanged(false);
}

bool BinaryComparePage::resolveUnsavedChanges()
{
    if (!hasUnsavedEdits()) {
        return true;
    }
    QMessageBox box(QMessageBox::Question,
                    text("保存字节修改"),
                    text("当前二进制会话包含未保存的字节修改，是否先保存？"),
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                    this);
    box.setDefaultButton(QMessageBox::Cancel);
    if (auto* btn = box.button(QMessageBox::Save)) btn->setText(text("保存"));
    if (auto* btn = box.button(QMessageBox::Discard)) btn->setText(text("放弃"));
    if (auto* btn = box.button(QMessageBox::Cancel)) btn->setText(text("取消"));
    const int chosen = box.exec();
    if (chosen == QMessageBox::Cancel) {
        return false;
    }
    if (chosen == QMessageBox::Save) {
        return saveAllEdits();
    }
    discardEdits();
    return true;
}

bool BinaryComparePage::canRecompare() const
{
    return !busy();
}

void BinaryComparePage::recompare()
{
    startCompare();
}

int BinaryComparePage::recommendedLineBytes() const
{
    if (!leftHexEdit_ || !leftHexEdit_->viewport()) {
        return 16;
    }
    const int vpWidth = leftHexEdit_->viewport()->width();
    if (vpWidth <= 0) {
        return 16;
    }
    const int charW = hexview_detail::hexCellStep(leftHexEdit_->font());
    const int digits = 8;
    const int bytePitch = hexview_detail::hexBytePitch(charW);
    const int baseFixed = 6 + hexview_detail::hexBookmarkMargin(charW)
        + digits * charW + hexview_detail::hexAddressGap(charW) + 18;
    const bool showAscii = showAsciiCheck_ && showAsciiCheck_->isChecked();
    for (int candidate : {32, 24, 16}) {
        const int groupGap = hexview_detail::hexGroupGap(candidate, charW);
        const int asciiPart = showAscii
            ? (hexview_detail::asciiSeparatorGap(charW) + candidate * charW)
            : 0;
        const int needed = baseFixed + candidate * bytePitch + groupGap + asciiPart;
        if (vpWidth >= needed) {
            return candidate;
        }
    }
    return 16;
}

int BinaryComparePage::effectiveLineBytes() const
{
    if (autoLineBytes_) {
        return recommendedLineBytes();
    }
    bool ok = false;
    const int val = lineBytesEdit_->text().trimmed().toInt(&ok);
    return (ok && val >= 1 && val <= 256) ? val : 16;
}

void BinaryComparePage::applyAutoLineBytes()
{
    if (!autoLineBytes_ || !leftHexEdit_ || !rightHexEdit_) {
        return;
    }
    const int rec = recommendedLineBytes();
    if (leftHexEdit_->bytesPerLine() != rec || rightHexEdit_->bytesPerLine() != rec) {
        leftHexEdit_->setLineBytes(rec);
        rightHexEdit_->setLineBytes(rec);
        updateBinaryInfo();
        if (parameterSummary_) {
            const QString range = compareLengthEdit_->text().trimmed() == QLatin1String("0")
                ? text("全文件")
                : text("长度 ") + compareLengthEdit_->text().trimmed();
            const QString limit = showAllDiffCheck_->isChecked()
                ? text("保留全部差异")
                : (stopAtMaxCheck_->isChecked()
                       ? text("快速扫描，保留前 ") + maxDiffEdit_->text().trimmed()
                       : text("自动显示差异"));
            const QString summary = range
                + text(" · %1 字节/行（自动） · ").arg(rec)
                + blockSizeEdit_->text().trimmed() + text(" MB · ") + limit;
            parameterSummary_->setText(summary);
            parameterSummary_->setToolTip(summary);
        }
    }
}

void BinaryComparePage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    applyAutoLineBytes();
}

bool BinaryComparePage::eventFilter(QObject* watched, QEvent* event)
{
    if (event && event->type() == QEvent::Resize
        && leftHexEdit_ && watched == leftHexEdit_->viewport()) {
        applyAutoLineBytes();
    }
    return QWidget::eventFilter(watched, event);
}
