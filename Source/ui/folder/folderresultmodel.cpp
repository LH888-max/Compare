#include "folderresultmodel.h"

#include "apptheme.h"
#include "archivecomparer.h"
#include "folderwidgets.h"
#include "formatregistry.h"
#include "formatutils.h"
#include "pairedresultview.h"
#include "workflowid.h"
#include "i18n.h"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QPalette>

#include <algorithm>

using namespace foldercommon;

bool foldercommon::isVirtualPath(const QString& path)
{
    if (path.isEmpty()) return false;
    const int hashPos = path.indexOf(QLatin1Char('#'));
    if (hashPos > 0 && foldercompare::isSnapshotPath(path.left(hashPos))) {
        return true;
    }
    const int bangPos = path.indexOf(QLatin1Char('!'));
    if (bangPos > 0 && archivecompare::isSupportedArchivePath(path.left(bangPos))) {
        return true;
    }
    return false;
}

namespace {

int spineKindForStatus(foldercompare::EntryStatus status,
                       foldersync::SyncAction action)
{
    if (status == foldercompare::ReadError) {
        return FolderStatusSpine::ErrorOrDelete;
    }
    if (action == foldersync::DeleteLeft || action == foldersync::DeleteRight) {
        return FolderStatusSpine::ErrorOrDelete;
    }
    if (action == foldersync::CopyLeftToRight) {
        return FolderStatusSpine::LeftToRight;
    }
    if (action == foldersync::CopyRightToLeft) {
        return FolderStatusSpine::RightToLeft;
    }
    if (status == foldercompare::Equal) {
        return FolderStatusSpine::Equal;
    }
    if (status == foldercompare::LeftOnly || status == foldercompare::LeftNewer) {
        return FolderStatusSpine::LeftToRight;
    }
    if (status == foldercompare::RightOnly || status == foldercompare::RightNewer) {
        return FolderStatusSpine::RightToLeft;
    }
    return FolderStatusSpine::Different;
}

QString spineSymbolForKind(int kind)
{
    switch (kind) {
    case FolderStatusSpine::Equal: return QStringLiteral("=");
    case FolderStatusSpine::LeftToRight: return QString::fromUtf8("→");
    case FolderStatusSpine::RightToLeft: return QString::fromUtf8("←");
    case FolderStatusSpine::ErrorOrDelete: return QString::fromUtf8("×");
    case FolderStatusSpine::Different:
    default:
        return QString::fromUtf8("≠");
    }
}

int badgeForStatus(foldercompare::EntryStatus status)
{
    if (status == foldercompare::Equal) return PairedResultView::EqualBadge;
    if (status == foldercompare::LeftOnly || status == foldercompare::LeftNewer) {
        return PairedResultView::LeftBadge;
    }
    if (status == foldercompare::RightOnly || status == foldercompare::RightNewer) {
        return PairedResultView::RightBadge;
    }
    if (status == foldercompare::ReadError) return PairedResultView::WarnBadge;
    return PairedResultView::DiffBadge;
}

QVariant statusBackground(foldercompare::EntryStatus status, int column, bool dark)
{
    if (status == foldercompare::Equal) {
        return QVariant();
    }
    if (status == foldercompare::ReadError) {
        const apptheme::Tokens tk = apptheme::tokens(dark);
        return apptheme::blendOver(QColor(tk.warning.red(), tk.warning.green(), tk.warning.blue(), dark ? 68 : 44), tk.surface);
    }
    if (status == foldercompare::LeftOnly) {
        return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
    }
    if (status == foldercompare::RightOnly) {
        return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
    }
    if (status == foldercompare::LeftNewer) {
        const bool leftCol = (column == 0 || column == 1 || column == 2 || column == 4);
        return leftCol
            ? apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark)
            : apptheme::tokens(dark).sunken;
    }
    if (status == foldercompare::RightNewer) {
        const bool rightCol = (column == 0 || column == 1 || column == 3 || column == 5);
        return rightCol
            ? apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark)
            : apptheme::tokens(dark).sunken;
    }
    return apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
}

