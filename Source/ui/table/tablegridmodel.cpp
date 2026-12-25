#include "tablegridmodel.h"
#include "tableresultmodel.h"

#include "apptheme.h"
#include "sqlite_table_adapter.h"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QPalette>
#include <QStringView>

#include <algorithm>

using tableui::columnsText;
using tableui::rowText;
using tableui::text;

static bool isAsciiDigit(QChar c)
{
    const ushort u = c.unicode();
    return u >= '0' && u <= '9';
}

static bool alignedNumeric(QStringView raw)
{
    const QStringView s = raw.trimmed();
    const qsizetype n = s.size();
    if (n == 0 || n > 48) {
        return false;
    }

    // 1. Numeric / currency / percentage: [¥￥$€£]?[-+]?(digits | 1-3(,\d{3})*)(.\d+)?%?
    {
        qsizetype i = 0;
        const QChar c0 = s.at(0);
        if (c0 == QLatin1Char('$') || c0 == QChar(0x00A5) || c0 == QChar(0xFFE5)
            || c0 == QChar(0x20AC) || c0 == QChar(0x00A3)) {
            ++i;
        }
        if (i < n && (s.at(i) == QLatin1Char('+') || s.at(i) == QLatin1Char('-'))) {
            ++i;
        }
        qsizetype intDigits = 0;
        bool hasComma = false;
        bool commaValid = true;
        qsizetype groupDigits = 0;
        bool firstGroup = true;
        while (i < n) {
            const QChar ch = s.at(i);
            if (isAsciiDigit(ch)) {
                ++intDigits;
                ++groupDigits;
                ++i;
            } else if (ch == QLatin1Char(',')) {
                if (firstGroup) {
                    if (groupDigits < 1 || groupDigits > 3) { commaValid = false; break; }
                    firstGroup = false;
                } else if (groupDigits != 3) {
                    commaValid = false;
                    break;
                }
                hasComma = true;
                groupDigits = 0;
                ++i;
            } else {
                break;
            }
        }
        if (hasComma && groupDigits != 3) commaValid = false;
        if (commaValid && intDigits > 0) {
            bool ok = true;
            if (i < n && s.at(i) == QLatin1Char('.')) {
                ++i;
                qsizetype fracDigits = 0;
                while (i < n && isAsciiDigit(s.at(i))) { ++fracDigits; ++i; }
                if (fracDigits == 0) ok = false;
            }
            if (ok && i < n && s.at(i) == QLatin1Char('%')) {
                ++i;
            }
            if (ok && i == n) {
                return true;
            }
        }
    }

    // 2. Date / datetime: d{1,4}[-/.年]d{1,2}[-/.月]d{1,2}日?([ T]d{1,2}:d{2}(:d{2})?)?
    qsizetype i = 0;
    const auto readDigits = [&](qsizetype minLen, qsizetype maxLen) -> bool {
        qsizetype count = 0;
        while (i < n && isAsciiDigit(s.at(i)) && count < maxLen) { ++count; ++i; }
        return count >= minLen && (i >= n || !isAsciiDigit(s.at(i)));
    };
    const auto isDateSep1 = [](QChar c) {
        return c == QLatin1Char('-') || c == QLatin1Char('/') || c == QLatin1Char('.') || c == QChar(0x5E74);
    };
    const auto isDateSep2 = [](QChar c) {
        return c == QLatin1Char('-') || c == QLatin1Char('/') || c == QLatin1Char('.') || c == QChar(0x6708);
    };
    if (!readDigits(1, 4) || i >= n || !isDateSep1(s.at(i++))) return false;
    if (!readDigits(1, 2) || i >= n || !isDateSep2(s.at(i++))) return false;
    if (!readDigits(1, 2)) return false;
    if (i < n && s.at(i) == QChar(0x65E5)) ++i;
    if (i == n) return true;
    if (s.at(i) != QLatin1Char(' ') && s.at(i) != QLatin1Char('T')) return false;
    ++i;
    if (!readDigits(1, 2) || i >= n || s.at(i++) != QLatin1Char(':')) return false;
    if (!readDigits(2, 2)) return false;
    if (i == n) return true;
    if (s.at(i++) != QLatin1Char(':')) return false;
    return readDigits(2, 2) && i == n;
}

const tablecompare::TableDifference* TableGridDataset::rowAt(int visualRow) const
{
    if (visualRow < 0 || visualRow >= rows.size()) {
        return nullptr;
    }
    const RowRef ref = rows.at(visualRow);
    const auto& list = ref.isEqual ? equalRows : differences;
    return (ref.index >= 0 && ref.index < list.size()) ? &list.at(ref.index) : nullptr;
}

bool TableGridDataset::isEffectiveEqual(const tablecompare::TableDifference& diff) const
{
    return diff.kind == tablecompare::Equal || (ignoreMinorDifferences && diff.isMinor);
}

