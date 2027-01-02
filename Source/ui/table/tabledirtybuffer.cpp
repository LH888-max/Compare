#include "tabledirtybuffer.h"

#include <algorithm>

void TableDirtyBuffer::clear()
{
    undoStack_.clear();
    redoStack_.clear();
    cellOverrides_.clear();
    cellOrigRows_.clear();
    deletedRows_.clear();
    insertedRows_.clear();
}

void TableDirtyBuffer::pushCellEdit(bool rightSide,
                                    bool isEqual,
                                    int rowIndex,
                                    quint64 origRow1Based,
                                    int logicalCol,
                                    const QString& oldValue,
                                    const QString& newValue)
{
    if (rowIndex < 0 || logicalCol < 0 || oldValue == newValue) {
        return;
    }
    Operation op;
    op.kind = OpKind::CellEdit;
    op.rightSide = rightSide;
    op.isEqual = isEqual;
    op.rowIndex = rowIndex;
    op.origRow1Based = origRow1Based;
    op.logicalCol = logicalCol;
    op.oldValue = oldValue;
    op.newValue = newValue;
    if (undoStack_.size() >= kMaxUndoDepth) {
        undoStack_.removeFirst();
    }
    undoStack_.append(std::move(op));
    redoStack_.clear();
    rebuildOverlay();
}

void TableDirtyBuffer::pushRowDelete(bool rightSide,
                                     bool isEqual,
                                     int rowIndex,
                                     quint64 origRow1Based)
{
    if (rowIndex < 0) {
        return;
    }
    Operation op;
    op.kind = OpKind::RowDelete;
    op.rightSide = rightSide;
    op.isEqual = isEqual;
    op.rowIndex = rowIndex;
    op.origRow1Based = origRow1Based;
    if (undoStack_.size() >= kMaxUndoDepth) {
        undoStack_.removeFirst();
    }
    undoStack_.append(std::move(op));
    redoStack_.clear();
    rebuildOverlay();
}

void TableDirtyBuffer::pushRowInsert(bool rightSide,
                                     bool isEqual,
                                     int rowIndex,
                                     quint64 insertAtOrigRow1Based,
                                     const QVector<QPair<int, QString>>& logicalColValues)
{
    if (rowIndex < 0 || logicalColValues.isEmpty()) {
        return;
    }
    Operation op;
    op.kind = OpKind::RowInsert;
    op.rightSide = rightSide;
    op.isEqual = isEqual;
    op.rowIndex = rowIndex;
    op.insertAtOrigRow1Based = insertAtOrigRow1Based;
    op.rowCells = logicalColValues;
    if (undoStack_.size() >= kMaxUndoDepth) {
        undoStack_.removeFirst();
    }
    undoStack_.append(std::move(op));
    redoStack_.clear();
    rebuildOverlay();
}

bool TableDirtyBuffer::undo()
{
    if (undoStack_.isEmpty()) {
        return false;
    }
    Operation op = undoStack_.takeLast();
    if (redoStack_.size() >= kMaxUndoDepth) {
        redoStack_.removeFirst();
    }
    redoStack_.append(std::move(op));
    rebuildOverlay();
    return true;
}

bool TableDirtyBuffer::redo()
{
    if (redoStack_.isEmpty()) {
        return false;
    }
    Operation op = redoStack_.takeLast();
    if (undoStack_.size() >= kMaxUndoDepth) {
        undoStack_.removeFirst();
    }
    undoStack_.append(std::move(op));
    rebuildOverlay();
    return true;
}

bool TableDirtyBuffer::hasUnsavedChanges() const
{
    return !cellOverrides_.isEmpty() || !deletedRows_.isEmpty() || !insertedRows_.isEmpty();
}

bool TableDirtyBuffer::hasSideChanges(bool rightSide) const
{
    for (auto it = cellOverrides_.cbegin(); it != cellOverrides_.cend(); ++it) {
        if (it.key().rightSide == rightSide) return true;
    }
    for (auto it = deletedRows_.cbegin(); it != deletedRows_.cend(); ++it) {
        if (it.key().rightSide == rightSide) return true;
    }
    for (auto it = insertedRows_.cbegin(); it != insertedRows_.cend(); ++it) {
        if (it.key().rightSide == rightSide) return true;
    }
    return false;
}

int TableDirtyBuffer::pendingChangeCount() const
{
    return cellOverrides_.size() + deletedRows_.size() + insertedRows_.size();
}

std::optional<QString> TableDirtyBuffer::cellOverride(bool rightSide, bool isEqual, int rowIndex, int logicalCol) const
{
    const auto it = cellOverrides_.constFind(TableOverlayCellKey{rightSide, isEqual, rowIndex, logicalCol});
    if (it == cellOverrides_.cend()) return std::nullopt;
    return it.value();
}

bool TableDirtyBuffer::isRowDeleted(bool rightSide, bool isEqual, int rowIndex) const
{
    return deletedRows_.contains(TableOverlayRowKey{rightSide, isEqual, rowIndex});
}

bool TableDirtyBuffer::isRowInserted(bool rightSide, bool isEqual, int rowIndex) const
{
    return insertedRows_.contains(TableOverlayRowKey{rightSide, isEqual, rowIndex});
}

std::optional<QString> TableDirtyBuffer::insertedCell(bool rightSide, bool isEqual, int rowIndex, int logicalCol) const
{
    const auto it = insertedRows_.constFind(TableOverlayRowKey{rightSide, isEqual, rowIndex});
    if (it == insertedRows_.cend()) return std::nullopt;
    return it.value().cells.value(logicalCol);
}

