#include "tablecomparer.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"
#include "i18n.h"

#include <QFile>
#include <QFileInfo>

namespace {


bool parseCsvFileWithEncoding(const QString& filePath,
                              char delimiter,
                              const atomicwriter::FileSnapshot* expectedSnapshot,
                              atomicwriter::FileSnapshot* snapshotOut,
                              QVector<QStringList>* rowsOut,
                              QString* error)
{
    if (filePath.isEmpty()) {
        if (error) *error = i18n::tr("目标表格文件路径不能为空。");
        return false;
    }
    const QString lower = filePath.toLower();
    if (lower.endsWith(QLatin1String(".xlsx")) || lower.endsWith(QLatin1String(".xlsm"))
        || lower.endsWith(QLatin1String(".xls")) || lower.endsWith(QLatin1String(".ods"))
        || lower.endsWith(QLatin1String(".html")) || lower.endsWith(QLatin1String(".htm"))) {
        if (error) {
            *error = lower.endsWith(QLatin1String(".xls"))
                ? i18n::tr("旧版 Excel（.xls）工作簿当前为只读格式，暂不支持直接保存修改；请另存为 .xlsx 或 .csv 后再编辑。")
                : i18n::tr("当前表格文件不支持直接编辑，请先另存为 .xlsx 或 .csv 后再编辑。");
        }
        return false;
    }
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile()) {
        if (error) *error = i18n::tr("目标表格文件不存在：") + filePath;
        return false;
    }
    constexpr qint64 kMaxEditableCsvBytes = 64ll * 1024ll * 1024ll;
    if (info.size() > kMaxEditableCsvBytes) {
        if (error) *error = i18n::tr("表格文件超过 64 MiB 直接编辑安全上限，已保护原文件不修改。");
        return false;
    }
    if (expectedSnapshot && expectedSnapshot->valid) {
        if (!atomicwriter::verifySnapshotUnchanged(*expectedSnapshot, error)) {
            return false;
        }
    }
    atomicwriter::FileSnapshot snapshot;
    if (!atomicwriter::captureSnapshot(filePath, &snapshot, error, kMaxEditableCsvBytes)) {
        return false;
    }
    if (expectedSnapshot && expectedSnapshot->valid) {
        snapshot.sha256 = expectedSnapshot->sha256;
        snapshot.size = expectedSnapshot->size;
        snapshot.modified = expectedSnapshot->modified;
    }
    QByteArray raw;
    QString readErr;
    if (!atomicwriter::readBoundedFile(filePath, static_cast<qint64>(kMaxEditableCsvBytes), &raw, &readErr)) {
        if (error) *error = readErr.isEmpty() ? (i18n::tr("无法读取表格文件：") + filePath) : readErr;
        return false;
    }

    const int bomLen = textcodec::bomLength(raw, snapshot.encoding);
    const QByteArray body = bomLen > 0 ? raw.mid(bomLen) : raw;
    const QString content = textcodec::decodeLine(body, snapshot.encoding);
    const QChar delimChar = QLatin1Char(delimiter == '\0' ? ',' : delimiter);