int TableGridDataset::physicalColumn(int logicalCol, bool rightSide) const
{
    if (logicalCol < 0) return -1;
    if (!rightSide || rightColumnOrder.isEmpty()) {
        return logicalCol;
    }
    return logicalCol < rightColumnOrder.size()
        ? rightColumnOrder.at(logicalCol)
        : -1;
}

QString TableGridDataset::headerFor(int logicalCol, bool rightSide) const
{
    const auto cleanHeader = [](QString h) {
        h.replace(QStringLiteral("\r\n"), QStringLiteral(" "));
        h.replace(QLatin1Char('\n'), QLatin1Char(' '));
        h.replace(QLatin1Char('\r'), QLatin1Char(' '));
        return h.trimmed();
    };
    const QString colLetter = tableui::excelColumnName(logicalCol);
    QString base;
    if (!rightSide) {
        const QString h = logicalCol < headerA.size() ? cleanHeader(headerA.at(logicalCol)) : QString();
        base = !h.isEmpty() ? h : colLetter;
    } else {
        const int phys = physicalColumn(logicalCol, true);
        const QString hb = (phys >= 0 && phys < headerB.size()) ? cleanHeader(headerB.at(phys)) : QString();
        const QString ha = logicalCol < headerA.size() ? cleanHeader(headerA.at(logicalCol)) : QString();
        if (!hb.isEmpty()) {
            base = hb;
            if (!ha.isEmpty() && ha != base) {
                base += text(" ← %1").arg(ha);
            }
        } else if (!ha.isEmpty()) {
            base = ha;
        } else {
            base = colLetter;
        }
    }
    if (ignoredColumns.contains(logicalCol)) {
        base += text(" [忽略]");
    } else if (unimportantColumns.contains(logicalCol)) {
        base += text(" [次要]");
    }
    return base;
}

QString TableGridDataset::cellValue(const tablecompare::TableDifference& diff,
                                    int logicalCol,
                                    bool rightSide) const
{
    const quint64 sideRow = rightSide ? diff.rowB : diff.rowA;
    if (sideRow == 0 || logicalCol < 0) {
        return QString();
    }
    const QStringList& gridCells = rightSide ? diff.gridCellsB : diff.gridCellsA;
    if (logicalCol < gridCells.size()) {
        return gridCells.at(logicalCol);
    }
    const int pos = diff.fieldPreviewColumns.indexOf(logicalCol);
    const QStringList& previews = rightSide ? diff.fieldPreviewsB : diff.fieldPreviewsA;
    if (pos >= 0 && pos < previews.size()) {
        return previews.at(pos);
    }
    const int fieldCount = rightSide ? diff.fieldCountB : diff.fieldCountA;
    return logicalCol < fieldCount ? QString(QChar(0x2026)) : QString();
}

bool TableGridDataset::isCellTruncated(const tablecompare::TableDifference& diff,
                                       int logicalCol,
                                       bool rightSide) const
{
    const QStringList& gridCells = rightSide ? diff.gridCellsB : diff.gridCellsA;
    const int fieldCount = rightSide ? diff.fieldCountB : diff.fieldCountA;
    if (logicalCol >= gridCells.size() && logicalCol < fieldCount) {
        return true;
    }
    const QString val = cellValue(diff, logicalCol, rightSide);
    return val.size() >= tablecompare::kMaxGridCellChars && val.endsWith(QChar(0x2026));
}

bool TableGridDataset::isSideCellEditable(const tablecompare::TableDifference& diff,
                                          int logicalCol,
                                          bool rightSide) const
{
    if (busy || logicalCol < 0) return false;
    const bool sideEnabled = rightSide ? rightEditable : leftEditable;
    if (!sideEnabled) return false;
    const quint64 sideRow = rightSide ? diff.rowB : diff.rowA;
    if (sideRow == 0) return false;
    return physicalColumn(logicalCol, rightSide) >= 0;
}

int TableGridDataset::totalRowsForMode() const
{
    int total = 0;
    if (filter == 0) {
        return differences.size() + equalRows.size();
    }
    if (filter == 1) {
        if (!ignoreMinorDifferences) return differences.size();
        for (const auto& d : differences) {
            if (!d.isMinor) ++total;
        }
        return total;
    }
    if (filter == 2) {
        total = equalRows.size();
        if (ignoreMinorDifferences) {
            for (const auto& d : differences) {
                if (d.isMinor) ++total;
            }
        }
    }
    return total;
}