QString dirSyncAdvice(const foldercompare::DirectorySummary& sum)
{
    switch (sum.status) {
    case foldercompare::Equal: return i18n::tr("无需操作");
    case foldercompare::LeftOnly:
    case foldercompare::LeftNewer: return i18n::tr("复制到右侧");
    case foldercompare::RightOnly:
    case foldercompare::RightNewer: return i18n::tr("复制到左侧");
    case foldercompare::ReadError: return i18n::tr("读取错误");
    case foldercompare::Different:
    default: return i18n::tr("包含差异");
    }
}

QString dirCountLabel(const foldercompare::DirectorySummary& sum)
{
    if (sum.leftFileCount == sum.rightFileCount) {
        return i18n::tr("%1 项").arg(sum.leftFileCount);
    }
    return i18n::tr("左 %1 / 右 %2").arg(sum.leftFileCount).arg(sum.rightFileCount);
}

QString dirDetailText(const foldercompare::DirectorySummary& sum)
{
    const int changed = sum.diffCount + sum.leftOnlyCount + sum.rightOnlyCount
        + sum.leftNewerCount + sum.rightNewerCount + sum.readErrorCount;
    return i18n::tr("左 %1 项（%2） / 右 %3 项（%4），差异 %5 项")
        .arg(sum.leftFileCount)
        .arg(formatutils::formatBytes(sum.leftFileCount > 0 ? sum.leftTotalBytes : -1, formatutils::ByteUnitStyle::Short))
        .arg(sum.rightFileCount)
        .arg(formatutils::formatBytes(sum.rightFileCount > 0 ? sum.rightTotalBytes : -1, formatutils::ByteUnitStyle::Short))
        .arg(changed);
}

} // namespace

FolderResultModel::FolderResultModel(QVector<foldercompare::FolderEntry>* entries,
                                     QObject* parent)
    : QAbstractTableModel(parent),
      entries_(entries),
      filter_(0),
      sortColumn_(0),
      sortOrder_(Qt::AscendingOrder),
      structured_(true)
{
}

int FolderResultModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : rows_.size();
}

int FolderResultModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 8;
}

Qt::ItemFlags FolderResultModel::flags(const QModelIndex& index) const
{
    Qt::ItemFlags f = QAbstractTableModel::flags(index);
    if (index.isValid() && index.column() == 1
        && inlineEditSide_ != 0 && index.row() == inlineEditRow_
        && index.row() >= 0 && index.row() < rows_.size()) {
        const Row& row = rows_.at(index.row());
        if (!row.directory && row.entryIndex >= 0 && row.entryIndex < entries_->size()) {
            const foldercompare::FolderEntry& entry = entries_->at(row.entryIndex);
            const QString targetPath = inlineEditSide_ == 2 ? entry.rightPath : entry.leftPath;
            if (!entry.isDirectory && !targetPath.isEmpty()) {
                f |= Qt::ItemIsEditable;
            }
        }
    }
    return f;
}

bool FolderResultModel::setData(const QModelIndex& index, const QVariant& value, int role)
{
    if (role != Qt::EditRole || !index.isValid() || index.column() != 1
        || inlineEditSide_ == 0 || index.row() != inlineEditRow_
        || index.row() < 0 || index.row() >= rows_.size()) {
        return false;
    }
    const Row row = rows_.at(index.row());
    const bool onRight = (inlineEditSide_ == 2);
    disarmInlineEdit();
    if (row.directory || row.entryIndex < 0 || row.entryIndex >= entries_->size()) {
        return false;
    }
    const QString newName = value.toString().trimmed();
    if (inlineRenameHandler_) {
        inlineRenameHandler_(row.entryIndex, onRight, newName);
    }
    return true;
}

