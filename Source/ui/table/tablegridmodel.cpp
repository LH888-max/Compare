#include "tablegridmodel.h"
#include "tableresultmodel.h"

#include "apptheme_tokens.h"
#include "sqlite_table_adapter.h"
#include "i18n.h"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QPalette>
#include <QStringView>

#include <algorithm>

using tableui::columnsText;
using tableui::rowText;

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

std::optional<TableGridDataset::RowRef> TableGridDataset::rowRefAt(int visualRow) const
{
    if (visualRow < 0 || visualRow >= rows.size()) {
        return std::nullopt;
    }
    return rows.at(visualRow);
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
                base += i18n::tr(" ← %1").arg(ha);
            }
        } else if (!ha.isEmpty()) {
            base = ha;
        } else {
            base = colLetter;
        }
    }
    if (ignoredColumns.contains(logicalCol)) {
        base += i18n::tr(" [忽略]");
    } else if (unimportantColumns.contains(logicalCol)) {
        base += i18n::tr(" [次要]");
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
    const int storedCount = diff.cellCount(rightSide);
    if (logicalCol < storedCount && arena) {
        return diff.cellText(arena.get(), logicalCol, rightSide);
    }
    const int fieldCount = rightSide ? diff.fieldCountB : diff.fieldCountA;
    return logicalCol < fieldCount ? QString(QChar(0x2026)) : QString();
}

QString TableGridDataset::cellValueForRef(const RowRef& ref,
                                          int logicalCol,
                                          bool rightSide) const
{
    const auto& list = ref.isEqual ? equalRows : differences;
    if (ref.index < 0 || ref.index >= list.size() || logicalCol < 0) {
        return QString();
    }
    if (dirtyBuffer) {
        if (const auto ov = dirtyBuffer->cellOverride(rightSide, ref.isEqual, ref.index, logicalCol)) {
            return *ov;
        }
        if (const auto ins = dirtyBuffer->insertedCell(rightSide, ref.isEqual, ref.index, logicalCol)) {
            return *ins;
        }
    }
    return cellValue(list.at(ref.index), logicalCol, rightSide);
}

bool TableGridDataset::isSideRowDeletedForRef(const RowRef& ref, bool rightSide) const
{
    return dirtyBuffer && dirtyBuffer->isRowDeleted(rightSide, ref.isEqual, ref.index);
}

bool TableGridDataset::isSideMissingForRef(const RowRef& ref, bool rightSide) const
{
    const auto& list = ref.isEqual ? equalRows : differences;
    if (ref.index < 0 || ref.index >= list.size()) return true;
    const auto& diff = list.at(ref.index);
    const quint64 sideRow = rightSide ? diff.rowB : diff.rowA;
    if (sideRow > 0) return false;
    return !(dirtyBuffer && dirtyBuffer->isRowInserted(rightSide, ref.isEqual, ref.index));
}

