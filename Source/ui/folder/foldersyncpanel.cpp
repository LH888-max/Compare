#include "foldersyncpanel.h"
#include "asynctaskhost.h"
#include "formatutils.h"
#include "preferencesbus.h"
#include "smoothscroll.h"
#include "toggleswitch.h"
#include "i18n.h"

#include <QAbstractTableModel>
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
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


constexpr qint64 kUiPreviewRenameHashLimit = 32ll * 1024ll * 1024ll;

struct SyncDecisionRow {
    QString relativePath;
    QString foldedKey;
    QString statusText;
    foldersync::SyncAction defaultAction = foldersync::NoAction;
    foldersync::SyncAction effectiveAction = foldersync::NoAction;
    bool overridden = false;
};

enum SyncFilterCategory {
    FilterAll = 0,
    FilterCopyMove = 1,
    FilterDelete = 2,
    FilterConflict = 3,
    FilterSkipped = 4
};

QString syncActionLabel(foldersync::SyncAction action, bool isConflict, bool overridden)
{
    if (isConflict) {
        switch (action) {
        case foldersync::CopyLeftToRight: return i18n::tr("采用左侧 (A → B)");
        case foldersync::CopyRightToLeft: return i18n::tr("采用右侧 (B → A)");
        default: return i18n::tr("跳过");
        }
    }
    if (overridden && action == foldersync::NoAction) {
        return i18n::tr("已取消（跳过）");
    }
    switch (action) {
    case foldersync::CopyLeftToRight: return i18n::tr("复制到右侧 (A → B)");
    case foldersync::CopyRightToLeft: return i18n::tr("复制到左侧 (B → A)");
    case foldersync::MoveLeftToRight: return i18n::tr("重命名/移动 (A → B)");
    case foldersync::MoveRightToLeft: return i18n::tr("重命名/移动 (B → A)");
    case foldersync::DeleteLeft: return i18n::tr("删除左侧（回收站）");
    case foldersync::DeleteRight: return i18n::tr("删除右侧（回收站）");
    default: return i18n::tr("跳过");
    }
}