QVariant FolderResultModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size()
        || index.column() < 0 || index.column() >= 8) {
        return QVariant();
    }
    const Row& row = rows_.at(index.row());
    if (row.directory) {
        const foldercompare::DirectorySummary sum = dirSummaries_.value(row.path);
        const bool hasLeft = sum.leftFileCount > 0 || sum.hasLeftEmptyDir;
        const bool hasRight = sum.rightFileCount > 0 || sum.hasRightEmptyDir;
        if (role == Qt::UserRole) return -1;
        if (role == Qt::UserRole + 1) return false;
        if (role == Qt::UserRole + 2) return row.path;
        if (role == PairedResultView::MissingSideRole) {
            return !hasLeft ? 1 : (!hasRight ? 2 : 0);
        }
        if (role == PairedResultView::BadgeRole && index.column() == 0) {
            return badgeForStatus(sum.status);
        }
        if (role == PairedResultView::SpineKindRole) {
            return spineKindForStatus(sum.status, foldersync::NoAction);
        }
        if (role == PairedResultView::SpineSymbolRole) {
            return spineSymbolForKind(spineKindForStatus(sum.status, foldersync::NoAction));
        }
        if (role == Qt::BackgroundRole) {
            const bool dark = apptheme::isAppDarkPalette();
            const bool missingLeft = !hasLeft && (index.column() == 2 || index.column() == 4);
            const bool missingRight = !hasRight && (index.column() == 3 || index.column() == 5);
            if (missingLeft || missingRight) {
                return apptheme::missingHatchBrush(dark);
            }
            return statusBackground(sum.status, index.column(), dark);
        }
        if (role == Qt::ToolTipRole) {
            QStringList lines;
            lines << i18n::tr("目录：") + row.path
                  << i18n::tr("聚合状态：") + foldercompare::statusName(sum.status)
                  << i18n::tr("左侧：%1 项，共 %2").arg(sum.leftFileCount)
                         .arg(formatutils::formatBytes(sum.leftFileCount > 0 ? sum.leftTotalBytes : -1, formatutils::ByteUnitStyle::Short))
                  << i18n::tr("右侧：%1 项，共 %2").arg(sum.rightFileCount)
                         .arg(formatutils::formatBytes(sum.rightFileCount > 0 ? sum.rightTotalBytes : -1, formatutils::ByteUnitStyle::Short))
                  << i18n::tr("明细：相同 %1，不同 %2，仅左 %3，仅右 %4，左较新 %5，右较新 %6，错误 %7")
                         .arg(sum.equalCount).arg(sum.diffCount).arg(sum.leftOnlyCount)
                         .arg(sum.rightOnlyCount).arg(sum.leftNewerCount)
                         .arg(sum.rightNewerCount).arg(sum.readErrorCount);
            return lines.join(QLatin1Char('\n'));
        }
        if (role == Qt::DecorationRole && index.column() == 1) {
            return apptheme::icon(apptheme::IconId::Folder);
        }
        if (role == Qt::FontRole) {
            if (index.column() == 1) {
                QFont font;
                font.setBold(true);
                return font;
            }
            if (index.column() >= 2 && index.column() <= 5) {
                return apptheme::monoFont(9);
            }
            return QVariant();
        }
        if (role == Qt::TextAlignmentRole && (index.column() == 2 || index.column() == 3)) {
            return static_cast<int>(Qt::AlignVCenter | Qt::AlignRight);
        }
        if (role != Qt::DisplayRole) {
            return QVariant();
        }
        switch (index.column()) {
        case 0: return foldercompare::statusName(sum.status);
        case 1: {
            const QString marker = collapsedDirectories_.contains(row.path)
                ? i18n::tr("▸ ") : i18n::tr("▾ ");
            return QString(row.depth * 2, QLatin1Char(' ')) + marker
                + baseNameOf(row.path) + i18n::tr(" (") + dirCountLabel(sum) + i18n::tr(")");
        }
        case 2: return sum.leftFileCount > 0 ? formatutils::formatBytes(sum.leftTotalBytes, formatutils::ByteUnitStyle::Short) : i18n::tr("-");
        case 3: return sum.rightFileCount > 0 ? formatutils::formatBytes(sum.rightTotalBytes, formatutils::ByteUnitStyle::Short) : i18n::tr("-");
        case 4: return formatutils::formatTimestampCached(sum.leftNewestMs);
        case 5: return formatutils::formatTimestampCached(sum.rightNewestMs);
        case 6: return dirSyncAdvice(sum);
        case 7: return dirDetailText(sum);
        default: return QVariant();
        }
    }

    const int entryIndex = row.entryIndex;
    const foldercompare::FolderEntry& entry = entries_->at(entryIndex);

    if (role == Qt::EditRole && index.column() == 1) {
        const QString targetPath = inlineEditSide_ == 2 ? entry.rightPath : entry.leftPath;
        return baseNameOf(targetPath);
    }
    if (role == Qt::ToolTipRole) {
        const foldersync::SyncAction effectiveAction = effectiveSyncAction(entryIndex, entry);
        QStringList lines;
        lines << i18n::tr("状态：") + foldercompare::statusName(entry.status)
              << i18n::tr("路径：") + entry.relativePath
              << i18n::tr("左侧：") + formatutils::formatBytes(entry.leftSize, formatutils::ByteUnitStyle::Short) + i18n::tr("，")
                     + formatutils::formatTimestampCached(entry.leftModifiedMs)
              << i18n::tr("右侧：") + formatutils::formatBytes(entry.rightSize, formatutils::ByteUnitStyle::Short) + i18n::tr("，")
                     + formatutils::formatTimestampCached(entry.rightModifiedMs)
              << i18n::tr("同步建议：") + foldersync::actionName(effectiveAction);
        if (entry.leftAttributes != foldercompare::AttrNone
            || entry.rightAttributes != foldercompare::AttrNone) {
            lines << i18n::tr("NTFS 属性：左 %1 / 右 %2")
                         .arg(foldercompare::formatAttributes(entry.leftAttributes),
                              foldercompare::formatAttributes(entry.rightAttributes));
        }
        const QString leftVer = entry.leftVersion();
        const QString rightVer = entry.rightVersion();
        if (!leftVer.isEmpty() || !rightVer.isEmpty()) {
            lines << i18n::tr("PE 版本：左 %1 / 右 %2")
                         .arg(leftVer.isEmpty() ? i18n::tr("-") : leftVer,
                              rightVer.isEmpty() ? i18n::tr("-") : rightVer);
        }
        if (foldercompare::isReparseLinkKind(entry.leftLinkKind)
            || foldercompare::isReparseLinkKind(entry.rightLinkKind)) {
            const QString lt = entry.leftLinkTarget();
            const QString rt = entry.rightLinkTarget();
            lines << i18n::tr("链接目标：左 %1 / 右 %2")
                         .arg(lt.isEmpty() ? i18n::tr("-") : lt,
                              rt.isEmpty() ? i18n::tr("-") : rt);
        }
        if (entry.leftHardLinkCount() > 1 || entry.rightHardLinkCount() > 1) {
            lines << i18n::tr("硬链接数：左 %1 / 右 %2")
                         .arg(entry.leftHardLinkCount()).arg(entry.rightHardLinkCount());
        }
        if (!entry.detail.isEmpty()) {
            lines << i18n::tr("说明：") + entry.detail;
        }
        return lines.join(QLatin1Char('\n'));
    }
    if (role == Qt::BackgroundRole) {
        const bool dark = apptheme::isAppDarkPalette();
        const bool missingLeft = entry.leftPath.isEmpty()
            && (index.column() == 2 || index.column() == 4);
        const bool missingRight = entry.rightPath.isEmpty()
            && (index.column() == 3 || index.column() == 5);
        if (missingLeft || missingRight) {
            return apptheme::missingHatchBrush(dark);
        }
        return statusBackground(entry.status, index.column(), dark);
    }
    if (role == Qt::UserRole) return entryIndex;
    if (role == Qt::UserRole + 1) return entry.status != foldercompare::Equal;
    if (role == PairedResultView::MissingSideRole) {
        return entry.leftPath.isEmpty() ? 1 : (entry.rightPath.isEmpty() ? 2 : 0);
    }
    if (role == PairedResultView::BadgeRole && index.column() == 0) {
        return badgeForStatus(entry.status);
    }
    if (role == PairedResultView::SpineKindRole) {
        return spineKindForStatus(entry.status, effectiveSyncAction(entryIndex, entry));
    }
    if (role == PairedResultView::SpineSymbolRole) {
        return spineSymbolForKind(spineKindForStatus(entry.status, effectiveSyncAction(entryIndex, entry)));
    }
    if (role == Qt::DecorationRole && index.column() == 1) {
        const int slash = entry.relativePath.lastIndexOf(QLatin1Char('/'));
        const QString fileName = slash >= 0 ? entry.relativePath.mid(slash + 1) : entry.relativePath;
        const QString wf = formatregistry::classifyFileNameWorkflow(fileName);
        if (wf == QLatin1String(workflowid::kBinary)) {
            return apptheme::icon(apptheme::IconId::File);
        }
        return apptheme::icon(apptheme::workflowIcon(wf));
    }
    if (role == Qt::FontRole && index.column() >= 2 && index.column() <= 5) {
        return apptheme::monoFont(9);
    }
    if (role == Qt::TextAlignmentRole && (index.column() == 2 || index.column() == 3)) {
        return static_cast<int>(Qt::AlignVCenter | Qt::AlignRight);
    }
    if (role != Qt::DisplayRole) {
        return QVariant();
    }
    if (index.column() == 1 && structured_) {
        QString rel = entry.relativePath;
        const bool trailingSlash = rel.endsWith(QLatin1Char('/'));
        if (trailingSlash) rel.chop(1);
        const int slash = rel.lastIndexOf(QLatin1Char('/'));
        QString name = slash >= 0 ? rel.mid(slash + 1) : rel;
        if (trailingSlash) name += QLatin1Char('/');
        return QString(row.depth * 2, QLatin1Char(' ')) + i18n::tr("  ") + name;
    }
    return value(entryIndex, entry, index.column());
}

