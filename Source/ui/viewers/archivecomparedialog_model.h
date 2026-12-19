#ifndef BFC_ARCHIVECOMPAREDIALOG_MODEL_H
#define BFC_ARCHIVECOMPAREDIALOG_MODEL_H

#include "apptheme.h"
#include "archivecomparer.h"
#include "pairedresultview.h"

#include <QAbstractTableModel>
#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QDateTime>
#include <QPalette>
#include <QTimeZone>
#include <QVector>
#include <algorithm>

namespace archivecomparedialog_detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

inline QString formatBytes(quint64 bytes)
{
    if (bytes < 1024ull) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    if (bytes < 1024ull * 1024ull) {
        return QStringLiteral("%1 KB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1);
    }
    if (bytes < 1024ull * 1024ull * 1024ull) {
        return QStringLiteral("%1 MB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 2);
    }
    return QStringLiteral("%1 GB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

inline QString sizeText(bool available, quint64 size)
{
    return available ? formatBytes(size) : text("-");
}

inline qint64 effectiveModifiedMs(const archivecompare::ArchiveEntry& entry)
{
    return entry.modifiedMs >= 0
        ? entry.modifiedMs
        : archivecompare::dosTimestampToMs(entry.dosTimestamp);
}

inline QString timeText(bool available, const archivecompare::ArchiveEntry& entry)
{
    if (!available) return text("-");
    const qint64 ms = effectiveModifiedMs(entry);
    if (ms < 0) return text("-");
    return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::systemTimeZone())
        .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

inline QString methodText(bool available, quint16 method)
{
    return available ? archivecompare::compressionMethodName(method) : text("-");
}

inline QString crcText(bool available, quint32 crc32)
{
    return available
        ? text("0x") + QString::number(crc32, 16).rightJustified(8, QLatin1Char('0')).toUpper()
        : text("-");
}

} // namespace archivecomparedialog_detail

class ArchiveResultModel : public QAbstractTableModel {
public:
    ArchiveResultModel(const QVector<archivecompare::ArchiveDifference>* differences,
                       QObject* parent)
        : QAbstractTableModel(parent),
          differences_(differences),
          filter_(0),
          sortColumn_(0),
          sortOrder_(Qt::AscendingOrder)
    {
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : rows_.size();
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 12;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size()
            || index.column() < 0 || index.column() >= 12) {
            return QVariant();
        }
        const archivecompare::ArchiveDifference& difference =
            differences_->at(rows_.at(index.row()));
        if (role == Qt::TextAlignmentRole) {
            if (index.column() == 2 || index.column() == 3
                || index.column() == 4 || index.column() == 5) {
                return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
            }
            return QVariant();
        }
        if (role == Qt::ToolTipRole) {
            if (index.column() == 2 && difference.hasLeft) {
                return archivecomparedialog_detail::text("%1 字节").arg(difference.left.uncompressedSize);
            }
            if (index.column() == 3 && difference.hasRight) {
                return archivecomparedialog_detail::text("%1 字节").arg(difference.right.uncompressedSize);
            }
            if (index.column() == 4 && difference.hasLeft) {
                return archivecomparedialog_detail::text("压缩后 %1 字节").arg(difference.left.compressedSize);
            }
            if (index.column() == 5 && difference.hasRight) {
                return archivecomparedialog_detail::text("压缩后 %1 字节").arg(difference.right.compressedSize);
            }
            return QVariant();
        }
        if (role == PairedResultView::OverviewColorRole) {
            if (difference.status == archivecompare::Equal) return QVariant();
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            if (difference.status == archivecompare::LeftOnly) {
                return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark).darker(dark ? 65 : 135);
            }
            if (difference.status == archivecompare::RightOnly) {
                return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark).darker(dark ? 65 : 135);
            }
            return apptheme::diffColor(apptheme::DiffColorRole::Different, dark).darker(dark ? 65 : 135);
        }
        if (role == Qt::BackgroundRole) {
            if (difference.status == archivecompare::Equal) {
                return QVariant();
            }
            const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
            const bool missingLeft = !difference.hasLeft
                && (index.column() == 2 || index.column() == 4 || index.column() == 6
                    || index.column() == 8 || index.column() == 10);
            const bool missingRight = !difference.hasRight
                && (index.column() == 3 || index.column() == 5 || index.column() == 7
                    || index.column() == 9 || index.column() == 11);
            if (missingLeft || missingRight) {
                return QBrush(dark ? QColor(45, 52, 64) : QColor(226, 232, 240), Qt::BDiagPattern);
            }
            if (difference.status == archivecompare::LeftOnly) {
                return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
            }
            if (difference.status == archivecompare::RightOnly) {
                return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
            }
            return apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
        }
        if (role == Qt::UserRole) {
            return rows_.at(index.row());
        }
        if (role == Qt::UserRole + 1) {
            return difference.status != archivecompare::Equal;
        }
        if (role != Qt::DisplayRole) {
            return QVariant();
        }
        return value(difference, index.column());
    }

    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return QVariant();
        }
        static const char* headers[] = {
            "状态", "内部路径", "大小", "大小",
            "压缩后", "压缩后", "修改时间", "修改时间",
            "CRC32", "CRC32", "方法", "方法"
        };
        return section >= 0 && section < 12 ? archivecomparedialog_detail::text(headers[section]) : QVariant();
    }

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override
    {
        if (column < 0 || column >= 12) {
            return;
        }
        beginResetModel();
        sortColumn_ = column;
        sortOrder_ = order;
        sortRows();
        endResetModel();
    }

    void setFilter(int filter)
    {
        beginResetModel();
        filter_ = filter;
        rebuildRows();
        endResetModel();
    }

    void setSearchText(const QString& searchText)
    {
        const QString trimmed = searchText.trimmed();
        if (searchText_ == trimmed) {
            return;
        }
        beginResetModel();
        searchText_ = trimmed;
        rebuildRows();
        endResetModel();
    }

    void clearAndReset(QVector<archivecompare::ArchiveDifference>* target)
    {
        beginResetModel();
        if (target) target->clear();
        rebuildRows();
        endResetModel();
    }

    void refresh()
    {
        beginResetModel();
        rebuildRows();
        endResetModel();
    }

