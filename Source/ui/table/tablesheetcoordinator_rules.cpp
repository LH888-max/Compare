#include "tablesheetcoordinator.h"
#include "asynctaskhost.h"
#include "htmltableparser.h"
#include "jsonl_table_adapter.h"
#include "sqlite_table_adapter.h"
#include "tableadapter.h"
#include "tablefixedwidth.h"
#include "tablehelpers.h"
#include "tableresultmodel.h"
#include "textcodec.h"
#include "xlsx_table_adapter.h"
#include "i18n.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLineEdit>
#include <QPointer>
#include <QSet>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabBar>
#include <QWidget>

#include <algorithm>
#include <cmath>


namespace {

QString joinColumns(const QList<int>& columns)
{
    QList<int> sorted = columns;
    std::sort(sorted.begin(), sorted.end());
    QStringList parts;
    for (int col : sorted) parts.append(QString::number(col + 1));
    return parts.join(QLatin1Char(','));
}

int columnFromToken(const QString& token)
{
    bool ok = false;
    const int value = token.section(QLatin1Char(':'), 0, 0).trimmed().toInt(&ok);
    return ok && value > 0 && value <= 4096 ? value - 1 : -1;
}

QString kindName(int kind)
{
    if (kind == TableSheetCoordinator::TextKind) return QStringLiteral("text");
    if (kind == TableSheetCoordinator::NumberKind) return QStringLiteral("number");
    if (kind == TableSheetCoordinator::DateKind) return QStringLiteral("datetime");
    return QString();
}

bool isPlainDelimitedTablePath(const QString& path)
{
    if (path.trimmed().isEmpty()) return false;
    return !xlsxcompare::isSpreadsheetPath(path)
        && !htmltable::isHtmlPath(path)
        && !jsonlcompare::isJsonlPath(path)
        && !sqlitecompare::isSqlitePath(path);
}

QVector<QStringList> readSampleDelimitedRows(const QString& path, char delim, int maxRows)
{
    QVector<QStringList> rows;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return rows;
    const QByteArray raw = file.read(65536);
    if (raw.isEmpty()) return rows;
    QString decoded;
    if (!textcodec::decodeBytes(raw, &decoded)) {
        decoded = textcodec::decodePreview(raw, false);
    }
    QStringList current;
    QString field;
    bool inQuotes = false;
    const qsizetype n = decoded.size();
    for (qsizetype i = 0; i < n && rows.size() < maxRows; ++i) {
        const QChar ch = decoded.at(i);
        if (inQuotes) {
            if (ch == QLatin1Char('"')) {
                if (i + 1 < n && decoded.at(i + 1) == QLatin1Char('"')) {
                    field.append(QLatin1Char('"'));
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                field.append(ch);
            }
            continue;
        }
        if (ch == QLatin1Char('"') && field.isEmpty()) {
            inQuotes = true;
        } else if (ch == QLatin1Char(delim)) {
            current.append(field.trimmed());
            field.clear();
        } else if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r')) {
            if (ch == QLatin1Char('\r') && i + 1 < n && decoded.at(i + 1) == QLatin1Char('\n')) ++i;
            current.append(field.trimmed());
            field.clear();
            bool hasVal = false;
            for (const QString& c : current) {
                if (!c.isEmpty()) { hasVal = true; break; }
            }
            if (hasVal) rows.append(current);
            current.clear();
        } else {
            field.append(ch);
        }
    }
    if (rows.size() < maxRows && (!field.isEmpty() || !current.isEmpty())) {
        current.append(field.trimmed());
        rows.append(current);
    }
    return rows;
}

bool headersSuggestAlignByName(const QStringList& hA, const QStringList& hB)
{
    if (hA.size() < 2 || hB.size() < 2) return false;
    QStringList normA, normB;
    normA.reserve(hA.size());
    normB.reserve(hB.size());
    QSet<QString> setA, setB;
    for (const QString& s : hA) {
        const QString k = s.trimmed().toCaseFolded();
        normA.append(k);
        if (!k.isEmpty()) setA.insert(k);
    }
    for (const QString& s : hB) {
        const QString k = s.trimmed().toCaseFolded();
        normB.append(k);
        if (!k.isEmpty()) setB.insert(k);
    }
    if (setA.size() < 2 || setB.size() < 2) return false;
    // Duplicate headers on either side make header-name alignment ambiguous.
    if (setA.size() != normA.size() || setB.size() != normB.size()) return false;
    if (normA == normB) return false;
    int shared = 0;
    for (const QString& k : std::as_const(setA)) {
        if (setB.contains(k)) ++shared;
    }
    const int minCols = qMin(setA.size(), setB.size());
    return shared >= 2 && shared * 10 >= minCols * 6;
}

bool rowsSuggestFirstColumnKey(const QVector<QStringList>& rowsA,
                               const QVector<QStringList>& rowsB,
                               bool hasHeader)
{
    const int startRow = hasHeader ? 1 : 0;
    const int countA = rowsA.size() - startRow;
    const int countB = rowsB.size() - startRow;
    if (countA < 4 || countB < 4) return false;
    QSet<QString> keysA, keysB;
    QStringList seqA, seqB;
    seqA.reserve(countA);
    seqB.reserve(countB);
    for (int i = startRow; i < rowsA.size(); ++i) {
        if (rowsA.at(i).isEmpty()) return false;
        const QString k = rowsA.at(i).constFirst().trimmed();
        if (k.isEmpty()) return false;
        keysA.insert(k);
        seqA.append(k);
    }
    for (int i = startRow; i < rowsB.size(); ++i) {
        if (rowsB.at(i).isEmpty()) return false;
        const QString k = rowsB.at(i).constFirst().trimmed();
        if (k.isEmpty()) return false;
        keysB.insert(k);
        seqB.append(k);
    }
    if (keysA.size() * 100 < countA * 95 || keysB.size() * 100 < countB * 95) return false;
    int shared = 0;
    for (const QString& k : std::as_const(keysA)) {
        if (keysB.contains(k)) ++shared;
    }
    const int minKeys = qMin(keysA.size(), keysB.size());
    if (shared * 2 < minKeys) return false;
    // Trigger automatic first-column key alignment only when row counts or key positions actually shifted.
    if (countA != countB) return true;
    int positionalMismatches = 0;
    for (int i = 0; i < seqA.size(); ++i) {
        if (seqA.at(i) != seqB.at(i) && keysB.contains(seqA.at(i))) {
            ++positionalMismatches;
        }
    }
    return positionalMismatches >= 2;
}

} // namespace