void TableGridDataset::rebuildRows()
{
    rows.clear();
    const auto matches = [this](const tablecompare::TableDifference& diff) {
        if (searchText.isEmpty()) return true;
        if (diff.key.contains(searchText, Qt::CaseInsensitive)
            || diff.previewA.contains(searchText, Qt::CaseInsensitive)
            || diff.previewB.contains(searchText, Qt::CaseInsensitive)
            || tablecompare::differenceKindName(diff.kind).contains(searchText, Qt::CaseInsensitive)
            || columnsText(diff.changedColumns, headerA).contains(searchText, Qt::CaseInsensitive)) {
            return true;
        }
        for (const QString& cell : diff.gridCellsA) {
            if (cell.contains(searchText, Qt::CaseInsensitive)) return true;
        }
        for (const QString& cell : diff.gridCellsB) {
            if (cell.contains(searchText, Qt::CaseInsensitive)) return true;
        }
        return false;
    };

    for (int i = 0; i < differences.size(); ++i) {
        const auto& diff = differences.at(i);
        const bool treatedEqual = ignoreMinorDifferences && diff.isMinor;
        const bool keep = (filter == 0)
            || (filter == 1 && !treatedEqual)
            || (filter == 2 && treatedEqual);
        if (keep && matches(diff)) {
            rows.append({false, i});
        }
    }
    if (filter == 0 || filter == 2) {
        for (int i = 0; i < equalRows.size(); ++i) {
            if (matches(equalRows.at(i))) {
                rows.append({true, i});
            }
        }
    }
    // Keep natural visual order by row number when showing all rows
    std::stable_sort(rows.begin(), rows.end(), [this](const RowRef& a, const RowRef& b) {
        const auto& da = a.isEqual ? equalRows.at(a.index) : differences.at(a.index);
        const auto& db = b.isEqual ? equalRows.at(b.index) : differences.at(b.index);
        const quint64 ka = da.rowA > 0 ? da.rowA : da.rowB;
        const quint64 kb = db.rowA > 0 ? db.rowA : db.rowB;
        if (ka != kb) return ka < kb;
        return da.rowB < db.rowB;
    });
}

TableGridModel::TableGridModel(std::shared_ptr<TableGridDataset> dataset,
                               bool rightSide,
                               QObject* parent)
    : QAbstractTableModel(parent),
      dataset_(std::move(dataset)),
      rightSide_(rightSide)
{
}

int TableGridModel::rowCount(const QModelIndex& parent) const
{
    return (parent.isValid() || !dataset_) ? 0 : dataset_->rows.size();
}

int TableGridModel::columnCount(const QModelIndex& parent) const
{
    if (parent.isValid() || !dataset_) return 0;
    return 1 + dataset_->dataColumnCount;
}

Qt::ItemFlags TableGridModel::flags(const QModelIndex& index) const
{
    if (!index.isValid() || !dataset_) return Qt::NoItemFlags;
    Qt::ItemFlags base = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    if (index.column() >= 1) {
        const tablecompare::TableDifference* diff = dataset_->rowAt(index.row());
        if (diff && dataset_->isSideCellEditable(*diff, index.column() - 1, rightSide_)) {
            base |= Qt::ItemIsEditable;
        }
    }
    return base;
}