QVariant FolderResultModel::headerData(int section,
                                       Qt::Orientation orientation,
                                       int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QVariant();
    }
    static const char* headers[] = {
        i18n::trNoop("状态"), i18n::trNoop("相对路径"), i18n::trNoop("大小"), i18n::trNoop("大小"), i18n::trNoop("修改时间"),
        i18n::trNoop("修改时间"), i18n::trNoop("同步建议"), i18n::trNoop("说明")
    };
    return section >= 0 && section < 8 ? i18n::tr(headers[section]) : QVariant();
}

void FolderResultModel::sort(int column, Qt::SortOrder order)
{
    if (column < 0 || column >= 8) return;
    beginResetModel();
    sortColumn_ = column;
    sortOrder_ = order;
    if (structured_) {
        rebuildRows();
    } else {
        sortRows();
    }
    endResetModel();
}

void FolderResultModel::setFilter(int filter)
{
    if (filter_ == filter) return;
    beginResetModel();
    filter_ = filter;
    rebuildRows();
    endResetModel();
}

void FolderResultModel::setQuickFilter(const QString& pattern)
{
    const QString trimmed = pattern.trimmed();
    if (quickFilter_ == trimmed) return;
    beginResetModel();
    quickFilter_ = trimmed;
    rebuildRows();
    endResetModel();
}