int TableSheetCoordinator::ruleKind(const QString& raw, int column)
{
    const QStringList tokens = raw.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& token : tokens) {
        const QString part = token.trimmed();
        if (columnFromToken(part) != column) continue;
        const QString kind = part.section(QLatin1Char(':'), 1, 1).trimmed().toLower();
        if (kind == QStringLiteral("text")) return TextKind;
        if (kind == QStringLiteral("number")) return NumberKind;
        if (kind == QStringLiteral("datetime")) return DateKind;
    }
    return AutoKind;
}

QString TableSheetCoordinator::ruleToleranceText(const QString& raw, int column, int* kindOut)
{
    if (kindOut) *kindOut = AutoKind;
    const QStringList tokens = raw.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& token : tokens) {
        const QString part = token.trimmed();
        if (columnFromToken(part) != column) continue;
        const QStringList fields = part.split(QLatin1Char(':'));
        const QString kindStr = fields.value(1).trimmed().toLower();
        int k = AutoKind;
        if (kindStr == QStringLiteral("text")) k = TextKind;
        else if (kindStr == QStringLiteral("number")) k = NumberKind;
        else if (kindStr == QStringLiteral("datetime")) k = DateKind;
        if (kindOut) *kindOut = k;
        if (fields.size() >= 3) return fields.at(2).trimmed();
        return QString();
    }
    return QString();
}

QString TableSheetCoordinator::ruleRelativeToleranceText(const QString& raw, int column)
{
    const QStringList tokens = raw.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& token : tokens) {
        const QString part = token.trimmed();
        if (columnFromToken(part) != column) continue;
        const QStringList fields = part.split(QLatin1Char(':'));
        if (fields.value(1).trimmed().toLower() == QStringLiteral("number") && fields.size() >= 4) {
            return fields.at(3).trimmed();
        }
        return QString();
    }
    return QString();
}

QString TableSheetCoordinator::shiftColumnListText(const QString& raw, int delta)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) return QString();
    QString normalized = trimmed;
    normalized.replace(QLatin1Char(';'), QLatin1Char(','));
    normalized.replace(QLatin1Char(' '), QLatin1Char(','));
    const QStringList parts = normalized.split(QLatin1Char(','), Qt::SkipEmptyParts);
    QStringList out;
    out.reserve(parts.size());
    for (const QString& part : parts) {
        bool ok = false;
        const int val = part.toInt(&ok);
        if (!ok) { out.append(part); continue; }
        const int shifted = val + delta;
        if ((delta < 0 && val < 1) || (delta > 0 && val < 0)) out.append(part);
        else out.append(QString::number(shifted));
    }
    return out.join(QStringLiteral(", "));
}

