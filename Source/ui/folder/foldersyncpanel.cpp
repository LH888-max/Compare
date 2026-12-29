#include "foldersyncpanel.h"
#include "asynctaskhost.h"
#include "formatutils.h"
#include "smoothscroll.h"
#include "toggleswitch.h"

#include <QAbstractTableModel>
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QMetaObject>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTreeView>

#include <functional>
#include <memory>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

constexpr qint64 kUiPreviewRenameHashLimit = 32ll * 1024ll * 1024ll;

struct SyncDecisionRow {
    QString relativePath;
    QString foldedKey;
    QString statusText;
    foldersync::SyncAction effectiveAction = foldersync::NoAction;
};

QString syncActionLabel(foldersync::SyncAction action)
{
    switch (action) {
    case foldersync::CopyLeftToRight:
        return text("采用左侧 (A → B)");
    case foldersync::CopyRightToLeft:
        return text("采用右侧 (B → A)");
    default:
        return text("跳过");
    }
}

class SyncActionDelegate final : public QStyledItemDelegate {
public:
    explicit SyncActionDelegate(QObject* parent = nullptr)
        : QStyledItemDelegate(parent)
    {
    }

    QWidget* createEditor(QWidget* parent,
                          const QStyleOptionViewItem&,
                          const QModelIndex&) const override
    {
        auto* combo = new QComboBox(parent);
        combo->addItem(text("跳过"), static_cast<int>(foldersync::NoAction));
        combo->addItem(text("采用左侧 (A → B)"), static_cast<int>(foldersync::CopyLeftToRight));
        combo->addItem(text("采用右侧 (B → A)"), static_cast<int>(foldersync::CopyRightToLeft));
        connect(combo, QOverload<int>::of(&QComboBox::activated), this,
                [this, combo](int) {
            auto* self = const_cast<SyncActionDelegate*>(this);
            emit self->commitData(combo);
            emit self->closeEditor(combo);
        });
        return combo;
    }

    void setEditorData(QWidget* editor, const QModelIndex& index) const override
    {
        if (auto* combo = qobject_cast<QComboBox*>(editor)) {
            const int val = index.data(Qt::EditRole).toInt();
            const int idx = combo->findData(val);
            combo->setCurrentIndex(idx >= 0 ? idx : 0);
        }
    }

    void setModelData(QWidget* editor,
                      QAbstractItemModel* model,
                      const QModelIndex& index) const override
    {
        if (auto* combo = qobject_cast<QComboBox*>(editor)) {
            model->setData(index, combo->currentData(), Qt::EditRole);
        }
    }
};

} // namespace

class FolderSyncDecisionModel final : public QAbstractTableModel {
public:
    using OverrideCallback = std::function<void(const QString&, foldersync::SyncAction)>;

    explicit FolderSyncDecisionModel(OverrideCallback onOverride, QObject* parent = nullptr)
        : QAbstractTableModel(parent), onOverride_(std::move(onOverride))
    {
    }

    void setRows(QVector<SyncDecisionRow> rows)
    {
        beginResetModel();
        rows_ = std::move(rows);
        endResetModel();
    }

    int rowForPath(const QString& relativePath) const
    {
        for (int i = 0; i < rows_.size(); ++i) {
            if (rows_.at(i).relativePath == relativePath) return i;
        }
        return -1;
    }

    QVector<QString> conflictKeys() const
    {
        QVector<QString> keys;
        keys.reserve(rows_.size());
        for (const SyncDecisionRow& row : rows_) {
            keys.append(row.foldedKey);
        }
        return keys;
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : static_cast<int>(rows_.size());
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 3;
    }