bool matchesFilterCategory(const SyncDecisionRow& row, int category)
{
    switch (category) {
    case FilterCopyMove:
        return row.defaultAction == foldersync::CopyLeftToRight
            || row.defaultAction == foldersync::CopyRightToLeft
            || row.defaultAction == foldersync::MoveLeftToRight
            || row.defaultAction == foldersync::MoveRightToLeft;
    case FilterDelete:
        return row.defaultAction == foldersync::DeleteLeft
            || row.defaultAction == foldersync::DeleteRight;
    case FilterConflict:
        return row.defaultAction == foldersync::Conflict;
    case FilterSkipped:
        return row.effectiveAction == foldersync::NoAction
            || row.effectiveAction == foldersync::Conflict;
    default:
        return true;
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
        combo->addItem(i18n::tr("跳过"), static_cast<int>(foldersync::NoAction));
        combo->addItem(i18n::tr("采用左侧 (A → B)"), static_cast<int>(foldersync::CopyLeftToRight));
        combo->addItem(i18n::tr("采用右侧 (B → A)"), static_cast<int>(foldersync::CopyRightToLeft));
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
    using OverrideCallback = std::function<void(const QString&, foldersync::SyncAction, bool removeOverride)>;

    explicit FolderSyncDecisionModel(OverrideCallback onOverride, QObject* parent = nullptr)
        : QAbstractTableModel(parent), onOverride_(std::move(onOverride))
    {
    }

    void setRows(QVector<SyncDecisionRow> rows)
    {
        beginResetModel();
        allRows_ = std::move(rows);
        rebuildFilter();
        endResetModel();
    }

    void setFilter(int category, const QString& search)
    {
        if (filterCategory_ == category && filterText_ == search) return;
        beginResetModel();
        filterCategory_ = category;
        filterText_ = search;
        rebuildFilter();
        endResetModel();
    }

    int totalRowCount() const { return static_cast<int>(allRows_.size()); }

    int rowForPath(const QString& relativePath) const
    {
        for (int i = 0; i < visible_.size(); ++i) {
            if (allRows_.at(visible_.at(i)).relativePath == relativePath) return i;
        }
        return -1;
    }

    QVector<QString> conflictKeys() const
    {
        QVector<QString> keys;
        for (const SyncDecisionRow& row : allRows_) {
            if (row.defaultAction == foldersync::Conflict) keys.append(row.foldedKey);
        }
        return keys;
    }

    QVector<SyncDecisionRow> visibleRows() const
    {
        QVector<SyncDecisionRow> out;
        out.reserve(visible_.size());
        for (int idx : visible_) out.append(allRows_.at(idx));
        return out;
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : static_cast<int>(visible_.size());
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 3;
    }

    Qt::ItemFlags flags(const QModelIndex& index) const override
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= visible_.size()) return Qt::NoItemFlags;
        const SyncDecisionRow& row = allRows_.at(visible_.at(index.row()));
        Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
        if (index.column() == 0) f |= Qt::ItemIsUserCheckable;
        if (index.column() == 2 && row.defaultAction == foldersync::Conflict) f |= Qt::ItemIsEditable;
        return f;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= visible_.size()) return {};
        const SyncDecisionRow& row = allRows_.at(visible_.at(index.row()));
        if (role == Qt::CheckStateRole && index.column() == 0) {
            const bool active = row.effectiveAction != foldersync::NoAction
                && row.effectiveAction != foldersync::Conflict;
            return active ? Qt::Checked : Qt::Unchecked;
        }
        if (role == Qt::EditRole && index.column() == 2) {
            return static_cast<int>(row.effectiveAction);
        }
        if (role != Qt::DisplayRole) return {};
        switch (index.column()) {
        case 0: return row.relativePath;
        case 1: return row.statusText;
        case 2: return syncActionLabel(row.effectiveAction,
                                       row.defaultAction == foldersync::Conflict,
                                       row.overridden);
        default: return {};
        }
    }

    bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= visible_.size()) return false;
        SyncDecisionRow& row = allRows_[visible_.at(index.row())];
        if (role == Qt::CheckStateRole && index.column() == 0) {
            const bool checked = (value.toInt() == Qt::Checked);
            const bool isConflict = (row.defaultAction == foldersync::Conflict);
            if (isConflict) {
                const foldersync::SyncAction next = checked ? foldersync::CopyLeftToRight : foldersync::NoAction;
                if (row.effectiveAction == next) return false;
                row.effectiveAction = next;
                row.overridden = true;
                emit dataChanged(index, index.siblingAtColumn(2), {Qt::CheckStateRole, Qt::DisplayRole, Qt::EditRole});
                if (onOverride_) onOverride_(row.foldedKey, next, false);
                return true;
            }
            const foldersync::SyncAction next = checked ? row.defaultAction : foldersync::NoAction;
            if (row.effectiveAction == next) return false;
            row.effectiveAction = next;
            row.overridden = !checked;
            emit dataChanged(index, index.siblingAtColumn(2), {Qt::CheckStateRole, Qt::DisplayRole, Qt::EditRole});
            if (onOverride_) onOverride_(row.foldedKey, next, checked);
            return true;
        }
        if (role != Qt::EditRole || index.column() != 2 || row.defaultAction != foldersync::Conflict) {
            return false;
        }
        const auto chosen = static_cast<foldersync::SyncAction>(value.toInt());
        if (row.effectiveAction == chosen) return false;
        row.effectiveAction = chosen;
        row.overridden = true;
        emit dataChanged(index.siblingAtColumn(0), index, {Qt::CheckStateRole, Qt::DisplayRole, Qt::EditRole});
        if (onOverride_) onOverride_(row.foldedKey, chosen, false);
        return true;
    }

    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
        switch (section) {
        case 0: return i18n::tr("同步项（勾选执行）");
        case 1: return i18n::tr("状态");
        case 2: return i18n::tr("计划动作 / 冲突裁决");
        default: return {};
        }
    }

private:
    void rebuildFilter()
    {
        visible_.clear();
        const QString needle = filterText_.trimmed();
        for (int i = 0; i < allRows_.size(); ++i) {
            const SyncDecisionRow& r = allRows_.at(i);
            if (!matchesFilterCategory(r, filterCategory_)) continue;
            if (!needle.isEmpty() && !r.relativePath.contains(needle, Qt::CaseInsensitive)) continue;
            visible_.append(i);
        }
    }

    QVector<SyncDecisionRow> allRows_;
    QVector<int> visible_;
    int filterCategory_ = FilterAll;
    QString filterText_;
    OverrideCallback onOverride_;
};

