#include "tableresultmodel.h"

#include "apptheme_tokens.h"
#include "pairedresultview.h"
#include "i18n.h"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QPalette>

#include <algorithm>

namespace tableui {

QString rowText(quint64 row)
{
    return row == 0 ? i18n::tr("-") : QString::number(row);
}

QString excelColumnName(int zeroBasedColumn)
{
    if (zeroBasedColumn < 0) return i18n::tr("A");
    int n = zeroBasedColumn;
    QString out;
    do {
        out.prepend(QChar(QLatin1Char('A').unicode() + (n % 26)));
        n = (n / 26) - 1;
    } while (n >= 0);
    return out;
}

QString columnLabel(int column, const QStringList& headers)
{
    const QString letter = excelColumnName(column);
    if (column >= 0 && column < headers.size() && !headers.at(column).trimmed().isEmpty()) {
        QString h = headers.at(column);
        h.replace(QStringLiteral("\r\n"), QStringLiteral(" "));
        h.replace(QLatin1Char('\n'), QLatin1Char(' '));
        h.replace(QLatin1Char('\r'), QLatin1Char(' '));
        return i18n::tr("%1 [%2]").arg(h.trimmed(), letter);
    }
    return i18n::tr("列 %1").arg(letter);
}

QString columnsText(const QVector<int>& columns, const QStringList& headers)
{
    QStringList values;
    for (int column : columns) {
        values.append(columnLabel(column, headers));
    }
    return values.join(i18n::tr(", "));
}

QString changedFieldsText(const tablecompare::TableDifference& difference,
                          const tablecompare::TableTextArena* arena,
                          bool left,
                          const QStringList& headers)
{
    QStringList values;
    const int fieldCount = left ? difference.fieldCountA : difference.fieldCountB;
    const int storedCount = difference.cellCount(!left);
    for (int column : difference.changedColumns) {
        const QString field = column >= fieldCount ? i18n::tr("<缺失>")
            : (column < storedCount && arena ? difference.fieldPreviewText(arena, column, !left)
                                             : QString(QChar(0x2026)));
        values.append(i18n::tr("%1 = %2").arg(columnLabel(column, headers), field));
    }
    return values.join(i18n::tr(" · "));
}

} // namespace tableui

using tableui::changedFieldsText;
using tableui::columnsText;
using tableui::rowText;

TableResultModel::TableResultModel(QVector<tablecompare::TableDifference>* differences,
                                   QVector<tablecompare::TableDifference>* equalRows,
                                   QObject* parent)
    : QAbstractTableModel(parent),
      differences_(differences),
      equalRows_(equalRows),
      filter_(0),
      ignoreMinor_(false),
      sortColumn_(0),
      sortOrder_(Qt::AscendingOrder)
{
}

int TableResultModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : rows_.size();
}

int TableResultModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 11;
}

QVariant TableResultModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0
        || index.row() >= rows_.size() || index.column() < 0
        || index.column() >= 11) {
        return QVariant();
    }
    const Entry entry = rows_.at(index.row());
    const tablecompare::TableDifference& difference = rowAt(entry);
    const bool effectiveEqual = entry.isEqual
        || difference.kind == tablecompare::Equal
        || (ignoreMinor_ && difference.isMinor);
    if (role == Qt::BackgroundRole) {
        if (effectiveEqual) {
            return QVariant();
        }
        const bool dark = apptheme::isAppDarkPalette();
        const bool missingLeft = difference.rowA == 0
            && (index.column() == 1 || index.column() == 3
                || index.column() == 7 || index.column() == 9);
        const bool missingRight = difference.rowB == 0
            && (index.column() == 2 || index.column() == 4
                || index.column() == 8 || index.column() == 10);
        if (missingLeft || missingRight) {
            return apptheme::missingHatchBrush(dark);
        }
        if (difference.isMinor) {
            return apptheme::diffColor(apptheme::DiffColorRole::MinorDiff, dark);
        }
        if (difference.kind == tablecompare::LeftOnly) {
            return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
        }
        if (difference.kind == tablecompare::RightOnly) {
            return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
        }
        if (difference.kind == tablecompare::Modified && (index.column() == 7 || index.column() == 8)) {
            return apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
        }
        if (difference.kind == tablecompare::HeaderDifferent) {
            const apptheme::Tokens tk = apptheme::tokens(dark);
            return apptheme::blendOver(QColor(tk.warning.red(), tk.warning.green(), tk.warning.blue(), dark ? 64 : 40), tk.surface);
        }
        return apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    }
    if (role == Qt::UserRole + 1) {
        return !effectiveEqual;
    }
    if (role == PairedResultView::BadgeRole && index.column() == 0) {
        if (effectiveEqual) {
            return PairedResultView::EqualBadge;
        }
        if (difference.isMinor) return PairedResultView::WarnBadge;
        if (difference.kind == tablecompare::LeftOnly) return PairedResultView::LeftBadge;
        if (difference.kind == tablecompare::RightOnly) return PairedResultView::RightBadge;
        if (difference.kind == tablecompare::HeaderDifferent) return PairedResultView::WarnBadge;
        return PairedResultView::DiffBadge;
    }
    if (role == Qt::FontRole && index.column() >= 1 && index.column() <= 4) {
        return apptheme::monoFont(9);
    }
    if (role == Qt::TextAlignmentRole && index.column() >= 1 && index.column() <= 4) {
        return static_cast<int>(Qt::AlignVCenter | Qt::AlignRight);
    }
    if (role == Qt::FontRole && !entry.isEqual && index.column() >= 6 && index.column() <= 8) {
        QFont font;
        font.setBold(true);
        return font;
    }
    if (role == Qt::ToolTipRole && index.column() >= 6) {
        return value(difference, index.column());
    }
    if (role != Qt::DisplayRole) {
        return QVariant();
    }
    return value(difference, index.column());
}

