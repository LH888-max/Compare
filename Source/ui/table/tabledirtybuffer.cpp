#include "tabledirtybuffer.h"

#include <algorithm>

void TableDirtyBuffer::clear()
{
    undoStack_.clear();
    redoStack_.clear();
    baseOverlay_.clear();
    overlay_.clear();
}

void TableDirtyBuffer::clearSide(bool rightSide)
{
    const auto eraseSideOverlay = [rightSide](OverlayState& st) {
        for (auto it = st.cellOverrides.begin(); it != st.cellOverrides.end();) {
            if (it.key().rightSide == rightSide) {
                st.cellOrigRows.remove(it.key());
                it = st.cellOverrides.erase(it);
            } else {
                ++it;
            }
        }
        for (auto it = st.deletedRows.begin(); it != st.deletedRows.end();) {
            if (it.key().rightSide == rightSide) it = st.deletedRows.erase(it);
            else ++it;
        }
        for (auto it = st.insertedRows.begin(); it != st.insertedRows.end();) {
            if (it.key().rightSide == rightSide) it = st.insertedRows.erase(it);
            else ++it;
        }
    };
    eraseSideOverlay(baseOverlay_);
    undoStack_.erase(std::remove_if(undoStack_.begin(), undoStack_.end(),
                                    [rightSide](const Operation& op) { return op.rightSide == rightSide; }),
                     undoStack_.end());
    redoStack_.erase(std::remove_if(redoStack_.begin(), redoStack_.end(),
                                    [rightSide](const Operation& op) { return op.rightSide == rightSide; }),
                     redoStack_.end());
    rebuildOverlay();
}

void TableDirtyBuffer::appendUndoOperation(Operation op)
{
    if (undoStack_.size() >= kMaxUndoDepth) {
        applyOperation(undoStack_.takeFirst(), &baseOverlay_);
    }
    undoStack_.append(std::move(op));
    redoStack_.clear();
    rebuildOverlay();
}

void TableDirtyBuffer::pushCellEdit(bool rightSide,
                                    bool isEqual,
                                    int rowIndex,
                                    quint64 origRow1Based,
                                    int logicalCol,
                                    const QString& oldValue,
                                    const QString& newValue)
{
    if (rowIndex < 0 || logicalCol < 0) {
        return;
    }
    const bool restoringDeleted = isRowDeleted(rightSide, isEqual, rowIndex);
    if (!restoringDeleted && oldValue == newValue) {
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
    appendUndoOperation(std::move(op));
}

void TableDirtyBuffer::pushRowReplace(bool rightSide,
                                      bool isEqual,
                                      int rowIndex,
                                      quint64 origRow1Based,
                                      const QVector<QPair<int, QString>>& logicalColValues)
{
    if (rowIndex < 0 || origRow1Based == 0 || logicalColValues.isEmpty()) {
        return;
    }
    Operation op;
    op.kind = OpKind::RowReplace;
    op.rightSide = rightSide;
    op.isEqual = isEqual;
    op.rowIndex = rowIndex;
    op.origRow1Based = origRow1Based;
    op.rowCells = logicalColValues;
    appendUndoOperation(std::move(op));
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
    appendUndoOperation(std::move(op));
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
    appendUndoOperation(std::move(op));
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
        applyOperation(undoStack_.takeFirst(), &baseOverlay_);
    }
    undoStack_.append(std::move(op));
    rebuildOverlay();
    return true;
}

bool TableDirtyBuffer::hasUnsavedChanges() const
{
    return !overlay_.cellOverrides.isEmpty() || !overlay_.deletedRows.isEmpty() || !overlay_.insertedRows.isEmpty();
}

bool TableDirtyBuffer::hasSideChanges(bool rightSide) const
{
    for (auto it = overlay_.cellOverrides.cbegin(); it != overlay_.cellOverrides.cend(); ++it) {
        if (it.key().rightSide == rightSide) return true;
    }
    for (auto it = overlay_.deletedRows.cbegin(); it != overlay_.deletedRows.cend(); ++it) {
        if (it.key().rightSide == rightSide) return true;
    }
    for (auto it = overlay_.insertedRows.cbegin(); it != overlay_.insertedRows.cend(); ++it) {
        if (it.key().rightSide == rightSide) return true;
    }
    return false;
}

int TableDirtyBuffer::pendingChangeCount() const
{
    return overlay_.cellOverrides.size() + overlay_.deletedRows.size() + overlay_.insertedRows.size();
}

std::optional<QString> TableDirtyBuffer::cellOverride(bool rightSide, bool isEqual, int rowIndex, int logicalCol) const
{
    const auto it = overlay_.cellOverrides.constFind(TableOverlayCellKey{rightSide, isEqual, rowIndex, logicalCol});
    if (it == overlay_.cellOverrides.cend()) return std::nullopt;
    return it.value();
}

bool TableDirtyBuffer::isRowDeleted(bool rightSide, bool isEqual, int rowIndex) const
{
    return overlay_.deletedRows.contains(TableOverlayRowKey{rightSide, isEqual, rowIndex});
}

bool TableDirtyBuffer::isRowInserted(bool rightSide, bool isEqual, int rowIndex) const
{
    return overlay_.insertedRows.contains(TableOverlayRowKey{rightSide, isEqual, rowIndex});
}