FolderSyncPanel::FolderSyncPanel(bool standaloneStyle, QWidget* parent)
    : QWidget(parent),
      operationCombo_(new QComboBox(this)),
      summaryLabel_(new QLabel(this)),
      acceptButton_(new QPushButton(i18n::tr("接受预览"), this)),
      cancelPreviewButton_(new QPushButton(i18n::tr("取消预览"), this)),
      syncNowButton_(new QPushButton(i18n::tr("立即同步"), this)),
      filterBar_(new QWidget(this)),
      filterCombo_(new QComboBox(filterBar_)),
      searchEdit_(new QLineEdit(filterBar_)),
      checkAllBtn_(new QPushButton(i18n::tr("全选可见"), filterBar_)),
      uncheckAllBtn_(new QPushButton(i18n::tr("取消可见"), filterBar_)),
      decisionTree_(new QTreeView(this)),
      conflictBar_(new QWidget(this)),
      backupCheck_(new ToggleSwitch(i18n::tr("覆盖或删除前自动版本化备份（.compare_backup）"), this)),
      previewTaskHost_(new comparetask::AsyncTaskHost(this))
{
    setObjectName(QStringLiteral("folderSyncPreview"));
    PreferencesBus::bindHelpShortcut(this, QStringLiteral("folder_sync"));
    operationCombo_->setObjectName(QStringLiteral("folderSyncOperation"));
    summaryLabel_->setObjectName(QStringLiteral("folderSyncSummary"));
    summaryLabel_->setProperty("role", QStringLiteral("mutedHint"));
    acceptButton_->setObjectName(QStringLiteral("folderSyncAccept"));
    cancelPreviewButton_->setObjectName(QStringLiteral("folderSyncCancelPreview"));
    syncNowButton_->setObjectName(QStringLiteral("folderSyncNow"));
    syncNowButton_->setProperty("primaryAction", true);
    filterBar_->setObjectName(QStringLiteral("folderSyncFilterBar"));
    filterCombo_->setObjectName(QStringLiteral("folderSyncFilterCombo"));
    searchEdit_->setObjectName(QStringLiteral("folderSyncSearchEdit"));
    checkAllBtn_->setObjectName(QStringLiteral("folderSyncCheckAllBtn"));
    uncheckAllBtn_->setObjectName(QStringLiteral("folderSyncUncheckAllBtn"));
    decisionTree_->setObjectName(QStringLiteral("folderSyncDecisions"));
    backupCheck_->setObjectName(QStringLiteral("folderSyncBackup"));

    operationCombo_->addItem(i18n::tr("按建议双向更新"));
    operationCombo_->addItem(i18n::tr("更新右侧 (A → B，安全默认)"));
    operationCombo_->addItem(i18n::tr("仅更新左侧 (B → A)"));
    operationCombo_->addItem(i18n::tr("镜像 A → B（删除 B 侧多余文件）"));
    operationCombo_->addItem(i18n::tr("镜像 B → A（删除 A 侧多余文件）"));
    operationCombo_->setCurrentIndex(static_cast<int>(foldersync::UpdateLeftToRight));
    summaryLabel_->setWordWrap(true);
    syncNowButton_->setEnabled(false);

    filterCombo_->addItem(i18n::tr("全部操作"), FilterAll);
    filterCombo_->addItem(i18n::tr("仅复制 / 移动"), FilterCopyMove);
    filterCombo_->addItem(i18n::tr("仅删除"), FilterDelete);
    filterCombo_->addItem(i18n::tr("仅冲突"), FilterConflict);
    filterCombo_->addItem(i18n::tr("仅已跳过"), FilterSkipped);
    searchEdit_->setPlaceholderText(i18n::tr("按路径筛选同步项..."));
    searchEdit_->setClearButtonEnabled(true);
    checkAllBtn_->setProperty("compactAction", true);
    uncheckAllBtn_->setProperty("compactAction", true);
    auto* filterLay = new QHBoxLayout(filterBar_);
    filterLay->setContentsMargins(0, 0, 0, 0);
    filterLay->setSpacing(6);
    filterLay->addWidget(new QLabel(i18n::tr("动作预览筛选"), filterBar_));
    filterLay->addWidget(filterCombo_);
    filterLay->addWidget(searchEdit_, 1);
    filterLay->addWidget(checkAllBtn_);
    filterLay->addWidget(uncheckAllBtn_);
    filterBar_->setVisible(false);

    decisionModel_ = new FolderSyncDecisionModel(
        [this](const QString& key, foldersync::SyncAction chosen, bool removeOverride) {
            if (removeOverride) overrides_.remove(key);
            else overrides_.insert(key, chosen);
            QMetaObject::invokeMethod(this, &FolderSyncPanel::rebuildPreview, Qt::QueuedConnection);
        },
        this);
    decisionTree_->setModel(decisionModel_);
    decisionTree_->setItemDelegateForColumn(2, new SyncActionDelegate(decisionTree_));
    decisionTree_->setEditTriggers(QAbstractItemView::DoubleClicked
                                   | QAbstractItemView::EditKeyPressed
                                   | QAbstractItemView::SelectedClicked);
    decisionTree_->setRootIsDecorated(false);
    decisionTree_->setUniformRowHeights(true);
    decisionTree_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    decisionTree_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    smoothscroll::install(decisionTree_);
    decisionTree_->setMinimumHeight(140);
    decisionTree_->setMaximumHeight(320);
    const QFontMetrics syncFm(decisionTree_->font());
    decisionTree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    decisionTree_->header()->setSectionResizeMode(1, QHeaderView::Interactive);
    decisionTree_->header()->setSectionResizeMode(2, QHeaderView::Interactive);
    decisionTree_->setColumnWidth(1, qMax(136, syncFm.horizontalAdvance(i18n::tr("两边内容不同（冲突）")) + 24));
    decisionTree_->setColumnWidth(2, qMax(164, syncFm.horizontalAdvance(i18n::tr("复制到右侧 (A → B)")) + 32));
    decisionTree_->setVisible(false);

    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &FolderSyncPanel::applyFilterControls);
    connect(searchEdit_, &QLineEdit::textChanged, this, &FolderSyncPanel::applyFilterControls);
    connect(checkAllBtn_, &QPushButton::clicked, this, [this]() { setVisibleRowsChecked(true); });
    connect(uncheckAllBtn_, &QPushButton::clicked, this, [this]() { setVisibleRowsChecked(false); });

    QHBoxLayout* conflictBarLayout = new QHBoxLayout(conflictBar_);
    conflictBarLayout->setContentsMargins(0, 0, 0, 0);
    conflictBarLayout->setSpacing(6);
    QLabel* conflictHint = new QLabel(i18n::tr("冲突逐项裁决："), conflictBar_);
    QPushButton* allLeftBtn = new QPushButton(i18n::tr("冲突全用左侧 (A → B)"), conflictBar_);
    QPushButton* allRightBtn = new QPushButton(i18n::tr("冲突全用右侧 (B → A)"), conflictBar_);
    QPushButton* allSkipBtn = new QPushButton(i18n::tr("冲突全部跳过"), conflictBar_);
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
    layout->addWidget(new QLabel(i18n::tr("操作"), this), 0, 0);
    layout->addWidget(operationCombo_, 0, 1);
    acceptButton_->setVisible(false);
    layout->addWidget(cancelPreviewButton_, 0, 2);
    layout->addWidget(syncNowButton_, 0, 3);
    layout->addWidget(summaryLabel_, 1, 0, 1, 4);
    layout->addWidget(backupCheck_, 2, 0, 1, 4);
    layout->addWidget(filterBar_, 3, 0, 1, 4);
    layout->addWidget(conflictBar_, 4, 0, 1, 4);
    layout->addWidget(decisionTree_, 5, 0, 1, 4);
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
    if (filterCombo_) filterCombo_->setEnabled(enabled);
    if (searchEdit_) searchEdit_->setEnabled(enabled);
    if (checkAllBtn_) checkAllBtn_->setEnabled(enabled);
    if (uncheckAllBtn_) uncheckAllBtn_->setEnabled(enabled);
    if (decisionTree_) decisionTree_->setEnabled(enabled);
    acceptButton_->setEnabled(enabled && !previewPlan_.operations.isEmpty());
    cancelPreviewButton_->setEnabled(enabled);
    syncNowButton_->setEnabled(enabled && !previewPlan_.operations.isEmpty());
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

