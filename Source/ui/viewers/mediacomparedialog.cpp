#include "mediacomparedialog.h"

#include "asynctaskhost.h"
#include "formatregistry.h"
#include "mediacover.h"
#include "mediacoverpanel.h"
#include "printbus.h"
#include "mediareport.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QShortcut>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

} // namespace

class MediaResultModel : public QAbstractTableModel {
public:
    explicit MediaResultModel(QObject* parent)
        : QAbstractTableModel(parent), result_(0), sortColumn_(0),
          sortOrder_(Qt::AscendingOrder)
    {
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : fields_.size();
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 4;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!result_ || !index.isValid() || index.row() < 0
            || index.row() >= fields_.size() || index.column() < 0
            || index.column() >= 4) {
            return QVariant();
        }
        const QString& field = fields_.at(index.row());
        const bool hasLeft = result_->left.fields.contains(field);
        const bool hasRight = result_->right.fields.contains(field);
        const QString leftValue = result_->left.fields.value(field);
        const QString rightValue = result_->right.fields.value(field);
        const bool equal = hasLeft && hasRight && leftValue == rightValue;
        if (role == Qt::BackgroundRole) {
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            if ((index.column() == 1 && !hasLeft) || (index.column() == 2 && !hasRight)) {
                return QBrush(dark ? QColor(45, 52, 64) : QColor(226, 232, 240), Qt::BDiagPattern);
            }
            if (!equal) {
                return dark ? QColor(62, 30, 36) : QColor(255, 225, 228);
            }
        }
        if (role == Qt::UserRole + 1) {
            return !equal;
        }
        if (role != Qt::DisplayRole) {
            return QVariant();
        }
        return displayValue(field, index.column());
    }

    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return QVariant();
        }
        static const char* headers[] = {"标签", "值", "值", "状态"};
        return section >= 0 && section < 4 ? text(headers[section]) : QVariant();
    }

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override
    {
        if (column < 0 || column >= 4) {
            return;
        }
        beginResetModel();
        sortColumn_ = column;
        sortOrder_ = order;
        sortFields();
        endResetModel();
    }

    void refresh(const mediacompare::MediaCompareResult* result,
                 bool differencesOnly,
                 const QString& filterText = QString())
    {
        beginResetModel();
        result_ = result && result->ok ? result : 0;
        fields_.clear();
        if (result_) {
            QSet<QString> fieldSet;
            for (auto it = result_->left.fields.constBegin();
                 it != result_->left.fields.constEnd(); ++it) {
                fieldSet.insert(it.key());
            }
            for (auto it = result_->right.fields.constBegin();
                 it != result_->right.fields.constEnd(); ++it) {
                fieldSet.insert(it.key());
            }
            fields_ = fieldSet.values();
            fields_.sort(Qt::CaseInsensitive);
            if (differencesOnly) {
                for (int i = fields_.size() - 1; i >= 0; --i) {
                    const QString& field = fields_.at(i);
                    const bool hasLeft = result_->left.fields.contains(field);
                    const bool hasRight = result_->right.fields.contains(field);
                    if (hasLeft == hasRight
                        && (!hasLeft || result_->left.fields.value(field)
                                           == result_->right.fields.value(field))) {
                        fields_.removeAt(i);
                    }
                }
            }
            const QString needle = filterText.trimmed();
            if (!needle.isEmpty()) {
                for (int i = fields_.size() - 1; i >= 0; --i) {
                    const QString& field = fields_.at(i);
                    const QString lv = result_->left.fields.value(field);
                    const QString rv = result_->right.fields.value(field);
                    if (!field.contains(needle, Qt::CaseInsensitive)
                        && !lv.contains(needle, Qt::CaseInsensitive)
                        && !rv.contains(needle, Qt::CaseInsensitive)) {
                        fields_.removeAt(i);
                    }
                }
            }
            sortFields();
        }
        endResetModel();
    }

