#include "foldermergepage.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "emptystateoverlay.h"
#include "foldercopy.h"
#include "formatregistry.h"
#include "pairedresultview_overview.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "smoothscroll.h"
#include "toggleswitch.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QShortcut>
#include <QSizePolicy>
#include <QTableView>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

namespace {


QLineEdit* pathEdit(QWidget* parent, const QString& value)
{
    QLineEdit* edit = new QLineEdit(parent);
    edit->setText(value);
    edit->setMinimumWidth(120);
    return edit;
}

bool looksNonTextMergeFile(const QString& path)
{
    if (path.isEmpty()) return false;
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == QLatin1String("docx") || ext == QLatin1String("pdf")
        || ext == QLatin1String("xlsx") || ext == QLatin1String("xlsm")
        || ext == QLatin1String("ods") || ext == QLatin1String("xls")) {
        return true;
    }
    const QString route = formatregistry::routeWorkflow(path, path);
    if (route != QLatin1String("text") && route != QLatin1String("table")) {
        return true;
    }
    // Bounded probe cache keyed by (path, size, mtime) to avoid repeated UI-thread disk reads on context menu.
    struct BinaryProbeEntry { qint64 size = -1; qint64 mtimeMs = -1; bool isBinary = false; };
    static QHash<QString, BinaryProbeEntry> probeCache;
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) return false;
    const qint64 fSize = fi.size();
    const qint64 fMtime = fi.lastModified().toMSecsSinceEpoch();
    auto it = probeCache.constFind(path);
    if (it != probeCache.constEnd() && it->size == fSize && it->mtimeMs == fMtime) {
        return it->isBinary;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray head = f.read(4096);
    bool isBin = false;
    if (head.size() >= 2) {
        const unsigned char b0 = static_cast<unsigned char>(head.at(0));
        const unsigned char b1 = static_cast<unsigned char>(head.at(1));
        if (!((b0 == 0xFF && b1 == 0xFE) || (b0 == 0xFE && b1 == 0xFF))) {
            isBin = head.contains('\0');
        }
    } else {
        isBin = head.contains('\0');
    }
    if (probeCache.size() >= 4096) probeCache.clear();
    probeCache.insert(path, BinaryProbeEntry{fSize, fMtime, isBin});
    return isBin;
}

bool isBinaryMergeEntry(const foldermerge::MergeEntry& e)
{
    return looksNonTextMergeFile(e.leftPath)
        || looksNonTextMergeFile(e.rightPath)
        || looksNonTextMergeFile(e.basePath);
}

} // namespace