bool TableSheetCoordinator::parseKeyColumns(const QSpinBox* keyColumnSpin,
                                            const QLineEdit* additionalKeyColumnsEdit,
                                            QVector<int>* columns,
                                            QString* error) const
{
    columns->clear();
    QString input = additionalKeyColumnsEdit->text().trimmed();
    input.replace(QLatin1Char(';'), QLatin1Char(','));
    input.replace(QLatin1Char(' '), QLatin1Char(','));
    const QStringList values = input.split(QLatin1Char(','), Qt::SkipEmptyParts);
    const int primaryZero = keyColumnSpin->value() > 0 ? (keyColumnSpin->value() - 1) : -1;
    for (const QString& v : values) {
        bool ok = false;
        const int colOne = v.toInt(&ok);
        const int colZero = colOne - 1;
        if (!ok || colOne < 1 || colOne > 4096 || columns->contains(colZero) || colZero == primaryZero) {
            *error = i18n::tr("附加关键列必须是 1 到 4096 之间且不重复的列编号（从 1 开始），以逗号分隔。");
            return false;
        }
        columns->append(colZero);
    }
    return true;
}

bool TableSheetCoordinator::parseIgnoredColumns(const QLineEdit* ignoredColumnsEdit,
                                                const QVector<int>& keyColumns,
                                                QSet<int>* columns,
                                                QString* error) const
{
    columns->clear();
    if (!ignoredColumnsEdit) return true;
    QString input = ignoredColumnsEdit->text().trimmed();
    input.replace(QLatin1Char(';'), QLatin1Char(','));
    input.replace(QLatin1Char(' '), QLatin1Char(','));
    const QStringList values = input.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& v : values) {
        bool ok = false;
        const int colOne = v.toInt(&ok);
        const int colZero = colOne - 1;
        if (!ok || colOne < 1 || colOne > 4096 || columns->contains(colZero)) {
            if (error) *error = i18n::tr("忽略列必须是 1 到 4096 之间且不重复的列编号（从 1 开始），以逗号分隔。");
            return false;
        }
        if (keyColumns.contains(colZero)) {
            if (error) *error = i18n::tr("关键列不能同时设为忽略列。");
            return false;
        }
        columns->insert(colZero);
    }
    return true;
}

bool TableSheetCoordinator::parseUnimportantColumns(const QLineEdit* unimportantColumnsEdit,
                                                    const QVector<int>& keyColumns,
                                                    QSet<int>* columns,
                                                    QString* error) const
{
    columns->clear();
    if (!unimportantColumnsEdit) return true;
    QString input = unimportantColumnsEdit->text().trimmed();
    input.replace(QLatin1Char(';'), QLatin1Char(','));
    input.replace(QLatin1Char(' '), QLatin1Char(','));
    const QStringList values = input.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& v : values) {
        bool ok = false;
        const int colOne = v.toInt(&ok);
        const int colZero = colOne - 1;
        if (!ok || colOne < 1 || colOne > 4096 || columns->contains(colZero)) {
            if (error) *error = i18n::tr("不重要列必须是 1 到 4096 之间且不重复的列编号（从 1 开始），以逗号分隔。");
            return false;
        }
        if (keyColumns.contains(colZero)) {
            if (error) *error = i18n::tr("关键列不能同时设为不重要列。");
            return false;
        }
        columns->insert(colZero);
    }
    return true;
}