void FolderResultModel::setTimestampToleranceMs(qint64 toleranceMs)
{
    const qint64 clamped = qMax<qint64>(0, toleranceMs);
    if (timestampToleranceMs_ == clamped) return;
    timestampToleranceMs_ = clamped;
    if (!rows_.isEmpty()) {
        emit dataChanged(index(0, 0), index(rows_.size() - 1, 6));
    }
}

void FolderResultModel::setIgnoreDstHour(bool ignoreDstHour)
{
    if (ignoreDstHour_ == ignoreDstHour) return;
    ignoreDstHour_ = ignoreDstHour;
    if (!rows_.isEmpty()) {
        emit dataChanged(index(0, 0), index(rows_.size() - 1, 6));
    }
}

void FolderResultModel::setSyncOverrides(const QHash<QString, foldersync::SyncAction>& overrides)
{
    syncOverrides_ = overrides;
    rebuildEntrySyncOverrides();
    if (!rows_.isEmpty()) {
        emit dataChanged(index(0, 0), index(rows_.size() - 1, 6));
    }
}

void FolderResultModel::setInlineRenameHandler(std::function<void(int, bool, const QString&)> handler)
{
    inlineRenameHandler_ = std::move(handler);
}

void FolderResultModel::armInlineEdit(int row, int side)
{
    inlineEditRow_ = row;
    inlineEditSide_ = side;
}

void FolderResultModel::disarmInlineEdit()
{
    inlineEditRow_ = -1;
    inlineEditSide_ = 0;
}

void FolderResultModel::replaceEntries(const QVector<foldercompare::FolderEntry>& entries)
{
    disarmInlineEdit();
    beginResetModel();
    *entries_ = entries;
    rebuildRows();
    endResetModel();
}

void FolderResultModel::appendEntriesBatch(const QVector<foldercompare::FolderEntry>& batch)
{
    if (batch.isEmpty()) return;
    entries_->reserve(entries_->size() + batch.size());
    for (const foldercompare::FolderEntry& e : batch) {
        entries_->append(e);
    }
}

