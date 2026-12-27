#ifndef BFC_VIRTUALTEXTPANE_H
#define BFC_VIRTUALTEXTPANE_H

#include "pagedtextindex.h"
#include "pagedtextpatch.h"
#include "textcomparer.h"
#include "virtualtextpainter.h"

#include <QAbstractScrollArea>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include <memory>

class VirtualTextPane : public QAbstractScrollArea {
    Q_OBJECT

public:
    explicit VirtualTextPane(bool rightSide, QWidget* parent = nullptr);
    ~VirtualTextPane() override;

    bool isRightSide() const { return rightSide_; }
    void setPlaceholderText(const QString& text);
    QString placeholderText() const { return placeholderText_; }

    void setSource(const std::shared_ptr<textwindow::PagedTextIndex>& source);
    void setPatchLayer(const std::shared_ptr<textwindow::PagedTextPatch>& patch);
    void clearSource();
    std::shared_ptr<textwindow::PagedTextIndex> source() const { return source_; }
    std::shared_ptr<textwindow::PagedTextPatch> patchLayer() const { return patch_; }

    quint64 displayTotalLines() const;
    bool readDisplayLine(quint64 lineIndex0, textwindow::PagedLineInfo* out) const;
    bool isDisplayLinePatched(quint64 lineIndex0) const;
    quint64 displayByteOffsetForLine(quint64 lineIndex0) const;
    void notifyPatchChanged();

    void setDifferences(const QVector<textcompare::TextDifference>* differences,
                        const textcompare::TextCompareOptions& options);
    void clearDifferences();
    const QVector<textcompare::TextDifference>* differences() const { return differences_; }
    const textcompare::TextCompareOptions& compareOptions() const { return options_; }
    const QVector<virtualtext::LineDiffTag>& lineDiffTags() const { return lineDiffTags_; }

    void setCurrentDiffRow(int row);
    int currentDiffRow() const { return currentDiffRow_; }

    void setSearchHighlight(quint64 lineIndex0, int col, int length);
    void clearSearchHighlight();
    bool hasSearchHighlight() const { return searchLen_ > 0; }
    quint64 searchHighlightLine() const { return searchLine_; }
    int searchHighlightCol() const { return searchCol_; }
    int searchHighlightLen() const { return searchLen_; }

    void scrollToLine(quint64 lineIndex0, bool center = true);
    void scrollToByteOffset(quint64 byteOffset, bool center = true);
    void setFirstVisibleLineExternal(quint64 lineIndex0);
    void setHorizontalScrollExternal(int px);

    quint64 firstVisibleLine() const { return firstLine_; }
    int visibleLineCount() const;
    int lineHeight() const;
    int gutterWidth() const;
    quint64 topByteOffset() const;
    quint64 visibleByteSpan() const;

    quint64 cursorLine() const { return cursorLine_; }
    int cursorCol() const { return cursorCol_; }
    bool hasSelection() const;
    void normalizedSelection(quint64* startLine, int* startCol,
                             quint64* endLine, int* endCol) const;
    QString copySelectionToClipboard();
    void selectAllBounded();

    virtualtext::PainterCache* painterCache() { return &painterCache_; }

signals:
    void scrolledVertical(quint64 firstLine0);
    void scrolledHorizontal(int px);
    void cursorMoved(quint64 line1, int col1, quint64 byteOffset);
    void focused();
    void diffRowClicked(int diffRow);
    void findRequested();
    void goToLineRequested();
    void openBinaryOffsetRequested(quint64 offset);
    void fontZoomRequested(int steps);
    void copyFeedback(const QString& message);
    void adoptCurrentDiffRequested(bool leftToRight);
    void undoRequested();
    void redoRequested();
    void saveRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void updateScrollBars();
    void applyFirstLine(quint64 newFirstLine, bool emitSignal);
    void syncVerticalBarFromFirstLine();
    void hitTestPoint(const QPoint& pos, quint64* lineOut, int* colOut) const;
    void ensureCursorVisible();
    void emitCursorPosition();
    void refreshMaxLineWidthEstimate();
    int diffRowForLine(quint64 lineIndex0) const;

    bool rightSide_ = false;
    QString placeholderText_;
    std::shared_ptr<textwindow::PagedTextIndex> source_;
    std::shared_ptr<textwindow::PagedTextPatch> patch_;
    const QVector<textcompare::TextDifference>* differences_ = nullptr;
    textcompare::TextCompareOptions options_;
    QVector<virtualtext::LineDiffTag> lineDiffTags_;

    virtualtext::PainterCache painterCache_;
    quint64 firstLine_ = 0;
    bool updatingScrollBars_ = false;
    int maxLineWidthPx_ = 0;
    qreal wheelPixelRemainder_ = 0.0;

    int currentDiffRow_ = -1;
    quint64 searchLine_ = 0;
    int searchCol_ = 0;
    int searchLen_ = 0;

    quint64 anchorLine_ = 0;
    int anchorCol_ = 0;
    quint64 cursorLine_ = 0;
    int cursorCol_ = 0;
    bool mouseSelecting_ = false;
};

#endif // BFC_VIRTUALTEXTPANE_H
