#ifndef HEXVIEWWIDGET_H
#define HEXVIEWWIDGET_H

#include "atomicdocumentwriter.h"
#include "filecomparer.h"
#include "hexviewpainter.h"

#include <QAbstractScrollArea>
#include <QByteArray>
#include <QDateTime>
#include <QPair>
#include <QPointer>
#include <QString>
#include <QVector>
#include <functional>

class Chunks;
class QFile;
class QIODevice;
class UndoStack;

class HexViewWidget : public QAbstractScrollArea {
    Q_OBJECT

public:
    explicit HexViewWidget(QWidget* parent = 0);
    ~HexViewWidget() override;

    void setPeerView(HexViewWidget* peer);
    void notifyPeerChanged();
    bool hasLoadedFile() const;
    quint64 availableLogicalBytes() const;

    void setFiles(const QString& path,
                  const QString& otherPath,
                  quint64 startOffset,
                  quint64 otherStartOffset,
                  quint64 compareLength);
    void clearView();
    void setLineBytes(int bytesPerLine);
    int bytesPerLine() const;
    void setShowAsciiColumn(bool visible);
    bool showAsciiColumn() const;
    void scrollOffset(quint64 logicalOffset);
    void ensureLogicalOffsetVisible(quint64 logicalOffset);
    void setFirstOffset(quint64 logicalOffset);
    quint64 firstOffset() const;
    void setFirstVisualLine(quint64 line);
    quint64 firstVisualLine() const;
    quint64 visibleByteCount() const;
    QString offsetText(quint64 absoluteOffset) const;
    void setCurrentRange(quint64 logicalOffset, quint64 length);
    void setSearchRange(quint64 absoluteOffset, quint64 length);
    void setBookmarks(const QVector<quint64>& logicalOffsets);
    const QVector<quint64>& bookmarks() const { return bookmarks_; }
    void setDifferenceRanges(const QVector<QPair<quint64, quint64> >& ranges);
    void setStaleDiffs(bool stale)
    {
        if (staleDiffs_ != stale) {
            staleDiffs_ = stale;
            if (viewport()) viewport()->update();
        }
    }
    bool staleDiffs() const { return staleDiffs_; }
    void setAlignmentRanges(const QVector<bincompare::DifferenceRange>& ranges,
                            quint64 startOffsetA,
                            quint64 startOffsetB,
                            bool isRightSide);
    void clearAlignmentRanges();
    bool hasAlignmentGaps() const;
    quint64 totalVisualBytes() const;
    quint64 logicalToVisualOffset(quint64 logicalOffset) const;
    bool visualToLogicalOffset(quint64 visualOffset,
                               quint64* logicalOut,
                               bool* isGapOut = nullptr,
                               quint64* peerLogicalOut = nullptr,
                               bool* peerIsGapOut = nullptr) const;
    void setDifferencesOnly(bool enabled);
    bool differencesOnly() const;
    bool replaceByte(quint64 logicalOffset, unsigned char value);
    bool replaceBytes(quint64 logicalOffset, const QByteArray& bytes);
    bool insertBytes(quint64 logicalOffset, const QByteArray& bytes);
    bool removeBytes(quint64 logicalOffset, quint64 length = 1);
    bool replaceRange(quint64 logicalOffset,
                      quint64 removeLength,
                      const QByteArray& replacement);
    bool undoEdit();
    bool redoEdit();
    bool canUndoEdit() const;
    bool canRedoEdit() const;
    using AsyncSaveWriter = std::function<bool(
        QIODevice&,
        const std::function<bool()>&,
        const std::function<void(qint64, qint64)>&)>;
    bool saveEdits(QString* error = 0);
    bool prepareAsyncSave(QString* targetPathOut,
                          AsyncSaveWriter* writerOut,
                          QString* error = nullptr,
                          atomicwriter::FileSnapshot* expectedSnapshotOut = nullptr) const;
    atomicwriter::FileSnapshot currentExpectedSnapshot() const;
    void completeAsyncSave();
    bool writeSnapshot(const QString& path, QString* error = 0) const;
    int editedByteCount() const;
    bool hasEdits() const;
    quint64 logicalFileSize() const;
    void selectLogicalOffset(quint64 logicalOffset);
    bool hasSelection() const;
    quint64 selectedLogicalOffset() const;
    quint64 selectionStart() const;
    quint64 selectionEnd() const;
    quint64 selectionLength() const;
    QByteArray readBytesAt(quint64 logicalOffset, int maxLength) const;
    bool lastSaveUsedInPlaceFastPath() const { return lastSaveInPlace_; }
    void setEditingEnabled(bool enabled);
    void releaseFileHandle();
    void setFileAccessSuspended(bool suspended);

signals:
    void firstOffsetChanged(quint64 logicalOffset);
    void firstVisualLineChanged(quint64 visualLine);
    void editStateChanged(bool modified);
    void contentsEdited();
    void selectionChanged(quint64 logicalOffset, quint64 length);
    void fontZoomRequested(int deltaSteps);
    void copyToOtherRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private slots:
    void verticalValueChanged(int value);

private:
    friend struct HexViewInteraction;
    friend struct HexViewPainter;
    static const int kScrollResolution = 1000000;

