#include "mediacomparepage.h"
#include "apptheme.h"
#include "mediacomparepage_model.h"

#include "asynctaskhost.h"
#include "emptystateoverlay.h"
#include "formatregistry.h"
#include "formatutils.h"
#include "mediacover.h"
#include "mediacoverpanel.h"
#include "printbus.h"
#include "mediareport.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "toastwidget.h"
#include "toggleswitch.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QBuffer>
#include <QCheckBox>
#include <QClipboard>
#include <QColor>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QShortcut>
#include <QTableView>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>


MediaComparePage::MediaComparePage(const QString& leftPath,
                                       const QString& rightPath,
                                       QWidget* parent,
                                       const workflowux::AppMenus& menus)
    : QWidget(parent),
      leftEdit_(new QLineEdit(leftPath, this)),
      rightEdit_(new QLineEdit(rightPath, this)),
      quickFilterEdit_(new QLineEdit(this)),
      leftButton_(new QPushButton(i18n::tr("浏览..."), this)),
      rightButton_(new QPushButton(i18n::tr("浏览..."), this)),
      startButton_(new QPushButton(i18n::tr("重新比较"), this)),
      cancelButton_(new QPushButton(i18n::tr("取消"), this)),
      exportButton_(new QPushButton(i18n::tr("导出 CSV"), this)),
      differencesOnlyCheck_(new ToggleSwitch(i18n::tr("仅显示不同标签"), this)),
      ignoreCaseCheck_(new ToggleSwitch(i18n::tr("忽略标签值大小写差异"), this)),
      ignoreTrimWsCheck_(new ToggleSwitch(i18n::tr("忽略标签值首尾空白"), this)),
      advancedButton_(new QToolButton(this)),
      allButton_(new QToolButton(this)), differencesButton_(new QToolButton(this)),
      coverButton_(new QToolButton(this)),
      swapButton_(new QToolButton(this)),
      startAction_(new QAction(i18n::tr("重新比较"), this)),
      cancelAction_(new QAction(i18n::tr("取消"), this)),
      leftBrowseAction_(new QAction(i18n::tr("选择左侧媒体文件..."), this)),
      rightBrowseAction_(new QAction(i18n::tr("选择右侧媒体文件..."), this)),
      exportAction_(new QAction(i18n::tr("导出 CSV..."), this)),
      differencesAction_(new QAction(i18n::tr("仅显示差异"), this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      coverPanel_(new MediaCoverPanel(this)),
      pairedResults_(new PairedResultView(this)),
      table_(0),
      model_(new MediaResultModel(this)),
      taskHost_(new comparetask::AsyncTaskHost(this)),
      restoring_(false)
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        i18n::tr("请选择左右两个 MP3、FLAC、WAV、Ogg、Opus、MP4/M4A/MOV 或 MKV 文件。"), this);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    connect(startAction_, &QAction::triggered, this, &MediaComparePage::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &MediaComparePage::cancelCompare);
    connect(leftBrowseAction_, &QAction::triggered, this, &MediaComparePage::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &MediaComparePage::browseRight);
    connect(exportAction_, &QAction::triggered, this, &MediaComparePage::exportReport);
    differencesAction_->setCheckable(true);
    connect(differencesAction_, &QAction::toggled, differencesOnlyCheck_, &QCheckBox::setChecked);
    qRegisterMetaType<mediacompare::MediaCompareResult>("mediacompare::MediaCompareResult");
    setWindowTitle(i18n::tr("媒体标签比较"));
    resize(1100, 680);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    leftEdit_->setObjectName(QStringLiteral("mediaLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("mediaRightPath"));
    quickFilterEdit_->setObjectName(QStringLiteral("mediaQuickFilter"));
    quickFilterEdit_->setPlaceholderText(i18n::tr("筛选标签或值..."));
    quickFilterEdit_->setClearButtonEnabled(true);
    quickFilterEdit_->setMaximumWidth(200);
    leftButton_->setObjectName(QStringLiteral("mediaLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("mediaRightBrowse"));
    startButton_->setObjectName(QStringLiteral("mediaStartButton"));
    cancelButton_->setObjectName(QStringLiteral("mediaCancelButton"));
    exportButton_->setObjectName(QStringLiteral("mediaExportButton"));
    differencesOnlyCheck_->setObjectName(QStringLiteral("mediaDifferencesOnly"));
    ignoreCaseCheck_->setObjectName(QStringLiteral("mediaIgnoreCase"));
    ignoreTrimWsCheck_->setObjectName(QStringLiteral("mediaIgnoreTrimWhitespace"));
    advancedButton_->setObjectName(QStringLiteral("mediaRulesToggle"));
    advancedButton_->setCheckable(true);
    workflowux::setDisclosureButton(advancedButton_, false, i18n::tr("规则"));
    const QList<QPair<QToolButton*, QPair<QString, QString>>> taskButtons = {
        {allButton_, {QStringLiteral("mediaAll"), i18n::tr("全部")}},
        {differencesButton_, {QStringLiteral("mediaDiffs"), i18n::tr("差异")}},
        {coverButton_, {QStringLiteral("mediaCoverToggleButton"), i18n::tr("封面")}},
        {swapButton_, {QStringLiteral("mediaSwap"), i18n::tr("交换")}}
    };
    for (const auto& taskButton : taskButtons) { taskButton.first->setObjectName(taskButton.second.first); taskButton.first->setText(taskButton.second.second); }
    allButton_->setCheckable(true); allButton_->setChecked(true); differencesButton_->setCheckable(true);
    coverButton_->setCheckable(true);
    for (QToolButton* pill : {allButton_, differencesButton_, coverButton_}) {
        pill->setProperty("filterPill", true);
    }
    progressBar_->setObjectName(QStringLiteral("mediaProgress"));
    statusLabel_->setObjectName(QStringLiteral("mediaStatus"));
    pairedResults_->setObjectName(QStringLiteral("mediaPairedResults"));
    pairedResults_->setSideTitles(i18n::tr("左侧媒体 A"), i18n::tr("右侧媒体 B"));
    table_ = pairedResults_->leftView();
    table_->setObjectName(QStringLiteral("mediaResults"));
    pairedResults_->rightView()->setObjectName(QStringLiteral("mediaRightResults"));
    model_->setObjectName(QStringLiteral("mediaResultsModel"));
    pairedResults_->setModel(model_);
    pairedResults_->setVisibleColumns({0, 1, 3}, {2});
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);
    progressBar_->setRange(0, 2);

    QGridLayout* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    QLabel* leftPathLabel = new QLabel(i18n::tr("A"), this);
    QLabel* rightPathLabel = new QLabel(i18n::tr("B"), this);
    leftPathLabel->setToolTip(i18n::tr("左侧媒体 A"));
    rightPathLabel->setToolTip(i18n::tr("右侧媒体 B"));
    leftPathLabel->setObjectName(QStringLiteral("mediaLeftPathSideBadge"));
    rightPathLabel->setObjectName(QStringLiteral("mediaRightPathSideBadge"));
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_,
                                   i18n::tr("左侧媒体文件路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_,
                                   i18n::tr("右侧媒体文件路径"));
    paths->addWidget(leftPathLabel, 0, 0);
    paths->addWidget(leftEdit_, 0, 1);
    paths->addWidget(leftButton_, 0, 2);
    paths->addWidget(rightPathLabel, 0, 3);
    paths->addWidget(rightEdit_, 0, 4);
    paths->addWidget(rightButton_, 0, 5);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(4, 1);
    QWidget* pathsWidget = new QWidget(this);
    pathsWidget->setLayout(paths);

    allButton_->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    differencesButton_->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    coverButton_->setIcon(apptheme::icon(apptheme::IconId::ImageCompare));
    swapButton_->setIcon(apptheme::icon(apptheme::IconId::Swap));
    startButton_->setIcon(apptheme::icon(apptheme::IconId::Reload));
    cancelButton_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    exportButton_->setIcon(apptheme::icon(apptheme::IconId::Save));
    for (QToolButton* tb : {allButton_, differencesButton_, coverButton_, swapButton_}) {
        tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        tb->setIconSize(QSize(14, 14));
    }
    for (QPushButton* pb : {startButton_, cancelButton_, exportButton_}) pb->setIconSize(QSize(14, 14));

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("mediaCommandBar"), this);
    auto* filterSeg = new SegmentedGroup(this);
    filterSeg->setObjectName(QStringLiteral("mediaFilterSegment"));
    filterSeg->setButtons({allButton_, differencesButton_});
    controls->addWidget(filterSeg);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(advancedButton_, ResponsiveCommandBar::Secondary, i18n::tr("规则"));
    controls->addButton(coverButton_, ResponsiveCommandBar::WideOnly, i18n::tr("封面"));
    pairedResults_->attachNav(controls);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary, i18n::tr("交换"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, i18n::tr("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Essential, i18n::tr("取消"));
    workflowux::bindReloadCancelSlot(startButton_, cancelButton_, false);
    controls->addButton(exportButton_, ResponsiveCommandBar::WideOnly);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addAuxiliaryWidget(quickFilterEdit_, ResponsiveCommandBar::Secondary);

    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    sessionAdvancedRow->setVisible(false);

    rulesDialog_ = new SessionRulesDialog(i18n::tr("媒体标签比较规则"), this);
    rulesDialog_->setObjectName(QStringLiteral("mediaRulesDialog"));
    auto* rulesTab = new QWidget(rulesDialog_);
    auto* rulesLay = new QVBoxLayout(rulesTab);
    rulesLay->setContentsMargins(0, 0, 0, 0);
    rulesLay->setSpacing(10);
    rulesLay->addWidget(SessionRulesDialog::createGroupCard(
        i18n::tr("标签内容比对规则"), {ignoreCaseCheck_, ignoreTrimWsCheck_}, rulesTab));
    rulesLay->addWidget(SessionRulesDialog::createGroupCard(
        i18n::tr("显示过滤"), {differencesOnlyCheck_}, rulesTab));
    rulesDialog_->addTab(i18n::tr("比较规则"), rulesTab);
    rulesDialog_->setApplyHandler([this]() {
        const bool diffOnly = differencesOnlyCheck_->isChecked();
        allButton_->setChecked(!diffOnly);
        differencesButton_->setChecked(diffOnly);
        if (differencesAction_->isChecked() != diffOnly) {
            QSignalBlocker b(differencesAction_);
            differencesAction_->setChecked(diffOnly);
        }
        notifyInputsChanged();
        populateTable();
    });
    connect(advancedButton_, &QToolButton::toggled, this, [this](bool checked) {
        workflowux::setDisclosureButton(advancedButton_, checked);
        if (!rulesDialog_) return;
        if (checked) rulesDialog_->openRules();
        else if (rulesDialog_->isVisible()) rulesDialog_->reject();
    });
    connect(rulesDialog_, &QDialog::finished, this, [this](int) {
        if (advancedButton_ && advancedButton_->isChecked()) advancedButton_->setChecked(false);
    });


    pairedResults_->setSplitRatio(60, 40);
    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        view->verticalHeader()->setDefaultSectionSize(24);
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
        view->setColumnWidth(0, 176);
        view->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        view->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        view->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Fixed);
        view->setColumnWidth(3, qMax(72, view->fontMetrics().horizontalAdvance(i18n::tr("不同")) + 24));
    }
    pairedResults_->persistLayout(QStringLiteral("media"));
    pairedResults_->setEmptyOverlayEnabled(false);
    pairedResults_->setMenuHook([this](QMenu& menu, int row, int) {
        const QString tag = model_->index(row, 0).data(Qt::DisplayRole).toString();
        const QString leftVal = model_->index(row, 1).data(Qt::DisplayRole).toString();
        const QString rightVal = model_->index(row, 2).data(Qt::DisplayRole).toString();
        QAction* copyPair = menu.addAction(i18n::tr("复制标签对照"));
        connect(copyPair, &QAction::triggered, this, [this, tag, leftVal, rightVal]() {
            if (QClipboard* cb = QApplication::clipboard()) {
                cb->setText(QStringLiteral("%1\t%2\t%3").arg(tag, leftVal, rightVal));
                ToastWidget::showToast(this, i18n::tr("已复制媒体标签到剪贴板"));
            }
        });
        QAction* toggleCover = menu.addAction(coverButton_->isChecked() ? i18n::tr("隐藏封面图面板") : i18n::tr("显示封面图面板"));
        connect(toggleCover, &QAction::triggered, coverButton_, &QToolButton::toggle);
        if (QFileInfo::exists(inputPath(false))) {
            QAction* revealLeft = menu.addAction(i18n::tr("在资源管理器中显示左侧媒体文件"));
            connect(revealLeft, &QAction::triggered, this, [this]() { workflowux::revealInExplorer(inputPath(false)); });
        }
        if (QFileInfo::exists(inputPath(true))) {
            QAction* revealRight = menu.addAction(i18n::tr("在资源管理器中显示右侧媒体文件"));
            connect(revealRight, &QAction::triggered, this, [this]() { workflowux::revealInExplorer(inputPath(true)); });
        }
    });
    emptyOverlay_ = new EmptyStateOverlay(pairedResults_);
    emptyOverlay_->setIcon(apptheme::IconId::MediaCompare);
    emptyOverlay_->setTitle(i18n::tr("开始媒体标签比较"));
    emptyOverlay_->setDescription(i18n::tr("拖入两个 MP3 / FLAC / WAV / Ogg / Opus / MP4 / M4A / MKV 文件，对比标签、码率与内嵌封面"));
    emptyOverlay_->setAction(i18n::tr("选择左侧媒体文件"), [this]() { browseLeft(); });
    emptyOverlay_->attachTo(pairedResults_);
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    coverPanel_->setVisible(false);
    sessionContentLayout->addWidget(coverPanel_);
    sessionContentLayout->addWidget(pairedResults_, 1);

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathsWidget, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);

    QAction* coverPanelAction = workflowux::registerOptionalPanel(
        this, coverPanel_, i18n::tr("专辑封面图对照面板"),
        QStringLiteral("media/coverPanelVisible"), false,
        coverButton_, coverPanel_->closeButton());
    connect(coverPanel_, &MediaCoverPanel::compareCoversRequested, this,
            [this](const QByteArray& leftBytes, const QString& leftFmt,
                   const QByteArray& rightBytes, const QString& rightFmt) {
        if (!coverTempDir_) coverTempDir_ = std::make_unique<QTemporaryDir>();
        if (!coverTempDir_->isValid()) return;
        const int seq = ++coverExportSeq_;
        auto extOf = [](const QString& fmt) {
            if (fmt.compare(QStringLiteral("JPEG"), Qt::CaseInsensitive) == 0) return QStringLiteral("jpg");
            if (fmt.compare(QStringLiteral("WEBP"), Qt::CaseInsensitive) == 0) return QStringLiteral("webp");
            return QStringLiteral("png");
        };
        const QString lp = coverTempDir_->filePath(QStringLiteral("cover_left_%1.%2").arg(seq).arg(extOf(leftFmt)));
        const QString rp = coverTempDir_->filePath(QStringLiteral("cover_right_%1.%2").arg(seq).arg(extOf(rightFmt)));
        QFile lf(lp);
        QFile rf(rp);
        if (lf.open(QIODevice::WriteOnly | QIODevice::Truncate) && lf.write(leftBytes) == leftBytes.size()
            && rf.open(QIODevice::WriteOnly | QIODevice::Truncate) && rf.write(rightBytes) == rightBytes.size()) {
            lf.close();
            rf.close();
            emit openFilesRequested(lp, rp);
        }
    });

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, startAction_}, {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction_}, {QString(), nullptr, rightBrowseAction_}, {QString(), nullptr, exportAction_}};
    shellCommands.view = {{QString(), nullptr, differencesAction_},
                          {QString(), nullptr, nullptr},
                          {QString(), nullptr, coverPanelAction}};

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell,
        i18n::tr("媒体标签比较"), shellCommands, menus);
    layout->addWidget(shell, 1);

    workflowux::setShellAction(allButton_, workflowux::ShellAll);
    workflowux::setShellAction(differencesButton_, workflowux::ShellDifferences);
    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(startButton_, workflowux::ShellReload);
    connect(leftEdit_, &QLineEdit::textChanged, this, &MediaComparePage::notifyInputsChanged);
    connect(rightEdit_, &QLineEdit::textChanged, this, &MediaComparePage::notifyInputsChanged);
    auto* filterDebounce = new QTimer(this);
    filterDebounce->setSingleShot(true);
    filterDebounce->setInterval(150);
    connect(filterDebounce, &QTimer::timeout, this, &MediaComparePage::populateTable);
    connect(quickFilterEdit_, &QLineEdit::textChanged, this, [this, filterDebounce](const QString&) {
        if (!quickFilterEdit_->hasFocus() || model_->rowCount() <= 1000) {
            filterDebounce->stop();
            populateTable();
        } else {
            filterDebounce->start();
        }
    });
    connect(leftButton_, &QPushButton::clicked, this, &MediaComparePage::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &MediaComparePage::browseRight);
    for (QLineEdit* edit : {leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(startButton_, &QPushButton::clicked, this, &MediaComparePage::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &MediaComparePage::cancelCompare);
    connect(exportButton_, &QPushButton::clicked, this, &MediaComparePage::exportReport);
    connect(differencesOnlyCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        if (rulesDialog_ && rulesDialog_->isEditing()) return;
        notifyInputsChanged();
        allButton_->setChecked(!checked);
        differencesButton_->setChecked(checked);
        if (differencesAction_->isChecked() != checked) {
            QSignalBlocker b(differencesAction_);
            differencesAction_->setChecked(checked);
        }
        populateTable();
    });
    for (QCheckBox* ck : {ignoreCaseCheck_, ignoreTrimWsCheck_}) {
        connect(ck, &QCheckBox::toggled, this, [this](bool) {
            if (rulesDialog_ && rulesDialog_->isEditing()) return;
            notifyInputsChanged();
            populateTable();
        });
    }
    connect(allButton_, &QToolButton::clicked, this, [this]() { differencesOnlyCheck_->setChecked(false); });
    connect(differencesButton_, &QToolButton::clicked, this, [this]() { differencesOnlyCheck_->setChecked(true); });
    auto* focusFilterSc = new QShortcut(QKeySequence::Find, this);
    focusFilterSc->setContext(Qt::WidgetWithChildrenShortcut);
    workflowux::bindCustomShortcut(focusFilterSc, QStringLiteral("find"), QKeySequence::Find);
    connect(focusFilterSc, &QShortcut::activated, this, [this]() {
        if (quickFilterEdit_) {
            quickFilterEdit_->setFocus(Qt::ShortcutFocusReason);
            quickFilterEdit_->selectAll();
        }
    });
    connect(swapButton_, &QToolButton::clicked, this, &MediaComparePage::swapSides);
    workflowux::configureExport(exportButton_, i18n::tr("全部已读取的媒体标签和流字段"));
    workflowux::installStandardShortcuts(
        this, startButton_, cancelButton_, nullptr, nullptr,
        [this]() {
            if (quickFilterEdit_ && quickFilterEdit_->hasFocus()) {
                if (!quickFilterEdit_->text().isEmpty()) {
                    quickFilterEdit_->clear();
                }
                if (pairedResults_ && pairedResults_->leftView()) {
                    pairedResults_->leftView()->setFocus(Qt::ShortcutFocusReason);
                }
                return true;
            }
            return false;
        });
    workflowux::installLinkedFontZoom(this, {pairedResults_->leftView(), pairedResults_->rightView()});
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                allButton_, differencesButton_,
                                swapButton_, startButton_, cancelButton_,
                                exportButton_, pairedResults_->leftView()});
    setRunning(false);
}