std::optional<QString> TableDirtyBuffer::insertedCell(bool rightSide, bool isEqual, int rowIndex, int logicalCol) const
{
    const auto it = overlay_.insertedRows.constFind(TableOverlayRowKey{rightSide, isEqual, rowIndex});
    if (it == overlay_.insertedRows.cend()) return std::nullopt;
    return it.value().cells.value(logicalCol);
}

bool TableDirtyBuffer::isCellDirty(bool rightSide, bool isEqual, int rowIndex, int logicalCol) const
{
    const TableOverlayRowKey rk{rightSide, isEqual, rowIndex};
    if (overlay_.deletedRows.contains(rk) || overlay_.insertedRows.contains(rk)) return true;
    return overlay_.cellOverrides.contains(TableOverlayCellKey{rightSide, isEqual, rowIndex, logicalCol});
}

bool TableDirtyBuffer::isRowDirty(bool rightSide, bool isEqual, int rowIndex) const
{
    const TableOverlayRowKey rk{rightSide, isEqual, rowIndex};
    if (overlay_.deletedRows.contains(rk) || overlay_.insertedRows.contains(rk)) return true;
    for (auto it = overlay_.cellOverrides.cbegin(); it != overlay_.cellOverrides.cend(); ++it) {
        if (it.key().rightSide == rightSide && it.key().isEqual == isEqual && it.key().rowIndex == rowIndex) {
            return true;
        }
    }
    return false;
}

void TableDirtyBuffer::applyOperation(const Operation& op, OverlayState* state)
{
    if (!state) return;
    const TableOverlayRowKey rk{op.rightSide, op.isEqual, op.rowIndex};
    if (op.kind == OpKind::CellEdit) {
        state->deletedRows.remove(rk);
        auto insIt = state->insertedRows.find(rk);
        if (insIt != state->insertedRows.end()) {
            insIt->cells.insert(op.logicalCol, op.newValue);
        } else {
            const TableOverlayCellKey ck{op.rightSide, op.isEqual, op.rowIndex, op.logicalCol};
            state->cellOverrides.insert(ck, op.newValue);
            state->cellOrigRows.insert(ck, op.origRow1Based);
        }
    } else if (op.kind == OpKind::RowReplace) {
        state->deletedRows.remove(rk);
        auto insIt = state->insertedRows.find(rk);
        if (insIt != state->insertedRows.end()) {
            for (const auto& cv : op.rowCells) {
                insIt->cells.insert(cv.first, cv.second);
            }
        } else {
            for (const auto& cv : op.rowCells) {
                const TableOverlayCellKey ck{op.rightSide, op.isEqual, op.rowIndex, cv.first};
                state->cellOverrides.insert(ck, cv.second);
                state->cellOrigRows.insert(ck, op.origRow1Based);
            }
        }
    } else if (op.kind == OpKind::RowInsert) {
        state->deletedRows.remove(rk);
        auto& entry = state->insertedRows[rk];
        entry.insertAtOrigRow1Based = op.insertAtOrigRow1Based;
        for (const auto& cv : op.rowCells) {
            entry.cells.insert(cv.first, cv.second);
        }
    } else if (op.kind == OpKind::RowDelete) {
        if (state->insertedRows.contains(rk)) {
            state->insertedRows.remove(rk);
        } else if (op.origRow1Based > 0) {
            state->deletedRows.insert(rk, op.origRow1Based);
            for (auto it = state->cellOverrides.begin(); it != state->cellOverrides.end();) {
                if (it.key().rightSide == op.rightSide
                    && it.key().isEqual == op.isEqual
                    && it.key().rowIndex == op.rowIndex) {
                    state->cellOrigRows.remove(it.key());
                    it = state->cellOverrides.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }
}

void TableDirtyBuffer::rebuildOverlay()
{
    overlay_ = baseOverlay_;
    for (const Operation& op : std::as_const(undoStack_)) {
        applyOperation(op, &overlay_);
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

    for (auto it = overlay_.cellOverrides.cbegin(); it != overlay_.cellOverrides.cend(); ++it) {
        if (it.key().rightSide != rightSide) continue;
        const quint64 origRow = overlay_.cellOrigRows.value(it.key(), 0);
        const int physCol = physicalColMapper(it.key().logicalCol);
        if (origRow > 0 && physCol >= 0) {
            batch.cellUpdates[origRow].append({physCol, it.value()});
        }
    }

    for (auto it = overlay_.deletedRows.cbegin(); it != overlay_.deletedRows.cend(); ++it) {
        if (it.key().rightSide != rightSide) continue;
        if (it.value() > 0) {
            batch.deletedRows1Based.append(it.value());
        }
    }

    for (auto it = overlay_.insertedRows.cbegin(); it != overlay_.insertedRows.cend(); ++it) {
        if (it.key().rightSide != rightSide) continue;
        QVector<QPair<int, QString>> physCells;
        physCells.reserve(it.value().cells.size());
        for (auto cit = it.value().cells.cbegin(); cit != it.value().cells.cend(); ++cit) {
            const int physCol = physicalColMapper(cit.key());
            if (physCol >= 0) {
                physCells.append({physCol, cit.value()});
            }
        }
        if (!physCells.isEmpty()) {
            batch.insertedRows.append({it.value().insertAtOrigRow1Based, std::move(physCells)});
        }
    }
    return batch;
}