QVariant TableResultModel::headerData(int section,
                                      Qt::Orientation orientation,
                                      int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QVariant();
    }
    static const char* headers[] = {
        i18n::trNoop("类型"), i18n::trNoop("行"), i18n::trNoop("行"), i18n::trNoop("字节偏移"), i18n::trNoop("字节偏移"),
        i18n::trNoop("键"), i18n::trNoop("变化列"), i18n::trNoop("变化字段"), i18n::trNoop("变化字段"), i18n::trNoop("完整预览"), i18n::trNoop("完整预览")
    };
    return section >= 0 && section < 11 ? i18n::tr(headers[section]) : QVariant();
}

void TableResultModel::sort(int column, Qt::SortOrder order)
{
    if (column < 0 || column >= 11) {
        return;
    }
    if (sorted_ && column == sortColumn_ && order == sortOrder_) {
        return;
    }
    beginResetModel();
    sortColumn_ = column;
    sortOrder_ = order;
    sortRows();
    sorted_ = true;
    endResetModel();
}

void TableResultModel::setFilter(int filter)
{
    if (filter_ == filter) {
        return;
    }
    beginResetModel();
    filter_ = filter;
    rebuildRows();
    endResetModel();
}

void TableResultModel::setIgnoreMinorDifferences(bool ignore)
{
    if (ignoreMinor_ == ignore) {
        return;
    }
    beginResetModel();
    ignoreMinor_ = ignore;
    rebuildRows();
    endResetModel();
}

void TableResultModel::setSearchText(const QString& query)
{
    const QString trimmed = query.trimmed();
    if (searchText_ == trimmed) {
        return;
    }
    beginResetModel();
    searchText_ = trimmed;
    rebuildRows();
    endResetModel();
}

int TableResultModel::totalRowsForMode() const
{
    int total = 0;
    if (filter_ == 0) {
        if (differences_) total += differences_->size();
        if (equalRows_) total += equalRows_->size();
        return total;
    }
    if (filter_ == 1 && differences_) {
        if (!ignoreMinor_) return differences_->size();
        for (const auto& d : *differences_) {
            if (!d.isMinor) ++total;
        }
        return total;
    }
    if (filter_ == 2) {
        if (equalRows_) total += equalRows_->size();
        if (ignoreMinor_ && differences_) {
            for (const auto& d : *differences_) {
                if (d.isMinor) ++total;
            }
        }
    }
    return total;
}

const tablecompare::TableDifference* TableResultModel::differenceAtRow(int row) const
{
    if (row < 0 || row >= rows_.size()) {
        return nullptr;
    }
    return &rowAt(rows_.at(row));
}

void TableResultModel::replaceResults(const QVector<tablecompare::TableDifference>& differences,
                                      const QVector<tablecompare::TableDifference>& equalRows,
                                      const QStringList& headers,
                                      const std::shared_ptr<tablecompare::TableTextArena>& arena)
{
    beginResetModel();
    if (differences_) {
        *differences_ = differences;
    }
    if (equalRows_) {
        *equalRows_ = equalRows;
    }
    arena_ = arena;
    headers_ = headers;
    rebuildRows();
    endResetModel();
}

const tablecompare::TableDifference& TableResultModel::rowAt(const Entry& entry) const
{
    return entry.isEqual ? equalRows_->at(entry.index) : differences_->at(entry.index);
}

