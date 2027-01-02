#include "foldermergetablemodel.h"

#include "apptheme_tokens.h"
#include "formatutils.h"
#include "i18n.h"
#include "pairedresultview.h"

#include <QBrush>
#include <QColor>
#include <QDir>
#include <QFont>

#include <functional>
#include <map>
#include <memory>

namespace {

QString formatMergeSize(qint64 bytes)
{
    return formatutils::formatBytes(bytes, formatutils::ByteUnitStyle::Short, -1);
}

QString formatMergeTime(qint64 modifiedMs)
{
    return formatutils::formatTimestampCached(modifiedMs);
}

} // namespace

FolderMergeTableModel::FolderMergeTableModel(
    const QVector<foldermerge::MergeEntry>* entries, QObject* parent)
    : QAbstractTableModel(parent), entries_(entries)
{
}

void FolderMergeTableModel::setStructured(bool on)
{
    if (structured_ == on) return;
    structured_ = on;
    rebuildRows();
}

bool FolderMergeTableModel::isStructured() const
{
    return structured_;
}

void FolderMergeTableModel::setVisibleIndices(QVector<int> indices)
{
    visibleIndices_ = std::move(indices);
    rebuildRows();
}

bool FolderMergeTableModel::isDirectoryRow(int row) const
{
    return row >= 0 && row < rows_.size() && rows_.at(row).isDir;
}

QString FolderMergeTableModel::dirPathAt(int row) const
{
    return isDirectoryRow(row) ? rows_.at(row).dirPath : QString();
}

int FolderMergeTableModel::depthAt(int row) const
{
    return (row >= 0 && row < rows_.size()) ? rows_.at(row).depth : 0;
}

int FolderMergeTableModel::rowForEntryIndex(int entryIdx) const
{
    for (int i = 0; i < rows_.size(); ++i) {
        if (!rows_.at(i).isDir && rows_.at(i).entryIndex == entryIdx) return i;
    }
    return -1;
}

int FolderMergeTableModel::rowForDirPath(const QString& dirPath) const
{
    for (int i = 0; i < rows_.size(); ++i) {
        if (rows_.at(i).isDir && rows_.at(i).dirPath == dirPath) return i;
    }
    return -1;
}

void FolderMergeTableModel::refreshDirectoryCounts()
{
    if (!entries_ || rows_.isEmpty()) return;
    if (structured_) {
        for (DisplayRow& dr : rows_) {
            if (!dr.isDir) continue;
            int conf = 0;
            const QString prefix = dr.dirPath + QLatin1Char('/');
            for (int idx : visibleIndices_) {
                if (idx < 0 || idx >= entries_->size()) continue;
                const QString norm = QDir::fromNativeSeparators(entries_->at(idx).relativePath);
                if (norm.startsWith(prefix, Qt::CaseInsensitive) && isEntryConflict(entries_->at(idx))) ++conf;
            }
            dr.conflictCount = conf;
        }
    }
    emit dataChanged(index(0, 0), index(static_cast<int>(rows_.size()) - 1, 8));
}

bool FolderMergeTableModel::toggleDirectory(int row)
{
    if (!isDirectoryRow(row)) return false;
    const QString key = rows_.at(row).dirPath;
    if (collapsedDirs_.contains(key)) collapsedDirs_.remove(key);
    else collapsedDirs_.insert(key);
    rebuildRows();
    return true;
}

void FolderMergeTableModel::expandAll()
{
    if (collapsedDirs_.isEmpty()) return;
    collapsedDirs_.clear();
    rebuildRows();
}

void FolderMergeTableModel::collapseAll()
{
    if (!structured_) return;
    QSet<QString> dirs;
    for (int idx : visibleIndices_) {
        if (!entries_ || idx < 0 || idx >= entries_->size()) continue;
        const QString norm = QDir::fromNativeSeparators(entries_->at(idx).relativePath);
        int slash = norm.indexOf(QLatin1Char('/'));
        while (slash > 0) {
            dirs.insert(norm.left(slash));
            slash = norm.indexOf(QLatin1Char('/'), slash + 1);
        }
    }
    collapsedDirs_ = dirs;
    rebuildRows();
}