MediaComparePage::~MediaComparePage()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
}

bool MediaComparePage::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

void MediaComparePage::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

bool MediaComparePage::canRecompare() const
{
    return !busy();
}

void MediaComparePage::recompare()
{
    if (canRecompare()) startCompare();
}

QString MediaComparePage::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
}

void MediaComparePage::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path);
}

bool MediaComparePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(i18n::tr("媒体比较正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void MediaComparePage::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<bool> MediaComparePage::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {table_, leftEdit_, leftButton_},
        {pairedResults_->rightView(), rightEdit_, rightButton_});
}

void MediaComparePage::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isFile();
        })) {
        setDropStatus(i18n::tr("请拖入一个或两个本地媒体文件。"));
        return;
    }
    if (paths.size() == 2) {
        setInputPath(false, paths.first());
        setInputPath(true, paths.last());
    } else {
        const bool right = side.value_or(!inputPath(false).isEmpty() && inputPath(true).isEmpty());
        if (busy()) return;
        setInputPath(right, paths.first());
    }
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
}

QJsonObject MediaComparePage::sessionState() const
{
    return {
        {QStringLiteral("mediaLeftPath"), leftEdit_->text()},
        {QStringLiteral("mediaRightPath"), rightEdit_->text()},
        {QStringLiteral("mediaDifferencesOnly"), differencesOnlyCheck_->isChecked()},
        {QStringLiteral("mediaIgnoreCase"), ignoreCaseCheck_->isChecked()},
        {QStringLiteral("mediaIgnoreTrimWhitespace"), ignoreTrimWsCheck_->isChecked()}
    };
}