bool TableSheetCoordinator::buildCompareOptions(const OptionsControls& c,
                                                bool busy,
                                                bool restoring,
                                                tablecompare::TableCompareOptions* optionsOut,
                                                QString* titleOut,
                                                QString* errorOut)
{
    const QString leftPath = c.leftEdit->text().trimmed();
    const QString rightPath = c.rightEdit->text().trimmed();
    const bool leftHtml = htmltable::isHtmlPath(leftPath);
    const bool rightHtml = htmltable::isHtmlPath(rightPath);
    const bool leftXlsx = xlsxcompare::isSpreadsheetPath(leftPath);
    const bool rightXlsx = xlsxcompare::isSpreadsheetPath(rightPath);

    tablecompare::TableCompareOptions options;
    if (!restoring) {
        const QString pairKey = leftPath + QLatin1Char('|') + rightPath;
        if (pairKey != lastAutoPairKey_) {
            lastAutoPairKey_ = pairKey;
            if (autoAppliedAlignColumns_ && !userTouchedAlignColumns_) {
                const QSignalBlocker block(c.alignColumnsCheck);
                c.alignColumnsCheck->setChecked(false);
                autoAppliedAlignColumns_ = false;
            }
            if (autoAppliedKeyColumn_ && !userTouchedKeyColumn_) {
                const QSignalBlocker block(c.keyColumnSpin);
                c.keyColumnSpin->setValue(0);
                autoAppliedKeyColumn_ = false;
            }
        }
    }
    options.keyColumn = c.keyColumnSpin->value() > 0 ? (c.keyColumnSpin->value() - 1) : -1;
    if (!parseKeyColumns(c.keyColumnSpin, c.additionalKeyColumnsEdit, &options.keyColumns, errorOut)) {
        if (titleOut) *titleOut = i18n::tr("表格规则无效");
        return false;
    }
    QVector<int> allKeys = options.keyColumns;
    if (options.keyColumn >= 0) allKeys.prepend(options.keyColumn);
    if (!parseIgnoredColumns(c.ignoredColumnsEdit, allKeys, &options.ignoredColumns, errorOut)) {
        if (titleOut) *titleOut = i18n::tr("表格规则无效");
        return false;
    }
    if (!parseUnimportantColumns(c.unimportantColumnsEdit, allKeys, &options.unimportantColumns, errorOut)) {
        if (titleOut) *titleOut = i18n::tr("表格规则无效");
        return false;
    }
    options.unimportantColumns.subtract(options.ignoredColumns);
    options.delimiter = static_cast<char>(c.delimiterCombo->currentData().toInt());
    if (!userTouchedDelimiter_ && !restoring && options.delimiter != 0
        && (isPlainDelimitedTablePath(leftPath) || isPlainDelimitedTablePath(rightPath))) {
        const QString delimKey = leftPath + QLatin1Char('|') + rightPath;
        if (delimKey != lastAutoDelimKey_) {
            lastAutoDelimKey_ = delimKey;
            const char dLeft = isPlainDelimitedTablePath(leftPath)
                ? tablecompare::detectDelimiter(leftPath, ',')
                : ',';
            const char dRight = isPlainDelimitedTablePath(rightPath)
                ? tablecompare::detectDelimiter(rightPath, dLeft)
                : dLeft;
            const char primaryDelim = isPlainDelimitedTablePath(leftPath) ? dLeft : dRight;
            const int idx = c.delimiterCombo->findData(static_cast<int>(primaryDelim));
            if (idx >= 0 && c.delimiterCombo->currentIndex() != idx) {
                const QSignalBlocker block(c.delimiterCombo);
                c.delimiterCombo->setCurrentIndex(idx);
            }
            options.delimiter = primaryDelim;
            options.delimiterB = (dRight != primaryDelim) ? dRight : 0;
        } else {
            const char dRight = isPlainDelimitedTablePath(rightPath)
                ? tablecompare::detectDelimiter(rightPath, options.delimiter)
                : options.delimiter;
            options.delimiterB = (dRight != options.delimiter) ? dRight : 0;
        }
    }
    if (options.delimiter == 0 && c.fixedWidthsEdit && !c.fixedWidthsEdit->text().trimmed().isEmpty()) {
        QString fwErr;
        options.fixedColumnWidths = tablecompare::parseFixedWidthsSpec(c.fixedWidthsEdit->text(), &fwErr);
        if (!fwErr.isEmpty()) {
            if (titleOut) *titleOut = i18n::tr("固定列宽无效");
            if (errorOut) *errorOut = fwErr;
            return false;
        }
    }
    options.hasHeader = c.headerCheck->isChecked();
    options.alignColumnsByHeader = c.alignColumnsCheck->isChecked();
    options.ignoreWhitespace = c.whitespaceCheck->isChecked();
    options.ignoreCase = c.caseCheck->isChecked();
    options.numericTolerance = c.numericToleranceSpin->value();
    options.numericRelativeTolerance = c.numericRelativeToleranceSpin ? c.numericRelativeToleranceSpin->value() : 0.0;
    options.dateTimeToleranceSeconds = c.dateTimeToleranceSpin->value();
    options.mergeMode = c.mergeModeCombo->currentData().toInt();
    options.formulaMode = c.formulaModeCombo->currentData().toInt();

    if (!userTouchedHeader_ && !restoring && !c.alignColumnsCheck->isChecked()) {
        const QString probeSheet = leftXlsx && c.leftSheetCombo->isEnabled() ? c.leftSheetCombo->currentData().toString() : QString();
        const int probeHtml = leftHtml && c.leftSheetCombo->isEnabled() ? c.leftSheetCombo->currentData().toInt() : 0;
        const QString headerKey = leftPath + QLatin1Char('|') + probeSheet + QLatin1Char('|') + QString::number(probeHtml);
        if (headerKey != lastAutoHeaderKey_) {
            lastAutoHeaderKey_ = headerKey;
            const bool detected = tableui::detectSmartHasHeader(leftPath, options.delimiter, probeSheet, probeHtml);
            if (c.headerCheck->isChecked() != detected) {
                const QSignalBlocker block(c.headerCheck);
                c.headerCheck->setChecked(detected);
                c.alignColumnsCheck->setEnabled(detected && !busy);
            }
        }
        options.hasHeader = c.headerCheck->isChecked();
    }
    if (!restoring && options.delimiter != 0
        && isPlainDelimitedTablePath(leftPath) && isPlainDelimitedTablePath(rightPath)) {
        const char rightDelim = options.delimiterB != 0 ? options.delimiterB : options.delimiter;
        const QString smartKey = leftPath + QLatin1Char('|') + rightPath
            + QLatin1Char('|') + QLatin1Char(options.delimiter)
            + QLatin1Char('|') + QLatin1Char(rightDelim)
            + QLatin1Char('|') + (options.hasHeader ? QLatin1Char('1') : QLatin1Char('0'));
        if (smartKey != lastAutoSmartKey_) {
            lastAutoSmartKey_ = smartKey;
            const QVector<QStringList> rowsA = readSampleDelimitedRows(leftPath, options.delimiter, 128);
            const QVector<QStringList> rowsB = readSampleDelimitedRows(rightPath, rightDelim, 128);
            if (options.hasHeader && !userTouchedAlignColumns_ && !rowsA.isEmpty() && !rowsB.isEmpty()) {
                if (headersSuggestAlignByName(rowsA.first(), rowsB.first())) {
                    const QSignalBlocker block(c.alignColumnsCheck);
                    c.alignColumnsCheck->setEnabled(!busy);
                    c.alignColumnsCheck->setChecked(true);
                    options.alignColumnsByHeader = true;
                    autoAppliedAlignColumns_ = true;
                }
            }
            if (!userTouchedKeyColumn_ && options.keyColumn < 0 && options.keyColumns.isEmpty()
                && !options.ignoredColumns.contains(0) && !options.unimportantColumns.contains(0)
                && rowsSuggestFirstColumnKey(rowsA, rowsB, options.hasHeader)) {
                const QSignalBlocker block(c.keyColumnSpin);
                c.keyColumnSpin->setValue(1);
                options.keyColumn = 0;
                allKeys.prepend(0);
                autoAppliedKeyColumn_ = true;
            }
        }
    }
    if (leftXlsx) {
        if (!c.leftSheetCombo->isEnabled() || !c.leftSheetCombo->currentData().isValid()) {
            if (titleOut) *titleOut = i18n::tr("XLSX 工作表无效");
            if (errorOut) *errorOut = i18n::tr("无法读取左侧 XLSX 工作表，请检查文件是否有效。");
            return false;
        }
        options.leftSheetName = c.leftSheetCombo->currentData().toString();
    } else if (leftHtml && c.leftSheetCombo->isEnabled()) {
        options.leftHtmlTable = c.leftSheetCombo->currentData().toInt();
    }
    if (rightXlsx) {
        if (!c.rightSheetCombo->isEnabled() || !c.rightSheetCombo->currentData().isValid()) {
            if (titleOut) *titleOut = i18n::tr("XLSX 工作表无效");
            if (errorOut) *errorOut = i18n::tr("无法读取右侧 XLSX 工作表，请检查文件是否有效。");
            return false;
        }
        options.rightSheetName = c.rightSheetCombo->currentData().toString();
    } else if (rightHtml && c.rightSheetCombo->isEnabled()) {
        options.rightHtmlTable = c.rightSheetCombo->currentData().toInt();
    }
    if (leftXlsx && rightXlsx && options.leftSheetName == options.rightSheetName) options.xlsxSheetName = options.leftSheetName;

    const QString mapRaw = c.columnMappingEdit->text().trimmed();
    if (!mapRaw.isEmpty()) {
        const QStringList parts = mapRaw.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        for (const QString& part : parts) {
            const int eq = part.indexOf(QLatin1Char('='));
            if (eq > 0) {
                const QString k = part.left(eq).trimmed();
                const QString v = part.mid(eq + 1).trimmed();
                if (!k.isEmpty() && !v.isEmpty()) options.columnNameMapping.insert(k, v);
            }
        }
    }
    const QString rulesRaw = c.columnRulesEdit->text().trimmed();
    if (!rulesRaw.isEmpty()) {
        const QStringList parts = rulesRaw.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        for (const QString& part : parts) {
            const QStringList segs = part.trimmed().split(QLatin1Char(':'), Qt::KeepEmptyParts);
            if (segs.size() < 2) continue;
            bool okCol = false;
            const int colOne = segs.at(0).trimmed().toInt(&okCol);
            if (!okCol || colOne <= 0) continue;
            tablecompare::ColumnRule rule;
            const QString kind = segs.at(1).trimmed().toLower();
            if (kind == QLatin1String("text")) rule.type = tablecompare::ColumnDataType::Text;
            else if (kind == QLatin1String("number")) rule.type = tablecompare::ColumnDataType::Number;
            else if (kind == QLatin1String("datetime")) rule.type = tablecompare::ColumnDataType::DateTime;
            if (segs.size() >= 3) {
                const QString rawTol = segs.at(2).trimmed();
                if (!rawTol.isEmpty()) {
                    bool okTol = false;
                    if (rule.type == tablecompare::ColumnDataType::DateTime) {
                        const qint64 t = rawTol.toLongLong(&okTol);
                        if (okTol && t >= 0) rule.dateTimeToleranceSeconds = t;
                    } else if (rawTol.endsWith(QLatin1Char('%'))) {
                        const double pct = rawTol.left(rawTol.size() - 1).trimmed().toDouble(&okTol);
                        if (okTol && std::isfinite(pct) && pct >= 0.0) {
                            rule.numericRelativeTolerance = pct * 0.01;
                        }
                    } else {
                        const double t = rawTol.toDouble(&okTol);
                        if (okTol && std::isfinite(t) && t >= 0.0) rule.numericTolerance = t;
                    }
                }
            }
            if (segs.size() >= 4 && rule.type != tablecompare::ColumnDataType::DateTime) {
                const QString rawRel = segs.at(3).trimmed();
                if (!rawRel.isEmpty()) {
                    bool okRel = false;
                    if (rawRel.endsWith(QLatin1Char('%'))) {
                        const double pct = rawRel.left(rawRel.size() - 1).trimmed().toDouble(&okRel);
                        if (okRel && std::isfinite(pct) && pct >= 0.0) rule.numericRelativeTolerance = pct * 0.01;
                    } else {
                        const double r = rawRel.toDouble(&okRel);
                        if (okRel && std::isfinite(r) && r >= 0.0) rule.numericRelativeTolerance = r;
                    }
                }
            }
            options.columnRules.insert(colOne - 1, rule);
        }
    }
    options.sortByKeyColumns = c.sortCheck->isChecked();
    options.alignUnsortedRows = allKeys.isEmpty() && c.alignUnsortedCheck && c.alignUnsortedCheck->isChecked();
    // Engine sort memory, temp directory, lookahead, record cap, and difference retention are auto-managed.
    options.sortMemoryBytes = 64ll * 1024ll * 1024ll;
    options.sortTemporaryDirectory.clear();
    options.lookaheadRecords = 16;
    options.maxRecordBytes = 1ll * 1024ll * 1024ll;
    options.maxDifferences = 100000;
    options.maxEqualRows = options.maxDifferences;
    options.stopAfterMaxDifferences = false;
    *optionsOut = options;
    return true;
}

