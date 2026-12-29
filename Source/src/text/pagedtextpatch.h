#ifndef BFC_PAGEDTEXTPATCH_H
#define BFC_PAGEDTEXTPATCH_H

#include "atomicdocumentwriter.h"
#include "pagedtextindex.h"

#include <QByteArray>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include <memory>

class QFile;

namespace textwindow {

class PagedTextPatch {
public:
    static constexpr qint64 kMaxAdoptionBlockBytes = 16ll * 1024ll * 1024ll;
    static constexpr int kMaxUndoDepth = 256;

    struct Piece {
        bool isPatched = false;
        quint64 origStartLine0 = 0;
        int patchIndex = -1;
        quint64 lineCount = 0;
    };

    PagedTextPatch() = default;

    void reset(const std::shared_ptr<PagedTextIndex>& base,
               const atomicwriter::FileSnapshot& snapshot = atomicwriter::FileSnapshot());
    void clear();

    bool isOpen() const { return base_ != nullptr && base_->isOpen(); }
    std::shared_ptr<PagedTextIndex> baseIndex() const { return base_; }
    const atomicwriter::FileSnapshot& snapshot() const { return snapshot_; }

    quint64 totalLines() const { return totalLines_; }
    bool isDirty() const { return editRevision_ != savedRevision_; }
    int activePatchedPieceCount() const;
    int pieceCount() const { return static_cast<int>(pieces_.size()); }
    quint64 patchMemoryBytes() const;

    bool canUndo() const { return !undoStack_.isEmpty(); }
    bool canRedo() const { return !redoStack_.isEmpty(); }
    bool undo();
    bool redo();

    bool readLine(quint64 virtualLine0, PagedLineInfo* out) const;
    bool isLinePatched(quint64 virtualLine0) const;
    quint64 byteOffsetForLine(quint64 virtualLine0) const;
    quint64 mapOriginalLineToVirtual(quint64 origLine0, bool* replacedOut = nullptr) const;

    bool readExactLinesForAdoption(quint64 virtualStartLine0,
                                   quint64 count,
                                   QVector<QString>* linesOut,
                                   QString* errorOut = nullptr) const;

    bool replaceLineRange(quint64 virtualStartLine0,
                          quint64 oldLineCount,
                          const QVector<QString>& newLines);

    QString copyRange(quint64 startLine0,
                      int startCol,
                      quint64 endLine0,
                      int endCol,
                      qint64 maxBytes = 8ll * 1024ll * 1024ll,
                      bool* truncatedOut = nullptr) const;

    bool writeAtomically(const QString& targetPath,
                         atomicwriter::FileSnapshot* updatedSnapshotOut = nullptr,
                         QString* errorOut = nullptr) const;

    quint8 defaultLineEndingKind() const { return defaultLineEndingKind_; }
    QByteArray defaultLineEndingBytes() const;

private:
    void rebuildPrefixIndex();
    int pieceIndexForVirtualLine(quint64 virtualLine0, quint64* localOffsetOut) const;
    void coalescePieces();
    bool readExactOriginalLine(quint64 origLine0,
                               QFile* reusableFile,
                               QString* lineOut,
                               qint64* budgetRem,
                               QString* errorOut) const;

    std::shared_ptr<PagedTextIndex> base_;
    atomicwriter::FileSnapshot snapshot_;
    QVector<Piece> pieces_;
    QVector<quint64> prefixLines_;
    QVector<QVector<QString>> patchBuffers_;
    QVector<QVector<Piece>> undoStack_;
    QVector<QVector<Piece>> redoStack_;
    quint64 totalLines_ = 0;
    quint64 editRevision_ = 0;
    quint64 savedRevision_ = 0;
    quint8 defaultLineEndingKind_ = LineEndingLf;
    bool origTrailingNewline_ = true;
};

} // namespace textwindow

#endif // BFC_PAGEDTEXTPATCH_H