FolderMergePage::FolderMergePage(const QString& basePath,
                                     const QString& leftPath,
                                     const QString& rightPath,
                                     QWidget* parent,
                                     const workflowux::AppMenus& menus)
    : QWidget(parent),
      leftEdit_(pathEdit(this, leftPath)),
      baseEdit_(pathEdit(this, basePath)),
      rightEdit_(pathEdit(this, rightPath)),
      outputEdit_(pathEdit(this, QString())),
      leftBrowse_(new QPushButton(i18n::tr("浏览..."), this)),
      baseBrowse_(new QPushButton(i18n::tr("浏览..."), this)),
      rightBrowse_(new QPushButton(i18n::tr("浏览..."), this)),
      outputBrowse_(new QPushButton(i18n::tr("浏览..."), this)),
      analyzeButton_(new QPushButton(i18n::tr("分析三方差异"), this)),
      executeButton_(new QPushButton(i18n::tr("确认并执行合并"), this)),
      cancelButton_(new QPushButton(i18n::tr("取消"), this)),
      analyzeAction_(new QAction(i18n::tr("分析三方差异"), this)),
      executeAction_(new QAction(i18n::tr("确认并执行合并"), this)),
      cancelAction_(new QAction(i18n::tr("取消任务"), this)),
      leftChoiceButton_(new QPushButton(i18n::tr("采用左侧"), this)),
      baseChoiceButton_(new QPushButton(i18n::tr("采用基准"), this)),
      rightChoiceButton_(new QPushButton(i18n::tr("采用右侧"), this)),
      skipChoiceButton_(new QPushButton(i18n::tr("跳过"), this)),
      filterCombo_(new QComboBox(this)),
      filterEdit_(new QLineEdit(this)),
      rulesToggleButton_(new QToolButton(this)),
      includeEdit_(new QLineEdit(i18n::tr("*"), this)),
      excludeEdit_(new QLineEdit(this)),
      hiddenCheck_(new ToggleSwitch(i18n::tr("包含隐藏文件"), this)),
      summaryLabel_(nullptr),
      progressBar_(nullptr),
      table_(new QTableView(this)),
      taskHost_(new comparetask::AsyncTaskHost(this))
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        i18n::tr("请选择三个输入文件夹并分析。"), this);
    summaryLabel_ = sessionStatusBar->messageLabel();
    progressBar_ = sessionStatusBar->progressBar();
    setWindowTitle(i18n::tr("三方文件夹合并"));
    leftEdit_->setObjectName(QStringLiteral("folderMergeLeftPath"));
    baseEdit_->setObjectName(QStringLiteral("folderMergeBasePath"));
    rightEdit_->setObjectName(QStringLiteral("folderMergeRightPath"));
    outputEdit_->setObjectName(QStringLiteral("folderMergeOutputPath"));
    analyzeButton_->setObjectName(QStringLiteral("folderMergeAnalyze"));
    executeButton_->setObjectName(QStringLiteral("folderMergeExecute"));
    cancelButton_->setObjectName(QStringLiteral("folderMergeCancel"));
    leftChoiceButton_->setObjectName(QStringLiteral("folderMergeUseLeft"));
    baseChoiceButton_->setObjectName(QStringLiteral("folderMergeUseBase"));
    rightChoiceButton_->setObjectName(QStringLiteral("folderMergeUseRight"));
    skipChoiceButton_->setObjectName(QStringLiteral("folderMergeSkip"));
    summaryLabel_->setObjectName(QStringLiteral("folderMergeStatus"));
    analyzeButton_->setProperty("primaryAction", true);
    analyzeButton_->setIcon(apptheme::icon(apptheme::IconId::Play));
    executeButton_->setIcon(apptheme::icon(apptheme::IconId::Sync));
    cancelButton_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    summaryLabel_->setProperty("statusRole", true);
    summaryLabel_->setWordWrap(false);
    summaryLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    setMinimumSize(760, 520);

    QPushButton* leftBrowse = leftBrowse_;
    QPushButton* baseBrowse = baseBrowse_;
    QPushButton* rightBrowse = rightBrowse_;
    QPushButton* outputBrowse = outputBrowse_;
    leftBrowse->setObjectName(QStringLiteral("folderMergeLeftBrowse"));
    baseBrowse->setObjectName(QStringLiteral("folderMergeBaseBrowse"));
    rightBrowse->setObjectName(QStringLiteral("folderMergeRightBrowse"));
    outputBrowse->setObjectName(QStringLiteral("folderMergeOutputBrowse"));

    QLabel* leftLabel = new QLabel(i18n::tr("左侧"), this);
    QLabel* baseLabel = new QLabel(i18n::tr("基准"), this);
    QLabel* rightLabel = new QLabel(i18n::tr("右侧"), this);
    QLabel* outputLabel = new QLabel(i18n::tr("输出"), this);
    workflowux::configurePathField(leftLabel, leftEdit_, leftBrowse,
                                   i18n::tr("左侧文件夹路径"));
    workflowux::configurePathField(baseLabel, baseEdit_, baseBrowse,
                                   i18n::tr("基准文件夹路径"));
    workflowux::configurePathField(rightLabel, rightEdit_, rightBrowse,
                                   i18n::tr("右侧文件夹路径"));
    workflowux::configurePathField(outputLabel, outputEdit_, outputBrowse,
                                   i18n::tr("合并输出文件夹路径"));

    QGridLayout* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    paths->setVerticalSpacing(2);
    for (QLineEdit* ed : {leftEdit_, baseEdit_, rightEdit_, outputEdit_}) {
        ed->setMinimumHeight(24);
    }
    paths->addWidget(leftLabel, 0, 0);
    paths->addWidget(leftEdit_, 0, 1);
    paths->addWidget(leftBrowse, 0, 2);
    paths->addWidget(baseLabel, 0, 3);
    paths->addWidget(baseEdit_, 0, 4);
    paths->addWidget(baseBrowse, 0, 5);
    paths->addWidget(rightLabel, 1, 0);
    paths->addWidget(rightEdit_, 1, 1);
    paths->addWidget(rightBrowse, 1, 2);
    paths->addWidget(outputLabel, 1, 3);
    paths->addWidget(outputEdit_, 1, 4);
    paths->addWidget(outputBrowse, 1, 5);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(4, 1);
    QWidget* pathsWidget = new QWidget(this);
    pathsWidget->setLayout(paths);

    ResponsiveCommandBar* commands = new ResponsiveCommandBar(
        QStringLiteral("folderMergeCommandBar"), this);
    auto* allFilterBtn = new QToolButton(this);
    auto* conflictFilterBtn = new QToolButton(this);
    auto* changedFilterBtn = new QToolButton(this);
    allFilterBtn->setObjectName(QStringLiteral("folderMergeAll"));
    allFilterBtn->setText(i18n::tr("全部"));
    allFilterBtn->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    conflictFilterBtn->setObjectName(QStringLiteral("folderMergeConflicts"));
    conflictFilterBtn->setText(i18n::tr("冲突"));
    conflictFilterBtn->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    changedFilterBtn->setObjectName(QStringLiteral("folderMergeChanged"));
    changedFilterBtn->setText(i18n::tr("变更"));
    changedFilterBtn->setIcon(apptheme::icon(apptheme::IconId::FilterSame));
    for (QToolButton* b : {allFilterBtn, conflictFilterBtn, changedFilterBtn}) {
        b->setCheckable(true);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setIconSize(QSize(14, 14));
        b->setProperty("filterPill", true);
    }
    allFilterBtn->setChecked(true);
    auto* filterSeg = new SegmentedGroup(this);
    filterSeg->setObjectName(QStringLiteral("folderMergeFilterSegment"));
    filterSeg->setButtons({allFilterBtn, conflictFilterBtn, changedFilterBtn});
    commands->addWidget(filterSeg);
    commands->addSeparator(ResponsiveCommandBar::Secondary);
    commands->addButton(analyzeButton_, ResponsiveCommandBar::Essential, i18n::tr("分析"));
    commands->addButton(cancelButton_, ResponsiveCommandBar::Essential, i18n::tr("取消"));
    workflowux::bindReloadCancelSlot(analyzeButton_, cancelButton_, false);
    commands->addButton(executeButton_, ResponsiveCommandBar::Essential, i18n::tr("执行"));
    commands->addSeparator(ResponsiveCommandBar::Secondary);
    commands->addButton(leftChoiceButton_, ResponsiveCommandBar::Secondary, i18n::tr("左侧"));
    commands->addButton(baseChoiceButton_, ResponsiveCommandBar::Secondary, i18n::tr("基准"));
    commands->addButton(rightChoiceButton_, ResponsiveCommandBar::Secondary, i18n::tr("右侧"));
    commands->addButton(skipChoiceButton_, ResponsiveCommandBar::WideOnly);
    commands->addSeparator(ResponsiveCommandBar::Secondary);
    prevConflictBtn_ = new QToolButton(this);
    prevConflictBtn_->setObjectName(QStringLiteral("folderMergePrevConflict"));
    prevConflictBtn_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    prevConflictBtn_->setIconSize(QSize(14, 14));
    prevConflictBtn_->setToolTip(i18n::tr("上一处冲突 (F7)"));
    prevConflictBtn_->setAccessibleName(i18n::tr("上一处冲突"));
    nextConflictBtn_ = new QToolButton(this);
    nextConflictBtn_->setObjectName(QStringLiteral("folderMergeNextConflict"));
    nextConflictBtn_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    nextConflictBtn_->setIconSize(QSize(14, 14));
    nextConflictBtn_->setToolTip(i18n::tr("下一处冲突 (F8)"));
    nextConflictBtn_->setAccessibleName(i18n::tr("下一处冲突"));
    commands->addButton(prevConflictBtn_, ResponsiveCommandBar::Secondary);
    commands->addButton(nextConflictBtn_, ResponsiveCommandBar::Secondary);
    commands->addSeparator(ResponsiveCommandBar::Secondary);
    rulesToggleButton_->setObjectName(QStringLiteral("folderMergeRulesToggle"));
    rulesToggleButton_->setIcon(apptheme::icon(apptheme::IconId::Rules));
    rulesToggleButton_->setCheckable(true);
    workflowux::setDisclosureButton(rulesToggleButton_, false, i18n::tr("规则"));
    commands->addButton(rulesToggleButton_, ResponsiveCommandBar::Secondary, i18n::tr("规则"));

    includeEdit_->setObjectName(QStringLiteral("folderMergeIncludePatterns"));
    includeEdit_->setPlaceholderText(i18n::tr("包含规则，如 *.cpp;*.h"));
    excludeEdit_->setObjectName(QStringLiteral("folderMergeExcludePatterns"));
    excludeEdit_->setPlaceholderText(i18n::tr("排除规则，如 .git;node_modules;*.tmp"));
    hiddenCheck_->setObjectName(QStringLiteral("folderMergeIncludeHidden"));
    hiddenCheck_->setChecked(true);

    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    sessionAdvancedRow->setVisible(false);

    auto* rulesTab = new QWidget(this);
    auto* rulesTabLay = new QVBoxLayout(rulesTab);
    rulesTabLay->setContentsMargins(0, 0, 0, 0);
    rulesTabLay->setSpacing(10);
    auto* incRow = new QWidget;
    auto* incLay = new QHBoxLayout(incRow);
    incLay->setContentsMargins(0, 0, 0, 0);
    incLay->addWidget(new QLabel(i18n::tr("包含规则")));
    incLay->addWidget(includeEdit_, 1);
    auto* excRow = new QWidget;
    auto* excLay = new QHBoxLayout(excRow);
    excLay->setContentsMargins(0, 0, 0, 0);
    excLay->addWidget(new QLabel(i18n::tr("排除规则")));
    excLay->addWidget(excludeEdit_, 1);
    rulesTabLay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("名称与隐藏过滤"), {
        incRow, excRow, hiddenCheck_
    }, rulesTab));
    rulesDialog_ = new SessionRulesDialog(i18n::tr("三方文件夹合并规则"), this);
    rulesDialog_->setObjectName(QStringLiteral("folderMergeRulesDialog"));
    rulesDialog_->addTab(i18n::tr("过滤规则"), rulesTab);
    rulesDialog_->setApplyHandler([this]() {
        notifyInputsChanged();
        if (!busy() && !leftEdit_->text().trimmed().isEmpty()
            && !baseEdit_->text().trimmed().isEmpty()
            && !rightEdit_->text().trimmed().isEmpty()) {
            analyze();
        }
    });
    connect(rulesToggleButton_, &QToolButton::toggled, this, [this](bool checked) {
        workflowux::setDisclosureButton(rulesToggleButton_, checked);
        if (!rulesDialog_) return;
        if (checked) rulesDialog_->openRules();
        else if (rulesDialog_->isVisible()) rulesDialog_->reject();
    });
    connect(rulesDialog_, &QDialog::finished, this, [this](int) {
        if (rulesToggleButton_ && rulesToggleButton_->isChecked()) {
            rulesToggleButton_->setChecked(false);
        }
    });

    initTableModel();
    emptyOverlay_ = new EmptyStateOverlay(table_->viewport());
    emptyOverlay_->setIcon(apptheme::IconId::FolderMerge);
    emptyOverlay_->setTitle(i18n::tr("开始三方文件夹合并"));
    emptyOverlay_->setDescription(i18n::tr("拖入左侧、基准与右侧文件夹，分析目录差异并选择保留策略后安全合并输出"));
    emptyOverlay_->setAction(i18n::tr("选择左侧文件夹"), [this]() { browseLeft(); });
    emptyOverlay_->attachTo(table_->viewport());
    table_->verticalHeader()->setVisible(false);
    table_->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    table_->verticalHeader()->setDefaultSectionSize(26);
    table_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    table_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    smoothscroll::install(table_);
    table_->setAlternatingRowColors(true);
    QHeaderView* hh = table_->horizontalHeader();
    hh->setStretchLastSection(false);
    hh->setMinimumSectionSize(64);
    hh->setSectionResizeMode(QHeaderView::Interactive);
    const QFontMetrics mergeFm(table_->font());
    const int mergeStatusW = qMax(136, mergeFm.horizontalAdvance(i18n::tr("两侧修改冲突")) + 24);
    const int mergeChoiceW = qMax(96, mergeFm.horizontalAdvance(i18n::tr("采用合并结果")) + 22);
    const int mergeSizeW = qMax(92, mergeFm.horizontalAdvance(QStringLiteral("999.99 MB")) + 22);
    const int mergeTimeW = qMax(164, mergeFm.horizontalAdvance(QStringLiteral("2026-12-31 23:59:59")) + 22);
    table_->setColumnWidth(1, mergeStatusW);
    table_->setColumnWidth(2, mergeChoiceW);
    table_->setColumnWidth(3, mergeSizeW);
    table_->setColumnWidth(4, mergeSizeW);
    table_->setColumnWidth(5, mergeSizeW);
    table_->setColumnWidth(6, mergeTimeW);
    table_->setColumnWidth(7, mergeTimeW);
    table_->setColumnWidth(8, mergeTimeW);
    hh->setSectionResizeMode(0, QHeaderView::Stretch);
    workflowux::persistHeaderWidths(hh, QStringLiteral("foldermerge_hdr"));
    setDetailColumnsVisible(false);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setObjectName(QStringLiteral("folderMergeResults"));
    table_->setToolTip(i18n::tr("支持多选批量裁决；双击文本冲突行可直达三方文本合并，二进制文件将打开对比视图"));
    const auto openRowAction = [this](int row) {
        if (isDirectoryRow(row)) {
            toggleDirectoryRow(row);
            return;
        }
        const int entryIdx = entryIndexAtRow(row);
        if (entryIdx < 0 || entryIdx >= entries_.size()) return;
        const foldermerge::MergeEntry& e = entries_.at(entryIdx);
        if (e.leftPath.isEmpty() && e.rightPath.isEmpty() && e.basePath.isEmpty()) return;
        if (isBinaryMergeEntry(e)) {
            const QString left = !e.leftPath.isEmpty() ? e.leftPath : e.basePath;
            const QString right = !e.rightPath.isEmpty() ? e.rightPath : e.basePath;
            if (!left.isEmpty() || !right.isEmpty()) {
                emit openFilesRequested(left, right);
            }
            summaryLabel_->setText(
                i18n::tr("该文件为二进制或非文本格式，不支持三方文本合并，已打开对比视图，请返回后选择采用左侧/基准/右侧。"));
            return;
        }
        const QString outRoot = outputEdit_->text().trimmed();
        const QString outFile = outRoot.isEmpty() ? QString() : QDir(outRoot).filePath(e.relativePath);
        emit openTextMergeRequested(e.basePath, e.leftPath, e.rightPath, outFile, e.relativePath);
    };
    QObject::connect(table_, &QTableView::doubleClicked, this, [openRowAction](const QModelIndex& idx) {
        if (idx.isValid()) openRowAction(idx.row());
    });
    table_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table_, &QWidget::customContextMenuRequested, this, [this, openRowAction](const QPoint& pos) {
        const QModelIndex idx = table_->indexAt(pos);
        if (!idx.isValid()) return;
        if (table_->selectionModel() && !table_->selectionModel()->isRowSelected(idx.row(), QModelIndex())) {
            table_->selectRow(idx.row());
        }
        const bool isDir = isDirectoryRow(idx.row());
        const int entryIdx = entryIndexAtRow(idx.row());
        const bool isBin = !isDir && entryIdx >= 0 && entryIdx < entries_.size()
            && isBinaryMergeEntry(entries_.at(entryIdx));
        QMenu menu(table_);
        const QString primaryLabel = isDir
            ? i18n::tr("展开 / 折叠目录 (Space)")
            : (isBin ? i18n::tr("在对比视图中打开 (Enter)") : i18n::tr("在三方文本合并中打开 (Enter)"));
        menu.addAction(primaryLabel, this, [openRowAction, idx]() {
            openRowAction(idx.row());
        });
        menu.addSeparator();
        menu.addAction(i18n::tr("采用左侧"), this, &FolderMergePage::chooseLeft);
        menu.addAction(i18n::tr("采用基准"), this, &FolderMergePage::chooseBase);
        menu.addAction(i18n::tr("采用右侧"), this, &FolderMergePage::chooseRight);
        menu.addAction(i18n::tr("跳过"), this, &FolderMergePage::chooseSkip);
        menu.exec(table_->viewport()->mapToGlobal(pos));
    });
    for (Qt::Key key : {Qt::Key_Return, Qt::Key_Enter}) {
        auto* enterSc = new QShortcut(QKeySequence(key), table_);
        enterSc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(enterSc, &QShortcut::activated, this, [this, openRowAction]() {
            const int curRow = table_->currentIndex().row();
            if (curRow >= 0) openRowAction(curRow);
        });
    }

    filterCombo_->setObjectName(QStringLiteral("folderMergeFilterCombo"));
    filterCombo_->addItem(i18n::tr("全部条目"), 0);
    filterCombo_->addItem(i18n::tr("仅冲突与未解决"), 1);
    filterCombo_->addItem(i18n::tr("仅发生变更"), 2);
    filterEdit_->setObjectName(QStringLiteral("folderMergeFilterEdit"));
    filterEdit_->setPlaceholderText(i18n::tr("按相对路径过滤..."));
    filterEdit_->setClearButtonEnabled(true);
    filterEdit_->setMaximumWidth(200);
    filterCombo_->setVisible(false);
    commands->addAuxiliaryWidget(filterEdit_, ResponsiveCommandBar::Secondary);
    const auto syncFilterSegment = [this, allFilterBtn, conflictFilterBtn, changedFilterBtn](int idx) {
        allFilterBtn->setChecked(idx == 0);
        conflictFilterBtn->setChecked(idx == 1);
        changedFilterBtn->setChecked(idx == 2);
        if (viewAllAction_) { QSignalBlocker b(viewAllAction_); viewAllAction_->setChecked(idx == 0); }
        if (viewConflictsAction_) { QSignalBlocker b(viewConflictsAction_); viewConflictsAction_->setChecked(idx == 1); }
        if (viewChangedAction_) { QSignalBlocker b(viewChangedAction_); viewChangedAction_->setChecked(idx == 2); }
    };
    connect(allFilterBtn, &QToolButton::clicked, this, [this]() { filterCombo_->setCurrentIndex(0); });
    connect(conflictFilterBtn, &QToolButton::clicked, this, [this]() { filterCombo_->setCurrentIndex(1); });
    connect(changedFilterBtn, &QToolButton::clicked, this, [this]() { filterCombo_->setCurrentIndex(2); });
    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, syncFilterSegment);

    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QHBoxLayout* sessionContentLayout = new QHBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    diffOverview_ = new pairedresultview_detail::RowDifferenceOverview(table_, sessionContent);
    diffOverview_->setObjectName(QStringLiteral("folderMergeDiffOverview"));
    diffOverview_->setAccessibleName(i18n::tr("三方文件夹合并差异地图"));
    diffOverview_->setToolTip(i18n::tr("三方文件夹差异地图：红=冲突/异常，绿=已合并，蓝=单侧变更；点击快速定位"));
    diffOverview_->setRole(Qt::UserRole + 1);
    diffOverview_->setModel(table_->model());
    sessionContentLayout->addWidget(table_, 1);
    sessionContentLayout->addWidget(diffOverview_, 0);

    auto* sessionHeader = new workflowux::CompareShellHeader(commands, pathsWidget, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);

    QAction* leftBrowseAction = new QAction(i18n::tr("选择左侧文件夹..."), this);
    QAction* baseBrowseAction = new QAction(i18n::tr("选择基准文件夹..."), this);
    QAction* rightBrowseAction = new QAction(i18n::tr("选择右侧文件夹..."), this);
    QAction* outputBrowseAction = new QAction(i18n::tr("选择输出文件夹..."), this);
    QObject::connect(analyzeAction_, &QAction::triggered, analyzeButton_, &QPushButton::click);
    QObject::connect(executeAction_, &QAction::triggered, executeButton_, &QPushButton::click);
    QObject::connect(cancelAction_, &QAction::triggered, cancelButton_, &QPushButton::click);
    QObject::connect(leftBrowseAction, &QAction::triggered, leftBrowse, &QPushButton::click);
    QObject::connect(baseBrowseAction, &QAction::triggered, baseBrowse, &QPushButton::click);
    QObject::connect(rightBrowseAction, &QAction::triggered, rightBrowse, &QPushButton::click);
    QObject::connect(outputBrowseAction, &QAction::triggered, outputBrowse, &QPushButton::click);
    leftChoiceAction_ = new QAction(i18n::tr("采用左侧"), this);
    baseChoiceAction_ = new QAction(i18n::tr("采用基准"), this);
    rightChoiceAction_ = new QAction(i18n::tr("采用右侧"), this);
    skipChoiceAction_ = new QAction(i18n::tr("跳过"), this);
    QObject::connect(leftChoiceAction_, &QAction::triggered, leftChoiceButton_, &QPushButton::click);
    QObject::connect(baseChoiceAction_, &QAction::triggered, baseChoiceButton_, &QPushButton::click);
    QObject::connect(rightChoiceAction_, &QAction::triggered, rightChoiceButton_, &QPushButton::click);
    QObject::connect(skipChoiceAction_, &QAction::triggered, skipChoiceButton_, &QPushButton::click);
    printPreviewAction_ = new QAction(i18n::tr("打印预览..."), this);
    exportPdfAction_ = new QAction(i18n::tr("导出 PDF..."), this);
    printPreviewAction_->setEnabled(false);
    exportPdfAction_->setEnabled(false);
    connect(printPreviewAction_, &QAction::triggered, this, &FolderMergePage::printPreview);
    connect(exportPdfAction_, &QAction::triggered, this, &FolderMergePage::promptExportPdf);

    viewAllAction_ = new QAction(i18n::tr("显示全部条目"), this);
    viewConflictsAction_ = new QAction(i18n::tr("仅显示冲突与未解决"), this);
    viewChangedAction_ = new QAction(i18n::tr("仅显示发生变更"), this);
    auto* mergeFilterGroup = new QActionGroup(this);
    mergeFilterGroup->setExclusive(true);
    for (QAction* a : {viewAllAction_, viewConflictsAction_, viewChangedAction_}) {
        a->setCheckable(true);
        mergeFilterGroup->addAction(a);
    }
    viewAllAction_->setChecked(true);
    connect(viewAllAction_, &QAction::triggered, this, [this]() { filterCombo_->setCurrentIndex(0); });
    connect(viewConflictsAction_, &QAction::triggered, this, [this]() { filterCombo_->setCurrentIndex(1); });
    connect(viewChangedAction_, &QAction::triggered, this, [this]() { filterCombo_->setCurrentIndex(2); });

    structuredTreeAction_ = new QAction(i18n::tr("按目录树结构显示"), this);
    structuredTreeAction_->setCheckable(true);
    structuredTreeAction_->setChecked(true);
    expandAllAction_ = new QAction(i18n::tr("展开全部目录"), this);
    collapseAllAction_ = new QAction(i18n::tr("折叠全部目录"), this);
    connect(structuredTreeAction_, &QAction::toggled, this, &FolderMergePage::setStructuredTreeMode);
    connect(expandAllAction_, &QAction::triggered, this, &FolderMergePage::expandAllDirectories);
    connect(collapseAllAction_, &QAction::triggered, this, &FolderMergePage::collapseAllDirectories);
    detailColumnsAction_ = new QAction(i18n::tr("显示大小与修改时间列"), this);
    detailColumnsAction_->setObjectName(QStringLiteral("folderMergeDetailColumnsAction"));
    detailColumnsAction_->setCheckable(true);
    detailColumnsAction_->setChecked(false);
    connect(detailColumnsAction_, &QAction::toggled, this, &FolderMergePage::setDetailColumnsVisible);

    auto* focusFilterAct = new QAction(i18n::tr("按路径过滤"), this);
    workflowux::bindCustomShortcut(focusFilterAct, QStringLiteral("find"), QKeySequence::Find);
    focusFilterAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(focusFilterAct, &QAction::triggered, this, [this]() {
        if (filterEdit_) {
            filterEdit_->setFocus(Qt::ShortcutFocusReason);
            filterEdit_->selectAll();
        }
    });
    auto* prevConflictAct = new QAction(i18n::tr("上一处冲突"), this);
    workflowux::bindCustomShortcut(prevConflictAct, QStringLiteral("prevDiff"), QKeySequence(Qt::Key_F7));
    prevConflictAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    addAction(prevConflictAct);
    connect(prevConflictAct, &QAction::triggered, this, [this]() { jumpConflict(-1); });
    auto* nextConflictAct = new QAction(i18n::tr("下一处冲突"), this);
    workflowux::bindCustomShortcut(nextConflictAct, QStringLiteral("nextDiff"), QKeySequence(Qt::Key_F8));
    nextConflictAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    addAction(nextConflictAct);
    connect(nextConflictAct, &QAction::triggered, this, [this]() { jumpConflict(1); });
    connect(prevConflictBtn_, &QToolButton::clicked, prevConflictAct, &QAction::trigger);
    connect(nextConflictBtn_, &QToolButton::clicked, nextConflictAct, &QAction::trigger);

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, analyzeAction_},
                             {QString(), nullptr, executeAction_},
                             {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction},
                          {QString(), nullptr, baseBrowseAction},
                          {QString(), nullptr, rightBrowseAction},
                          {QString(), nullptr, outputBrowseAction},
                          {QString(), nullptr, nullptr},
                          {QString(), nullptr, printPreviewAction_},
                          {QString(), nullptr, exportPdfAction_}};
    shellCommands.edit = {{QString(), nullptr, leftChoiceAction_},
                          {QString(), nullptr, baseChoiceAction_},
                          {QString(), nullptr, rightChoiceAction_},
                          {QString(), nullptr, skipChoiceAction_}};
    shellCommands.search = {{QString(), nullptr, focusFilterAct},
                            {QString(), nullptr, nullptr},
                            {QString(), nullptr, prevConflictAct},
                            {QString(), nullptr, nextConflictAct}};
    shellCommands.view = {{QString(), nullptr, viewAllAction_},
                          {QString(), nullptr, viewConflictsAction_},
                          {QString(), nullptr, viewChangedAction_},
                          {QString(), nullptr, nullptr},
                          {QString(), nullptr, structuredTreeAction_},
                          {QString(), nullptr, expandAllAction_},
                          {QString(), nullptr, collapseAllAction_},
                          {QString(), nullptr, nullptr},
                          {QString(), nullptr, detailColumnsAction_}};

    QVBoxLayout* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell,
        i18n::tr("三方文件夹合并"), shellCommands, menus);
    root->addWidget(shell, 1);

    executeButton_->setEnabled(false);
    executeAction_->setEnabled(false);
    for (QLineEdit* edit : {leftEdit_, baseEdit_, rightEdit_, outputEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, &FolderMergePage::notifyInputsChanged);
    }
    for (QLineEdit* edit : {includeEdit_, excludeEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, [this]() {
            if (rulesDialog_ && rulesDialog_->isEditing()) return;
            notifyInputsChanged();
        });
    }
    connect(hiddenCheck_, &QCheckBox::toggled, this, [this](bool) {
        if (rulesDialog_ && rulesDialog_->isEditing()) return;
        notifyInputsChanged();
    });
    for (QLineEdit* edit : {includeEdit_, excludeEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (rulesDialog_ && rulesDialog_->isEditing()) return;
            if (!leftEdit_->text().trimmed().isEmpty()
                && !baseEdit_->text().trimmed().isEmpty()
                && !rightEdit_->text().trimmed().isEmpty()) {
                analyze();
            }
        });
    }
    const auto invalidateAnalysis = [this](const QString& reason) {
        if (restoring_) return;
        if (!entries_.isEmpty()) {
            entries_.clear();
            lastSkippedSymlinks_ = 0;
            rebuildTable();
            executeButton_->setEnabled(false);
            executeAction_->setEnabled(false);
            updateChoiceButtons();
            summaryLabel_->setText(reason);
        }
    };
    for (QLineEdit* edit : {leftEdit_, baseEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, [invalidateAnalysis]() {
            invalidateAnalysis(i18n::tr("输入文件夹路径已变更，请重新分析三方差异。"));
        });
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!leftEdit_->text().trimmed().isEmpty()
                && !baseEdit_->text().trimmed().isEmpty()
                && !rightEdit_->text().trimmed().isEmpty()) {
                analyze();
            }
        });
    }
    for (QLineEdit* edit : {includeEdit_, excludeEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, [this]() {
            if (restoring_ || entries_.isEmpty() || (rulesDialog_ && rulesDialog_->isEditing())) return;
            executeButton_->setEnabled(false);
            executeAction_->setEnabled(false);
            summaryLabel_->setText(i18n::tr("过滤规则已变更，请按回车或点击「分析三方差异」生效（当前裁决已保留）。"));
        });
    }
    connect(hiddenCheck_, &QCheckBox::toggled, this, [this](bool) {
        if (restoring_ || entries_.isEmpty() || (rulesDialog_ && rulesDialog_->isEditing())) return;
        executeButton_->setEnabled(false);
        executeAction_->setEnabled(false);
        summaryLabel_->setText(i18n::tr("隐藏文件选项已变更，请重新分析三方差异（当前裁决已保留）。"));
    });
    connect(outputEdit_, &QLineEdit::textChanged, this, [this]() {
        if (!restoring_ && !entries_.isEmpty()) updateSummary();
    });
    connect(leftBrowse, &QPushButton::clicked, this, &FolderMergePage::browseLeft);
    connect(baseBrowse, &QPushButton::clicked, this, &FolderMergePage::browseBase);
    connect(rightBrowse, &QPushButton::clicked, this, &FolderMergePage::browseRight);
    connect(outputBrowse, &QPushButton::clicked, this, &FolderMergePage::browseOutput);
    connect(analyzeButton_, &QPushButton::clicked, this, &FolderMergePage::analyze);
    connect(executeButton_, &QPushButton::clicked, this, &FolderMergePage::execute);
    connect(cancelButton_, &QPushButton::clicked, this, &FolderMergePage::cancelTask);
    connect(leftChoiceButton_, &QPushButton::clicked, this, &FolderMergePage::chooseLeft);
    connect(baseChoiceButton_, &QPushButton::clicked, this, &FolderMergePage::chooseBase);
    connect(rightChoiceButton_, &QPushButton::clicked, this, &FolderMergePage::chooseRight);
    connect(skipChoiceButton_, &QPushButton::clicked, this, &FolderMergePage::chooseSkip);
    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { rebuildTable(); });
    auto* filterTimer = new QTimer(this);
    filterTimer->setSingleShot(true);
    filterTimer->setInterval(150);
    connect(filterTimer, &QTimer::timeout, this, [this]() { rebuildTable(); });
    connect(filterEdit_, &QLineEdit::textChanged, this, [this, filterTimer](const QString&) {
        if (!filterEdit_->hasFocus() || entries_.size() <= 1000) {
            filterTimer->stop();
            rebuildTable();
        } else {
            filterTimer->start();
        }
    });
    auto* focusFilterSc = new QShortcut(QKeySequence::Find, this);
    focusFilterSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(focusFilterSc, &QShortcut::activated, this, [this]() {
        if (filterEdit_) {
            filterEdit_->setFocus(Qt::ShortcutFocusReason);
            filterEdit_->selectAll();
        }
    });
    workflowux::installStandardShortcuts(
        this, analyzeButton_, cancelButton_, nullptr, nullptr,
        [this]() {
            if (filterEdit_ && filterEdit_->hasFocus()) {
                if (!filterEdit_->text().isEmpty()) {
                    filterEdit_->clear();
                }
                if (table_) table_->setFocus(Qt::ShortcutFocusReason);
                return true;
            }
            return false;
        });
    workflowux::installLinkedFontZoom(this, {table_});
    workflowux::setTabSequence({leftEdit_, leftBrowse, baseEdit_, baseBrowse,
                                rightEdit_, rightBrowse, outputEdit_, outputBrowse,
                                analyzeButton_});
    if (table_->selectionModel()) {
        connect(table_->selectionModel(), &QItemSelectionModel::selectionChanged,
                this, &FolderMergePage::updateChoiceButtons);
    }
    updateChoiceButtons();
    scheduleAutoAnalyze();
}