bool TableSheetCoordinator::setDataColumnIgnored(const OptionsControls& c, int columnIndex, bool ignored, QString* errorOut)
{
    if (columnIndex < 0 || columnIndex > 4095) return false;
    QVector<int> keys;
    if (!parseKeyColumns(c.keyColumnSpin, c.additionalKeyColumnsEdit, &keys, errorOut)) return false;
    if (c.keyColumnSpin->value() > 0) keys.prepend(c.keyColumnSpin->value() - 1);
    if (ignored && keys.contains(columnIndex)) {
        if (errorOut) *errorOut = i18n::tr("关键列不能同时设为忽略列。");
        return false;
    }
    QSet<int> cols;
    if (!parseIgnoredColumns(c.ignoredColumnsEdit, keys, &cols, errorOut)) return false;
    if (ignored) {
        cols.insert(columnIndex);
        if (c.unimportantColumnsEdit) {
            QSet<int> unimp;
            if (parseUnimportantColumns(c.unimportantColumnsEdit, keys, &unimp, nullptr) && unimp.remove(columnIndex)) {
                c.unimportantColumnsEdit->setText(joinColumns(QList<int>(unimp.begin(), unimp.end())));
            }
        }
    } else {
        cols.remove(columnIndex);
    }
    c.ignoredColumnsEdit->setText(joinColumns(QList<int>(cols.begin(), cols.end())));
    return true;
}

