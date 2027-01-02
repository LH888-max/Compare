#ifndef BFC_TABLEDIRTYBUFFER_H
#define BFC_TABLEDIRTYBUFFER_H

#include "tablecomparer.h"

#include <QHash>
#include <QPair>
#include <QSet>
#include <QString>
#include <QVector>

#include <functional>
#include <optional>

struct TableOverlayRowKey {
    bool rightSide = false;
    bool isEqual = false;
    int rowIndex = -1;

    bool operator==(const TableOverlayRowKey& o) const noexcept
    {
        return rightSide == o.rightSide && isEqual == o.isEqual && rowIndex == o.rowIndex;
    }
};

inline size_t qHash(const TableOverlayRowKey& k, size_t seed = 0) noexcept
{
    const quint64 packed = (static_cast<quint64>(k.rightSide ? 1 : 0) << 63)
        | (static_cast<quint64>(k.isEqual ? 1 : 0) << 62)
        | static_cast<quint64>(static_cast<quint32>(k.rowIndex));
    return ::qHash(packed, seed);
}

struct TableOverlayCellKey {
    bool rightSide = false;
    bool isEqual = false;
    int rowIndex = -1;
    int logicalCol = -1;

    bool operator==(const TableOverlayCellKey& o) const noexcept
    {
        return rightSide == o.rightSide && isEqual == o.isEqual
            && rowIndex == o.rowIndex && logicalCol == o.logicalCol;
    }
};

inline size_t qHash(const TableOverlayCellKey& k, size_t seed = 0) noexcept
{
    return ::qHash(TableOverlayRowKey{k.rightSide, k.isEqual, k.rowIndex}, seed)
        ^ (static_cast<size_t>(k.logicalCol) * 2654435761u);
}

// Single-source-of-truth in-memory edit buffer for TableComparePage:
// - Holds pending cell edits, row deletions, and row insertions
// - Provides full Ctrl+Z / Ctrl+Y undo/redo across all three operation types
// - Derives O(1) visual overlays directly from the active undo stack so UI & save never drift
class TableDirtyBuffer final {
public:
    enum class OpKind {
        CellEdit,
        RowReplace,
        RowDelete,
        RowInsert
    };

    struct Operation {
        OpKind kind = OpKind::CellEdit;
        bool rightSide = false;
        bool isEqual = false;
        int rowIndex = -1;
        quint64 origRow1Based = 0; // For CellEdit / RowReplace / RowDelete
        quint64 insertAtOrigRow1Based = 0; // For RowInsert
        int logicalCol = -1; // For CellEdit
        QString oldValue;
        QString newValue;
        QVector<QPair<int, QString>> rowCells; // For RowInsert / RowReplace
    };

    static constexpr int kMaxUndoDepth = 200;

    void clear();
    void clearSide(bool rightSide);

    void pushCellEdit(bool rightSide,
                      bool isEqual,
                      int rowIndex,
                      quint64 origRow1Based,
                      int logicalCol,
                      const QString& oldValue,
                      const QString& newValue);

    void pushRowReplace(bool rightSide,
                        bool isEqual,
                        int rowIndex,
                        quint64 origRow1Based,
                        const QVector<QPair<int, QString>>& logicalColValues);

    void pushRowDelete(bool rightSide,
                       bool isEqual,
                       int rowIndex,
                       quint64 origRow1Based);

    void pushRowInsert(bool rightSide,
                       bool isEqual,
                       int rowIndex,
                       quint64 insertAtOrigRow1Based,
                       const QVector<QPair<int, QString>>& logicalColValues);

    bool undo();
    bool redo();

    bool canUndo() const { return !undoStack_.isEmpty(); }
    bool canRedo() const { return !redoStack_.isEmpty(); }
    int undoDepth() const { return undoStack_.size(); }
    int redoDepth() const { return redoStack_.size(); }

    bool hasUnsavedChanges() const;
    bool hasSideChanges(bool rightSide) const;
    int pendingChangeCount() const;

    std::optional<QString> cellOverride(bool rightSide, bool isEqual, int rowIndex, int logicalCol) const;
    bool isRowDeleted(bool rightSide, bool isEqual, int rowIndex) const;
    bool isRowInserted(bool rightSide, bool isEqual, int rowIndex) const;
    std::optional<QString> insertedCell(bool rightSide, bool isEqual, int rowIndex, int logicalCol) const;
    bool isCellDirty(bool rightSide, bool isEqual, int rowIndex, int logicalCol) const;
    bool isRowDirty(bool rightSide, bool isEqual, int rowIndex) const;

    tablecompare::BatchTableEdit buildBatchForSide(
        bool rightSide,
        const std::function<int(int logicalCol)>& physicalColMapper) const;

private:
    struct InsertedRowOverlay {
        quint64 insertAtOrigRow1Based = 0;
        QHash<int, QString> cells;
    };

    struct OverlayState {
        QHash<TableOverlayCellKey, QString> cellOverrides;
        QHash<TableOverlayCellKey, quint64> cellOrigRows;
        QHash<TableOverlayRowKey, quint64> deletedRows;
        QHash<TableOverlayRowKey, InsertedRowOverlay> insertedRows;

        void clear()
        {
            cellOverrides.clear();
            cellOrigRows.clear();
            deletedRows.clear();
            insertedRows.clear();
        }
    };

    static void applyOperation(const Operation& op, OverlayState* state);
    void appendUndoOperation(Operation op);
    void rebuildOverlay();

    QVector<Operation> undoStack_;
    QVector<Operation> redoStack_;

    // Base overlay folds operations evicted past kMaxUndoDepth so unsaved edits are never dropped.
    OverlayState baseOverlay_;
    OverlayState overlay_;
};

#endif // BFC_TABLEDIRTYBUFFER_H