QVariant TableGridModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || !dataset_) return QVariant();
    const tablecompare::TableDifference* diff = dataset_->rowAt(index.row());
    if (!diff) return QVariant();
    const int col = index.column();
    const int dataCol = col - 1;
    const quint64 sideRow = rightSide_ ? diff->rowB : diff->rowA;
    const bool isMissingSide = (sideRow == 0);
    const bool isEqual = dataset_->isEffectiveEqual(*diff);
    const bool isIgnored = (dataCol >= 0 && dataset_->ignoredColumns.contains(dataCol));
    const bool isUnimportantCol = (dataCol >= 0 && !isIgnored
        && dataset_->unimportantColumns.contains(dataCol));
    const bool isChangedCell = (dataCol >= 0 && diff->kind != tablecompare::Equal
        && diff->changedColumns.contains(dataCol));
    const bool isMinorCell = !dataset_->ignoreMinorDifferences && diff->kind == tablecompare::Modified
        && ((col == 0 && diff->isMinor)
            || (dataCol >= 0 && isChangedCell && (isUnimportantCol || diff->isMinor)));
    const bool isImportantChangedCell = isChangedCell && !isUnimportantCol && !diff->isMinor;

    if (role == Qt::UserRole + 1) {
        return !isEqual;
    }
    if (role == MinorDiffRole) {
        return isMinorCell;
    }
    if (role == UnimportantColumnRole) {
        return isUnimportantCol;
    }
    if (role == Qt::BackgroundRole) {
        const bool dark = apptheme::isAppDarkPalette();
        if (isMissingSide) {
            return apptheme::missingHatchBrush(dark);
        }
        const apptheme::Tokens tk = apptheme::tokens(dark);
        if (isIgnored) {
            return tk.sunken;
        }
        if (col == 0) {
            if (isEqual) {
                return QVariant();
            }
            if (diff->isMinor) {
                return apptheme::diffColor(apptheme::DiffColorRole::MinorDiff, dark);
            }
            if (diff->kind == tablecompare::HeaderDifferent) {
                return apptheme::blendOver(QColor(tk.warning.red(), tk.warning.green(), tk.warning.blue(), dark ? 64 : 40), tk.surface);
            }
            return apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
        }
        if (isEqual) {
            return QVariant();
        }
        if (diff->kind == tablecompare::LeftOnly || diff->kind == tablecompare::RightOnly) {
            return apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
        }
        if (diff->kind == tablecompare::HeaderDifferent) {
            return isChangedCell
                ? apptheme::blendOver(QColor(tk.warning.red(), tk.warning.green(), tk.warning.blue(), dark ? 84 : 56), tk.surface)
                : QVariant();
        }
        if (isChangedCell) {
            if (isUnimportantCol || diff->isMinor) {
                return dataset_->ignoreMinorDifferences
                    ? QVariant()
                    : apptheme::diffColor(apptheme::DiffColorRole::MinorDiff, dark);
            }
            return apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
        }
        return QVariant();
    }
    if (role == Qt::ForegroundRole) {
        const bool dark = apptheme::isAppDarkPalette();
        const apptheme::Tokens tk = apptheme::tokens(dark);
        if (isIgnored) {
            return tk.textMuted;
        }
        if (dataCol >= 0 && !isMissingSide && dataset_->highlightNullToken
            && dataset_->cellValue(*diff, dataCol, rightSide_) == sqlitecompare::nullDisplayToken()) {
            return tk.textSecondary;
        }
        return QVariant();
    }
    if (role == Qt::FontRole) {
        if (col == 0) {
            return apptheme::monoFont(9);
        }
        const bool isNullCell = dataCol >= 0 && !isMissingSide && dataset_->highlightNullToken
            && dataset_->cellValue(*diff, dataCol, rightSide_) == sqlitecompare::nullDisplayToken();
        if (isImportantChangedCell || isNullCell) {
            QFont font;
            if (isImportantChangedCell) font.setBold(true);
            if (isNullCell) font.setItalic(true);
            return font;
        }
        return QVariant();
    }
    if (role == Qt::TextAlignmentRole) {
        if (col == 0) return static_cast<int>(Qt::AlignVCenter | Qt::AlignRight);
        if (alignedNumeric(dataset_->cellValue(*diff, dataCol, rightSide_))) {
            return static_cast<int>(Qt::AlignVCenter | Qt::AlignRight);
        }
        return static_cast<int>(Qt::AlignVCenter | Qt::AlignLeft);
    }
    if (role == Qt::DisplayRole || role == Qt::EditRole) {
        if (col == 0) {
            return rowText(sideRow);
        }
        return dataset_->cellValue(*diff, dataCol, rightSide_);
    }
    if (role == Qt::ToolTipRole) {
        if (col == 0) {
            const QString kindName = diff->isMinor
                ? text("修改（次要）")
                : tablecompare::differenceKindName(diff->kind);
            return text("%1 · 左侧行 %2 / 右侧行 %3")
                .arg(kindName,
                     rowText(diff->rowA),
                     rowText(diff->rowB));
        }
        const QString val = dataset_->cellValue(*diff, dataCol, rightSide_);
        const QString colTitle = dataset_->headerFor(dataCol, rightSide_);
        if (isMissingSide) {
            return text("%1（该侧无对应记录）").arg(colTitle);
        }
        return val.isEmpty()
            ? text("%1（空）").arg(colTitle)
            : text("%1：%2").arg(colTitle, val);
    }
    return QVariant();
}

bool TableGridModel::setData(const QModelIndex& index, const QVariant& value, int role)
{
    if (role != Qt::EditRole || !index.isValid() || index.column() < 1 || !dataset_) {
        return false;
    }
    const tablecompare::TableDifference* diff = dataset_->rowAt(index.row());
    if (!diff || !dataset_->isSideCellEditable(*diff, index.column() - 1, rightSide_)) {
        return false;
    }
    const QString newText = value.toString();
    const QString oldText = dataset_->cellValue(*diff, index.column() - 1, rightSide_);
    if (newText == oldText) {
        return false;
    }
    // Emit request for background atomic disk write without mutating memory prematurely.
    emit cellEditRequested(rightSide_, index.row(), index.column() - 1, newText);
    return false;
}

QVariant TableGridModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || !dataset_) {
        return QVariant();
    }
    if (role == Qt::DisplayRole) {
        if (section == 0) return text("行");
        return dataset_->headerFor(section - 1, rightSide_);
    }
    if (role == Qt::ToolTipRole && section >= 1) {
        return dataset_->headerFor(section - 1, rightSide_);
    }
    return QVariant();
}

void TableGridModel::beginReset()
{
    beginResetModel();
}

void TableGridModel::endReset()
{
    endResetModel();
}