private:
    QVariant displayValue(const QString& field, int column) const
    {
        const bool hasLeft = result_->left.fields.contains(field);
        const bool hasRight = result_->right.fields.contains(field);
        const QString leftValue = result_->left.fields.value(field);
        const QString rightValue = result_->right.fields.value(field);
        const bool equal = hasLeft && hasRight && leftValue == rightValue;
        switch (column) {
        case 0: return field;
        case 1: return !hasLeft ? QString() : leftValue.isEmpty() ? text("(空)") : leftValue;
        case 2: return !hasRight ? QString() : rightValue.isEmpty() ? text("(空)") : rightValue;
        case 3: return equal ? text("相同") : text("不同");
        default: return QVariant();
        }
    }

    void sortFields()
    {
        const int column = sortColumn_;
        const Qt::SortOrder order = sortOrder_;
        std::stable_sort(fields_.begin(), fields_.end(),
                         [this, column, order](const QString& left,
                                               const QString& right) {
            const int comparison = QString::localeAwareCompare(
                displayValue(left, column).toString(),
                displayValue(right, column).toString());
            return order == Qt::AscendingOrder ? comparison < 0 : comparison > 0;
        });
    }

    const mediacompare::MediaCompareResult* result_;
    QStringList fields_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
};

MediaCompareDialog::MediaCompareDialog(const QString& leftPath,
                                       const QString& rightPath,
                                       QWidget* parent,
                                       const workflowux::AppMenus& menus)
    : QDialog(parent),
      leftEdit_(new QLineEdit(leftPath, this)),
      rightEdit_(new QLineEdit(rightPath, this)),
      quickFilterEdit_(new QLineEdit(this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      startButton_(new QPushButton(text("重新比较"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      exportButton_(new QPushButton(text("导出 CSV"), this)),
      differencesOnlyCheck_(new QCheckBox(text("仅显示不同标签"), this)),
      allButton_(new QToolButton(this)), differencesButton_(new QToolButton(this)),
      coverButton_(new QToolButton(this)),
      swapButton_(new QToolButton(this)),
      startAction_(new QAction(text("重新比较"), this)),
      cancelAction_(new QAction(text("取消"), this)),
      leftBrowseAction_(new QAction(text("选择左侧媒体文件..."), this)),
      rightBrowseAction_(new QAction(text("选择右侧媒体文件..."), this)),
      exportAction_(new QAction(text("导出 CSV..."), this)),
      differencesAction_(new QAction(text("仅显示差异"), this)),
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
        text("请选择左右两个 MP3、FLAC、WAV、Ogg、Opus、MP4/M4A/MOV 或 MKV 文件。"), this, false);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    connect(startAction_, &QAction::triggered, this, &MediaCompareDialog::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &MediaCompareDialog::cancelCompare);
    connect(leftBrowseAction_, &QAction::triggered, this, &MediaCompareDialog::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &MediaCompareDialog::browseRight);
    connect(exportAction_, &QAction::triggered, this, &MediaCompareDialog::exportReport);
    differencesAction_->setCheckable(true);
    connect(differencesAction_, &QAction::toggled, differencesOnlyCheck_, &QCheckBox::setChecked);
    qRegisterMetaType<mediacompare::MediaCompareResult>("mediacompare::MediaCompareResult");
    setWindowTitle(text("媒体标签比较"));
    resize(1100, 680);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    leftEdit_->setObjectName(QStringLiteral("mediaLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("mediaRightPath"));
    quickFilterEdit_->setObjectName(QStringLiteral("mediaQuickFilter"));
    quickFilterEdit_->setPlaceholderText(text("筛选标签或值..."));
    quickFilterEdit_->setClearButtonEnabled(true);
    quickFilterEdit_->setMaximumWidth(200);
    leftButton_->setObjectName(QStringLiteral("mediaLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("mediaRightBrowse"));
    startButton_->setObjectName(QStringLiteral("mediaStartButton"));
    cancelButton_->setObjectName(QStringLiteral("mediaCancelButton"));
    exportButton_->setObjectName(QStringLiteral("mediaExportButton"));
    differencesOnlyCheck_->setObjectName(QStringLiteral("mediaDifferencesOnly"));
    const QList<QPair<QToolButton*, QPair<QString, QString>>> taskButtons = {
        {allButton_, {QStringLiteral("mediaAll"), text("全部")}},
        {differencesButton_, {QStringLiteral("mediaDiffs"), text("差异")}},
        {coverButton_, {QStringLiteral("mediaCoverToggleButton"), text("封面")}},
        {swapButton_, {QStringLiteral("mediaSwap"), text("交换")}}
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
    pairedResults_->setSideTitles(text("左侧媒体 A"), text("右侧媒体 B"));
    table_ = pairedResults_->leftView();
    table_->setObjectName(QStringLiteral("mediaResults"));
    pairedResults_->rightView()->setObjectName(QStringLiteral("mediaRightResults"));
    model_->setObjectName(QStringLiteral("mediaResultsModel"));
    pairedResults_->setModel(model_);
    pairedResults_->setVisibleColumns({0, 1, 3}, {0, 2});
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);
    progressBar_->setRange(0, 2);

    QGridLayout* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    QLabel* leftPathLabel = new QLabel(text("左侧媒体 A"), this);
    QLabel* rightPathLabel = new QLabel(text("右侧媒体 B"), this);
    leftPathLabel->setObjectName(QStringLiteral("mediaLeftPathSideBadge"));
    rightPathLabel->setObjectName(QStringLiteral("mediaRightPathSideBadge"));
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_,
                                   text("左侧媒体文件路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_,
                                   text("右侧媒体文件路径"));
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

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("mediaCommandBar"), this);
    controls->addButton(allButton_, ResponsiveCommandBar::Essential, text("全部"));
    controls->addButton(differencesButton_, ResponsiveCommandBar::Essential, text("差异"));
    controls->addButton(coverButton_, ResponsiveCommandBar::WideOnly, text("封面"));
    pairedResults_->attachNav(controls);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary, text("交换"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Secondary, text("取消"));
    controls->addButton(exportButton_, ResponsiveCommandBar::WideOnly);
    controls->addAuxiliaryWidget(quickFilterEdit_, ResponsiveCommandBar::Secondary);

    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    sessionAdvancedRow->setVisible(false);
    differencesOnlyCheck_->setVisible(false);


    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        view->setColumnWidth(0, 128);
        view->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        view->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        view->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
        view->setColumnWidth(3, 96);
    }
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

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, startAction_}, {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction_}, {QString(), nullptr, rightBrowseAction_}, {QString(), nullptr, exportAction_}};
    shellCommands.view = {{QString(), nullptr, differencesAction_}};

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell,
        text("媒体标签比较"), shellCommands, menus);
    layout->addWidget(shell, 1);

    workflowux::setShellAction(allButton_, workflowux::ShellAll);
    workflowux::setShellAction(differencesButton_, workflowux::ShellDifferences);
    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(startButton_, workflowux::ShellReload);
    connect(leftEdit_, &QLineEdit::textChanged, this, &MediaCompareDialog::notifyInputsChanged);
    connect(rightEdit_, &QLineEdit::textChanged, this, &MediaCompareDialog::notifyInputsChanged);
    connect(differencesOnlyCheck_, &QCheckBox::toggled, this, &MediaCompareDialog::notifyInputsChanged);
    connect(quickFilterEdit_, &QLineEdit::textChanged, this, &MediaCompareDialog::populateTable);
    connect(leftButton_, &QPushButton::clicked, this, &MediaCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &MediaCompareDialog::browseRight);
    for (QLineEdit* edit : {leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(startButton_, &QPushButton::clicked, this, &MediaCompareDialog::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &MediaCompareDialog::cancelCompare);
    connect(exportButton_, &QPushButton::clicked, this, &MediaCompareDialog::exportReport);
    connect(differencesOnlyCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        allButton_->setChecked(!checked);
        differencesButton_->setChecked(checked);
        populateTable();
    });
    connect(allButton_, &QToolButton::clicked, this, [this]() { differencesOnlyCheck_->setChecked(false); });
    connect(differencesButton_, &QToolButton::clicked, this, [this]() { differencesOnlyCheck_->setChecked(true); });
    auto* focusFilterSc = new QShortcut(QKeySequence::Find, this);
    focusFilterSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(focusFilterSc, &QShortcut::activated, this, [this]() {
        if (quickFilterEdit_) {
            quickFilterEdit_->setFocus(Qt::ShortcutFocusReason);
            quickFilterEdit_->selectAll();
        }
    });
    connect(coverButton_, &QToolButton::toggled, coverPanel_, &QWidget::setVisible);
    connect(swapButton_, &QToolButton::clicked, this, &MediaCompareDialog::swapSides);
    workflowux::configureExport(exportButton_, text("全部已读取的媒体标签和流字段"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_);
    workflowux::installLinkedFontZoom(this, {pairedResults_->leftView(), pairedResults_->rightView()});
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                allButton_, differencesButton_,
                                swapButton_, startButton_, cancelButton_,
                                exportButton_, pairedResults_->leftView()});
    setRunning(false);
}

MediaCompareDialog::~MediaCompareDialog()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
}

bool MediaCompareDialog::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

void MediaCompareDialog::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

bool MediaCompareDialog::canRecompare() const
{
    return !busy();
}

void MediaCompareDialog::recompare()
{
    if (canRecompare()) startCompare();
}

QString MediaCompareDialog::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
}