bool TableSheetCoordinator::setDataColumnUnimportant(const OptionsControls& c, int columnIndex, bool unimportant, QString* errorOut)
{
    if (columnIndex < 0 || columnIndex > 4095 || !c.unimportantColumnsEdit) return false;
    QVector<int> keys;
    if (!parseKeyColumns(c.keyColumnSpin, c.additionalKeyColumnsEdit, &keys, errorOut)) return false;
    if (c.keyColumnSpin->value() > 0) keys.prepend(c.keyColumnSpin->value() - 1);
    if (unimportant && keys.contains(columnIndex)) {
        if (errorOut) *errorOut = i18n::tr("关键列不能同时设为不重要列。");
        return false;
    }
    QSet<int> cols;
    if (!parseUnimportantColumns(c.unimportantColumnsEdit, keys, &cols, errorOut)) return false;
    if (unimportant) {
        cols.insert(columnIndex);
        QSet<int> ign;
        if (parseIgnoredColumns(c.ignoredColumnsEdit, keys, &ign, nullptr) && ign.remove(columnIndex)) {
            c.ignoredColumnsEdit->setText(joinColumns(QList<int>(ign.begin(), ign.end())));
        }
    } else {
        cols.remove(columnIndex);
    }
    c.unimportantColumnsEdit->setText(joinColumns(QList<int>(cols.begin(), cols.end())));
    return true;
}