    Qt::ItemFlags flags(const QModelIndex& index) const override
    {
        if (!index.isValid()) return Qt::NoItemFlags;
        Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
        if (index.column() == 2) f |= Qt::ItemIsEditable;
        return f;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size()) return {};
        const SyncDecisionRow& row = rows_.at(index.row());
        if (role == Qt::EditRole && index.column() == 2) {
            return static_cast<int>(row.effectiveAction);
        }
        if (role != Qt::DisplayRole) return {};
        switch (index.column()) {
        case 0: return row.relativePath;
        case 1: return row.statusText;
        case 2: return syncActionLabel(row.effectiveAction);
        default: return {};
        }
    }

    bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override
    {
        if (role != Qt::EditRole || !index.isValid() || index.column() != 2
            || index.row() < 0 || index.row() >= rows_.size()) {
            return false;
        }
        const auto chosen = static_cast<foldersync::SyncAction>(value.toInt());
        if (rows_[index.row()].effectiveAction == chosen) {
            return false;
        }
        rows_[index.row()].effectiveAction = chosen;
        emit dataChanged(index, index, {Qt::DisplayRole, Qt::EditRole});
        if (onOverride_) {
            onOverride_(rows_.at(index.row()).foldedKey, chosen);
        }
        return true;
    }

    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
        switch (section) {
        case 0: return text("冲突文件");
        case 1: return text("状态");
        case 2: return text("裁决方式");
        default: return {};
        }
    }

private:
    QVector<SyncDecisionRow> rows_;
    OverrideCallback onOverride_;
};