void FolderSyncPanel::setVisibleRowsChecked(bool checked)
{
    if (!decisionModel_) return;
    const QVector<SyncDecisionRow> vis = decisionModel_->visibleRows();
    if (vis.isEmpty()) return;
    for (const SyncDecisionRow& row : vis) {
        if (row.defaultAction == foldersync::Conflict) {
            overrides_.insert(row.foldedKey, checked ? foldersync::CopyLeftToRight : foldersync::NoAction);
        } else if (checked) {
            overrides_.remove(row.foldedKey);
        } else {
            overrides_.insert(row.foldedKey, foldersync::NoAction);
        }
    }
    rebuildPreview();
}

void FolderSyncPanel::applyFilterControls()
{
    if (!decisionModel_) return;
    const int cat = filterCombo_ ? filterCombo_->currentData().toInt() : FilterAll;
    const QString kw = searchEdit_ ? searchEdit_->text() : QString();
    decisionModel_->setFilter(cat, kw);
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
        summaryLabel_->setText(i18n::tr("正在后台生成同步预览…"));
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
    int conflictItemsCount = 0;
    for (const foldersync::SyncDecisionItem& item : plan.items) {
        if (item.defaultAction == foldersync::NoAction && item.effectiveAction == foldersync::NoAction) continue;
        const bool isConflict = (item.defaultAction == foldersync::Conflict);
        if (isConflict) ++conflictItemsCount;
        const foldersync::SyncAction eff = isConflict
            ? (item.overridden ? item.effectiveAction : foldersync::NoAction)
            : item.effectiveAction;
        decisionRows.append(SyncDecisionRow{
            item.relativePath,
            item.relativePath.toCaseFolded(),
            foldercompare::statusName(item.status),
            item.defaultAction,
            eff,
            item.overridden
        });
    }
    const int actionableCount = decisionRows.size();
    decisionModel_->setRows(std::move(decisionRows));
    applyFilterControls();
    filterBar_->setVisible(actionableCount > 0);
    conflictBar_->setVisible(conflictItemsCount > 0);
    decisionTree_->setVisible(actionableCount > 0);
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
        syncNowButton_->setEnabled(false);
        summaryLabel_->setText(prepareError);
        return;
    }
    const bool hasOps = !previewPlan_.operations.isEmpty();
    previewAccepted_ = hasOps;
    acceptButton_->setEnabled(controlsEnabled_ && hasOps);
    syncNowButton_->setEnabled(controlsEnabled_ && hasOps);
    const QString moveSegment = plan.movedCount > 0
        ? i18n::tr("，移动/重命名 %1").arg(plan.movedCount)
        : QString();
    const QString deleteNote = (plan.deleteLeftCount > 0 || plan.deleteRightCount > 0)
        ? i18n::tr("（删除移入系统回收站）")
        : QString();
    summaryLabel_->setText(
        i18n::tr("预览：A → B %1，B → A %2，删除 A %3，删除 B %4%5；将执行 %6 个，冲突 %7，跳过 %8%9")
            .arg(plan.leftToRightCount)
            .arg(plan.rightToLeftCount)
            .arg(plan.deleteLeftCount)
            .arg(plan.deleteRightCount)
            .arg(moveSegment)
            .arg(previewPlan_.operations.size())
            .arg(plan.conflictCount)
            .arg(plan.skippedCount)
            .arg(deleteNote));
}

void FolderSyncPanel::acceptPreview()
{
    if (previewPlan_.operations.isEmpty()) return;
    previewAccepted_ = true;
    syncNowButton_->setEnabled(controlsEnabled_);
    summaryLabel_->setText(summaryLabel_->text() + i18n::tr(" 预览已接受，可立即同步。"));
    emit previewAccepted(previewPlan_.operations.size());
}

void FolderSyncPanel::cancelPreview()
{
    clearAndHide();
    emit previewCanceled();
}

void FolderSyncPanel::executePreview()
{
    if (previewPlan_.operations.isEmpty() || !controlsEnabled_) return;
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
            i18n::tr("确认同步删除操作"),
            i18n::tr("本次同步计划包含 %1 个删除项（约 %2，共 %3 项操作）。\n"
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