void MediaCompareDialog::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path);
}

bool MediaCompareDialog::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("媒体比较正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void MediaCompareDialog::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<bool> MediaCompareDialog::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {table_, leftEdit_, leftButton_},
        {pairedResults_->rightView(), rightEdit_, rightButton_});
}

void MediaCompareDialog::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isFile();
        })) {
        setDropStatus(text("请拖入一个或两个本地媒体文件。"));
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

QJsonObject MediaCompareDialog::sessionState() const
{
    return {
        {QStringLiteral("mediaLeftPath"), leftEdit_->text()},         {QStringLiteral("mediaRightPath"), rightEdit_->text()},         {QStringLiteral("mediaDifferencesOnly"), differencesOnlyCheck_->isChecked()}
    };
}

bool MediaCompareDialog::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = text("媒体任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    restoring_ = true;
    leftEdit_->setText(state.value(QStringLiteral("mediaLeftPath")).toString());     rightEdit_->setText(state.value(QStringLiteral("mediaRightPath")).toString());     differencesOnlyCheck_->setChecked(state.value(QStringLiteral("mediaDifferencesOnly")).toBool());
    restoring_ = false;
    return true;
}

void MediaCompareDialog::browseLeft()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("选择左侧媒体文件"), QString(),
        formatregistry::fileDialogFilter(QStringLiteral("media")));
    if (!path.isEmpty()) {
        leftEdit_->setText(path);
        if (!rightEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void MediaCompareDialog::swapSides()
{
    if (busy()) return;
    const QString left = leftEdit_->text(); leftEdit_->setText(rightEdit_->text());
    rightEdit_->setText(left); if (result_.ok) startCompare();
}

void MediaCompareDialog::browseRight()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("选择右侧媒体文件"), QString(),
        formatregistry::fileDialogFilter(QStringLiteral("media")));
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void MediaCompareDialog::runCompare()
{
    startCompare();
}

void MediaCompareDialog::startCompare()
{
    if (busy()) {
        return;
    }
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, text("缺少文件"),
                             text("请选择左右两个媒体文件。"));
        return;
    }
    result_ = mediacompare::MediaCompareResult();
    coverPanel_->clearCovers();
    model_->refresh(0, differencesOnlyCheck_->isChecked());
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在读取媒体元数据..."));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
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
                    QImage img = QImage::fromData(info.imageBytes);
                    return img.isNull() ? QImage()
                                        : img.scaled(96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                };
                payload->leftThumb = decodeThumb(payload->leftCover);
                payload->rightThumb = decodeThumb(payload->rightCover);
            }
            comparetask::AsyncTaskOutcome out;
            out.ok = payload->result.ok;
            out.canceled = payload->result.canceled || canceled.load(std::memory_order_acquire);
            out.error = payload->result.error.isEmpty() ? text("无法完成媒体比较。") : payload->result.error;
            return out;
        },
        [this, payload](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || payload->result.canceled) comparisonCanceled();
            else if (!out.ok || !payload->result.ok) comparisonFailed(out.error);
            else {
                coverPanel_->setCovers(payload->leftCover, payload->leftThumb,
                                       payload->rightCover, payload->rightThumb);
                if (coverPanel_->hasAnyCover()) {
                    coverButton_->setChecked(true);
                }
                comparisonCompleted(payload->result);
            }
            setRunning(false);
        },
        [this](int done, int total, const QString& bytesStr) {
            updateProgress(done, total, bytesStr.toULongLong());
        });
    setRunning(true);
}

