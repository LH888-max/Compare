#include "foldermergedialog.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "foldercopy.h"
#include "formatregistry.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAction>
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
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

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
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray head = f.read(8192);
    if (head.size() >= 2) {
        const unsigned char b0 = static_cast<unsigned char>(head.at(0));
        const unsigned char b1 = static_cast<unsigned char>(head.at(1));
        if ((b0 == 0xFF && b1 == 0xFE) || (b0 == 0xFE && b1 == 0xFF)) {
            return false;
        }
    }
    return head.contains('\0');
}

bool isBinaryMergeEntry(const foldermerge::MergeEntry& e)
{
    return looksNonTextMergeFile(e.leftPath)
        || looksNonTextMergeFile(e.rightPath)
        || looksNonTextMergeFile(e.basePath);
}

} // namespace

FolderMergeDialog::FolderMergeDialog(const QString& basePath,
                                     const QString& leftPath,
                                     const QString& rightPath,
                                     QWidget* parent,
                                     const workflowux::AppMenus& menus)
    : QWidget(parent),
      leftEdit_(pathEdit(this, leftPath)),
      baseEdit_(pathEdit(this, basePath)),
      rightEdit_(pathEdit(this, rightPath)),
      outputEdit_(pathEdit(this, QString())),
      leftBrowse_(new QPushButton(text("浏览..."), this)),
      baseBrowse_(new QPushButton(text("浏览..."), this)),
      rightBrowse_(new QPushButton(text("浏览..."), this)),
      outputBrowse_(new QPushButton(text("浏览..."), this)),
      analyzeButton_(new QPushButton(text("分析三方差异"), this)),
      executeButton_(new QPushButton(text("确认并执行合并"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      analyzeAction_(new QAction(text("分析三方差异"), this)),
      executeAction_(new QAction(text("确认并执行合并"), this)),
      cancelAction_(new QAction(text("取消任务"), this)),
      leftChoiceButton_(new QPushButton(text("采用左侧"), this)),
      baseChoiceButton_(new QPushButton(text("采用基准"), this)),
      rightChoiceButton_(new QPushButton(text("采用右侧"), this)),
      skipChoiceButton_(new QPushButton(text("跳过"), this)),
      filterCombo_(new QComboBox(this)),
      filterEdit_(new QLineEdit(this)),
      rulesToggleButton_(new QToolButton(this)),
      includeEdit_(new QLineEdit(text("*"), this)),
      excludeEdit_(new QLineEdit(this)),
      hiddenCheck_(new QCheckBox(text("包含隐藏文件"), this)),
      summaryLabel_(nullptr),
      progressBar_(nullptr),
      table_(new QTableWidget(this)),
      taskHost_(new comparetask::AsyncTaskHost(this))
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        text("请选择三个输入文件夹并分析。"), this, false);
    summaryLabel_ = sessionStatusBar->messageLabel();
    progressBar_ = sessionStatusBar->progressBar();
    progressBar_->hide();
    setWindowTitle(text("三方文件夹合并"));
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

    QLabel* leftLabel = new QLabel(text("左侧"), this);
    QLabel* baseLabel = new QLabel(text("基准"), this);
    QLabel* rightLabel = new QLabel(text("右侧"), this);
    QLabel* outputLabel = new QLabel(text("输出"), this);
    workflowux::configurePathField(leftLabel, leftEdit_, leftBrowse,
                                   text("左侧文件夹路径"));
    workflowux::configurePathField(baseLabel, baseEdit_, baseBrowse,
                                   text("基准文件夹路径"));
    workflowux::configurePathField(rightLabel, rightEdit_, rightBrowse,
                                   text("右侧文件夹路径"));
    workflowux::configurePathField(outputLabel, outputEdit_, outputBrowse,
                                   text("合并输出文件夹路径"));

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
    commands->addButton(analyzeButton_, ResponsiveCommandBar::Essential, text("分析"));
    commands->addButton(executeButton_, ResponsiveCommandBar::Essential, text("执行"));
    commands->addButton(cancelButton_, ResponsiveCommandBar::Secondary, text("取消"));
    commands->addSeparator(ResponsiveCommandBar::Secondary);
    commands->addButton(leftChoiceButton_, ResponsiveCommandBar::Secondary);
    commands->addButton(baseChoiceButton_, ResponsiveCommandBar::Secondary);
    commands->addButton(rightChoiceButton_, ResponsiveCommandBar::Secondary);
    commands->addButton(skipChoiceButton_, ResponsiveCommandBar::WideOnly);
    commands->addSeparator(ResponsiveCommandBar::Secondary);
    rulesToggleButton_->setObjectName(QStringLiteral("folderMergeRulesToggle"));
    rulesToggleButton_->setIcon(apptheme::icon(apptheme::IconId::Rules));
    rulesToggleButton_->setCheckable(true);
    workflowux::setDisclosureButton(rulesToggleButton_, false, text("过滤规则"));
    commands->addButton(rulesToggleButton_, ResponsiveCommandBar::Secondary, text("规则"));

    includeEdit_->setObjectName(QStringLiteral("folderMergeIncludePatterns"));
    includeEdit_->setPlaceholderText(text("包含规则，如 *.cpp;*.h"));
    excludeEdit_->setObjectName(QStringLiteral("folderMergeExcludePatterns"));
    excludeEdit_->setPlaceholderText(text("排除规则，如 .git;node_modules;*.tmp"));
    hiddenCheck_->setObjectName(QStringLiteral("folderMergeIncludeHidden"));
    hiddenCheck_->setChecked(true);

    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    auto* advGrid = new QGridLayout(sessionAdvancedRow);
    advGrid->setContentsMargins(6, 4, 6, 4);
    advGrid->setHorizontalSpacing(6);
    advGrid->setVerticalSpacing(4);
    advGrid->addWidget(new QLabel(text("包含规则"), sessionAdvancedRow), 0, 0);
    advGrid->addWidget(includeEdit_, 0, 1);
    advGrid->addWidget(new QLabel(text("排除规则"), sessionAdvancedRow), 0, 2);
    advGrid->addWidget(excludeEdit_, 0, 3);
    advGrid->addWidget(hiddenCheck_, 0, 4);
    advGrid->setColumnStretch(1, 1);
    advGrid->setColumnStretch(3, 1);
    sessionAdvancedRow->setVisible(false);
    connect(rulesToggleButton_, &QToolButton::toggled, this, [this, sessionAdvancedRow](bool checked) {
        sessionAdvancedRow->setVisible(checked);
        workflowux::setDisclosureButton(rulesToggleButton_, checked);
    });

    table_->setColumnCount(9);
    table_->setHorizontalHeaderLabels({
        text("相对路径"), text("三方状态"), text("采用选择"),
        text("左侧大小"), text("基准大小"), text("右侧大小"),
        text("左侧修改时间"), text("基准修改时间"), text("右侧修改时间")
    });
    table_->verticalHeader()->setVisible(false);
    table_->verticalHeader()->setDefaultSectionSize(26);
    table_->setAlternatingRowColors(true);
    QHeaderView* hh = table_->horizontalHeader();
    hh->setStretchLastSection(false);
    hh->setMinimumSectionSize(64);
    hh->setSectionResizeMode(QHeaderView::Interactive);
    table_->setColumnWidth(1, 128);
    table_->setColumnWidth(2, 82);
    table_->setColumnWidth(3, 68);
    table_->setColumnWidth(4, 68);
    table_->setColumnWidth(5, 68);
    table_->setColumnWidth(6, 138);
    table_->setColumnWidth(7, 138);
    table_->setColumnWidth(8, 138);
    hh->setSectionResizeMode(0, QHeaderView::Stretch);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setObjectName(QStringLiteral("folderMergeResults"));
    table_->setToolTip(text("支持多选批量裁决；双击文本冲突行可直达三方文本合并，二进制文件将打开对比视图"));
    const auto openRowAction = [this](int row) {
        if (row < 0 || row >= table_->rowCount()) return;
        QTableWidgetItem* pathItem = table_->item(row, 0);
        const int entryIdx = pathItem ? pathItem->data(Qt::UserRole).toInt() : -1;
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
                text("该文件为二进制或非文本格式，不支持三方文本合并，已打开对比视图，请返回后选择采用左侧/基准/右侧。"));
            return;
        }
        const QString outRoot = outputEdit_->text().trimmed();
        const QString outFile = outRoot.isEmpty() ? QString() : QDir(outRoot).filePath(e.relativePath);
        emit openTextMergeRequested(e.basePath, e.leftPath, e.rightPath, outFile, e.relativePath);
    };
    QObject::connect(table_, &QTableWidget::cellDoubleClicked, this, [openRowAction](int row, int) {
        openRowAction(row);
    });
    table_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table_, &QWidget::customContextMenuRequested, this, [this, openRowAction](const QPoint& pos) {
        const QModelIndex idx = table_->indexAt(pos);
        if (!idx.isValid()) return;
        if (table_->selectionModel() && !table_->selectionModel()->isRowSelected(idx.row(), QModelIndex())) {
            table_->selectRow(idx.row());
        }
        QTableWidgetItem* pathItem = table_->item(idx.row(), 0);
        const int entryIdx = pathItem ? pathItem->data(Qt::UserRole).toInt() : -1;
        const bool isBin = entryIdx >= 0 && entryIdx < entries_.size()
            && isBinaryMergeEntry(entries_.at(entryIdx));
        QMenu menu(table_);
        menu.addAction(isBin ? text("在对比视图中打开 (Enter)") : text("在三方文本合并中打开 (Enter)"),
                       this, [openRowAction, idx]() {
            openRowAction(idx.row());
        });
        menu.addSeparator();
        menu.addAction(text("采用左侧"), this, &FolderMergeDialog::chooseLeft);
        menu.addAction(text("采用基准"), this, &FolderMergeDialog::chooseBase);
        menu.addAction(text("采用右侧"), this, &FolderMergeDialog::chooseRight);
        menu.addAction(text("跳过"), this, &FolderMergeDialog::chooseSkip);
        menu.exec(table_->viewport()->mapToGlobal(pos));
    });
    for (Qt::Key key : {Qt::Key_Return, Qt::Key_Enter}) {
        auto* enterSc = new QShortcut(QKeySequence(key), table_);
        enterSc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(enterSc, &QShortcut::activated, this, [this, openRowAction]() {
            if (table_->currentRow() >= 0) openRowAction(table_->currentRow());
        });
    }

    filterCombo_->setObjectName(QStringLiteral("folderMergeFilterCombo"));
    filterCombo_->addItem(text("全部条目"), 0);
    filterCombo_->addItem(text("仅冲突与未解决"), 1);
    filterCombo_->addItem(text("仅已手动合并"), 2);
    filterCombo_->addItem(text("仅发生变更"), 3);
    filterEdit_->setObjectName(QStringLiteral("folderMergeFilterEdit"));
    filterEdit_->setPlaceholderText(text("按相对路径过滤..."));
    filterEdit_->setClearButtonEnabled(true);
    filterEdit_->setMaximumWidth(200);
    commands->addAuxiliaryWidget(filterCombo_, ResponsiveCommandBar::Secondary);
    commands->addAuxiliaryWidget(filterEdit_, ResponsiveCommandBar::Secondary);

    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(table_, 1);

    auto* sessionHeader = new workflowux::CompareShellHeader(commands, pathsWidget, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);

    QAction* leftBrowseAction = new QAction(text("选择左侧文件夹..."), this);
    QAction* baseBrowseAction = new QAction(text("选择基准文件夹..."), this);
    QAction* rightBrowseAction = new QAction(text("选择右侧文件夹..."), this);
    QAction* outputBrowseAction = new QAction(text("选择输出文件夹..."), this);
    QObject::connect(analyzeAction_, &QAction::triggered, analyzeButton_, &QPushButton::click);
    QObject::connect(executeAction_, &QAction::triggered, executeButton_, &QPushButton::click);
    QObject::connect(cancelAction_, &QAction::triggered, cancelButton_, &QPushButton::click);
    QObject::connect(leftBrowseAction, &QAction::triggered, leftBrowse, &QPushButton::click);
    QObject::connect(baseBrowseAction, &QAction::triggered, baseBrowse, &QPushButton::click);
    QObject::connect(rightBrowseAction, &QAction::triggered, rightBrowse, &QPushButton::click);
    QObject::connect(outputBrowseAction, &QAction::triggered, outputBrowse, &QPushButton::click);
    leftChoiceAction_ = new QAction(text("采用左侧"), this);
    baseChoiceAction_ = new QAction(text("采用基准"), this);
    rightChoiceAction_ = new QAction(text("采用右侧"), this);
    skipChoiceAction_ = new QAction(text("跳过"), this);
    QObject::connect(leftChoiceAction_, &QAction::triggered, leftChoiceButton_, &QPushButton::click);
    QObject::connect(baseChoiceAction_, &QAction::triggered, baseChoiceButton_, &QPushButton::click);
    QObject::connect(rightChoiceAction_, &QAction::triggered, rightChoiceButton_, &QPushButton::click);
    QObject::connect(skipChoiceAction_, &QAction::triggered, skipChoiceButton_, &QPushButton::click);
    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, analyzeAction_},
                             {QString(), nullptr, executeAction_},
                             {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction}, {QString(), nullptr, baseBrowseAction}, {QString(), nullptr, rightBrowseAction}, {QString(), nullptr, outputBrowseAction}};
    shellCommands.edit = {{QString(), nullptr, leftChoiceAction_},
                          {QString(), nullptr, baseChoiceAction_},
                          {QString(), nullptr, rightChoiceAction_},
                          {QString(), nullptr, skipChoiceAction_}};

    QVBoxLayout* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell,
        text("三方文件夹合并"), shellCommands, menus);
    root->addWidget(shell, 1);

    executeButton_->setEnabled(false);
    executeAction_->setEnabled(false);
    for (QLineEdit* edit : {leftEdit_, baseEdit_, rightEdit_, outputEdit_, includeEdit_, excludeEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, &FolderMergeDialog::notifyInputsChanged);
    }
    connect(hiddenCheck_, &QCheckBox::toggled, this, &FolderMergeDialog::notifyInputsChanged);
    for (QLineEdit* edit : {includeEdit_, excludeEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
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
            table_->setRowCount(0);
            executeButton_->setEnabled(false);
            executeAction_->setEnabled(false);
            updateChoiceButtons();
            summaryLabel_->setText(reason);
        }
    };
    for (QLineEdit* edit : {leftEdit_, baseEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, [invalidateAnalysis]() {
            invalidateAnalysis(text("输入文件夹路径已变更，请重新分析三方差异。"));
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
        connect(edit, &QLineEdit::textChanged, this, [invalidateAnalysis]() {
            invalidateAnalysis(text("过滤规则已变更，请重新分析三方差异。"));
        });
    }
    connect(hiddenCheck_, &QCheckBox::toggled, this, [invalidateAnalysis](bool) {
        invalidateAnalysis(text("隐藏文件选项已变更，请重新分析三方差异。"));
    });
    connect(outputEdit_, &QLineEdit::textChanged, this, [this]() {
        if (!restoring_ && !entries_.isEmpty()) updateSummary();
    });
    connect(leftBrowse, &QPushButton::clicked, this, &FolderMergeDialog::browseLeft);
    connect(baseBrowse, &QPushButton::clicked, this, &FolderMergeDialog::browseBase);
    connect(rightBrowse, &QPushButton::clicked, this, &FolderMergeDialog::browseRight);
    connect(outputBrowse, &QPushButton::clicked, this, &FolderMergeDialog::browseOutput);
    connect(analyzeButton_, &QPushButton::clicked, this, &FolderMergeDialog::analyze);
    connect(executeButton_, &QPushButton::clicked, this, &FolderMergeDialog::execute);
    connect(cancelButton_, &QPushButton::clicked, this, &FolderMergeDialog::cancelTask);
    connect(leftChoiceButton_, &QPushButton::clicked, this, &FolderMergeDialog::chooseLeft);
    connect(baseChoiceButton_, &QPushButton::clicked, this, &FolderMergeDialog::chooseBase);
    connect(rightChoiceButton_, &QPushButton::clicked, this, &FolderMergeDialog::chooseRight);
    connect(skipChoiceButton_, &QPushButton::clicked, this, &FolderMergeDialog::chooseSkip);
    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { rebuildTable(); });
    connect(filterEdit_, &QLineEdit::textChanged, this, [this](const QString&) { rebuildTable(); });
    auto* focusFilterSc = new QShortcut(QKeySequence::Find, this);
    focusFilterSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(focusFilterSc, &QShortcut::activated, this, [this]() {
        if (filterEdit_) {
            filterEdit_->setFocus(Qt::ShortcutFocusReason);
            filterEdit_->selectAll();
        }
    });
    const auto jumpConflict = [this](int dir) {
        const int rows = table_->rowCount();
        if (rows <= 0) return;
        const int rawCur = table_->currentRow();
        const int start = (rawCur < 0) ? (dir > 0 ? -1 : rows) : rawCur;
        for (int step = 1; step <= rows; ++step) {
            const int r = (start + dir * step + rows * 2) % rows;
            const QTableWidgetItem* item = table_->item(r, 0);
            const int ei = item ? item->data(Qt::UserRole).toInt() : -1;
            if (ei >= 0 && ei < entries_.size()
                && (entries_.at(ei).choice == foldermerge::Unresolved
                    || entries_.at(ei).status == foldermerge::Conflict
                    || entries_.at(ei).status == foldermerge::AddedConflict
                    || entries_.at(ei).status == foldermerge::DeleteConflict
                    || entries_.at(ei).status == foldermerge::ReadError)) {
                table_->selectRow(r);
                table_->scrollToItem(table_->item(r, 0));
                return;
            }
        }
    };
    auto* prevConflictAct = new QAction(text("上一处冲突"), this);
    workflowux::bindCustomShortcut(prevConflictAct, QStringLiteral("prevDiff"), QKeySequence(Qt::Key_F7));
    addAction(prevConflictAct);
    connect(prevConflictAct, &QAction::triggered, this, [jumpConflict]() { jumpConflict(-1); });
    auto* nextConflictAct = new QAction(text("下一处冲突"), this);
    workflowux::bindCustomShortcut(nextConflictAct, QStringLiteral("nextDiff"), QKeySequence(Qt::Key_F8));
    addAction(nextConflictAct);
    connect(nextConflictAct, &QAction::triggered, this, [jumpConflict]() { jumpConflict(1); });
    workflowux::installStandardShortcuts(this, analyzeButton_, cancelButton_);
    workflowux::installLinkedFontZoom(this, {table_});
    workflowux::setTabSequence({leftEdit_, leftBrowse, baseEdit_, baseBrowse,
                                rightEdit_, rightBrowse, outputEdit_, outputBrowse,
                                analyzeButton_});
    if (table_->selectionModel()) {
        connect(table_->selectionModel(), &QItemSelectionModel::selectionChanged,
                this, &FolderMergeDialog::updateChoiceButtons);
    }
    updateChoiceButtons();
    scheduleAutoAnalyze();
}