void FolderResultModel::refreshModel()
{
    disarmInlineEdit();
    beginResetModel();
    rebuildRows();
    endResetModel();
}

void FolderResultModel::setStructured(bool structured)
{
    if (structured_ == structured) return;
    beginResetModel();
    structured_ = structured;
    rebuildRows();
    endResetModel();
}

void FolderResultModel::expandAll()
{
    beginResetModel();
    collapsedDirectories_.clear();
    rebuildRows();
    endResetModel();
}

void FolderResultModel::collapseAll()
{
    beginResetModel();
    collapsedDirectories_.clear();
    const QSet<QString> directories = directoryPaths();
    for (const QString& directory : directories) {
        collapsedDirectories_.insert(directory);
    }
    rebuildRows();
    endResetModel();
}

int FolderResultModel::expandDiffDirectoriesOnly()
{
    beginResetModel();
    collapsedDirectories_.clear();
    const QSet<QString> allDirs = directoryPaths();
    QSet<QString> diffDirs;
    if (entries_) {
        for (const foldercompare::FolderEntry& entry : std::as_const(*entries_)) {
            if (entry.status == foldercompare::Equal) continue;
            if (!matchesEntry(entry)) continue;
            QString cur = entry.isDirectory
                ? QDir::fromNativeSeparators(entry.relativePath)
                : parentDir(entry.relativePath);
            while (cur.endsWith(QLatin1Char('/'))) cur.chop(1);
            while (!cur.isEmpty()) {
                diffDirs.insert(cur);
                cur = parentDir(cur);
            }
        }
    }
    int expandedCount = 0;
    for (const QString& dir : allDirs) {
        if (diffDirs.contains(dir)) {
            ++expandedCount;
        } else {
            collapsedDirectories_.insert(dir);
        }
    }
    rebuildRows();
    endResetModel();
    return expandedCount;
}

bool FolderResultModel::toggleDirectory(int row)
{
    if (row < 0 || row >= rows_.size() || !rows_.at(row).directory) {
        return false;
    }
    beginResetModel();
    const QString path = rows_.at(row).path;
    if (collapsedDirectories_.contains(path)) {
        collapsedDirectories_.remove(path);
    } else {
        collapsedDirectories_.insert(path);
    }
    rebuildRows();
    endResetModel();
    return true;
}

int FolderResultModel::visibleFileCount() const
{
    int count = 0;
    for (const Row& row : std::as_const(rows_)) {
        count += row.directory ? 0 : 1;
    }
    return count;
}

bool FolderResultModel::matchesEntry(const foldercompare::FolderEntry& entry) const
{
    if (!quickFilter_.isEmpty()) {
        const bool isGlob = quickFilter_.contains(QLatin1Char('*'))
            || quickFilter_.contains(QLatin1Char('?'));
        const QString fileName = QFileInfo(entry.relativePath).fileName();
        const bool matched = isGlob
            ? (QDir::match(quickFilter_, entry.relativePath) || QDir::match(quickFilter_, fileName))
            : entry.relativePath.contains(quickFilter_, Qt::CaseInsensitive);
        if (!matched) return false;
    }
    switch (filter_) {
    case 1: return entry.status != foldercompare::Equal;
    case 2: return entry.status == foldercompare::Equal;
    case 3: return entry.status == foldercompare::LeftOnly;
    case 4: return entry.status == foldercompare::RightOnly;
    case 5: return entry.status == foldercompare::ReadError;
    case 6: return entry.status == foldercompare::LeftNewer;
    case 7: return entry.status == foldercompare::RightNewer;
    default: return true;
    }
}

foldercompare::DirectorySummary FolderResultModel::directorySummary(const QString& dirPath) const
{
    return dirSummaries_.value(dirPath);
}

void FolderResultModel::rebuildEntrySyncOverrides()
{
    entrySyncOverrides_.clear();
    if (syncOverrides_.isEmpty() || !entries_) {
        return;
    }
    entrySyncOverrides_.reserve(syncOverrides_.size());
    for (int i = 0; i < entries_->size(); ++i) {
        const QString key = entries_->at(i).relativePath.toCaseFolded();
        const auto it = syncOverrides_.constFind(key);
        if (it != syncOverrides_.constEnd()) {
            entrySyncOverrides_.insert(i, it.value());
        }
    }
}