bool TableSheetCoordinator::setPrimaryKeyColumn(const OptionsControls& c, int columnIndex, QString* errorOut)
{
    if (columnIndex < 0 || columnIndex > 4095) return false;
    QVector<int> extra;
    if (!parseKeyColumns(c.keyColumnSpin, c.additionalKeyColumnsEdit, &extra, errorOut)) return false;
    extra.removeAll(columnIndex);
    c.additionalKeyColumnsEdit->setText(joinColumns(QList<int>(extra.begin(), extra.end())));
    if (!setDataColumnIgnored(c, columnIndex, false, errorOut)) return false;
    if (c.unimportantColumnsEdit && !setDataColumnUnimportant(c, columnIndex, false, errorOut)) return false;
    c.keyColumnSpin->setValue(columnIndex + 1);
    return true;
}

bool TableSheetCoordinator::clearPrimaryKeyColumn(const OptionsControls& c)
{
    if (!c.keyColumnSpin) return false;
    c.keyColumnSpin->setValue(0);
    return true;
}

bool TableSheetCoordinator::setAdditionalKeyColumn(const OptionsControls& c, int columnIndex, bool enabled, QString* errorOut)
{
    if (columnIndex < 0 || columnIndex > 4095) return false;
    QVector<int> extra;
    if (!parseKeyColumns(c.keyColumnSpin, c.additionalKeyColumnsEdit, &extra, errorOut)) return false;
    if (enabled && c.keyColumnSpin->value() == columnIndex + 1) {
        if (errorOut) *errorOut = i18n::tr("该列已是主关键列。");
        return false;
    }
    if (enabled) {
        if (!setDataColumnIgnored(c, columnIndex, false, errorOut)) return false;
        if (c.unimportantColumnsEdit && !setDataColumnUnimportant(c, columnIndex, false, errorOut)) return false;
        if (!extra.contains(columnIndex)) extra.append(columnIndex);
    } else {
        extra.removeAll(columnIndex);
    }
    c.additionalKeyColumnsEdit->setText(joinColumns(QList<int>(extra.begin(), extra.end())));
    return true;
}

bool TableSheetCoordinator::setColumnRuleType(const OptionsControls& c, int columnIndex, int kind)
{
    if (columnIndex < 0 || columnIndex > 4095 || kind < AutoKind || kind > DateKind) return false;
    const QStringList raw = c.columnRulesEdit->text().split(QLatin1Char(';'), Qt::SkipEmptyParts);
    QStringList kept;
    QString old;
    for (const QString& token : raw) {
        const QString part = token.trimmed();
        if (part.isEmpty()) continue;
        if (columnFromToken(part) == columnIndex) old = part;
        else kept.append(part);
    }
    if (kind != AutoKind) {
        QString rule = QString::number(columnIndex + 1) + QLatin1Char(':') + kindName(kind);
        const QStringList fields = old.split(QLatin1Char(':'));
        if (fields.size() >= 3) {
            bool ok = false;
            const QString tol = fields.at(2).trimmed();
            if (kind == NumberKind && fields.at(1).trimmed().toLower() == QStringLiteral("number")) {
                if (tol.toDouble(&ok) >= 0.0 && ok) rule += QLatin1Char(':') + tol;
            } else if (kind == DateKind && fields.at(1).trimmed().toLower() == QStringLiteral("datetime")) {
                if (tol.toLongLong(&ok) >= 0 && ok) rule += QLatin1Char(':') + tol;
            }
        }
        kept.append(rule);
    }
    const QString joined = kept.join(QLatin1Char(';'));
    if (joined != c.columnRulesEdit->text().trimmed()) c.columnRulesEdit->setText(joined);
    return true;
}