FolderMergePage::~FolderMergePage()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
}

bool FolderMergePage::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

void FolderMergePage::setRunning(bool running)
{
    leftEdit_->setEnabled(!running);
    baseEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    outputEdit_->setEnabled(!running);
    leftBrowse_->setEnabled(!running);
    baseBrowse_->setEnabled(!running);
    rightBrowse_->setEnabled(!running);
    outputBrowse_->setEnabled(!running);
    analyzeButton_->setEnabled(!running);
    analyzeAction_->setEnabled(!running);
    workflowux::bindReloadCancelSlot(analyzeButton_, cancelButton_, running);
    cancelAction_->setEnabled(running);
    if (filterCombo_) filterCombo_->setEnabled(!running);
    if (filterEdit_) filterEdit_->setEnabled(!running);
    if (includeEdit_) includeEdit_->setEnabled(!running);
    if (excludeEdit_) excludeEdit_->setEnabled(!running);
    if (hiddenCheck_) hiddenCheck_->setEnabled(!running);
    if (running) {
        executeButton_->setEnabled(false);
        executeAction_->setEnabled(false);
    }
    updateChoiceButtons();
    emit busyChanged();
}

void FolderMergePage::updateChoiceButtons()
{
    const int rowCount = table_->model() ? table_->model()->rowCount() : 0;
    const bool hasSelection = !busy()
        && !entries_.isEmpty()
        && rowCount > 0
        && table_->selectionModel()
        && !table_->selectionModel()->selectedRows().isEmpty();
    leftChoiceButton_->setEnabled(hasSelection);
    baseChoiceButton_->setEnabled(hasSelection);
    rightChoiceButton_->setEnabled(hasSelection);
    skipChoiceButton_->setEnabled(hasSelection);
    if (leftChoiceAction_) leftChoiceAction_->setEnabled(hasSelection);
    if (baseChoiceAction_) baseChoiceAction_->setEnabled(hasSelection);
    if (rightChoiceAction_) rightChoiceAction_->setEnabled(hasSelection);
    if (skipChoiceAction_) skipChoiceAction_->setEnabled(hasSelection);
}

