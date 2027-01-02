#include "archivetreemodel.h"

#include "apptheme_tokens.h"
#include "archiveresultmodel.h"
#include "formatutils.h"
#include "i18n.h"

#include <QBrush>
#include <QColor>
#include <QDir>

using archivecomparepage_detail::crcText;
using archivecomparepage_detail::sizeText;
using archivecomparepage_detail::timeText;

ArchiveTreeModel::ArchiveTreeModel(QObject* parent)
    : QAbstractItemModel(parent)
{
}

void ArchiveTreeModel::rebuild(const QVector<archivecompare::ArchiveDifference>& differences,
                               int filter,
                               const QString& needle)
{
    beginResetModel();
    nodes_.clear();
    rootChildren_.clear();
    diffToNode_.clear();

    QHash<QString, int> folderNodes;
    auto addNode = [&](int parentIdx, Node node) -> int {
        const int id = static_cast<int>(nodes_.size());
        node.parent = parentIdx;
        if (parentIdx < 0) {
            node.rowInParent = rootChildren_.size();
            rootChildren_.append(id);
        } else {
            node.rowInParent = nodes_[parentIdx].children.size();
            nodes_[parentIdx].children.append(id);
        }
        nodes_.push_back(std::move(node));
        return id;
    };

    for (int i = 0; i < differences.size(); ++i) {
        const archivecompare::ArchiveDifference& diff = differences.at(i);
        bool statusOk = true;
        if (filter == 1) statusOk = diff.status != archivecompare::Equal;
        else if (filter == 2) statusOk = diff.status == archivecompare::Equal;
        else if (filter == 3) statusOk = diff.status == archivecompare::LeftOnly;
        else if (filter == 4) statusOk = diff.status == archivecompare::RightOnly;
        if (!statusOk) continue;

        const archivecompare::ArchiveEntry& entry = diff.hasLeft ? diff.left : diff.right;
        if (!needle.isEmpty() && !entry.path.contains(needle, Qt::CaseInsensitive)) {
            continue;
        }
        const QString normPath = QDir::fromNativeSeparators(entry.path);
        const QStringList parts = normPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        int parentId = -1;
        QString accPath;
        for (int p = 0; p + 1 < parts.size(); ++p) {
            accPath = accPath.isEmpty() ? parts.at(p) : (accPath + QLatin1Char('/') + parts.at(p));
            auto fit = folderNodes.constFind(accPath);
            int dirId = -1;
            if (fit == folderNodes.constEnd()) {
                Node dn;
                dn.name = parts.at(p) + QLatin1Char('/');
                dn.fullPath = accPath;
                dn.isDir = true;
                dn.diffIndex = -1;
                dirId = addNode(parentId, std::move(dn));
                folderNodes.insert(accPath, dirId);
            } else {
                dirId = fit.value();
            }
            Node& dirRef = nodes_[dirId];
            if (diff.status != archivecompare::Equal) dirRef.hasDiff = true;
            if (!entry.directory) {
                if (diff.hasLeft) dirRef.leftBytes += diff.left.uncompressedSize;
                if (diff.hasRight) dirRef.rightBytes += diff.right.uncompressedSize;
                dirRef.itemCount += 1;
            }
            parentId = dirId;
        }
        if (entry.directory) {
            const QString dirName = parts.isEmpty() ? normPath : parts.last();
            const QString dirKey = accPath.isEmpty() ? dirName
                : (accPath + QLatin1Char('/') + dirName);
            auto fit = folderNodes.constFind(dirKey);
            int dirId = -1;
            if (fit == folderNodes.constEnd()) {
                Node dn;
                dn.name = dirName + QLatin1Char('/');
                dn.fullPath = entry.path;
                dn.isDir = true;
                dn.diffIndex = i;
                dirId = addNode(parentId, std::move(dn));
                folderNodes.insert(dirKey, dirId);
            } else {
                dirId = fit.value();
                nodes_[dirId].fullPath = entry.path;
                nodes_[dirId].diffIndex = i;
            }
            Node& dirRef = nodes_[dirId];
            dirRef.explicitStatus = true;
            dirRef.status = diff.status;
            dirRef.statusLabel = archivecompare::statusName(diff.status);
            if (diff.status != archivecompare::Equal) dirRef.hasDiff = true;
            dirRef.leftTime = timeText(diff.hasLeft, diff.left);
            dirRef.rightTime = timeText(diff.hasRight, diff.right);
            continue;
        }

        const QString leafName = parts.isEmpty() ? normPath : parts.last();
        const bool encrypted = (diff.hasLeft && archivecompare::isEntryEncrypted(diff.left))
            || (diff.hasRight && archivecompare::isEntryEncrypted(diff.right));
        Node leaf;
        leaf.name = encrypted ? (leafName + i18n::tr(" [已加密]")) : leafName;
        leaf.fullPath = entry.path;
        leaf.isDir = false;
        leaf.diffIndex = i;
        leaf.status = diff.status;
        leaf.hasLeft = diff.hasLeft;
        leaf.hasRight = diff.hasRight;
        leaf.leftBytes = diff.hasLeft ? diff.left.uncompressedSize : 0;
        leaf.rightBytes = diff.hasRight ? diff.right.uncompressedSize : 0;
        leaf.statusLabel = archivecompare::statusName(diff.status);
        leaf.leftSizeText = sizeText(diff.hasLeft, diff.left.uncompressedSize);
        leaf.rightSizeText = sizeText(diff.hasRight, diff.right.uncompressedSize);
        leaf.compText = (diff.hasLeft && diff.hasRight
                         && diff.left.compressedSize == diff.right.compressedSize)
            ? formatutils::formatBytes(diff.left.compressedSize, formatutils::ByteUnitStyle::Short, -1)
            : (sizeText(diff.hasLeft, diff.left.compressedSize) + QStringLiteral(" / ")
               + sizeText(diff.hasRight, diff.right.compressedSize));
        leaf.leftTime = timeText(diff.hasLeft, diff.left);
        leaf.rightTime = timeText(diff.hasRight, diff.right);
        const QString leftM = diff.hasLeft
            ? archivecompare::compressionMethodName(diff.left.compressionMethod) : i18n::tr("-");
        const QString rightM = diff.hasRight
            ? archivecompare::compressionMethodName(diff.right.compressionMethod) : i18n::tr("-");
        leaf.methodText = (leftM == rightM) ? leftM : (leftM + QStringLiteral(" / ") + rightM);
        leaf.pathToolTip = i18n::tr("%1\n左侧 CRC: %2 | 右侧 CRC: %3")
            .arg(entry.path,
                 crcText(diff.hasLeft, diff.left.crc32),
                 crcText(diff.hasRight, diff.right.crc32));
        const int leafId = addNode(parentId, std::move(leaf));
        diffToNode_.insert(i, leafId);
    }

    for (auto it = folderNodes.constBegin(); it != folderNodes.constEnd(); ++it) {
        Node& node = nodes_[it.value()];
        if (node.leftBytes > 0) {
            node.leftSizeText = formatutils::formatBytes(node.leftBytes, formatutils::ByteUnitStyle::Short, -1);
        }
        if (node.rightBytes > 0) {
            node.rightSizeText = formatutils::formatBytes(node.rightBytes, formatutils::ByteUnitStyle::Short, -1);
        }
        if (node.hasDiff) {
            node.statusLabel = i18n::tr("含差异");
        } else if (!node.explicitStatus || node.statusLabel.isEmpty()) {
            node.statusLabel = i18n::tr("相同");
        }
        if (node.itemCount > 0) {
            node.pathToolTip = i18n::tr("%1（共 %2 项，左侧 %3 / 右侧 %4）")
                .arg(it.key()).arg(node.itemCount)
                .arg(formatutils::formatBytes(node.leftBytes, formatutils::ByteUnitStyle::Short, -1),
                     formatutils::formatBytes(node.rightBytes, formatutils::ByteUnitStyle::Short, -1));
        }
    }
    endResetModel();
}