FolderSyncPanel::FolderSyncPanel(bool standaloneStyle, QWidget* parent)
    : QWidget(parent),
      operationCombo_(new QComboBox(this)),
      summaryLabel_(new QLabel(this)),
      acceptButton_(new QPushButton(text("接受预览"), this)),
      cancelPreviewButton_(new QPushButton(text("取消预览"), this)),
      syncNowButton_(new QPushButton(text("立即同步"), this)),
      decisionTree_(new QTreeView(this)),
      conflictBar_(new QWidget(this)),
      backupCheck_(new ToggleSwitch(text("覆盖或删除前自动版本化备份（.compare_backup）"), this)),
      previewTaskHost_(new comparetask::AsyncTaskHost(this))
{
    setObjectName(QStringLiteral("folderSyncPreview"));
    operationCombo_->setObjectName(QStringLiteral("folderSyncOperation"));
    summaryLabel_->setObjectName(QStringLiteral("folderSyncSummary"));
    summaryLabel_->setProperty("role", QStringLiteral("mutedHint"));
    acceptButton_->setObjectName(QStringLiteral("folderSyncAccept"));
    cancelPreviewButton_->setObjectName(QStringLiteral("folderSyncCancelPreview"));
    syncNowButton_->setObjectName(QStringLiteral("folderSyncNow"));
    decisionTree_->setObjectName(QStringLiteral("folderSyncDecisions"));
    backupCheck_->setObjectName(QStringLiteral("folderSyncBackup"));

    operationCombo_->addItem(text("按建议双向更新"));
    operationCombo_->addItem(text("更新右侧 (A → B，安全默认)"));
    operationCombo_->addItem(text("仅更新左侧 (B → A)"));
    operationCombo_->addItem(text("镜像 A → B（删除 B 侧孤立文件）"));
    operationCombo_->addItem(text("镜像 B → A（删除 A 侧孤立文件）"));
    operationCombo_->setCurrentIndex(static_cast<int>(foldersync::UpdateLeftToRight));
    summaryLabel_->setWordWrap(true);
    syncNowButton_->setEnabled(false);

    decisionModel_ = new FolderSyncDecisionModel(
        [this](const QString& key, foldersync::SyncAction chosen) {
            overrides_.insert(key, chosen);
            QMetaObject::invokeMethod(this, &FolderSyncPanel::rebuildPreview, Qt::QueuedConnection);
        },
        this);
    decisionTree_->setModel(decisionModel_);
    decisionTree_->setItemDelegateForColumn(2, new SyncActionDelegate(decisionTree_));
    decisionTree_->setEditTriggers(QAbstractItemView::CurrentChanged
                                   | QAbstractItemView::SelectedClicked
                                   | QAbstractItemView::DoubleClicked
                                   | QAbstractItemView::EditKeyPressed);
    decisionTree_->setRootIsDecorated(false);
    decisionTree_->setUniformRowHeights(true);
    decisionTree_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    decisionTree_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    smoothscroll::install(decisionTree_);
    decisionTree_->setMaximumHeight(130);
    const QFontMetrics syncFm(decisionTree_->font());
    decisionTree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    decisionTree_->header()->setSectionResizeMode(1, QHeaderView::Interactive);
    decisionTree_->header()->setSectionResizeMode(2, QHeaderView::Interactive);
    decisionTree_->setColumnWidth(1, qMax(148, syncFm.horizontalAdvance(text("两边内容不同（冲突）")) + 24));
    decisionTree_->setColumnWidth(2, qMax(156, syncFm.horizontalAdvance(text("采用左侧 (A → B)")) + 32));
    decisionTree_->setVisible(false);

    QHBoxLayout* conflictBarLayout = new QHBoxLayout(conflictBar_);
    conflictBarLayout->setContentsMargins(0, 0, 0, 0);
    conflictBarLayout->setSpacing(6);
    QLabel* conflictHint = new QLabel(text("冲突逐项裁决："), conflictBar_);
    QPushButton* allLeftBtn = new QPushButton(text("冲突全用左侧 (A → B)"), conflictBar_);
    QPushButton* allRightBtn = new QPushButton(text("冲突全用右侧 (B → A)"), conflictBar_);
    QPushButton* allSkipBtn = new QPushButton(text("冲突全部跳过"), conflictBar_);
    for (QPushButton* b : {allLeftBtn, allRightBtn, allSkipBtn}) {
        b->setProperty("compactAction", true);
    }
    conflictBarLayout->addWidget(conflictHint);
    conflictBarLayout->addWidget(allLeftBtn);
    conflictBarLayout->addWidget(allRightBtn);
    conflictBarLayout->addWidget(allSkipBtn);
    conflictBarLayout->addStretch();
    conflictBar_->setVisible(false);

    connect(allLeftBtn, &QPushButton::clicked, this, [this]() {
        applyConflictOverride(foldersync::CopyLeftToRight);
    });
    connect(allRightBtn, &QPushButton::clicked, this, [this]() {
        applyConflictOverride(foldersync::CopyRightToLeft);
    });
    connect(allSkipBtn, &QPushButton::clicked, this, [this]() {
        applyConflictOverride(foldersync::NoAction);
    });

    QGridLayout* layout = new QGridLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setHorizontalSpacing(8);
    layout->setVerticalSpacing(8);
    layout->addWidget(new QLabel(text("操作"), this), 0, 0);
    layout->addWidget(operationCombo_, 0, 1);
    layout->addWidget(acceptButton_, 0, 2);
    layout->addWidget(cancelPreviewButton_, 0, 3);
    layout->addWidget(syncNowButton_, 0, 4);
    layout->addWidget(summaryLabel_, 1, 0, 1, 5);
    layout->addWidget(backupCheck_, 2, 0, 1, 5);
    layout->addWidget(conflictBar_, 3, 0, 1, 5);
    layout->addWidget(decisionTree_, 4, 0, 1, 5);
    layout->setColumnStretch(1, 1);

    Q_UNUSED(standaloneStyle);
    setVisible(false);

    connect(backupCheck_, &QCheckBox::toggled, this, [this]() {
        emit settingsChanged();
        if (isVisible()) rebuildPreview();
    });
    connect(operationCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this]() {
        if (isVisible()) rebuildPreview();
    });
    connect(acceptButton_, &QPushButton::clicked, this, &FolderSyncPanel::acceptPreview);
    connect(cancelPreviewButton_, &QPushButton::clicked, this, &FolderSyncPanel::cancelPreview);
    connect(syncNowButton_, &QPushButton::clicked, this, &FolderSyncPanel::executePreview);
}

FolderSyncPanel::~FolderSyncPanel()
{
    if (previewTaskHost_) previewTaskHost_->cancelAndWait();
}

