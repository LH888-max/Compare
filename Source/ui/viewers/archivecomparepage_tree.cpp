#include "archivecomparepage.h"

#include "apptheme.h"
#include "archivecomparepage_model.h"
#include "emptystateoverlay.h"
#include "formatutils.h"

#include <QAbstractItemModel>
#include <QBrush>
#include <QColor>
#include <QComboBox>
#include <QDir>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QTreeView>
#include <QVector>

#include <vector>

using archivecomparepage_detail::crcText;
using archivecomparepage_detail::sizeText;
using archivecomparepage_detail::text;
using archivecomparepage_detail::timeText;

class ArchiveTreeModel final : public QAbstractItemModel {
public:
    struct Node {
        int parent = -1;
        int rowInParent = 0;
        QVector<int> children;
        QString name;
        QString fullPath;
        bool isDir = false;
        int diffIndex = -1;
        archivecompare::DifferenceStatus status = archivecompare::Equal;
        bool hasDiff = false;
        bool explicitStatus = false;
        bool hasLeft = false;
        bool hasRight = false;
        quint64 leftBytes = 0;
        quint64 rightBytes = 0;
        int itemCount = 0;
        QString statusLabel;
        QString leftSizeText;
        QString rightSizeText;
        QString compText;
        QString leftTime;
        QString rightTime;
        QString methodText;
        QString pathToolTip;
    };

    explicit ArchiveTreeModel(QObject* parent = nullptr)
        : QAbstractItemModel(parent)
    {
    }

    void rebuild(const QVector<archivecompare::ArchiveDifference>& differences,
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
            leaf.name = encrypted ? (leafName + text(" [已加密]")) : leafName;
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
                ? archivecompare::compressionMethodName(diff.left.compressionMethod) : text("-");
            const QString rightM = diff.hasRight
                ? archivecompare::compressionMethodName(diff.right.compressionMethod) : text("-");
            leaf.methodText = (leftM == rightM) ? leftM : (leftM + QStringLiteral(" / ") + rightM);
            leaf.pathToolTip = text("%1\n左侧 CRC: %2 | 右侧 CRC: %3")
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
                node.statusLabel = text("含差异");
            } else if (!node.explicitStatus || node.statusLabel.isEmpty()) {
                node.statusLabel = text("相同");
            }
            if (node.itemCount > 0) {
                node.pathToolTip = text("%1（共 %2 项，左侧 %3 / 右侧 %4）")
                    .arg(it.key()).arg(node.itemCount)
                    .arg(formatutils::formatBytes(node.leftBytes, formatutils::ByteUnitStyle::Short, -1),
                         formatutils::formatBytes(node.rightBytes, formatutils::ByteUnitStyle::Short, -1));
            }
        }
        endResetModel();
    }

    int totalNodeCount() const { return static_cast<int>(nodes_.size()); }

    QModelIndex indexForDiffIndex(int diffIdx) const
    {
        const auto it = diffToNode_.constFind(diffIdx);
        if (it == diffToNode_.constEnd()) return {};
        const int id = it.value();
        if (id < 0 || id >= static_cast<int>(nodes_.size())) return {};
        return createIndex(nodes_[id].rowInParent, 0, static_cast<quintptr>(id));
    }

    QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex()) const override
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

    QModelIndex parent(const QModelIndex& child) const override
    {
        if (!child.isValid()) return {};
        const int id = static_cast<int>(child.internalId());
        if (id < 0 || id >= static_cast<int>(nodes_.size())) return {};
        const int pid = nodes_[id].parent;
        if (pid < 0 || pid >= static_cast<int>(nodes_.size())) return {};
        return createIndex(nodes_[pid].rowInParent, 0, static_cast<quintptr>(pid));
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        if (parent.column() > 0) return 0;
        if (!parent.isValid()) return rootChildren_.size();
        const int pid = static_cast<int>(parent.internalId());
        if (pid < 0 || pid >= static_cast<int>(nodes_.size())) return 0;
        return nodes_[pid].children.size();
    }

    int columnCount(const QModelIndex& = QModelIndex()) const override { return 8; }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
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
                return text("%1 字节").arg(node.leftBytes);
            }
            if (!node.isDir && index.column() == 3 && node.hasRight) {
                return text("%1 字节").arg(node.rightBytes);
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

    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
        static const char* kHeaders[8] = {
            "路径 / 目录", "状态", "左侧大小", "右侧大小",
            "压缩后", "左侧修改时间", "右侧修改时间", "方法"
        };
        return (section >= 0 && section < 8) ? text(kHeaders[section]) : QVariant();
    }

private:
    std::vector<Node> nodes_;
    QVector<int> rootChildren_;
    QHash<int, int> diffToNode_;
};

void ArchiveComparePage::applyPreferences()
{
    workflowux::refreshPagePreferences(this);
    if (treeView_ && treeView_->viewport()) {
        treeView_->viewport()->update();
    }
}

void ArchiveComparePage::initTreeModel()
{
    treeModel_ = new ArchiveTreeModel(this);
    treeView_->setModel(treeModel_);
}

void ArchiveComparePage::selectTreeDiffIndex(int diffIdx)
{
    if (!treeModel_ || !treeView_) return;
    const QModelIndex idx = treeModel_->indexForDiffIndex(diffIdx);
    if (idx.isValid()) {
        treeView_->setCurrentIndex(idx);
        treeView_->scrollTo(idx, QAbstractItemView::PositionAtCenter);
    }
}

void ArchiveComparePage::expandTreeSafely()
{
    if (!treeModel_ || !treeView_) return;
    constexpr int kMaxAutoExpandNodes = 2000;
    if (treeModel_->totalNodeCount() <= kMaxAutoExpandNodes) {
        treeView_->expandAll();
    } else {
        treeView_->expandToDepth(2);
        if (statusLabel_) {
            statusLabel_->setText(
                text("归档节点较多（共 %1 项），为保持界面流畅已展开前 3 层。").arg(treeModel_->totalNodeCount()));
        }
    }
}

void ArchiveComparePage::rebuildTreeView()
{
    if (!treeModel_) return;
    if (treeEmptyOverlay_) treeEmptyOverlay_->setVisible(differences_.isEmpty());
    const QString needle = quickFilterEdit_->text().trimmed();
    const int filter = filterCombo_->currentIndex();
    treeModel_->rebuild(differences_, filter, needle);
    constexpr int kMaxAutoExpandNodes = 2000;
    if (treeModel_->totalNodeCount() <= kMaxAutoExpandNodes) {
        treeView_->expandAll();
    } else {
        treeView_->expandToDepth(0);
    }
}
