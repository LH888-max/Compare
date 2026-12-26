#ifndef TEXTALIGNCONTROLLER_H
#define TEXTALIGNCONTROLLER_H

#include "textalignmap.h"
#include "textcomparer.h"
#include "textincrementaldiff.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QTextCursor>
#include <QTextEdit>
#include <QVector>

#include <functional>

class TextPreviewEdit;

namespace comparetask {
class AsyncTaskHost;
}

class TextAlignController final : public QObject {
    Q_OBJECT

public:
    struct RecompareOutput {
        QVector<int> diffBlocksA;
        QVector<int> diffBlocksB;
        bool aligned = false;
    };

    explicit TextAlignController(TextPreviewEdit* leftPreview,
                                 TextPreviewEdit* rightPreview,
                                 QObject* parent = nullptr);
    ~TextAlignController() override;

    void setActive(bool active);
    bool isActive() const { return active_; }
    bool isSuppressingTracking() const { return suppressTracking_ || inUndoRedo_; }

    const textcompare::TextAlignMap& alignMap() const { return alignMap_; }

    void syncLinearFromEditors(bool resetHistory);
    void reset();
    void syncIncrementalBaseline(const QString& realLeft,
                                 const QString& realRight,
                                 const textcompare::TextCompareOptions& options,
                                 const textcompare::TextCompareResult& baseline);
    bool tryIncrementalRecompare(const QString& realLeft,
                                 const QString& realRight,
                                 const textcompare::TextCompareOptions& options,
                                 textcompare::IncrementalUpdateResult* out);

    QString realText(bool rightSide) const;
    int visualRowForSourceLine(bool rightSide, quint64 sourceLine) const;
    QList<QTextEdit::ExtraSelection> placeholderSelections(bool rightSide, bool dark) const;

    RecompareOutput applyCompareResult(const textcompare::TextCompareResult& result,
                                       bool allowPlaceholders,
                                       bool forceRebuildDocs,
                                       bool resetUndo);
    RecompareOutput applyCompareResultFromTexts(const QString& realLeft,
                                                const QString& realRight,
                                                const textcompare::TextCompareResult& result,
                                                bool allowPlaceholders,
                                                bool forceRebuildDocs,
                                                bool resetUndo);

    void requestAsyncRecompare(
        const QString& realLeft,
        const QString& realRight,
        const textcompare::TextCompareOptions& options,
        const std::function<void(const textcompare::TextCompareResult&)>& onDone);
    void cancelAsyncRecompare();
    void cancelAndWait();
    bool isAsyncRecomparing() const;

    void markSideSaved(bool rightSide);
    void swapSides(bool leftWasModified, bool rightWasModified);

    bool adoptHunk(int firstDiffRow,
                   int lastDiffRow,
                   const QVector<textcompare::TextDifference>& diffs,
                   const QVector<int>& diffBlocksA,
                   const QVector<int>& diffBlocksB,
                   bool leftToRight);
    int copySelectedLines(bool leftToRight);

    bool canUndo(bool rightSide) const;
    bool canRedo(bool rightSide) const;
    bool undo(bool rightSide);
    bool redo(bool rightSide);

signals:
    void statusHint(const QString& message);
    void undoRedoApplied(bool rightSide);
    void sourceLinesEdited(bool rightSide, quint64 startLine, int lineDelta);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct SideHistory {
        QHash<int, QVector<quint64>> undoStepLines;
        int lastUndoSteps = 0;
        int lastRedoSteps = 0;
        QVector<QString> realSnapshots;
        int snapshotIndex = 0;
        int savedSnapshotIndex = 0;
        QString lastStableReal;
        int lastNavDirection = 0;
    };

    static QVector<quint64> buildLinearLines(int blockCount);
    static void pruneRedoMapEntries(QHash<int, QVector<quint64>>& map, int keepUpToStep);

    TextPreviewEdit* editorFor(bool rightSide) const;
    void onDocumentContentsChange(bool rightSide, int pos, int charsRemoved, int charsAdded);
    void onCursorPositionChanged(bool rightSide);
    void ensureCursorOffPlaceholder(bool rightSide, int preferredDirection);
    bool isRowProtected(bool rightSide, int blockNumber) const;
    bool selectionTouchesProtected(bool rightSide, const QTextCursor& cursor) const;
    void copyRealSelectionToClipboard(bool rightSide);
    void resetSideHistory(bool rightSide, const QString& currentRealText);
    void recordFallbackBeforeRebuild(bool rightSide, const QString& currentRealText);
    void rewriteSidePreservingCursor(bool rightSide,
                                     const QString& displayText,
                                     const QVector<quint64>& newSourceLines,
                                     bool resetUndo,
                                     bool keepModified);
    void applyFallbackSnapshot(bool rightSide, const QString& targetRealText, bool modified);
    void launchAsyncWorker(
        quint64 generation,
        const QString& realLeft,
        const QString& realRight,
        const textcompare::TextCompareOptions& options,
        const std::function<void(const textcompare::TextCompareResult&)>& onDone);

    TextPreviewEdit* leftPreview_ = nullptr;
    TextPreviewEdit* rightPreview_ = nullptr;
    comparetask::AsyncTaskHost* recompareHost_ = nullptr;
    textcompare::TextAlignMap alignMap_;
    textcompare::IncrementalDiffSession incrementalSession_;
    SideHistory history_[2];
    quint64 recompareGen_ = 0;
    bool pendingAsync_ = false;
    QString pendingLeft_;
    QString pendingRight_;
    textcompare::TextCompareOptions pendingOptions_;
    std::function<void(const textcompare::TextCompareResult&)> pendingCallback_;
    bool active_ = false;
    bool suppressTracking_ = false;
    bool adjustingCursor_ = false;
    bool inUndoRedo_ = false;
};

#endif // TEXTALIGNCONTROLLER_H