bool TableSheetCoordinator::setColumnNumericTolerance(const OptionsControls& c, int columnIndex, double tolerance)
{
    if (columnIndex < 0 || columnIndex > 4095 || !c.columnRulesEdit || tolerance < 0.0) return false;
    const QString prevRel = ruleRelativeToleranceText(c.columnRulesEdit->text(), columnIndex);
    const QStringList raw = c.columnRulesEdit->text().split(QLatin1Char(';'), Qt::SkipEmptyParts);
    QStringList kept;
    for (const QString& token : raw) {
        const QString part = token.trimmed();
        if (part.isEmpty() || columnFromToken(part) == columnIndex) continue;
        kept.append(part);
    }
    QString rule = QStringLiteral("%1:number:%2")
                       .arg(columnIndex + 1)
                       .arg(QString::number(tolerance, 'g', 12));
    if (!prevRel.isEmpty()) {
        rule += QLatin1Char(':') + prevRel;
    }
    kept.append(rule);
    c.columnRulesEdit->setText(kept.join(QLatin1Char(';')));
    return true;
}

bool TableSheetCoordinator::setColumnNumericRelativeTolerance(const OptionsControls& c, int columnIndex, double relativeTolerance)
{
    if (columnIndex < 0 || columnIndex > 4095 || !c.columnRulesEdit || relativeTolerance < 0.0) return false;
    int prevKind = AutoKind;
    const QString prevAbs = ruleToleranceText(c.columnRulesEdit->text(), columnIndex, &prevKind);
    const QString absStr = (prevKind == NumberKind && !prevAbs.isEmpty()) ? prevAbs : QString();
    const QStringList raw = c.columnRulesEdit->text().split(QLatin1Char(';'), Qt::SkipEmptyParts);
    QStringList kept;
    for (const QString& token : raw) {
        const QString part = token.trimmed();
        if (part.isEmpty() || columnFromToken(part) == columnIndex) continue;
        kept.append(part);
    }
    kept.append(QStringLiteral("%1:number:%2:%3")
                    .arg(columnIndex + 1)
                    .arg(absStr, QString::number(relativeTolerance, 'g', 12)));
    c.columnRulesEdit->setText(kept.join(QLatin1Char(';')));
    return true;
}

bool TableSheetCoordinator::setColumnDateTimeTolerance(const OptionsControls& c, int columnIndex, qint64 seconds)
{
    if (columnIndex < 0 || columnIndex > 4095 || !c.columnRulesEdit || seconds < 0) return false;
    const QStringList raw = c.columnRulesEdit->text().split(QLatin1Char(';'), Qt::SkipEmptyParts);
    QStringList kept;
    for (const QString& token : raw) {
        const QString part = token.trimmed();
        if (part.isEmpty() || columnFromToken(part) == columnIndex) continue;
        kept.append(part);
    }
    kept.append(QStringLiteral("%1:datetime:%2")
                    .arg(columnIndex + 1)
                    .arg(seconds));
    c.columnRulesEdit->setText(kept.join(QLatin1Char(';')));
    return true;
}

bool TableSheetCoordinator::resetColumnRules(const OptionsControls& c, int columnIndex, QString* errorOut)
{
    if (columnIndex < 0 || columnIndex > 4095) return false;
    if (c.keyColumnSpin && c.keyColumnSpin->value() == columnIndex + 1) {
        c.keyColumnSpin->setValue(0);
    }
    if (!setAdditionalKeyColumn(c, columnIndex, false, errorOut)) return false;
    if (!setDataColumnIgnored(c, columnIndex, false, errorOut)) return false;
    if (c.unimportantColumnsEdit && !setDataColumnUnimportant(c, columnIndex, false, errorOut)) return false;
    setColumnRuleType(c, columnIndex, AutoKind);
    return true;
}