void MediaCompareDialog::cancelCompare()
{
    if (busy()) {
        taskHost_->requestCancel();
        cancelButton_->setEnabled(false);
        cancelAction_->setEnabled(false);
        statusLabel_->setText(text("正在取消媒体标签比较..."));
    }
}

void MediaCompareDialog::exportReport()
{
    if (!result_.ok) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(
        this, text("导出媒体标签报告"), QString(), text("CSV 文件 (*.csv)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!mediacompare::saveMediaReportCsv(path, result_, &error)) {
        QMessageBox::warning(this, text("导出失败"), error);
        return;
    }
    statusLabel_->setText(text("媒体标签报告已保存：") + path);
}

void MediaCompareDialog::updateProgress(int filesProcessed,
                                        int filesTotal,
                                        quint64 metadataBytesRead)
{
    progressBar_->setRange(0, filesTotal);
    progressBar_->setValue(filesProcessed);
    statusLabel_->setText(text("已读取 %1 / %2 个文件，元数据 %3 字节")
                              .arg(filesProcessed).arg(filesTotal).arg(metadataBytesRead));
}

void MediaCompareDialog::comparisonCompleted(const mediacompare::MediaCompareResult& result)
{
    result_ = result;
    populateTable();
    pairedResults_->selectFirstDifference();
    progressBar_->setValue(progressBar_->maximum());
    statusLabel_->setText(result.equal
                              ? text("媒体标签比较完成：相同。")
                              : text("媒体标签比较完成：发现 %1 项差异。")
                                    .arg(result.differences.size()));
}

void MediaCompareDialog::comparisonCanceled()
{
    statusLabel_->setText(text("媒体标签比较已取消。"));
}

void MediaCompareDialog::comparisonFailed(const QString& error)
{
    statusLabel_->setText(text("媒体标签比较失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void MediaCompareDialog::populateTable()
{
    model_->refresh(&result_, differencesOnlyCheck_->isChecked(), quickFilterEdit_->text());
    const bool filtered = differencesOnlyCheck_->isChecked() || !quickFilterEdit_->text().trimmed().isEmpty();
    pairedResults_->setEmptyText(
        filtered && model_->rowCount() == 0
            ? text("当前筛选没有匹配结果")
            : text("没有可显示的比较结果"));
    pairedResults_->refreshNavigation();
}

void MediaCompareDialog::setRunning(bool running)
{
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    swapButton_->setEnabled(!running);
    startButton_->setEnabled(!running);
    cancelButton_->setEnabled(running);
    differencesOnlyCheck_->setEnabled(!running);
    exportButton_->setEnabled(!running && result_.ok);
    startAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    exportAction_->setEnabled(!running && result_.ok);
    differencesAction_->setEnabled(!running);
    emit busyChanged();
}

bool MediaCompareDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的媒体标签比较结果。");
        return false;
    }
    QVector<QStringList> rows;
    for (const auto& f : result_.differences) {
        rows.append(QStringList{text("不同"), f.field, f.leftValue, f.rightValue});
    }
    printbus::PrintJob job;
    job.title = text("媒体标签比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧文件"), leftEdit_->text()}, {text("右侧文件"), rightEdit_->text()}},
        {text("状态"), text("标签"), text("左侧值"), text("右侧值")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_Media_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void MediaCompareDialog::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("打印预览"), text("请先完成媒体标签比较。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& f : result_.differences) {
        rows.append(QStringList{text("不同"), f.field, f.leftValue, f.rightValue});
    }
    printbus::PrintJob job;
    job.title = text("媒体标签比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧文件"), leftEdit_->text()}, {text("右侧文件"), rightEdit_->text()}},
        {text("状态"), text("标签"), text("左侧值"), text("右侧值")},
        rows);
    printbus::preview(this, job);
}

void MediaCompareDialog::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("导出 PDF"), text("请先完成媒体标签比较。"));
        return;
    }
    QVector<QStringList> rows;
    for (const auto& f : result_.differences) {
        rows.append(QStringList{text("不同"), f.field, f.leftValue, f.rightValue});
    }
    printbus::PrintJob job;
    job.title = text("媒体标签比较报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{text("左侧文件"), leftEdit_->text()}, {text("右侧文件"), rightEdit_->text()}},
        {text("状态"), text("标签"), text("左侧值"), text("右侧值")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_Media_Report.pdf");
    printbus::promptExportPdf(this, job);
}