bool MediaComparePage::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = i18n::tr("媒体任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    restoring_ = true;
    leftEdit_->setText(state.value(QStringLiteral("mediaLeftPath")).toString());
    rightEdit_->setText(state.value(QStringLiteral("mediaRightPath")).toString());
    differencesOnlyCheck_->setChecked(state.value(QStringLiteral("mediaDifferencesOnly")).toBool());
    ignoreCaseCheck_->setChecked(state.value(QStringLiteral("mediaIgnoreCase")).toBool());
    ignoreTrimWsCheck_->setChecked(state.value(QStringLiteral("mediaIgnoreTrimWhitespace")).toBool());
    restoring_ = false;
    return true;
}

void MediaComparePage::browseLeft()
{
    const QString path = workflowux::browseOpenFile(
        this, i18n::tr("选择左侧媒体文件"), leftEdit_->text(), rightEdit_->text(),
        QStringLiteral("media"), formatregistry::fileDialogFilter(QStringLiteral("media")));
    if (!path.isEmpty()) {
        leftEdit_->setText(path);
        if (!rightEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void MediaComparePage::swapSides()
{
    if (busy()) return;
    const QString left = leftEdit_->text(); leftEdit_->setText(rightEdit_->text());
    rightEdit_->setText(left); if (result_.ok) startCompare();
}

void MediaComparePage::browseRight()
{
    const QString path = workflowux::browseOpenFile(
        this, i18n::tr("选择右侧媒体文件"), rightEdit_->text(), leftEdit_->text(),
        QStringLiteral("media"), formatregistry::fileDialogFilter(QStringLiteral("media")));
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void MediaComparePage::runCompare()
{
    startCompare();
}

void MediaComparePage::startCompare()
{
    if (busy()) {
        return;
    }
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, i18n::tr("缺少文件"),
                             i18n::tr("请选择左右两个媒体文件。"));
        return;
    }
    const bool sameFiles = (leftPath == property("bfcLastLeftPath").toString()
                            && rightPath == property("bfcLastRightPath").toString()
                            && result_.ok);
    setProperty("bfcLastLeftPath", leftPath);
    setProperty("bfcLastRightPath", rightPath);
    if (!sameFiles) {
        result_ = mediacompare::MediaCompareResult();
        coverPanel_->clearCovers();
        model_->refresh(0, differencesOnlyCheck_->isChecked());
    }
    progressBar_->setValue(0);
    statusLabel_->setText(i18n::tr("正在读取媒体元数据..."));
    workflowux::setRetryState(startButton_, i18n::tr("重新比较"), false);
    struct MediaJobPayload {
        mediacompare::MediaCompareResult result;
        mediacompare::CoverArtInfo leftCover;
        mediacompare::CoverArtInfo rightCover;
        QImage leftThumb;
        QImage rightThumb;
    };
    auto payload = std::make_shared<MediaJobPayload>();
    taskHost_->start(
        [leftPath, rightPath, payload](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            payload->result = mediacompare::compareMediaTags(
                leftPath, rightPath,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [&report](const mediacompare::MediaProgress& progress) {
                    report(progress.filesProcessed, progress.filesTotal,
                           QString::number(progress.metadataBytesRead));
                });
            if (payload->result.ok && !canceled.load(std::memory_order_acquire)) {
                payload->leftCover = mediacompare::extractCoverArt(leftPath);
                payload->rightCover = mediacompare::extractCoverArt(rightPath);
                auto decodeThumb = [](const mediacompare::CoverArtInfo& info) {
                    if (!info.present || info.imageBytes.isEmpty()) return QImage();
                    QByteArray copy = info.imageBytes;
                    QBuffer buf(&copy);
                    buf.open(QIODevice::ReadOnly);
                    QImageReader reader(&buf);
                    reader.setAutoTransform(true);
                    const QSize rawSz = reader.size();
                    if (rawSz.isValid() && !rawSz.isEmpty()) {
                        QSize scaled = rawSz;
                        scaled.scale(96, 96, Qt::KeepAspectRatio);
                        reader.setScaledSize(scaled);
                    }
                    QImage img = reader.read();
                    if (img.isNull()) return QImage();
                    if (img.width() > 96 || img.height() > 96) {
                        img = img.scaled(96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    }
                    return img;
                };
                payload->leftThumb = decodeThumb(payload->leftCover);
                payload->rightThumb = decodeThumb(payload->rightCover);
            }
            comparetask::AsyncTaskOutcome out;
            out.ok = payload->result.ok;
            out.canceled = payload->result.canceled || canceled.load(std::memory_order_acquire);
            out.error = payload->result.error.isEmpty() ? i18n::tr("无法完成媒体比较。") : payload->result.error;
            return out;
        },
        [this, payload](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || payload->result.canceled) comparisonCanceled();
            else if (!out.ok || !payload->result.ok) comparisonFailed(out.error);
            else {
                coverPanel_->setCovers(payload->leftCover, payload->leftThumb,
                                       payload->rightCover, payload->rightThumb);
                comparisonCompleted(payload->result);
            }
            setRunning(false);
        },
        [this](int done, int total, const QString& bytesStr) {
            updateProgress(done, total, bytesStr.toULongLong());
        });
    setRunning(true);
}

void MediaComparePage::cancelCompare()
{
    if (busy()) {
        taskHost_->requestCancel();
        cancelButton_->setEnabled(false);
        cancelAction_->setEnabled(false);
        statusLabel_->setText(i18n::tr("正在取消媒体标签比较..."));
    }
}

void MediaComparePage::exportReport()
{
    if (!result_.ok) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(
        this, i18n::tr("导出媒体标签报告"), QString(), i18n::tr("CSV 文件 (*.csv)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!mediacompare::saveMediaReportCsv(path, result_, &error)) {
        QMessageBox::warning(this, i18n::tr("导出失败"), error);
        return;
    }
    const QString msg = i18n::tr("媒体标签报告已保存：") + path;
    statusLabel_->setText(msg);
    ToastWidget::showToast(this, msg);
}

void MediaComparePage::updateProgress(int filesProcessed,
                                        int filesTotal,
                                        quint64 metadataBytesRead)
{
    progressBar_->setRange(0, filesTotal);
    progressBar_->setValue(filesProcessed);
    statusLabel_->setText(i18n::tr("已读取 %1 / %2 个文件，元数据 %3")
                              .arg(filesProcessed)
                              .arg(filesTotal)
                              .arg(formatutils::formatBytes(static_cast<qint64>(metadataBytesRead),
                                                            formatutils::ByteUnitStyle::Short)));
}

void MediaComparePage::comparisonCompleted(const mediacompare::MediaCompareResult& result)
{
    result_ = result;
    populateTable();
    pairedResults_->selectFirstDifference();
    progressBar_->setValue(progressBar_->maximum());
    statusLabel_->setText(result.equal
                              ? i18n::tr("媒体标签比较完成：相同。")
                              : i18n::tr("媒体标签比较完成：发现 %1 项差异。")
                                    .arg(result.differences.size()));
}

void MediaComparePage::comparisonCanceled()
{
    statusLabel_->setText(i18n::tr("媒体标签比较已取消。"));
}

void MediaComparePage::comparisonFailed(const QString& error)
{
    statusLabel_->setText(i18n::tr("媒体标签比较失败：") + error);
    workflowux::setRetryState(startButton_, i18n::tr("重新比较"), true);
}

void MediaComparePage::populateTable()
{
    model_->refresh(&result_, differencesOnlyCheck_->isChecked(), quickFilterEdit_->text(),
                    ignoreCaseCheck_->isChecked(), ignoreTrimWsCheck_->isChecked());
    pairedResults_->setTotalDifferenceCount(model_->differenceCount());
    const bool filtered = differencesOnlyCheck_->isChecked() || !quickFilterEdit_->text().trimmed().isEmpty();
    pairedResults_->setEmptyOverlayEnabled(result_.ok);
    if (result_.ok) {
        pairedResults_->setEmptyText(
            filtered && model_->rowCount() == 0
                ? i18n::tr("当前筛选没有匹配结果")
                : i18n::tr("没有可显示的比较结果"));
    }
    if (emptyOverlay_) emptyOverlay_->setVisible(!busy() && !result_.ok);
    pairedResults_->refreshNavigation();
}

void MediaComparePage::setRunning(bool running)
{
    if (emptyOverlay_) emptyOverlay_->setVisible(!running && !result_.ok);
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    swapButton_->setEnabled(!running);
    startButton_->setEnabled(!running);
    workflowux::bindReloadCancelSlot(startButton_, cancelButton_, running);
    differencesOnlyCheck_->setEnabled(!running);
    ignoreCaseCheck_->setEnabled(!running);
    ignoreTrimWsCheck_->setEnabled(!running);
    exportButton_->setEnabled(!running && result_.ok);
    startAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    exportAction_->setEnabled(!running && result_.ok);
    differencesAction_->setEnabled(!running);
    emit busyChanged();
}

bool MediaComparePage::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = i18n::tr("当前没有可导出的媒体标签比较结果。");
        return false;
    }
    QVector<QStringList> rows;
    for (const auto& f : result_.differences) {
        rows.append(QStringList{i18n::tr("不同"), f.field, f.leftValue, f.rightValue});
    }
    printbus::PrintJob job;
    job.title = i18n::tr("媒体标签比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{i18n::tr("左侧文件"), leftEdit_->text()}, {i18n::tr("右侧文件"), rightEdit_->text()}},
        {i18n::tr("状态"), i18n::tr("标签"), i18n::tr("左侧值"), i18n::tr("右侧值")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_Media_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void MediaComparePage::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("打印预览"), i18n::tr("请先完成媒体标签比较。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& f : result_.differences) {
        rows.append(QStringList{i18n::tr("不同"), f.field, f.leftValue, f.rightValue});
    }
    printbus::PrintJob job;
    job.title = i18n::tr("媒体标签比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{i18n::tr("左侧文件"), leftEdit_->text()}, {i18n::tr("右侧文件"), rightEdit_->text()}},
        {i18n::tr("状态"), i18n::tr("标签"), i18n::tr("左侧值"), i18n::tr("右侧值")},
        rows);
    printbus::preview(this, job);
}

void MediaComparePage::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, i18n::tr("导出 PDF"), i18n::tr("请先完成媒体标签比较。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& f : result_.differences) {
        rows.append(QStringList{i18n::tr("不同"), f.field, f.leftValue, f.rightValue});
    }
    printbus::PrintJob job;
    job.title = i18n::tr("媒体标签比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{i18n::tr("左侧文件"), leftEdit_->text()}, {i18n::tr("右侧文件"), rightEdit_->text()}},
        {i18n::tr("状态"), i18n::tr("标签"), i18n::tr("左侧值"), i18n::tr("右侧值")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_Media_Report.pdf");
    printbus::promptExportPdf(this, job);
}

void MediaComparePage::applyPreferences()
{
    workflowux::refreshPagePreferences(this);
}