foldersync::SyncAction FolderResultModel::effectiveSyncAction(
    int entryIndex,
    const foldercompare::FolderEntry& entry) const
{
    if (!entrySyncOverrides_.isEmpty()) {
        const auto it = entrySyncOverrides_.constFind(entryIndex);
        if (it != entrySyncOverrides_.constEnd()) {
            return it.value();
        }
    }
    return foldersync::recommendedAction(entry, timestampToleranceMs_, ignoreDstHour_);
}

QVariant FolderResultModel::value(int entryIndex,
                                  const foldercompare::FolderEntry& entry,
                                  int column) const
{
    switch (column) {
    case 0: return foldercompare::statusName(entry.status);
    case 1: return entry.relativePath;
    case 2: return formatutils::formatBytes(entry.leftSize, formatutils::ByteUnitStyle::Short);
    case 3: return formatutils::formatBytes(entry.rightSize, formatutils::ByteUnitStyle::Short);
    case 4: return formatutils::formatTimestampCached(entry.leftModifiedMs);
    case 5: return formatutils::formatTimestampCached(entry.rightModifiedMs);
    case 6: return foldersync::actionName(effectiveSyncAction(entryIndex, entry));
    case 7: return entry.detail;
    default: return QVariant();
    }
}

QString FolderResultModel::baseNameOf(const QString& path)
{
    if (path.isEmpty()) return QString();
    int end = path.size();
    while (end > 0 && (path.at(end - 1) == QLatin1Char('/') || path.at(end - 1) == QLatin1Char('\\'))) {
        --end;
    }
    if (end == 0) return QString();
    int slash = end - 1;
    while (slash >= 0 && path.at(slash) != QLatin1Char('/') && path.at(slash) != QLatin1Char('\\')) {
        --slash;
    }
    return path.mid(slash + 1, end - slash - 1);
}

QString FolderResultModel::parentDir(const QString& relPath)
{
    const int slash = relPath.lastIndexOf(QLatin1Char('/'));
    return slash > 0 ? relPath.left(slash) : QString();
}

QSet<QString> FolderResultModel::directoryPaths() const
{
    QSet<QString> directories;
    for (int i = 0; i < entries_->size(); ++i) {
        if (!matchesEntry(entries_->at(i))) continue;
        QString norm = QDir::fromNativeSeparators(entries_->at(i).relativePath);
        while (norm.endsWith(QLatin1Char('/'))) norm.chop(1);
        QString cur = parentDir(norm);
        while (!cur.isEmpty() && !directories.contains(cur)) {
            directories.insert(cur);
            cur = parentDir(cur);
        }
    }
    return directories;
}

void FolderResultModel::rebuildRows()
{
    rows_.clear();
    dirSummaries_.clear();
    rebuildEntrySyncOverrides();
    if (!structured_) {
        rows_.reserve(entries_->size());
        for (int i = 0; i < entries_->size(); ++i) {
            if (matchesEntry(entries_->at(i))) {
                rows_.append({i, entries_->at(i).relativePath, 0, false});
            }
        }
        sortRows();
        return;
    }
    QHash<QString, QStringList> childDirs;
    QHash<QString, QVector<int>> childFiles;
    QSet<QString> seenDirs;
    QVector<int> matchedIndices;
    matchedIndices.reserve(entries_->size());
    for (int i = 0; i < entries_->size(); ++i) {
        if (!matchesEntry(entries_->at(i))) continue;
        matchedIndices.append(i);
        QString norm = QDir::fromNativeSeparators(entries_->at(i).relativePath);
        while (norm.endsWith(QLatin1Char('/'))) norm.chop(1);
        QString dir = parentDir(norm);
        childFiles[dir].append(i);
        while (!dir.isEmpty() && !seenDirs.contains(dir)) {
            seenDirs.insert(dir);
            const QString up = parentDir(dir);
            childDirs[up].append(dir);
            dir = up;
        }
    }
    dirSummaries_ = foldercompare::summarizeDirectoriesSubset(*entries_, matchedIndices);
    rows_.reserve(matchedIndices.size() + seenDirs.size());
    appendTree(QString(), 0, childDirs, childFiles);
}