bool TableDirtyBuffer::isCellDirty(bool rightSide, bool isEqual, int rowIndex, int logicalCol) const
{
    const TableOverlayRowKey rk{rightSide, isEqual, rowIndex};
    if (deletedRows_.contains(rk) || insertedRows_.contains(rk)) return true;
    return cellOverrides_.contains(TableOverlayCellKey{rightSide, isEqual, rowIndex, logicalCol});
}

bool TableDirtyBuffer::isRowDirty(bool rightSide, bool isEqual, int rowIndex) const
{
    const TableOverlayRowKey rk{rightSide, isEqual, rowIndex};
    if (deletedRows_.contains(rk) || insertedRows_.contains(rk)) return true;
    for (auto it = cellOverrides_.cbegin(); it != cellOverrides_.cend(); ++it) {
        if (it.key().rightSide == rightSide && it.key().isEqual == isEqual && it.key().rowIndex == rowIndex) {
            return true;
        }
    }
    return false;
}

void TableDirtyBuffer::rebuildOverlay()
{
    cellOverrides_.clear();
    cellOrigRows_.clear();
    deletedRows_.clear();
    insertedRows_.clear();

    for (const Operation& op : std::as_const(undoStack_)) {
        const TableOverlayRowKey rk{op.rightSide, op.isEqual, op.rowIndex};
        if (op.kind == OpKind::CellEdit) {
            auto insIt = insertedRows_.find(rk);
            if (insIt != insertedRows_.end()) {
                insIt->cells.insert(op.logicalCol, op.newValue);
            } else {
                const TableOverlayCellKey ck{op.rightSide, op.isEqual, op.rowIndex, op.logicalCol};
                cellOverrides_.insert(ck, op.newValue);
                cellOrigRows_.insert(ck, op.origRow1Based);
            }
        } else if (op.kind == OpKind::RowInsert) {
            deletedRows_.remove(rk);
            auto& entry = insertedRows_[rk];
            entry.insertAtOrigRow1Based = op.insertAtOrigRow1Based;
            for (const auto& cv : op.rowCells) {
                entry.cells.insert(cv.first, cv.second);
            }
        } else if (op.kind == OpKind::RowDelete) {
            if (insertedRows_.contains(rk)) {
                // Deleting a pending-inserted row simply cancels the pending insertion
                insertedRows_.remove(rk);
            } else if (op.origRow1Based > 0) {
                deletedRows_.insert(rk, op.origRow1Based);
                for (auto it = cellOverrides_.begin(); it != cellOverrides_.end();) {
                    if (it.key().rightSide == op.rightSide
                        && it.key().isEqual == op.isEqual
                        && it.key().rowIndex == op.rowIndex) {
                        cellOrigRows_.remove(it.key());
                        it = cellOverrides_.erase(it);
                    } else {
                        ++it;
                    }
                }
            }
        }
    }
}

tablecompare::BatchTableEdit TableDirtyBuffer::buildBatchForSide(
    bool rightSide,
    const std::function<int(int logicalCol)>& physicalColMapper) const
{
    tablecompare::BatchTableEdit batch;
    if (!physicalColMapper) {
        return batch;
    }

    for (auto it = cellOverrides_.cbegin(); it != cellOverrides_.cend(); ++it) {
        if (it.key().rightSide != rightSide) continue;
        const quint64 origRow = cellOrigRows_.value(it.key(), 0);
        const int physCol = physicalColMapper(it.key().logicalCol);
        if (origRow > 0 && physCol >= 0) {
            batch.cellUpdates[origRow].append({physCol, it.value()});
        }
    }

    for (auto it = deletedRows_.cbegin(); it != deletedRows_.cend(); ++it) {
        if (it.key().rightSide != rightSide) continue;
        if (it.value() > 0) {
            batch.deletedRows1Based.append(it.value());
        }
    }
    std::sort(batch.deletedRows1Based.begin(), batch.deletedRows1Based.end());
    batch.deletedRows1Based.erase(
        std::unique(batch.deletedRows1Based.begin(), batch.deletedRows1Based.end()),
        batch.deletedRows1Based.end());

    struct PendingIns {
        quint64 insertAt = 0;
        int orderTie = 0;
        QVector<QPair<int, QString>> physCells;
    };
    QVector<PendingIns> pendingIns;
    for (auto it = insertedRows_.cbegin(); it != insertedRows_.cend(); ++it) {
        if (it.key().rightSide != rightSide) continue;
        PendingIns item;
        item.insertAt = it.value().insertAtOrigRow1Based;
        item.orderTie = it.key().rowIndex;
        for (auto cit = it.value().cells.cbegin(); cit != it.value().cells.cend(); ++cit) {
            const int phys = physicalColMapper(cit.key());
            if (phys >= 0) {
                item.physCells.append({phys, cit.value()});
            }
        }
        if (!item.physCells.isEmpty()) {
            pendingIns.append(std::move(item));
        }
    }
    std::sort(pendingIns.begin(), pendingIns.end(), [](const PendingIns& a, const PendingIns& b) {
        if (a.insertAt != b.insertAt) return a.insertAt < b.insertAt;
        return a.orderTie < b.orderTie;
    });
    for (auto& item : pendingIns) {
        batch.insertedRows.append({item.insertAt, std::move(item.physCells)});
    }
    return batch;
}