bool TableGridDataset::isCellTruncated(const tablecompare::TableDifference& diff,
                                       int logicalCol,
                                       bool rightSide) const
{
    const int storedCount = diff.cellCount(rightSide);
    const int fieldCount = rightSide ? diff.fieldCountB : diff.fieldCountA;
    if (logicalCol >= storedCount && logicalCol < fieldCount) {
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

bool TableGridDataset::isSideCellEditableForRef(const RowRef& ref,
                                                int logicalCol,
                                                bool rightSide) const
{
    if (busy || logicalCol < 0) return false;
    const bool sideEnabled = rightSide ? rightEditable : leftEditable;
    if (!sideEnabled) return false;
    if (isSideRowDeletedForRef(ref, rightSide)) return false;
    if (isSideMissingForRef(ref, rightSide)) return false;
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
    const QByteArray asciiNeedleLower = searchText.isEmpty() ? QByteArray() : searchText.toLower().toUtf8();
    const auto matches = [this, &asciiNeedleLower](const tablecompare::TableDifference& diff) {
        if (searchText.isEmpty()) return true;
        if (diff.keyText(arena.get()).contains(searchText, Qt::CaseInsensitive)
            || tablecompare::differenceKindName(diff.kind).contains(searchText, Qt::CaseInsensitive)
            || columnsText(diff.changedColumns, headerA).contains(searchText, Qt::CaseInsensitive)) {
            return true;
        }
        if (arena) {
            if (arena->rowContains(diff.cellsA, asciiNeedleLower, searchText)) return true;
            if (diff.cellsB.byteOffset != diff.cellsA.byteOffset
                || diff.cellsB.cellStart != diff.cellsA.cellStart
                || diff.cellsB.cellCount != diff.cellsA.cellCount) {
                if (arena->rowContains(diff.cellsB, asciiNeedleLower, searchText)) return true;
            }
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
    // Sort row index refs (8-byte lightweight vector, keeps O(visible) virtualization)
    if (sortSection < 0) {
        std::stable_sort(rows.begin(), rows.end(), [this](const RowRef& a, const RowRef& b) {
            const auto& da = a.isEqual ? equalRows.at(a.index) : differences.at(a.index);
            const auto& db = b.isEqual ? equalRows.at(b.index) : differences.at(b.index);
            const quint64 ka = da.rowA > 0 ? da.rowA : da.rowB;
            const quint64 kb = db.rowA > 0 ? db.rowA : db.rowB;
            if (ka != kb) return ka < kb;
            return da.rowB < db.rowB;
        });
    } else if (sortSection == 0) {
        const bool desc = (sortOrder == Qt::DescendingOrder);
        std::stable_sort(rows.begin(), rows.end(), [this, desc](const RowRef& a, const RowRef& b) {
            const auto& da = a.isEqual ? equalRows.at(a.index) : differences.at(a.index);
            const auto& db = b.isEqual ? equalRows.at(b.index) : differences.at(b.index);
            const quint64 ka = sortByRightSide ? (da.rowB > 0 ? da.rowB : da.rowA) : (da.rowA > 0 ? da.rowA : da.rowB);
            const quint64 kb = sortByRightSide ? (db.rowB > 0 ? db.rowB : db.rowA) : (db.rowA > 0 ? db.rowA : db.rowB);
            if (ka == kb) return false;
            return desc ? (ka > kb) : (ka < kb);
        });
    } else {
        const int dataCol = sortSection - 1;
        const bool desc = (sortOrder == Qt::DescendingOrder);
        struct SortEntry {
            RowRef ref;
            bool empty = true;
            bool isNum = false;
            double numVal = 0.0;
            QString textLower;
        };
        QVector<SortEntry> keyed;
        keyed.reserve(rows.size());
        for (const RowRef& ref : std::as_const(rows)) {
            SortEntry e;
            e.ref = ref;
            QString val = cellValueForRef(ref, dataCol, sortByRightSide);
            if (val.isEmpty()) {
                val = cellValueForRef(ref, dataCol, !sortByRightSide);
            }
            const QString trimmed = val.trimmed();
            if (!trimmed.isEmpty()) {
                e.empty = false;
                bool ok = false;
                const double d = trimmed.toDouble(&ok);
                if (ok) {
                    e.isNum = true;
                    e.numVal = d;
                } else {
                    e.textLower = trimmed.toLower();
                }
            }
            keyed.append(std::move(e));
        }
        std::stable_sort(keyed.begin(), keyed.end(), [desc](const SortEntry& a, const SortEntry& b) {
            if (a.empty != b.empty) return !a.empty; // Always push empty/missing cells to bottom
            if (a.empty) return false;
            if (a.isNum && b.isNum) {
                if (a.numVal == b.numVal) return false;
                return desc ? (a.numVal > b.numVal) : (a.numVal < b.numVal);
            }
            if (a.isNum != b.isNum) {
                return desc ? !a.isNum : a.isNum;
            }
            const int cmp = QString::compare(a.textLower, b.textLower, Qt::CaseInsensitive);
            if (cmp == 0) return false;
            return desc ? (cmp > 0) : (cmp < 0);
        });
        for (int i = 0; i < keyed.size(); ++i) {
            rows[i] = keyed.at(i).ref;
        }
    }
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
        if (const auto ref = dataset_->rowRefAt(index.row())) {
            if (dataset_->isSideCellEditableForRef(*ref, index.column() - 1, rightSide_)) {
                base |= Qt::ItemIsEditable;
            }
        }
    }
    return base;
}

QVariant TableGridModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || !dataset_) return QVariant();
    const auto refOpt = dataset_->rowRefAt(index.row());
    const tablecompare::TableDifference* diff = dataset_->rowAt(index.row());
    if (!refOpt || !diff) return QVariant();
    const TableGridDataset::RowRef ref = *refOpt;
    const int col = index.column();
    const int dataCol = col - 1;
    const quint64 sideRow = rightSide_ ? diff->rowB : diff->rowA;
    const bool isDeletedPending = dataset_->isSideRowDeletedForRef(ref, rightSide_);
    const bool isInsertedPending = dataset_->dirtyBuffer
        && dataset_->dirtyBuffer->isRowInserted(rightSide_, ref.isEqual, ref.index);
    const bool isMissingSide = dataset_->isSideMissingForRef(ref, rightSide_);
    const bool isDirtyCell = (dataCol >= 0 && dataset_->dirtyBuffer)
        ? dataset_->dirtyBuffer->isCellDirty(rightSide_, ref.isEqual, ref.index, dataCol)
        : (col == 0 && dataset_->dirtyBuffer && dataset_->dirtyBuffer->isRowDirty(rightSide_, ref.isEqual, ref.index));

    const QString curVal = dataCol >= 0 ? dataset_->cellValueForRef(ref, dataCol, rightSide_) : QString();
    const bool otherMissing = dataset_->isSideMissingForRef(ref, !rightSide_)
        || dataset_->isSideRowDeletedForRef(ref, !rightSide_);
    const QString otherVal = (dataCol >= 0 && !otherMissing)
        ? dataset_->cellValueForRef(ref, dataCol, !rightSide_)
        : QString();

    const bool isEqual = dataset_->isEffectiveEqual(*diff) && !isDirtyCell
        && !(dataset_->dirtyBuffer && dataset_->dirtyBuffer->isRowDirty(!rightSide_, ref.isEqual, ref.index));
    const bool isIgnored = (dataCol >= 0 && dataset_->ignoredColumns.contains(dataCol));
    const bool isUnimportantCol = (dataCol >= 0 && !isIgnored
        && dataset_->unimportantColumns.contains(dataCol));
    const bool origChanged = (dataCol >= 0 && diff->kind != tablecompare::Equal
        && diff->changedColumns.contains(dataCol));
    const bool liveChanged = (dataCol >= 0 && !isIgnored && !isMissingSide && !isDeletedPending && !otherMissing)
        ? (isDirtyCell || (dataset_->dirtyBuffer && dataset_->dirtyBuffer->isCellDirty(!rightSide_, ref.isEqual, ref.index, dataCol))
               ? (curVal != otherVal)
               : origChanged)
        : origChanged;
    const bool isChangedCell = liveChanged;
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
    if (role == DirtyCellRole) {
        return isDirtyCell;
    }
    if (role == IsRightSideRole) {
        return rightSide_;
    }
    if (role == IsDiffCellRole) {
        return dataCol >= 0 && !isIgnored && !isMissingSide && !isDeletedPending && !otherMissing
            && isChangedCell && curVal != otherVal;
    }
    if (role == CounterpartTextRole) {
        if (dataCol >= 0 && !isIgnored && !isMissingSide && !isDeletedPending && !otherMissing
            && isChangedCell && curVal != otherVal) {
            return otherVal;
        }
        return QVariant();
    }
    if (role == Qt::BackgroundRole) {
        const bool dark = apptheme::isAppDarkPalette();
        if (isMissingSide) {
            return apptheme::missingHatchBrush(dark);
        }
        const apptheme::Tokens tk = apptheme::tokens(dark);
        if (isDeletedPending) {
            return apptheme::blendOver(QColor(tk.danger.red(), tk.danger.green(), tk.danger.blue(), dark ? 52 : 34), tk.surface);
        }
        if (isIgnored) {
            return tk.sunken;
        }
        if (col == 0) {
            if (isDirtyCell) {
                return apptheme::blendOver(QColor(tk.accent.red(), tk.accent.green(), tk.accent.blue(), dark ? 56 : 36), tk.surface);
            }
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
        if (isInsertedPending && !isChangedCell) {
            return apptheme::blendOver(QColor(tk.success.red(), tk.success.green(), tk.success.blue(), dark ? 44 : 28), tk.surface);
        }
        if (isEqual) {
            return QVariant();
        }
        if ((diff->kind == tablecompare::LeftOnly || diff->kind == tablecompare::RightOnly) && !isInsertedPending) {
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
        if (isDeletedPending) {
            return tk.textMuted;
        }
        if (isIgnored) {
            return tk.textMuted;
        }
        if (dataCol >= 0 && !isMissingSide && dataset_->highlightNullToken
            && curVal == sqlitecompare::nullDisplayToken()) {
            return tk.textSecondary;
        }
        return QVariant();
    }
    if (role == Qt::FontRole) {
        if (col == 0) {
            QFont f = apptheme::monoFont(9);
            if (isDeletedPending) f.setStrikeOut(true);
            return f;
        }
        const bool isNullCell = dataCol >= 0 && !isMissingSide && dataset_->highlightNullToken
            && curVal == sqlitecompare::nullDisplayToken();
        if (isImportantChangedCell || isNullCell || isDeletedPending) {
            QFont font;
            if (isImportantChangedCell) font.setBold(true);
            if (isNullCell) font.setItalic(true);
            if (isDeletedPending) font.setStrikeOut(true);
            return font;
        }
        return QVariant();
    }
    if (role == Qt::TextAlignmentRole) {
        if (col == 0) return static_cast<int>(Qt::AlignVCenter | Qt::AlignRight);
        if (alignedNumeric(curVal)) {
            return static_cast<int>(Qt::AlignVCenter | Qt::AlignRight);
        }
        return static_cast<int>(Qt::AlignVCenter | Qt::AlignLeft);
    }
    if (role == Qt::DisplayRole || role == Qt::EditRole) {
        if (col == 0) {
            if (isDeletedPending) return QStringLiteral("× ") + rowText(sideRow);
            if (isInsertedPending) return QStringLiteral("+");
            return rowText(sideRow);
        }
        return curVal;
    }
    if (role == Qt::ToolTipRole) {
        if (col == 0) {
            if (isDeletedPending) {
                return i18n::tr("已标记删除（按 Ctrl+Z 撤销，按 Ctrl+S 保存生效）");
            }
            if (isInsertedPending) {
                return i18n::tr("已暂存新增行（按 Ctrl+Z 撤销，按 Ctrl+S 保存生效）");
            }
            const QString kindName = diff->isMinor
                ? i18n::tr("修改（次要）")
                : tablecompare::differenceKindName(diff->kind);
            return i18n::tr("%1 · 左侧行 %2 / 右侧行 %3")
                .arg(kindName,
                     rowText(diff->rowA),
                     rowText(diff->rowB));
        }
        const QString colTitle = dataset_->headerFor(dataCol, rightSide_);
        if (isDeletedPending) {
            return i18n::tr("%1（所在行已标记删除，按 Ctrl+S 保存生效）").arg(colTitle);
        }
        if (isMissingSide) {
            return i18n::tr("%1（该侧无对应记录）").arg(colTitle);
        }
        QString tip = curVal.isEmpty()
            ? i18n::tr("%1（空）").arg(colTitle)
            : i18n::tr("%1：%2").arg(colTitle, curVal);
        if (isDirtyCell) {
            tip += i18n::tr(" [未保存]");
        }
        return tip;
    }
    return QVariant();
}

bool TableGridModel::setData(const QModelIndex& index, const QVariant& value, int role)
{
    if (role != Qt::EditRole || !index.isValid() || index.column() < 1 || !dataset_) {
        return false;
    }
    const auto ref = dataset_->rowRefAt(index.row());
    if (!ref || !dataset_->isSideCellEditableForRef(*ref, index.column() - 1, rightSide_)) {
        return false;
    }
    const QString newText = value.toString();
    const QString oldText = dataset_->cellValueForRef(*ref, index.column() - 1, rightSide_);
    if (newText == oldText) {
        return false;
    }
    emit cellEditRequested(rightSide_, index.row(), index.column() - 1, newText);
    return true;
}

QVariant TableGridModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || !dataset_) {
        return QVariant();
    }
    if (role == Qt::DisplayRole) {
        if (section == 0) return i18n::tr("行");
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

void TableGridModel::notifyAllDataChanged()
{
    const int r = rowCount();
    const int c = columnCount();
    if (r > 0 && c > 0) {
        emit dataChanged(index(0, 0), index(r - 1, c - 1));
    }
}