void FolderResultModel::appendTree(const QString& parent,
                                   int depth,
                                   QHash<QString, QStringList>& childDirs,
                                   QHash<QString, QVector<int>>& childFiles)
{
    auto dirIt = childDirs.find(parent);
    if (dirIt != childDirs.end()) {
        QStringList& dirs = dirIt.value();
        std::stable_sort(dirs.begin(), dirs.end(),
                         [this](const QString& left, const QString& right) {
            return directoryLess(left, right);
        });
        for (const QString& dir : std::as_const(dirs)) {
            rows_.append({-1, dir, depth, true});
            if (!collapsedDirectories_.contains(dir)) {
                appendTree(dir, depth + 1, childDirs, childFiles);
            }
        }
    }
    auto fileIt = childFiles.find(parent);
    if (fileIt != childFiles.end()) {
        QVector<int>& files = fileIt.value();
        std::stable_sort(files.begin(), files.end(),
                         [this](int leftIdx, int rightIdx) {
            return entryLess(leftIdx, rightIdx);
        });
        for (int entryIndex : std::as_const(files)) {
            rows_.append({entryIndex, entries_->at(entryIndex).relativePath, depth, false});
        }
    }
}

bool FolderResultModel::directoryLess(const QString& leftDir, const QString& rightDir) const
{
    const foldercompare::DirectorySummary l = dirSummaries_.value(leftDir);
    const foldercompare::DirectorySummary r = dirSummaries_.value(rightDir);
    const auto cmpInt = [](qint64 a, qint64 b) { return a < b ? -1 : (a > b ? 1 : 0); };
    int cmp = 0;
    switch (sortColumn_) {
    case 0:
        cmp = QString::localeAwareCompare(foldercompare::statusName(l.status),
                                          foldercompare::statusName(r.status));
        break;
    case 2:
        cmp = cmpInt(l.leftFileCount > 0 ? l.leftTotalBytes : -1,
                     r.leftFileCount > 0 ? r.leftTotalBytes : -1);
        break;
    case 3:
        cmp = cmpInt(l.rightFileCount > 0 ? l.rightTotalBytes : -1,
                     r.rightFileCount > 0 ? r.rightTotalBytes : -1);
        break;
    case 4:
        cmp = cmpInt(l.leftNewestMs, r.leftNewestMs);
        break;
    case 5:
        cmp = cmpInt(l.rightNewestMs, r.rightNewestMs);
        break;
    default:
        cmp = QString::localeAwareCompare(leftDir, rightDir);
        break;
    }
    if (cmp == 0) {
        cmp = QString::localeAwareCompare(leftDir, rightDir);
    }
    return sortOrder_ == Qt::AscendingOrder ? cmp < 0 : cmp > 0;
}

bool FolderResultModel::entryLess(int leftIndex, int rightIndex) const
{
    const foldercompare::FolderEntry& leftEntry = entries_->at(leftIndex);
    const foldercompare::FolderEntry& rightEntry = entries_->at(rightIndex);
    int comparison = 0;
    const auto compareInteger = [](qint64 leftValue, qint64 rightValue) {
        return leftValue < rightValue ? -1 : leftValue > rightValue ? 1 : 0;
    };
    switch (sortColumn_) {
    case 2: comparison = compareInteger(leftEntry.leftSize, rightEntry.leftSize); break;
    case 3: comparison = compareInteger(leftEntry.rightSize, rightEntry.rightSize); break;
    case 4: comparison = compareInteger(leftEntry.leftModifiedMs, rightEntry.leftModifiedMs); break;
    case 5: comparison = compareInteger(leftEntry.rightModifiedMs, rightEntry.rightModifiedMs); break;
    default:
        comparison = QString::localeAwareCompare(
            value(leftIndex, leftEntry, sortColumn_).toString(),
            value(rightIndex, rightEntry, sortColumn_).toString());
        break;
    }
    return sortOrder_ == Qt::AscendingOrder ? comparison < 0 : comparison > 0;
}

void FolderResultModel::sortRows()
{
    std::stable_sort(rows_.begin(), rows_.end(),
                     [this](const Row& left, const Row& right) {
        return entryLess(left.entryIndex, right.entryIndex);
    });
}