void FolderSyncPanel::openPreview(const QVector<foldercompare::FolderEntry>& entries,
                                  const QString& leftRoot,
                                  const QString& rightRoot,
                                  qint64 toleranceMs,
                                  bool ignoreDstHour)
{
    entries_ = entries;
    leftRoot_ = leftRoot;
    rightRoot_ = rightRoot;
    toleranceMs_ = toleranceMs;
    ignoreDstHour_ = ignoreDstHour;
    overrides_.clear();
    previewAccepted_ = false;
    syncNowButton_->setEnabled(false);
    setVisible(true);
    rebuildPreview();
}

void FolderSyncPanel::refreshPreview(const QVector<foldercompare::FolderEntry>& entries,
                                     const QString& leftRoot,
                                     const QString& rightRoot,
                                     qint64 toleranceMs,
                                     bool ignoreDstHour)
{
    entries_ = entries;
    leftRoot_ = leftRoot;
    rightRoot_ = rightRoot;
    toleranceMs_ = toleranceMs;
    ignoreDstHour_ = ignoreDstHour;
    if (isVisible()) {
        rebuildPreview();
    }
}

void FolderSyncPanel::clearAndHide()
{
    ++previewGen_;
    previewPending_ = false;
    if (previewTaskHost_ && previewTaskHost_->isRunning()) {
        previewTaskHost_->requestCancel();
    }
    setVisible(false);
    previewPlan_ = folderoperation::Plan();
    previewAccepted_ = false;
    syncNowButton_->setEnabled(false);
}

void FolderSyncPanel::setControlsEnabled(bool enabled)
{
    controlsEnabled_ = enabled;
    backupCheck_->setEnabled(enabled);
    operationCombo_->setEnabled(enabled);
    acceptButton_->setEnabled(enabled && !previewPlan_.operations.isEmpty());
    cancelPreviewButton_->setEnabled(enabled);
    syncNowButton_->setEnabled(enabled && previewAccepted_ && !previewPlan_.operations.isEmpty());
}

bool FolderSyncPanel::backupBeforeOverwrite() const
{
    return backupCheck_->isChecked();
}

void FolderSyncPanel::setBackupBeforeOverwrite(bool enabled)
{
    backupCheck_->setChecked(enabled);
}

int FolderSyncPanel::syncOperationIndex() const
{
    return operationCombo_->currentIndex();
}

void FolderSyncPanel::setSyncOperationIndex(int index)
{
    if (index >= 0 && index < operationCombo_->count()) {
        operationCombo_->setCurrentIndex(index);
    }
}

const QHash<QString, foldersync::SyncAction>& FolderSyncPanel::overrides() const
{
    return overrides_;
}

void FolderSyncPanel::applyConflictOverride(foldersync::SyncAction action)
{
    if (!decisionModel_) return;
    const QVector<QString> keys = decisionModel_->conflictKeys();
    if (keys.isEmpty()) return;
    for (const QString& key : keys) {
        overrides_.insert(key, action);
    }
    rebuildPreview();
}