    rowsOut->clear();
    QStringList currentRow;
    QString field;
    bool inQuotes = false;
    const int n = content.size();
    for (int i = 0; i < n; ++i) {
        const QChar ch = content.at(i);
        if (inQuotes) {
            if (ch == QLatin1Char('"')) {
                if (i + 1 < n && content.at(i + 1) == QLatin1Char('"')) {
                    field.append(QLatin1Char('"'));
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                field.append(ch);
            }
        } else {
            if (ch == QLatin1Char('"') && field.isEmpty()) {
                inQuotes = true;
            } else if (ch == delimChar) {
                currentRow.append(field);
                field.clear();
            } else if (ch == QLatin1Char('\r') || ch == QLatin1Char('\n')) {
                if (ch == QLatin1Char('\r') && i + 1 < n && content.at(i + 1) == QLatin1Char('\n')) {
                    ++i;
                }
                currentRow.append(field);
                field.clear();
                rowsOut->append(currentRow);
                currentRow.clear();
            } else {
                field.append(ch);
            }
        }
    }
    if (!field.isEmpty() || !currentRow.isEmpty()) {
        currentRow.append(field);
        rowsOut->append(currentRow);
    }
    if (snapshotOut) {
        *snapshotOut = snapshot;
    }
    return true;
}

QString serializeCsvRows(const QVector<QStringList>& rows, char delimiter)
{
    const QChar delimChar = QLatin1Char(delimiter == '\0' ? ',' : delimiter);
    auto escapeCsvField = [delimChar](const QString& s) -> QString {
        if (s.contains(delimChar) || s.contains(QLatin1Char('"'))
            || s.contains(QLatin1Char('\n')) || s.contains(QLatin1Char('\r'))) {
            QString quoted = s;
            quoted.replace(QLatin1Char('"'), QStringLiteral("\"\""));
            return QLatin1Char('"') + quoted + QLatin1Char('"');
        }
        return s;
    };

    QString serialized;
    for (int r = 0; r < rows.size(); ++r) {
        QStringList encoded;
        encoded.reserve(rows.at(r).size());
        for (const QString& cell : rows.at(r)) {
            encoded.append(escapeCsvField(cell));
        }
        serialized.append(encoded.join(delimChar));
        serialized.append(QLatin1Char('\n'));
    }
    return serialized;
}

} // namespace