QVector<int> FolderMergeTableModel::entryIndicesForRow(int row) const
{
    QVector<int> out;
    if (row < 0 || row >= rows_.size() || !entries_) return out;
    const DisplayRow& dr = rows_.at(row);
    if (!dr.isDir) {
        if (dr.entryIndex >= 0) out.append(dr.entryIndex);
        return out;
    }
    const QString prefix = dr.dirPath + QLatin1Char('/');
    for (int idx : visibleIndices_) {
        if (idx < 0 || idx >= entries_->size()) continue;
        const QString norm = QDir::fromNativeSeparators(entries_->at(idx).relativePath);
        if (norm.startsWith(prefix, Qt::CaseInsensitive)) out.append(idx);
    }
    return out;
}

void FolderMergeTableModel::notifyRowsChanged(const QList<int>& rows)
{
    for (int row : rows) {
        if (row >= 0 && row < rows_.size()) {
            emit dataChanged(index(row, 0), index(row, 8));
        }
    }
}

int FolderMergeTableModel::entryIndexAt(int row) const
{
    return (row >= 0 && row < rows_.size() && !rows_.at(row).isDir) ? rows_.at(row).entryIndex : -1;
}

int FolderMergeTableModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

int FolderMergeTableModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 9;
}

QVariant FolderMergeTableModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || !entries_ || index.row() < 0 || index.row() >= rows_.size()) return {};
    const DisplayRow& dr = rows_.at(index.row());
    if (dr.isDir) {
        if (role == Qt::UserRole) return -1;
        if (role == Qt::UserRole + 1) return dr.conflictCount > 0;
        if (role == Qt::FontRole && index.column() == 0) {
            QFont f;
            f.setBold(true);
            return f;
        }
        if (role == Qt::BackgroundRole) {
            const bool dark = apptheme::isAppDarkPalette();
            const apptheme::Tokens tk = apptheme::tokens(dark);
            return QBrush(apptheme::blendOver(
                QColor(tk.textPrimary.red(), tk.textPrimary.green(), tk.textPrimary.blue(), dark ? 18 : 10),
                tk.surface));
        }
        if (role == Qt::DisplayRole) {
            if (index.column() == 0) {
                const QString indent(dr.depth * 2, QLatin1Char(' '));
                const QString arrow = collapsedDirs_.contains(dr.dirPath)
                    ? QStringLiteral("▸ ") : QStringLiteral("▾ ");
                return indent + arrow + dr.label;
            }
            if (index.column() == 1) {
                return dr.conflictCount > 0
                    ? i18n::tr("%1 项（%2 冲突）").arg(dr.childCount).arg(dr.conflictCount)
                    : i18n::tr("%1 项").arg(dr.childCount);
            }
            return {};
        }
        if (role == Qt::ToolTipRole) return dr.dirPath;
        return {};
    }
    const int entryIdx = dr.entryIndex;
    if (entryIdx < 0 || entryIdx >= entries_->size()) return {};
    const foldermerge::MergeEntry& entry = entries_->at(entryIdx);
    if (role == Qt::UserRole) return entryIdx;
    if (role == Qt::UserRole + 1) return entry.status != foldermerge::Equal || entry.choice == foldermerge::Unresolved;
    if (role == PairedResultView::OverviewColorRole) {
        const bool dark = apptheme::isAppDarkPalette();
        const apptheme::Tokens tk = apptheme::tokens(dark);
        if (isEntryConflict(entry)) return tk.danger;
        if (entry.status == foldermerge::Merged || entry.choice == foldermerge::UseMerged) return tk.success;
        if (entry.status != foldermerge::Equal) return tk.accent;
        return QVariant();
    }
    if (role == Qt::TextAlignmentRole) {
        if (index.column() >= 3 && index.column() <= 5) {
            return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        }
        return {};
    }
    if (role == Qt::BackgroundRole) {
        const bool dark = apptheme::isAppDarkPalette();
        const apptheme::Tokens tk = apptheme::tokens(dark);
        const auto tintFor = [&](const QColor& c, int alpha) {
            return apptheme::blendOver(QColor(c.red(), c.green(), c.blue(), alpha), tk.surface);
        };
        if (isEntryConflict(entry)) return QBrush(tintFor(tk.danger, dark ? 64 : 36));
        if (entry.status == foldermerge::Merged || entry.choice == foldermerge::UseMerged) {
            return QBrush(tintFor(tk.success, dark ? 56 : 34));
        }
        if (entry.status != foldermerge::Equal) return QBrush(tintFor(tk.accent, dark ? 44 : 26));
        return {};
    }
    if (role == Qt::ToolTipRole) {
        return i18n::tr("%1\n左侧：%2（%3）\n基准：%4（%5）\n右侧：%6（%7）")
            .arg(entry.relativePath,
                 formatMergeSize(entry.leftSize), formatMergeTime(entry.leftModifiedMs),
                 formatMergeSize(entry.baseSize), formatMergeTime(entry.baseModifiedMs),
                 formatMergeSize(entry.rightSize), formatMergeTime(entry.rightModifiedMs));
    }
    if (role != Qt::DisplayRole) return {};
    switch (index.column()) {
    case 0:
        if (structured_ && dr.depth > 0) return QString(dr.depth * 2, QLatin1Char(' ')) + dr.label;
        return entry.relativePath;
    case 1: return foldermerge::statusName(entry.status);
    case 2: return foldermerge::choiceName(entry.choice);
    case 3: return formatMergeSize(entry.leftSize);
    case 4: return formatMergeSize(entry.baseSize);
    case 5: return formatMergeSize(entry.rightSize);
    case 6: return formatMergeTime(entry.leftModifiedMs);
    case 7: return formatMergeTime(entry.baseModifiedMs);
    case 8: return formatMergeTime(entry.rightModifiedMs);
    default: return {};
    }
}