void FolderSyncPanel::rebuildPreview()
{
    emit overridesChanged(overrides_);
    const foldersync::SyncMode mode = static_cast<foldersync::SyncMode>(
        operationCombo_->currentIndex());
    const bool backup = backupCheck_->isChecked();
    const quint64 gen = ++previewGen_;
    previewAccepted_ = false;
    syncNowButton_->setEnabled(false);

    // Small folders stay instant synchronously; larger folders move JSON/CRC32/preparePlan off UI thread.
    constexpr int kAsyncSyncPreviewEntryThreshold = 256;
    if (entries_.size() > kAsyncSyncPreviewEntryThreshold && previewTaskHost_) {
        acceptButton_->setEnabled(false);
        summaryLabel_->setText(text("正在后台生成同步预览…"));
        if (previewTaskHost_->isRunning()) {
            previewPending_ = true;
            previewTaskHost_->requestCancel();
            return;
        }
        previewPending_ = false;
        struct PreviewJob {
            foldersync::OperationPlan opPlan;
            folderoperation::Plan prepared;
            bool prepareOk = true;
            QString prepareErr;
        };
        auto box = std::make_shared<PreviewJob>();
        const auto entries = entries_;
        const QString leftRoot = leftRoot_;
        const QString rightRoot = rightRoot_;
        const qint64 tolMs = toleranceMs_;
        const bool ignoreDst = ignoreDstHour_;
        const auto overrides = overrides_;
        const QPointer<FolderSyncPanel> self(this);
        previewTaskHost_->start(
            [entries, leftRoot, rightRoot, mode, tolMs, overrides, ignoreDst, backup, box](
                const std::atomic_bool& canceled,
                const comparetask::AsyncTaskHost::ProgressReporter&) {
                comparetask::AsyncTaskOutcome out;
                if (canceled.load(std::memory_order_acquire)) { out.canceled = true; return out; }
                foldersync::SyncState prevState;
                const bool hasPrevState = (mode == foldersync::UpdateBoth)
                    && foldersync::loadSyncState(foldersync::syncStatePath(leftRoot, rightRoot), &prevState);
                if (canceled.load(std::memory_order_acquire)) { out.canceled = true; return out; }
                box->opPlan = foldersync::buildOperationPlan(
                    entries, leftRoot, rightRoot, mode, tolMs, overrides, true,
                    ignoreDst, hasPrevState ? &prevState : nullptr, true, kUiPreviewRenameHashLimit);
                box->prepared = box->opPlan.plan;
                box->prepared.backupBeforeOverwrite = backup;
                if (!canceled.load(std::memory_order_acquire) && !box->prepared.operations.isEmpty()) {
                    box->prepareOk = folderoperation::preparePlan(&box->prepared, &box->prepareErr);
                }
                out.canceled = canceled.load(std::memory_order_acquire);
                out.ok = !out.canceled;
                return out;
            },
            [self, gen, box](const comparetask::AsyncTaskOutcome& out) {
                if (!self) return;
                if (self->previewPending_) {
                    self->previewPending_ = false;
                    if (self->isVisible()) self->rebuildPreview();
                    return;
                }
                if (out.canceled || gen != self->previewGen_ || !self->isVisible()) return;
                self->applyBuiltPreview(box->opPlan, box->prepared, box->prepareOk, box->prepareErr);
            });
        return;
    }

    foldersync::SyncState prevState;
    const bool hasPrevState = (mode == foldersync::UpdateBoth)
        && foldersync::loadSyncState(foldersync::syncStatePath(leftRoot_, rightRoot_), &prevState);
    const foldersync::OperationPlan plan = foldersync::buildOperationPlan(
        entries_, leftRoot_, rightRoot_, mode, toleranceMs_, overrides_, true,
        ignoreDstHour_, hasPrevState ? &prevState : nullptr, true, kUiPreviewRenameHashLimit);
    folderoperation::Plan prepared = plan.plan;
    prepared.backupBeforeOverwrite = backup;
    QString error;
    const bool prepOk = prepared.operations.isEmpty() || folderoperation::preparePlan(&prepared, &error);
    applyBuiltPreview(plan, prepared, prepOk, error);
}