bool TableResultModel::matchesSearch(const tablecompare::TableDifference& diff) const
{
    if (searchText_.isEmpty()) {
        return true;
    }
    if (diff.keyText(arena_.get()).contains(searchText_, Qt::CaseInsensitive)
        || tablecompare::differenceKindName(diff.kind).contains(searchText_, Qt::CaseInsensitive)
        || columnsText(diff.changedColumns, headers_).contains(searchText_, Qt::CaseInsensitive)) {
        return true;
    }
    if (arena_) {
        const QByteArray lower = searchText_.toLower().toUtf8();
        if (arena_->rowContains(diff.cellsA, lower, searchText_)) return true;
        if (diff.cellsB.byteOffset != diff.cellsA.byteOffset
            || diff.cellsB.cellStart != diff.cellsA.cellStart
            || diff.cellsB.cellCount != diff.cellsA.cellCount) {
            if (arena_->rowContains(diff.cellsB, lower, searchText_)) return true;
        }
    }
    return false;
}

void TableResultModel::rebuildRows()
{
    rows_.clear();
    if (differences_) {
        for (int i = 0; i < differences_->size(); ++i) {
            const auto& diff = differences_->at(i);
            const bool treatedEqual = ignoreMinor_ && diff.isMinor;
            const bool keep = (filter_ == 0)
                || (filter_ == 1 && !treatedEqual)
                || (filter_ == 2 && treatedEqual);
            if (keep && matchesSearch(diff)) {
                rows_.append({false, i});
            }
        }
    }
    if (equalRows_ && (filter_ == 0 || filter_ == 2)) {
        for (int i = 0; i < equalRows_->size(); ++i) {
            if (matchesSearch(equalRows_->at(i))) {
                rows_.append({true, i});
            }
        }
    }
    sortRows();
    sorted_ = true;
}

QVariant TableResultModel::value(const tablecompare::TableDifference& difference, int column) const
{
    switch (column) {
    case 0:
        if (difference.isMinor) {
            return ignoreMinor_ ? i18n::tr("相同") : i18n::tr("修改（次要）");
        }
        return tablecompare::differenceKindName(difference.kind);
    case 1:
        return rowText(difference.rowA);
    case 2:
        return rowText(difference.rowB);
    case 3:
        return difference.rowA == 0 ? i18n::tr("-") : QString::number(difference.offsetA);
    case 4:
        return difference.rowB == 0 ? i18n::tr("-") : QString::number(difference.offsetB);
    case 5:
        return difference.keyText(arena_.get());
    case 6:
        return difference.kind == tablecompare::Equal
            ? i18n::tr("-") : columnsText(difference.changedColumns, headers_);
    case 7:
        return difference.kind == tablecompare::Equal
            ? i18n::tr("-") : changedFieldsText(difference, arena_.get(), true, headers_);
    case 8:
        return difference.kind == tablecompare::Equal
            ? i18n::tr("-") : changedFieldsText(difference, arena_.get(), false, headers_);
    case 9:
        return difference.previewText(arena_.get(), false);
    case 10:
        return difference.previewText(arena_.get(), true);
    default:
        return QVariant();
    }
}

void TableResultModel::sortRows()
{
    const int column = sortColumn_;
    const Qt::SortOrder order = sortOrder_;
    std::stable_sort(rows_.begin(), rows_.end(),
                     [this, column, order](const Entry& left, const Entry& right) {
        const tablecompare::TableDifference& leftDifference = rowAt(left);
        const tablecompare::TableDifference& rightDifference = rowAt(right);
        int comparison = 0;
        const auto compareUnsigned = [](quint64 leftValue, quint64 rightValue) {
            return leftValue < rightValue ? -1 : leftValue > rightValue ? 1 : 0;
        };
        switch (column) {
        case 0: {
            const int lk = static_cast<int>(leftDifference.kind) * 2 + (leftDifference.isMinor ? 1 : 0);
            const int rk = static_cast<int>(rightDifference.kind) * 2 + (rightDifference.isMinor ? 1 : 0);
            comparison = (lk < rk) ? -1 : (lk > rk ? 1 : 0);
            break;
        }
        case 1:
            comparison = compareUnsigned(leftDifference.rowA, rightDifference.rowA);
            break;
        case 2:
            comparison = compareUnsigned(leftDifference.rowB, rightDifference.rowB);
            break;
        case 3:
            comparison = compareUnsigned(leftDifference.offsetA,
                                         rightDifference.offsetA);
            break;
        case 4:
            comparison = compareUnsigned(leftDifference.offsetB,
                                         rightDifference.offsetB);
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