namespace tablecompare {

bool readCsvCell(const QString& filePath,
                 char delimiter,
                 quint64 oneBasedRow,
                 int zeroBasedCol,
                 QString* valueOut,
                 QString* error)
{
    if (!valueOut || oneBasedRow == 0 || zeroBasedCol < 0) {
        if (error) *error = i18n::tr("单元格读取参数无效。");
        return false;
    }
    QVector<QStringList> rows;
    if (!parseCsvFileWithEncoding(filePath, delimiter, nullptr, nullptr, &rows, error)) {
        return false;
    }
    if (oneBasedRow > static_cast<quint64>(rows.size())) {
        if (error) *error = i18n::tr("目标行号超出表格总行数。");
        return false;
    }
    const QStringList& targetRow = rows.at(static_cast<int>(oneBasedRow - 1));
    *valueOut = zeroBasedCol < targetRow.size() ? targetRow.at(zeroBasedCol) : QString();
    return true;
}

bool readCsvRow(const QString& filePath,
                char delimiter,
                quint64 oneBasedRow,
                QStringList* rowOut,
                QString* error)
{
    if (!rowOut || oneBasedRow == 0) {
        if (error) *error = i18n::tr("行读取参数无效。");
        return false;
    }
    QVector<QStringList> rows;
    if (!parseCsvFileWithEncoding(filePath, delimiter, nullptr, nullptr, &rows, error)) {
        return false;
    }
    if (oneBasedRow > static_cast<quint64>(rows.size())) {
        if (error) *error = i18n::tr("目标行号超出表格总行数。");
        return false;
    }
    *rowOut = rows.at(static_cast<int>(oneBasedRow - 1));
    return true;
}

bool updateCsvCellsAtomically(const QString& filePath,
                              char delimiter,
                              quint64 oneBasedRow,
                              const QVector<QPair<int, QString>>& colValuesZeroBased,
                              QString* error,
                              const atomicwriter::FileSnapshot* expectedSnapshot,
                              atomicwriter::FileSnapshot* updatedSnapshot)
{
    if (filePath.isEmpty() || oneBasedRow == 0 || colValuesZeroBased.isEmpty()) {
        if (error) *error = i18n::tr("单元格编辑参数无效。");
        return false;
    }
    for (const auto& entry : colValuesZeroBased) {
        if (entry.first < 0) {
            if (error) *error = i18n::tr("单元格列索引无效。");
            return false;
        }
    }
    atomicwriter::FileSnapshot snapshot;
    QVector<QStringList> rows;
    if (!parseCsvFileWithEncoding(filePath, delimiter, expectedSnapshot, &snapshot, &rows, error)) {
        return false;
    }
    if (oneBasedRow > static_cast<quint64>(rows.size())) {
        if (error) *error = i18n::tr("目标行号超出表格总行数。");
        return false;
    }
    QStringList& targetRow = rows[static_cast<int>(oneBasedRow - 1)];
    for (const auto& entry : colValuesZeroBased) {
        while (targetRow.size() <= entry.first) {
            targetRow.append(QString());
        }
        targetRow[entry.first] = entry.second;
    }

    const QString serialized = serializeCsvRows(rows, delimiter);
    return atomicwriter::writeTextDocument(filePath, serialized, &snapshot, updatedSnapshot, error);
}

bool insertCsvRowAtomically(const QString& filePath,
                            char delimiter,
                            quint64 insertAtOneBasedRow,
                            const QVector<QPair<int, QString>>& colValuesZeroBased,
                            QString* error,
                            const atomicwriter::FileSnapshot* expectedSnapshot,
                            atomicwriter::FileSnapshot* updatedSnapshot)
{
    if (filePath.isEmpty() || colValuesZeroBased.isEmpty()) {
        if (error) *error = i18n::tr("插入行参数无效。");
        return false;
    }
    int maxCol = -1;
    for (const auto& entry : colValuesZeroBased) {
        if (entry.first < 0) {
            if (error) *error = i18n::tr("单元格列索引无效。");
            return false;
        }
        if (entry.first > maxCol) maxCol = entry.first;
    }
    atomicwriter::FileSnapshot snapshot;
    QVector<QStringList> rows;
    if (!parseCsvFileWithEncoding(filePath, delimiter, expectedSnapshot, &snapshot, &rows, error)) {
        return false;
    }
    int colCount = maxCol + 1;
    if (!rows.isEmpty() && rows.first().size() > colCount) {
        colCount = rows.first().size();
    }
    QStringList newRow(colCount);
    for (const auto& entry : colValuesZeroBased) {
        newRow[entry.first] = entry.second;
    }
    int insertIdx = rows.size();
    if (insertAtOneBasedRow >= 1 && insertAtOneBasedRow <= static_cast<quint64>(rows.size()) + 1) {
        insertIdx = static_cast<int>(insertAtOneBasedRow - 1);
    }
    rows.insert(insertIdx, newRow);

    const QString serialized = serializeCsvRows(rows, delimiter);
    return atomicwriter::writeTextDocument(filePath, serialized, &snapshot, updatedSnapshot, error);
}

bool deleteCsvRowAtomically(const QString& filePath,
                            char delimiter,
                            quint64 oneBasedRow,
                            QString* error,
                            const atomicwriter::FileSnapshot* expectedSnapshot,
                            atomicwriter::FileSnapshot* updatedSnapshot)
{
    if (filePath.isEmpty() || oneBasedRow == 0) {
        if (error) *error = i18n::tr("删除行参数无效。");
        return false;
    }
    atomicwriter::FileSnapshot snapshot;
    QVector<QStringList> rows;
    if (!parseCsvFileWithEncoding(filePath, delimiter, expectedSnapshot, &snapshot, &rows, error)) {
        return false;
    }
    if (oneBasedRow > static_cast<quint64>(rows.size())) {
        if (error) *error = i18n::tr("目标行号超出表格总行数。");
        return false;
    }
    rows.removeAt(static_cast<int>(oneBasedRow - 1));

    const QString serialized = serializeCsvRows(rows, delimiter);
    return atomicwriter::writeTextDocument(filePath, serialized, &snapshot, updatedSnapshot, error);
}

bool updateCsvCellAtomically(const QString& filePath,
                             char delimiter,
                             quint64 oneBasedRow,
                             int zeroBasedCol,
                             const QString& newValue,
                             QString* error,
                             const atomicwriter::FileSnapshot* expectedSnapshot,
                             atomicwriter::FileSnapshot* updatedSnapshot)
{
    if (zeroBasedCol < 0) {
        if (error) *error = i18n::tr("单元格编辑参数无效。");
        return false;
    }
    return updateCsvCellsAtomically(
        filePath, delimiter, oneBasedRow, {{zeroBasedCol, newValue}},
        error, expectedSnapshot, updatedSnapshot);
}

bool applyCsvBatchEditsAtomically(const QString& filePath,
                                  char delimiter,
                                  const BatchTableEdit& batch,
                                  QString* error,
                                  const atomicwriter::FileSnapshot* expectedSnapshot,
                                  atomicwriter::FileSnapshot* updatedSnapshot)
{
    if (filePath.isEmpty()) {
        if (error) *error = i18n::tr("目标表格文件路径不能为空。");
        return false;
    }
    if (batch.isEmpty()) {
        if (expectedSnapshot && updatedSnapshot) {
            *updatedSnapshot = *expectedSnapshot;
        }
        return true;
    }
    atomicwriter::FileSnapshot snapshot;
    QVector<QStringList> rows;
    if (!parseCsvFileWithEncoding(filePath, delimiter, expectedSnapshot, &snapshot, &rows, error)) {
        return false;
    }

    int baseColCount = rows.isEmpty() ? 0 : rows.first().size();
    for (auto it = batch.cellUpdates.cbegin(); it != batch.cellUpdates.cend(); ++it) {
        const quint64 r = it.key();
        if (r == 0 || r > static_cast<quint64>(rows.size())) {
            if (error) *error = i18n::tr("批量保存时目标行号超出表格总行数。");
            return false;
        }
        QStringList& targetRow = rows[static_cast<int>(r - 1)];
        for (const auto& entry : it.value()) {
            if (entry.first < 0) {
                if (error) *error = i18n::tr("单元格列索引无效。");
                return false;
            }
            while (targetRow.size() <= entry.first) {
                targetRow.append(QString());
            }
            targetRow[entry.first] = entry.second;
            if (entry.first + 1 > baseColCount) {
                baseColCount = entry.first + 1;
            }
        }
    }

    QSet<quint64> deletedSet;
    for (quint64 r : batch.deletedRows1Based) {
        if (r == 0 || r > static_cast<quint64>(rows.size())) {
            if (error) *error = i18n::tr("批量删除时目标行号超出表格总行数。");
            return false;
        }
        deletedSet.insert(r);
    }

    QHash<quint64, QVector<QStringList>> insertsBefore;
    QVector<QStringList> trailingInserts;
    for (const auto& ins : batch.insertedRows) {
        int colCount = baseColCount;
        for (const auto& cv : ins.second) {
            if (cv.first < 0) {
                if (error) *error = i18n::tr("插入行列索引无效。");
                return false;
            }
            if (cv.first + 1 > colCount) colCount = cv.first + 1;
        }
        QStringList newRow(colCount);
        for (const auto& cv : ins.second) {
            newRow[cv.first] = cv.second;
        }
        if (ins.first >= 1 && ins.first <= static_cast<quint64>(rows.size())) {
            insertsBefore[ins.first].append(std::move(newRow));
        } else {
            trailingInserts.append(std::move(newRow));
        }
    }

    QVector<QStringList> outRows;
    outRows.reserve(rows.size() + batch.insertedRows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const quint64 origRow1 = static_cast<quint64>(i + 1);
        const auto insIt = insertsBefore.constFind(origRow1);
        if (insIt != insertsBefore.constEnd()) {
            for (const QStringList& newRow : insIt.value()) {
                outRows.append(newRow);
            }
        }
        if (!deletedSet.contains(origRow1)) {
            outRows.append(rows.at(i));
        }
    }
    for (const QStringList& newRow : trailingInserts) {
        outRows.append(newRow);
    }

    const QString serialized = serializeCsvRows(outRows, delimiter);
    return atomicwriter::writeTextDocument(filePath, serialized, &snapshot, updatedSnapshot, error);
}

} // namespace tablecompare