void FolderSyncPanel::applyBuiltPreview(const foldersync::OperationPlan& plan,
                                        const folderoperation::Plan& preparedPlan,
                                        bool preparedOk,
                                        const QString& prepareError)
{
    previewPlan_ = preparedPlan;
    previewAccepted_ = false;
    syncNowButton_->setEnabled(false);

    const int prevScroll = decisionTree_->verticalScrollBar()
        ? decisionTree_->verticalScrollBar()->value() : 0;
    const QModelIndex curIdx = decisionTree_->currentIndex();
    const QString prevCurrentKey = curIdx.isValid()
        ? curIdx.siblingAtColumn(0).data(Qt::DisplayRole).toString() : QString();
    QVector<SyncDecisionRow> decisionRows;
    for (const foldersync::SyncDecisionItem& item : plan.items) {
        if (item.defaultAction != foldersync::Conflict) continue;
        const foldersync::SyncAction eff = item.overridden
            ? item.effectiveAction
            : foldersync::NoAction;
        decisionRows.append(SyncDecisionRow{
            item.relativePath,
            item.relativePath.toCaseFolded(),
            foldercompare::statusName(item.status),
            eff
        });
    }
    const int conflictItemsCount = decisionRows.size();
    decisionModel_->setRows(std::move(decisionRows));
    conflictBar_->setVisible(conflictItemsCount > 0);
    decisionTree_->setVisible(conflictItemsCount > 0);
    if (!prevCurrentKey.isEmpty()) {
        const int restoreRow = decisionModel_->rowForPath(prevCurrentKey);
        if (restoreRow >= 0) {
            decisionTree_->setCurrentIndex(decisionModel_->index(restoreRow, 0));
        }
    }
    if (decisionTree_->verticalScrollBar()) {
        decisionTree_->verticalScrollBar()->setValue(prevScroll);
    }

    if (!previewPlan_.operations.isEmpty() && !preparedOk) {
        previewPlan_.operations.clear();
        acceptButton_->setEnabled(false);
        summaryLabel_->setText(prepareError);
        return;
    }
    acceptButton_->setEnabled(controlsEnabled_ && !previewPlan_.operations.isEmpty());
    const QString moveSegment = plan.movedCount > 0
        ? text("，移动/重命名 %1 个").arg(plan.movedCount)
        : QString();
    summaryLabel_->setText(
        text("预览：A → B %1 个，B → A %2 个，删除 A %3 个，删除 B %4 个%5；"
             "当前将执行 %6 个，待裁决冲突 %7 个、跳过 %8 个。"
             "复制会安全写入目标文件；删除仅尝试移入系统回收站。")
            .arg(plan.leftToRightCount)
            .arg(plan.rightToLeftCount)
            .arg(plan.deleteLeftCount)
            .arg(plan.deleteRightCount)
            .arg(moveSegment)
            .arg(previewPlan_.operations.size())
            .arg(plan.conflictCount)
            .arg(plan.skippedCount));
}

void FolderSyncPanel::acceptPreview()
{
    if (previewPlan_.operations.isEmpty()) return;
    previewAccepted_ = true;
    syncNowButton_->setEnabled(controlsEnabled_);
    summaryLabel_->setText(summaryLabel_->text() + text(" 预览已接受，可立即同步。"));
    emit previewAccepted(previewPlan_.operations.size());
}

void FolderSyncPanel::cancelPreview()
{
    clearAndHide();
    emit previewCanceled();
}

void FolderSyncPanel::executePreview()
{
    if (!previewAccepted_ || previewPlan_.operations.isEmpty() || !controlsEnabled_) return;
    int deleteCount = 0;
    qint64 deleteBytes = 0;
    for (const folderoperation::Operation& op : std::as_const(previewPlan_.operations)) {
        if (op.type == folderoperation::DeleteFile || op.type == folderoperation::DeleteDirectory) {
            ++deleteCount;
            if (op.expectedSize > 0) deleteBytes += op.expectedSize;
        }
    }
    if (deleteCount > 0) {
        const auto answer = QMessageBox::question(
            this,
            text("确认同步删除操作"),
            text("本次同步计划包含 %1 个删除项（约 %2，共 %3 项操作）。\n"
                 "被删除的文件将优先移入系统回收站（不会直接永久删除）。是否继续执行同步？")
                .arg(deleteCount)
                .arg(formatutils::formatBytes(deleteBytes, formatutils::ByteUnitStyle::Short))
                .arg(previewPlan_.operations.size()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes) return;
    }
    const folderoperation::Plan plan = previewPlan_;
    const bool persistSyncState = (operationCombo_->currentIndex() == foldersync::UpdateBoth);
    clearAndHide();
    emit executeRequested(plan, persistSyncState);
}