QModelIndex ArchiveTreeModel::indexForDiffIndex(int diffIdx) const
{
    const auto it = diffToNode_.constFind(diffIdx);
    if (it == diffToNode_.constEnd()) return {};
    const int id = it.value();
    if (id < 0 || id >= static_cast<int>(nodes_.size())) return {};
    return createIndex(nodes_[id].rowInParent, 0, static_cast<quintptr>(id));
}

QModelIndex ArchiveTreeModel::index(int row, int column, const QModelIndex& parent) const
{
    if (row < 0 || column < 0 || column >= 8) return {};
    if (!parent.isValid()) {
        if (row >= rootChildren_.size()) return {};
        return createIndex(row, column, static_cast<quintptr>(rootChildren_.at(row)));
    }
    const int pid = static_cast<int>(parent.internalId());
    if (pid < 0 || pid >= static_cast<int>(nodes_.size())) return {};
    const auto& children = nodes_[pid].children;
    if (row >= children.size()) return {};
    return createIndex(row, column, static_cast<quintptr>(children.at(row)));
}

QModelIndex ArchiveTreeModel::parent(const QModelIndex& child) const
{
    if (!child.isValid()) return {};
    const int id = static_cast<int>(child.internalId());
    if (id < 0 || id >= static_cast<int>(nodes_.size())) return {};
    const int pid = nodes_[id].parent;
    if (pid < 0 || pid >= static_cast<int>(nodes_.size())) return {};
    return createIndex(nodes_[pid].rowInParent, 0, static_cast<quintptr>(pid));
}