bool FolderMergePage::shouldAutoAnalyze() const
{
    if (busy() || !entries_.isEmpty()) return false;
    const QString left = leftEdit_->text().trimmed();
    const QString base = baseEdit_->text().trimmed();
    const QString right = rightEdit_->text().trimmed();
    return !left.isEmpty() && !base.isEmpty() && !right.isEmpty()
        && QFileInfo(left).isDir() && QFileInfo(base).isDir() && QFileInfo(right).isDir();
}

void FolderMergePage::scheduleAutoAnalyze()
{
    if (autoAnalyzeScheduled_ || !shouldAutoAnalyze()) return;
    autoAnalyzeScheduled_ = true;
    QTimer::singleShot(0, this, [this]() {
        autoAnalyzeScheduled_ = false;
        if (shouldAutoAnalyze()) {
            analyze();
        }
    });
}

void FolderMergePage::cancelTask()
{
    if (!taskHost_ || !taskHost_->isRunning()) {
        return;
    }
    taskHost_->requestCancel();
    summaryLabel_->setText(i18n::tr("正在取消三方文件夹任务..."));
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
}

void FolderMergePage::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

QString FolderMergePage::inputPath(int slot) const
{
    if (slot == 0) return leftEdit_->text().trimmed();
    if (slot == 1) return baseEdit_->text().trimmed();
    if (slot == 2) return rightEdit_->text().trimmed();
    return outputEdit_->text().trimmed();
}