    struct DisplayBand {
        quint64 startLine;
        quint64 lineCount;
        quint64 displayStart;
    };

    struct AlignmentSpan {
        quint64 visualStart = 0;
        quint64 visualLength = 0;
        quint64 ownStart = 0;
        quint64 ownLength = 0;
        quint64 peerStart = 0;
        quint64 peerLength = 0;
        bool isDiff = false;
    };

    QByteArray readWindow(const QString& path, quint64 offset, int length,
                          bool applyEdits = false) const;
    QByteArray readOwnLogical(quint64 logicalOffset, int length) const;
    QByteArray readOtherLogical(quint64 otherLogicalOffset, int length) const;
    quint64 effectiveVisualBytes() const;
    quint64 physicalTotalLines() const;
    quint64 totalLines() const;
    quint64 visibleLines() const;
    quint64 maximumFirstLine() const;
    int yAtLine(quint64 line) const;
    quint64 lineAtY(int value) const;
    int offsetDigitsFor(quint64 absoluteOffset) const;
    int offsetDigits() const;
    int contentWidth() const;
    quint64 toLogicalLine(quint64 displayLine) const;
    quint64 toDisplayLine(quint64 logicalLine) const;
    void rebuildDifferenceBands();
    void updateScrollBars();
    void setFirstLine(quint64 line, bool notify);
    void clearEditState();
    void refreshLogicalSize();
    bool byteEdited(quint64 logicalOffset) const;
    bool hitTestByte(const QPoint& pos, quint64* logicalOut, bool* isAsciiOut) const;
    void emitSelectionChanged();
    int findAlignmentSpan(quint64 visualOffset) const;

    QPointer<HexViewWidget> peerView_;
    QString path_;
    QString otherPath_;
    quint64 startOffset_;
    quint64 otherStartOffset_;
    quint64 totalLogicalBytes_;
    quint64 totalVisualBytes_ = 0;
    quint64 otherAvailableBytes_;
    quint64 compareLengthLimit_;
    quint64 firstLine_;
    quint64 currentOffset_;
    quint64 currentLength_;
    quint64 searchOffset_;
    quint64 searchLength_;
    int bytesPerLine_;
    bool showAsciiColumn_ = true;
    QVector<QPair<quint64, quint64> > differenceRanges_;
    QVector<quint64> bookmarks_;
    QVector<AlignmentSpan> alignmentSpans_;
    bool hasAlignmentGaps_ = false;
    QVector<DisplayBand> displayBands_;
    bool differencesOnly_;
    QFile* sourceDevice_;
    QFile* otherDevice_;
    Chunks* chunks_;
    UndoStack* undoStack_;
    quint64 selectedLogicalOffset_;
    quint64 selectionAnchorOffset_ = 0;
    bool hasSelection_;
    bool asciiColumnActive_ = false;
    bool mouseSelecting_ = false;
    bool lengthMutated_ = false;
    bool lastSaveInPlace_ = false;
    int pendingHexNibble_;
    bool editingEnabled_;
    bool staleDiffs_ = false;
    qint64 loadedFileSize_ = -1;
    qint64 loadedFileMtimeMs_ = -1;
    QDateTime loadedFileModified_;
    int wheelDeltaRemainder_ = 0;
    HexPainterCachePtr painterCache_;
};

#endif // HEXVIEWWIDGET_H