FolderMergeDialog::~FolderMergeDialog()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
}

bool FolderMergeDialog::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

void FolderMergeDialog::setRunning(bool running)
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
    cancelButton_->setEnabled(running);
    cancelAction_->setEnabled(running);
    if (filterCombo_) filterCombo_->setEnabled(!running);
    if (filterEdit_) filterEdit_->setEnabled(!running);
    if (includeEdit_) includeEdit_->setEnabled(!running);
    if (excludeEdit_) excludeEdit_->setEnabled(!running);
    if (hiddenCheck_) hiddenCheck_->setEnabled(!running);
    if (running) {
        executeButton_->setEnabled(false);
        executeAction_->setEnabled(false);
        progressBar_->show();
    } else {
        progressBar_->hide();
    }
    updateChoiceButtons();
    emit busyChanged();
}

void FolderMergeDialog::updateChoiceButtons()
{
    const bool hasSelection = !busy()
        && !entries_.isEmpty()
        && table_->rowCount() > 0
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

bool FolderMergeDialog::shouldAutoAnalyze() const
{
    if (busy() || !entries_.isEmpty()) return false;
    const QString left = leftEdit_->text().trimmed();
    const QString base = baseEdit_->text().trimmed();
    const QString right = rightEdit_->text().trimmed();
    return !left.isEmpty() && !base.isEmpty() && !right.isEmpty()
        && QFileInfo(left).isDir() && QFileInfo(base).isDir() && QFileInfo(right).isDir();
}

void FolderMergeDialog::scheduleAutoAnalyze()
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

void FolderMergeDialog::cancelTask()
{
    if (!taskHost_ || !taskHost_->isRunning()) {
        return;
    }
    taskHost_->requestCancel();
    summaryLabel_->setText(text("正在取消三方文件夹任务..."));
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
}

void FolderMergeDialog::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

QString FolderMergeDialog::inputPath(int slot) const
{
    if (slot == 0) return leftEdit_->text().trimmed();
    if (slot == 1) return baseEdit_->text().trimmed();
    if (slot == 2) return rightEdit_->text().trimmed();
    return outputEdit_->text().trimmed();
}

void FolderMergeDialog::setInputPath(int slot, const QString& path)
{
    if (slot == 0) leftEdit_->setText(path);
    else if (slot == 1) baseEdit_->setText(path);
    else if (slot == 2) rightEdit_->setText(path);
    else outputEdit_->setText(path);
}

bool FolderMergeDialog::rejectBusyDrop()
{
    if (!busy()) {
        return false;
    }
    setDropStatus(text("文件夹合并任务正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void FolderMergeDialog::setDropStatus(const QString& message)
{
    summaryLabel_->setText(message);
}

std::optional<int> FolderMergeDialog::dropSlot(const QPoint& globalPos) const
{
    const QWidget* hit = childAt(mapFromGlobal(globalPos));
    if (!hit) return std::nullopt;
    const QList<QPair<int, const QWidget*>> edits = {
        {0, leftEdit_}, {1, baseEdit_}, {2, rightEdit_}, {3, outputEdit_}
    };
    for (const auto& entry : edits) {
        if (entry.second == hit || entry.second->isAncestorOf(hit)) return entry.first;
    }
    return std::nullopt;
}

void FolderMergeDialog::dropFolders(const QStringList& paths, std::optional<int> slot)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 3 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isDir();
        })) {
        setDropStatus(text("请拖入一个至三个本地文件夹。"));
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

QJsonObject FolderMergeDialog::sessionState() const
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

bool FolderMergeDialog::restoreState(const QJsonObject& state, QString* error)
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