void FolderMergePage::setInputPath(int slot, const QString& path)
{
    if (slot == 0) leftEdit_->setText(path);
    else if (slot == 1) baseEdit_->setText(path);
    else if (slot == 2) rightEdit_->setText(path);
    else outputEdit_->setText(path);
}

bool FolderMergePage::rejectBusyDrop()
{
    if (!busy()) {
        return false;
    }
    setDropStatus(i18n::tr("文件夹合并任务正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void FolderMergePage::setDropStatus(const QString& message)
{
    summaryLabel_->setText(message);
}

std::optional<int> FolderMergePage::dropSlot(const QPoint& globalPos) const
{
    const QPoint local = mapFromGlobal(globalPos);
    const QWidget* hit = childAt(local);
    if (!hit) return std::nullopt;
    const QList<QPair<int, const QWidget*>> edits = {
        {0, leftEdit_}, {1, baseEdit_}, {2, rightEdit_}, {3, outputEdit_}
    };
    for (const auto& entry : edits) {
        if (entry.second == hit || entry.second->isAncestorOf(hit)) return entry.first;
    }
    if (table_ && (table_ == hit || table_->isAncestorOf(hit))) {
        const int third = qMax(1, width() / 3);
        if (local.x() < third) return 0;
        if (local.x() < third * 2) return 1;
        return 2;
    }
    return std::nullopt;
}

void FolderMergePage::dropFolders(const QStringList& paths, std::optional<int> slot)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 3 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isDir();
        })) {
        setDropStatus(i18n::tr("请拖入一个至三个本地文件夹。"));
        return;
    }
    if (paths.size() == 3) {
        setInputPath(0, paths.at(0));
        setInputPath(1, paths.at(1));
        setInputPath(2, paths.at(2));
        analyze();
        return;
    }
    if (paths.size() == 2) {
        setInputPath(0, paths.at(0));
        setInputPath(2, paths.at(1));
        if (!inputPath(1).isEmpty()) analyze();
        return;
    }
    int targetSlot = slot.value_or(-1);
    if (targetSlot < 0) {
        if (inputPath(0).isEmpty()) targetSlot = 0;
        else if (inputPath(1).isEmpty()) targetSlot = 1;
        else if (inputPath(2).isEmpty()) targetSlot = 2;
        else targetSlot = 3;
    }
    setInputPath(targetSlot, paths.first());
    if (!inputPath(0).isEmpty() && !inputPath(1).isEmpty() && !inputPath(2).isEmpty()) {
        analyze();
    }
}

