#include "xlsx_table_adapter.h"

#include "atomicdocumentwriter.h"
#include "i18n.h"
#include "tablecomparer.h"

#include <QBuffer>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QVector>

#include "xlsxcellformula.h"
#include "xlsxdocument.h"
#include "xlsxworksheet.h"

#include <memory>

namespace xlsxcompare {

namespace {

constexpr quint64 kMaxBatchXlsxBytes = 64ull * 1024ull * 1024ull;

void writeStringOrFormula(QXlsx::Worksheet* ws, int row1, int col1, const QString& val,
                          const QXlsx::Format& fmt = QXlsx::Format())
{
    if (!ws || row1 < 1 || col1 < 1) return;
    if (val.startsWith(QLatin1Char('='))) {
        ws->writeFormula(row1, col1, QXlsx::CellFormula(val.mid(1)), fmt);
    } else if (val.isEmpty()) {
        ws->writeBlank(row1, col1, fmt);
    } else {
        ws->writeString(row1, col1, val, fmt);
    }
}

void copyCellToRow(QXlsx::Worksheet* ws, int dstRow, int col, const std::shared_ptr<QXlsx::Cell>& cell)
{
    if (!ws || !cell) return;
    const QXlsx::Format fmt = cell->format();
    if (cell->hasFormula()) {
        ws->writeFormula(dstRow, col, cell->formula(), fmt);
    } else if (!cell->value().isValid() || cell->value().isNull()) {
        ws->writeBlank(dstRow, col, fmt);
    } else if (cell->cellType() == QXlsx::Cell::BooleanType) {
        ws->writeBool(dstRow, col, cell->value().toBool(), fmt);
    } else if (cell->cellType() == QXlsx::Cell::NumberType) {
        ws->writeNumeric(dstRow, col, cell->value().toDouble(), fmt);
    } else if (cell->cellType() == QXlsx::Cell::DateType) {
        ws->write(dstRow, col, cell->value(), fmt);
    } else {
        ws->writeString(dstRow, col, cell->value().toString(), fmt);
    }
}

} // namespace

bool applyXlsxBatchEdits(const QString& xlsxPath,
                         const QString& sheetName,
                         int originRow,
                         int originCol,
                         const tablecompare::BatchTableEdit& batch,
                         const atomicwriter::FileSnapshot* expectedSnapshot,
                         atomicwriter::FileSnapshot* updatedSnapshot,
                         QString* error)
{
    if (!isXlsxPath(xlsxPath)) {
        if (error) *error = i18n::tr("仅支持对 .xlsx 工作簿执行批量编辑写回。");
        return false;
    }
    if (batch.isEmpty()) {
        if (expectedSnapshot && updatedSnapshot) {
            *updatedSnapshot = *expectedSnapshot;
        }
        return true;
    }
    const QFileInfo info(xlsxPath);
    if (!info.exists() || !info.isFile()) {
        if (error) *error = i18n::tr("XLSX 文件不存在：") + xlsxPath;
        return false;
    }
    if (info.size() > static_cast<qint64>(kMaxBatchXlsxBytes)) {
        if (error) *error = i18n::tr("XLSX 文件超过 64 MiB 安全编辑上限，已保护原文件不修改。");
        return false;
    }
    atomicwriter::FileSnapshot snapshot;
    if (expectedSnapshot && expectedSnapshot->valid) {
        if (!atomicwriter::verifySnapshotUnchanged(*expectedSnapshot, error)) return false;
        snapshot = *expectedSnapshot;
    } else if (!atomicwriter::captureSnapshot(xlsxPath, &snapshot, error, kMaxBatchXlsxBytes)) {
        return false;
    }

    QByteArray rawBytes;
    if (!atomicwriter::readBoundedFile(xlsxPath, static_cast<qint64>(kMaxBatchXlsxBytes), &rawBytes, error)) {
        return false;
    }
    QBuffer readBuf(&rawBytes);
    if (!readBuf.open(QIODevice::ReadOnly)) {
        if (error) *error = i18n::tr("无法读取 XLSX 工作簿缓冲。");
        return false;
    }
    auto document = std::make_unique<QXlsx::Document>(&readBuf);
    if (!document || !document->load()) {
        if (error) *error = i18n::tr("无法解析 XLSX 工作簿：") + xlsxPath;
        return false;
    }

    const QStringList names = document->sheetNames();
    const QString targetSheet = sheetName.trimmed().isEmpty()
        ? (names.isEmpty() ? QString() : names.first())
        : sheetName.trimmed();
    const int sheetIdx = names.indexOf(targetSheet);
    if (sheetIdx < 0 || !document->selectSheet(targetSheet) || !document->currentWorksheet()) {
        if (error) *error = i18n::tr("XLSX 工作表不存在：") + targetSheet;
        return false;
    }

    QXlsx::Worksheet* oldWs = document->currentWorksheet();
    // Fast path: cell-only edits without row insertion/deletion preserve styles & merges in-place
    if (batch.insertedRows.isEmpty() && batch.deletedRows1Based.isEmpty()) {
        for (auto it = batch.cellUpdates.cbegin(); it != batch.cellUpdates.cend(); ++it) {
            const int wsRow = originRow + static_cast<int>(it.key()) - 1;
            for (const auto& entry : it.value()) {
                const int wsCol = originCol + entry.first;
                const auto existing = oldWs->cellAt(wsRow, wsCol);
                writeStringOrFormula(oldWs, wsRow, wsCol, entry.second,
                                     existing ? existing->format() : QXlsx::Format());
            }
        }
    } else {
        int maxRow = 0;
        int maxCol = 0;
        const QVector<QXlsx::CellLocation> cells = oldWs->getFullCells(&maxRow, &maxCol);
        const QList<QXlsx::CellRange> merges = oldWs->mergedCells();
        QVector<double> colWidths;
        colWidths.reserve(maxCol);
        for (int c = 1; c <= maxCol; ++c) colWidths.append(oldWs->columnWidth(c));

        QSet<int> deletedWsRows;
        for (quint64 r : batch.deletedRows1Based) {
            const int wsRow = originRow + static_cast<int>(r) - 1;
            if (wsRow >= 1) deletedWsRows.insert(wsRow);
        }

        // Map cell edits by worksheet 1-based row -> (wsCol1 -> val)
        QHash<int, QHash<int, QString>> cellOverrides;
        for (auto it = batch.cellUpdates.cbegin(); it != batch.cellUpdates.cend(); ++it) {
            const int wsRow = originRow + static_cast<int>(it.key()) - 1;
            for (const auto& entry : it.value()) {
                cellOverrides[wsRow].insert(originCol + entry.first, entry.second);
            }
        }

        // Group row insertions by target worksheet 1-based row
        QHash<int, QVector<QVector<QPair<int, QString>>>> insertsBeforeWsRow;
        QVector<QVector<QPair<int, QString>>> trailingInserts;
        for (const auto& ins : batch.insertedRows) {
            QVector<QPair<int, QString>> wsCols;
            wsCols.reserve(ins.second.size());
            for (const auto& cv : ins.second) {
                wsCols.append({originCol + cv.first, cv.second});
            }
            const int wsTarget = originRow + static_cast<int>(ins.first) - 1;
            if (wsTarget >= 1 && wsTarget <= maxRow) {
                insertsBeforeWsRow[wsTarget].append(std::move(wsCols));
            } else {
                trailingInserts.append(std::move(wsCols));
            }
        }

        // Group existing cells by worksheet row
        QHash<int, QVector<QXlsx::CellLocation>> cellsByRow;
        for (const QXlsx::CellLocation& loc : cells) {
            if (loc.cell) cellsByRow[loc.row].append(loc);
        }

        QString tmpName = QStringLiteral("__bfc_batch_tmp");
        for (int suffix = 0; names.contains(tmpName); ++suffix) {
            tmpName = QStringLiteral("__bfc_batch_tmp_%1").arg(suffix);
        }
        if (!document->insertSheet(sheetIdx, tmpName) || !document->selectSheet(tmpName)) {
            if (error) *error = i18n::tr("无法重建 XLSX 工作表以执行批量保存。");
            return false;
        }
        QXlsx::Worksheet* newWs = document->currentWorksheet();
        for (int c = 1; c <= colWidths.size(); ++c) {
            if (colWidths.at(c - 1) > 0.0) newWs->setColumnWidth(c, c, colWidths.at(c - 1));
        }

        QHash<int, int> oldToNewRow;
        int outRow = 1;
        const int rowLimit = qMax(maxRow, originRow);
        for (int oldRow = 1; oldRow <= rowLimit; ++oldRow) {
            const auto insIt = insertsBeforeWsRow.constFind(oldRow);
            if (insIt != insertsBeforeWsRow.constEnd()) {
                for (const auto& newRowCols : insIt.value()) {
                    for (const auto& cv : newRowCols) {
                        writeStringOrFormula(newWs, outRow, cv.first, cv.second);
                    }
                    ++outRow;
                }
            }
            if (deletedWsRows.contains(oldRow)) {
                continue;
            }
            oldToNewRow.insert(oldRow, outRow);
            const auto ovIt = cellOverrides.constFind(oldRow);
            QSet<int> writtenCols;
            if (const auto rowIt = cellsByRow.constFind(oldRow); rowIt != cellsByRow.constEnd()) {
                for (const QXlsx::CellLocation& loc : rowIt.value()) {
                    if (ovIt != cellOverrides.constEnd() && ovIt->contains(loc.col)) {
                        writeStringOrFormula(newWs, outRow, loc.col, ovIt->value(loc.col),
                                             loc.cell ? loc.cell->format() : QXlsx::Format());
                        writtenCols.insert(loc.col);
                    } else {
                        copyCellToRow(newWs, outRow, loc.col, loc.cell);
                    }
                }
            }
            if (ovIt != cellOverrides.constEnd()) {
                for (auto cit = ovIt->cbegin(); cit != ovIt->cend(); ++cit) {
                    if (!writtenCols.contains(cit.key())) {
                        writeStringOrFormula(newWs, outRow, cit.key(), cit.value());
                    }
                }
            }
            ++outRow;
        }
        for (const auto& newRowCols : trailingInserts) {
            for (const auto& cv : newRowCols) {
                writeStringOrFormula(newWs, outRow, cv.first, cv.second);
            }
            ++outRow;
        }

        for (const QXlsx::CellRange& mr : merges) {
            if (!mr.isValid()) continue;
            int newFirst = -1;
            int newLast = -1;
            for (int r = mr.firstRow(); r <= mr.lastRow(); ++r) {
                const auto mapped = oldToNewRow.constFind(r);
                if (mapped != oldToNewRow.constEnd()) {
                    if (newFirst < 0) newFirst = mapped.value();
                    newLast = mapped.value();
                }
            }
            if (newFirst >= 1 && newLast >= newFirst && (newLast > newFirst || mr.lastColumn() > mr.firstColumn())) {
                newWs->mergeCells(QXlsx::CellRange(newFirst, mr.firstColumn(), newLast, mr.lastColumn()));
            }
        }

        if (!document->deleteSheet(targetSheet) || !document->renameSheet(tmpName, targetSheet)) {
            if (error) *error = i18n::tr("无法替换目标 XLSX 工作表。");
            return false;
        }
    }

    QBuffer writeBuf;
    if (!writeBuf.open(QIODevice::WriteOnly) || !document->saveAs(&writeBuf)) {
        if (error) *error = i18n::tr("无法序列化修改后的 XLSX 工作簿：") + xlsxPath;
        return false;
    }
    writeBuf.close();
    return atomicwriter::writeBytes(xlsxPath, writeBuf.data(), &snapshot, updatedSnapshot, error);
}

} // namespace xlsxcompare
