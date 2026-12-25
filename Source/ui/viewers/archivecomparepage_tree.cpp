#include "archivecomparepage.h"

#include "apptheme.h"
#include "archivecomparepage_model.h"
#include "emptystateoverlay.h"
#include "formatutils.h"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QComboBox>
#include <QDir>
#include <QHash>
#include <QLineEdit>
#include <QTreeWidget>

using archivecomparepage_detail::crcText;
using archivecomparepage_detail::sizeText;
using archivecomparepage_detail::text;
using archivecomparepage_detail::timeText;

void ArchiveComparePage::rebuildTreeView()
{
    treeView_->clear();
    if (treeEmptyOverlay_) treeEmptyOverlay_->setVisible(differences_.isEmpty());
    const bool dark = apptheme::isAppDarkPalette();
    const QColor diffBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor leftBg = apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
    const QColor rightBg = apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
    const QString needle = quickFilterEdit_->text().trimmed();
    const int filter = filterCombo_->currentIndex();
    QHash<QString, QTreeWidgetItem*> folderNodes;
    QHash<QString, bool> folderHasDiff;
    QHash<QString, bool> folderExplicitStatus;
    QHash<QString, quint64> folderLeftBytes;
    QHash<QString, quint64> folderRightBytes;
    QHash<QString, int> folderItemCount;
    for (int i = 0; i < differences_.size(); ++i) {
        const archivecompare::ArchiveDifference& diff = differences_.at(i);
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
        QTreeWidgetItem* parentItem = nullptr;
        QString accPath;
        for (int p = 0; p + 1 < parts.size(); ++p) {
            accPath = accPath.isEmpty() ? parts.at(p) : (accPath + QLatin1Char('/') + parts.at(p));
            QTreeWidgetItem* dirNode = folderNodes.value(accPath, nullptr);
            if (!dirNode) {
                dirNode = parentItem ? new QTreeWidgetItem(parentItem)
                                     : new QTreeWidgetItem(treeView_);
                dirNode->setText(0, parts.at(p) + QLatin1Char('/'));
                dirNode->setData(0, Qt::UserRole, accPath);
                dirNode->setData(0, Qt::UserRole + 1, true);
                dirNode->setData(0, Qt::UserRole + 2, -1);
                dirNode->setExpanded(true);
                folderNodes.insert(accPath, dirNode);
            }
            if (diff.status != archivecompare::Equal) {
                folderHasDiff[accPath] = true;
            }
            if (!entry.directory) {
                if (diff.hasLeft) folderLeftBytes[accPath] += diff.left.uncompressedSize;
                if (diff.hasRight) folderRightBytes[accPath] += diff.right.uncompressedSize;
                folderItemCount[accPath] += 1;
            }
            parentItem = dirNode;
        }
        if (entry.directory) {
            const QString dirName = parts.isEmpty() ? normPath : parts.last();
            const QString dirKey = accPath.isEmpty() ? dirName
                : (accPath + QLatin1Char('/') + dirName);
            QTreeWidgetItem* dirNode = folderNodes.value(dirKey, nullptr);
            if (!dirNode) {
                dirNode = parentItem ? new QTreeWidgetItem(parentItem)
                                     : new QTreeWidgetItem(treeView_);
                dirNode->setText(0, dirName + QLatin1Char('/'));
                dirNode->setData(0, Qt::UserRole, entry.path);
                dirNode->setData(0, Qt::UserRole + 1, true);
                dirNode->setData(0, Qt::UserRole + 2, i);
                dirNode->setExpanded(true);
                folderNodes.insert(dirKey, dirNode);
            } else {
                dirNode->setData(0, Qt::UserRole, entry.path);
                dirNode->setData(0, Qt::UserRole + 2, i);
            }
            folderExplicitStatus[dirKey] = true;
            dirNode->setText(1, archivecompare::statusName(diff.status));
            if (diff.status != archivecompare::Equal) {
                folderHasDiff[dirKey] = true;
            }
            dirNode->setText(5, timeText(diff.hasLeft, diff.left));
            dirNode->setText(6, timeText(diff.hasRight, diff.right));
            if (diff.status != archivecompare::Equal) {
                const QColor bg = diff.status == archivecompare::LeftOnly ? leftBg
                    : diff.status == archivecompare::RightOnly ? rightBg : diffBg;
                for (int c = 0; c < 8; ++c) dirNode->setBackground(c, QBrush(bg));
            }
            continue;
        }
        const QString leafName = parts.isEmpty() ? normPath : parts.last();
        const bool encrypted = (diff.hasLeft && archivecompare::isEntryEncrypted(diff.left))
            || (diff.hasRight && archivecompare::isEntryEncrypted(diff.right));
        QTreeWidgetItem* leaf = parentItem ? new QTreeWidgetItem(parentItem)
                                           : new QTreeWidgetItem(treeView_);
        leaf->setText(0, encrypted ? (leafName + text(" [已加密]")) : leafName);
        leaf->setData(0, Qt::UserRole, entry.path);
        leaf->setData(0, Qt::UserRole + 1, entry.directory);
        leaf->setData(0, Qt::UserRole + 2, i);
        leaf->setText(1, archivecompare::statusName(diff.status));
        leaf->setText(2, sizeText(diff.hasLeft, diff.left.uncompressedSize));
        leaf->setText(3, sizeText(diff.hasRight, diff.right.uncompressedSize));
        leaf->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        leaf->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
        if (diff.hasLeft) leaf->setToolTip(2, text("%1 字节").arg(diff.left.uncompressedSize));
        if (diff.hasRight) leaf->setToolTip(3, text("%1 字节").arg(diff.right.uncompressedSize));
        const QString compText = (diff.hasLeft && diff.hasRight
                                  && diff.left.compressedSize == diff.right.compressedSize)
            ? formatutils::formatBytes(diff.left.compressedSize, formatutils::ByteUnitStyle::Short, -1)
            : (sizeText(diff.hasLeft, diff.left.compressedSize) + QStringLiteral(" / ")
               + sizeText(diff.hasRight, diff.right.compressedSize));
        leaf->setText(4, compText);
        leaf->setTextAlignment(4, Qt::AlignLeft | Qt::AlignVCenter);
        leaf->setText(5, timeText(diff.hasLeft, diff.left));
        leaf->setText(6, timeText(diff.hasRight, diff.right));
        const QString leftM = diff.hasLeft ? archivecompare::compressionMethodName(diff.left.compressionMethod) : text("-");
        const QString rightM = diff.hasRight ? archivecompare::compressionMethodName(diff.right.compressionMethod) : text("-");
        leaf->setText(7, leftM == rightM ? leftM : (leftM + QStringLiteral(" / ") + rightM));
        leaf->setToolTip(0, text("%1\n左侧 CRC: %2 | 右侧 CRC: %3")
                             .arg(entry.path,
                                  crcText(diff.hasLeft, diff.left.crc32),
                                  crcText(diff.hasRight, diff.right.crc32)));
        if (diff.status != archivecompare::Equal) {
            const QColor rowBg = diff.status == archivecompare::LeftOnly ? leftBg
                : diff.status == archivecompare::RightOnly ? rightBg : diffBg;
            for (int c = 0; c < 8; ++c) {
                leaf->setBackground(c, QBrush(rowBg));
            }
        }
    }
    for (auto it = folderNodes.constBegin(); it != folderNodes.constEnd(); ++it) {
        const QString& key = it.key();
        QTreeWidgetItem* node = it.value();
        const quint64 lb = folderLeftBytes.value(key, 0);
        const quint64 rb = folderRightBytes.value(key, 0);
        if (lb > 0) {
            node->setText(2, formatutils::formatBytes(lb, formatutils::ByteUnitStyle::Short, -1));
            node->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        }
        if (rb > 0) {
            node->setText(3, formatutils::formatBytes(rb, formatutils::ByteUnitStyle::Short, -1));
            node->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
        }
        if (folderHasDiff.value(key, false)) {
            node->setText(1, text("含差异"));
        } else if (!folderExplicitStatus.value(key, false) || node->text(1).isEmpty()) {
            node->setText(1, text("相同"));
        }
        const int cnt = folderItemCount.value(key, 0);
        if (cnt > 0) {
            node->setToolTip(0, text("%1（共 %2 项，左侧 %3 / 右侧 %4）")
                                    .arg(key).arg(cnt).arg(
                                        formatutils::formatBytes(lb, formatutils::ByteUnitStyle::Short, -1),
                                        formatutils::formatBytes(rb, formatutils::ByteUnitStyle::Short, -1)));
        }
    }
}