int ArchiveTreeModel::rowCount(const QModelIndex& parent) const
{
    if (parent.column() > 0) return 0;
    if (!parent.isValid()) return rootChildren_.size();
    const int pid = static_cast<int>(parent.internalId());
    if (pid < 0 || pid >= static_cast<int>(nodes_.size())) return 0;
    return nodes_[pid].children.size();
}

int ArchiveTreeModel::columnCount(const QModelIndex&) const
{
    return 8;
}

QVariant ArchiveTreeModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid()) return {};
    const int id = static_cast<int>(index.internalId());
    if (id < 0 || id >= static_cast<int>(nodes_.size())) return {};
    const Node& node = nodes_[id];
    if (role == Qt::UserRole) return node.fullPath;
    if (role == Qt::UserRole + 1) return node.isDir;
    if (role == Qt::UserRole + 2) return node.diffIndex;
    if (role == Qt::TextAlignmentRole) {
        if (index.column() == 2 || index.column() == 3) {
            return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        }
        if (index.column() == 4 && !node.isDir) {
            return static_cast<int>(Qt::AlignCenter);
        }
        return {};
    }
    if (role == Qt::BackgroundRole) {
        if (node.status != archivecompare::Equal) {
            const bool dark = apptheme::isAppDarkPalette();
            const QColor bg = node.status == archivecompare::LeftOnly
                ? apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark)
                : (node.status == archivecompare::RightOnly
                       ? apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark)
                       : apptheme::diffColor(apptheme::DiffColorRole::Different, dark));
            return QBrush(bg);
        }
        return {};
    }
    if (role == Qt::ToolTipRole) {
        if (index.column() == 0 && !node.pathToolTip.isEmpty()) return node.pathToolTip;
        if (!node.isDir && index.column() == 2 && node.hasLeft) {
            return i18n::tr("%1 字节").arg(node.leftBytes);
        }
        if (!node.isDir && index.column() == 3 && node.hasRight) {
            return i18n::tr("%1 字节").arg(node.rightBytes);
        }
        return {};
    }
    if (role != Qt::DisplayRole) return {};
    switch (index.column()) {
    case 0: return node.name;
    case 1: return node.statusLabel;
    case 2: return node.leftSizeText;
    case 3: return node.rightSizeText;
    case 4: return node.compText;
    case 5: return node.leftTime;
    case 6: return node.rightTime;
    case 7: return node.methodText;
    default: return {};
    }
}

QVariant ArchiveTreeModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
    static const char* kHeaders[8] = {
        i18n::trNoop("路径 / 目录"), i18n::trNoop("状态"), i18n::trNoop("左侧大小"), i18n::trNoop("右侧大小"),
        i18n::trNoop("压缩后"), i18n::trNoop("左侧修改时间"), i18n::trNoop("右侧修改时间"), i18n::trNoop("方法")
    };
    return (section >= 0 && section < 8) ? i18n::tr(kHeaders[section]) : QVariant();
}