QVariant FolderMergeTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
    static const char* kHeaders[9] = {
        i18n::trNoop("相对路径"), i18n::trNoop("三方状态"), i18n::trNoop("采用选择"),
        i18n::trNoop("左侧大小"), i18n::trNoop("基准大小"), i18n::trNoop("右侧大小"),
        i18n::trNoop("左侧修改时间"), i18n::trNoop("基准修改时间"), i18n::trNoop("右侧修改时间")
    };
    return (section >= 0 && section < 9) ? i18n::tr(kHeaders[section]) : QVariant();
}

bool FolderMergeTableModel::isEntryConflict(const foldermerge::MergeEntry& e)
{
    return e.choice == foldermerge::Unresolved
        || e.status == foldermerge::Conflict
        || e.status == foldermerge::AddedConflict
        || e.status == foldermerge::DeleteConflict
        || e.status == foldermerge::ReadError;
}

void FolderMergeTableModel::rebuildRows()
{
    beginResetModel();
    rows_.clear();
    if (!entries_ || visibleIndices_.isEmpty()) {
        endResetModel();
        return;
    }
    if (!structured_) {
        rows_.reserve(visibleIndices_.size());
        for (int idx : visibleIndices_) {
            if (idx < 0 || idx >= entries_->size()) continue;
            rows_.append(DisplayRow{false, 0, idx, QString(), entries_->at(idx).relativePath, 0, 0});
        }
        endResetModel();
        return;
    }

    struct DirNode {
        QString name;
        QString fullPath;
        std::map<QString, std::unique_ptr<DirNode>> children;
        QVector<int> files;
        int totalFiles = 0;
        int conflictFiles = 0;
    };
    DirNode root;
    for (int idx : visibleIndices_) {
        if (idx < 0 || idx >= entries_->size()) continue;
        const QString norm = QDir::fromNativeSeparators(entries_->at(idx).relativePath);
        const QStringList parts = norm.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        DirNode* cur = &root;
        QString acc;
        const bool isConf = isEntryConflict(entries_->at(idx));
        for (int i = 0; i + 1 < parts.size(); ++i) {
            const QString& seg = parts.at(i);
            acc = acc.isEmpty() ? seg : (acc + QLatin1Char('/') + seg);
            auto& slot = cur->children[seg.toLower() + QLatin1Char('|') + seg];
            if (!slot) {
                slot = std::make_unique<DirNode>();
                slot->name = seg;
                slot->fullPath = acc;
            }
            cur = slot.get();
            ++cur->totalFiles;
            if (isConf) ++cur->conflictFiles;
        }
        cur->files.append(idx);
    }

    std::function<void(const DirNode&, int)> emitNode = [&](const DirNode& node, int depth) {
        for (const auto& kv : node.children) {
            const DirNode& child = *kv.second;
            rows_.append(DisplayRow{true, depth, -1, child.fullPath, child.name,
                                    child.totalFiles, child.conflictFiles});
            if (!collapsedDirs_.contains(child.fullPath)) {
                emitNode(child, depth + 1);
            }
        }
        for (int idx : node.files) {
            const QString norm = QDir::fromNativeSeparators(entries_->at(idx).relativePath);
            const int slash = norm.lastIndexOf(QLatin1Char('/'));
            const QString leaf = (slash >= 0) ? norm.mid(slash + 1) : norm;
            rows_.append(DisplayRow{false, depth, idx, QString(), leaf, 0, 0});
        }
    };
    emitNode(root, 0);
    endResetModel();
}