private:
    QVariant value(const archivecompare::ArchiveDifference& difference,
                   int column) const
    {
        const archivecompare::ArchiveEntry& display = difference.hasLeft
            ? difference.left
            : difference.right;
        switch (column) {
        case 0:
            return archivecompare::statusName(difference.status);
        case 1: {
            const bool encrypted = (difference.hasLeft && archivecompare::isEntryEncrypted(difference.left))
                || (difference.hasRight && archivecompare::isEntryEncrypted(difference.right));
            return encrypted ? (display.path + archivecomparedialog_detail::text(" [已加密]")) : display.path;
        }
        case 2:
            return archivecomparedialog_detail::sizeText(difference.hasLeft, difference.left.uncompressedSize);
        case 3:
            return archivecomparedialog_detail::sizeText(difference.hasRight, difference.right.uncompressedSize);
        case 4:
            return archivecomparedialog_detail::sizeText(difference.hasLeft, difference.left.compressedSize);
        case 5:
            return archivecomparedialog_detail::sizeText(difference.hasRight, difference.right.compressedSize);
        case 6:
            return archivecomparedialog_detail::timeText(difference.hasLeft, difference.left);
        case 7:
            return archivecomparedialog_detail::timeText(difference.hasRight, difference.right);
        case 8:
            return archivecomparedialog_detail::crcText(difference.hasLeft, difference.left.crc32);
        case 9:
            return archivecomparedialog_detail::crcText(difference.hasRight, difference.right.crc32);
        case 10:
            return archivecomparedialog_detail::methodText(difference.hasLeft, difference.left.compressionMethod);
        case 11:
            return archivecomparedialog_detail::methodText(difference.hasRight, difference.right.compressionMethod);
        default:
            return QVariant();
        }
    }

    bool matchesFilter(const archivecompare::ArchiveDifference& difference) const
    {
        bool statusMatch = true;
        switch (filter_) {
        case 1:
            statusMatch = difference.status != archivecompare::Equal;
            break;
        case 2:
            statusMatch = difference.status == archivecompare::Equal;
            break;
        case 3:
            statusMatch = difference.status == archivecompare::LeftOnly;
            break;
        case 4:
            statusMatch = difference.status == archivecompare::RightOnly;
            break;
        default:
            statusMatch = true;
            break;
        }
        if (!statusMatch) {
            return false;
        }
        if (!searchText_.isEmpty()) {
            const archivecompare::ArchiveEntry& display = difference.hasLeft
                ? difference.left : difference.right;
            if (!display.path.contains(searchText_, Qt::CaseInsensitive)) {
                return false;
            }
        }
        return true;
    }

    void rebuildRows()
    {
        rows_.clear();
        rows_.reserve(differences_->size());
        for (int i = 0; i < differences_->size(); ++i) {
            if (matchesFilter(differences_->at(i))) {
                rows_.append(i);
            }
        }
        sortRows();
    }

    void sortRows()
    {
        const int column = sortColumn_;
        const Qt::SortOrder order = sortOrder_;
        const QVector<archivecompare::ArchiveDifference>* differences = differences_;
        std::stable_sort(rows_.begin(), rows_.end(),
                         [this, differences, column, order](int left, int right) {
            const archivecompare::ArchiveDifference& leftDifference =
                differences->at(left);
            const archivecompare::ArchiveDifference& rightDifference =
                differences->at(right);
            int comparison = 0;
            const auto compareUnsigned = [](quint64 leftValue, quint64 rightValue) {
                return leftValue < rightValue ? -1 : leftValue > rightValue ? 1 : 0;
            };
            const auto compareAvailable = [&compareUnsigned](bool leftAvailable,
                                                              quint64 leftValue,
                                                              bool rightAvailable,
                                                              quint64 rightValue) {
                if (leftAvailable != rightAvailable) {
                    return leftAvailable ? 1 : -1;
                }
                return leftAvailable ? compareUnsigned(leftValue, rightValue) : 0;
            };
            switch (column) {
            case 2:
                comparison = compareAvailable(leftDifference.hasLeft,
                    leftDifference.left.uncompressedSize,
                    rightDifference.hasLeft, rightDifference.left.uncompressedSize);
                break;
            case 3:
                comparison = compareAvailable(leftDifference.hasRight,
                    leftDifference.right.uncompressedSize,
                    rightDifference.hasRight, rightDifference.right.uncompressedSize);
                break;
            case 4:
                comparison = compareAvailable(leftDifference.hasLeft,
                    leftDifference.left.compressedSize,
                    rightDifference.hasLeft, rightDifference.left.compressedSize);
                break;
            case 5:
                comparison = compareAvailable(leftDifference.hasRight,
                    leftDifference.right.compressedSize,
                    rightDifference.hasRight, rightDifference.right.compressedSize);
                break;
            case 6: {
                const qint64 lm = leftDifference.hasLeft ? archivecomparedialog_detail::effectiveModifiedMs(leftDifference.left) : -1;
                const qint64 rm = rightDifference.hasLeft ? archivecomparedialog_detail::effectiveModifiedMs(rightDifference.left) : -1;
                comparison = lm < rm ? -1 : lm > rm ? 1 : 0;
                break;
            }
            case 7: {
                const qint64 lm = leftDifference.hasRight ? archivecomparedialog_detail::effectiveModifiedMs(leftDifference.right) : -1;
                const qint64 rm = rightDifference.hasRight ? archivecomparedialog_detail::effectiveModifiedMs(rightDifference.right) : -1;
                comparison = lm < rm ? -1 : lm > rm ? 1 : 0;
                break;
            }
            case 8:
                comparison = compareAvailable(leftDifference.hasLeft,
                    leftDifference.left.crc32,
                    rightDifference.hasLeft, rightDifference.left.crc32);
                break;
            case 9:
                comparison = compareAvailable(leftDifference.hasRight,
                    leftDifference.right.crc32,
                    rightDifference.hasRight, rightDifference.right.crc32);
                break;
            case 10:
                comparison = compareAvailable(leftDifference.hasLeft,
                    leftDifference.left.compressionMethod,
                    rightDifference.hasLeft, rightDifference.left.compressionMethod);
                break;
            case 11:
                comparison = compareAvailable(leftDifference.hasRight,
                    leftDifference.right.compressionMethod,
                    rightDifference.hasRight, rightDifference.right.compressionMethod);
                break;
            default:
                comparison = QString::localeAwareCompare(
                    value(leftDifference, column).toString(),
                    value(rightDifference, column).toString());
                break;
            }
            return order == Qt::AscendingOrder ? comparison < 0 : comparison > 0;
        });
    }

    const QVector<archivecompare::ArchiveDifference>* differences_;
    QVector<int> rows_;
    int filter_;
    QString searchText_;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
};

#endif // BFC_ARCHIVECOMPAREDIALOG_MODEL_H