QJsonObject FolderMergePage::sessionState() const
{
    QJsonObject state{
        {QStringLiteral("folderMergeLeftPath"), leftEdit_->text()},
        {QStringLiteral("folderMergeBasePath"), baseEdit_->text()},
        {QStringLiteral("folderMergeRightPath"), rightEdit_->text()},
        {QStringLiteral("folderMergeOutputPath"), outputEdit_->text()}
    };
    if (includeEdit_ && includeEdit_->text().trimmed() != QStringLiteral("*")) {
        state.insert(QStringLiteral("folderMergeIncludePatterns"), includeEdit_->text());
    }
    if (excludeEdit_ && !excludeEdit_->text().trimmed().isEmpty()) {
        state.insert(QStringLiteral("folderMergeExcludePatterns"), excludeEdit_->text());
    }
    if (hiddenCheck_ && !hiddenCheck_->isChecked()) {
        state.insert(QStringLiteral("folderMergeIncludeHidden"), false);
    }
    return state;
}

bool FolderMergePage::restoreState(const QJsonObject& state, QString* error)
{
    Q_UNUSED(error);
    restoring_ = true;
    leftEdit_->setText(state.value(QStringLiteral("folderMergeLeftPath")).toString());
    baseEdit_->setText(state.value(QStringLiteral("folderMergeBasePath")).toString());
    rightEdit_->setText(state.value(QStringLiteral("folderMergeRightPath")).toString());
    outputEdit_->setText(state.value(QStringLiteral("folderMergeOutputPath")).toString());
    if (includeEdit_) {
        const QString inc = state.value(QStringLiteral("folderMergeIncludePatterns")).toString();
        includeEdit_->setText(inc.isEmpty() ? QStringLiteral("*") : inc);
    }
    if (excludeEdit_) {
        excludeEdit_->setText(state.value(QStringLiteral("folderMergeExcludePatterns")).toString());
    }
    if (hiddenCheck_) {
        hiddenCheck_->setChecked(state.value(QStringLiteral("folderMergeIncludeHidden")).toBool(true));
    }
    restoring_ = false;
    return true;
}
