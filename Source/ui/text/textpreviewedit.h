#ifndef BFC_TEXTPREVIEWEDIT_H
#define BFC_TEXTPREVIEWEDIT_H

#include "textwindowreader.h"

#include <QIcon>
#include <QMap>
#include <QPlainTextEdit>
#include <QSet>
#include <QString>
#include <QVector>
#include <QWidget>

#include <functional>

class QMenu;
class QToolButton;
class TextPreviewEdit;

class LineArea : public QWidget {
public:
    LineArea(TextPreviewEdit* editor, const QString& objectName);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    TextPreviewEdit* editor_;
};

class TextPreviewEdit : public QPlainTextEdit {
public:
    struct CopyMarker {
        int blockNumber;
        int differenceRow;
        bool enabled;
        QString toolTip;
    };

    TextPreviewEdit(const QString& lineNumberObjectName,
                    const QString& copyButtonObjectName,
                    Qt::ArrowType copyArrow,
                    QWidget* parent);

    void setEmptySide(bool empty);
    int lineWidth() const;
    void setLineNumbers(bool visible);
    void setSourceLines(const QVector<quint64>& sourceLines);
    void setShowLineEndings(bool visible);
    bool showLineEndings() const;
    void setLineEndings(const QVector<quint8>& endings, quint8 defaultEnding);
    quint8 lineEndingAt(int blockNumber) const;
    void setLayoutChangedHandler(const std::function<void()>& handler);
    quint64 sourceLineAt(int blockNumber) const;
    int blockForSourceLine(quint64 sourceLine) const;
    void setBookmarks(const QMap<int, quint64>& bookmarks);
    void setBookmarkToggleHandler(const std::function<void(quint64)>& handler);
    void setAlignLines(const QSet<quint64>& lines);
    void setPendingAlignSourceRange(quint64 firstLine, quint64 lastLine);
    void setPendingAlignTargetMode(bool active);
    void setEscapeHandler(const std::function<bool()>& handler);
    quint64 maximumSourceLine() const;
    void setAlignHandler(const std::function<bool(quint64)>& handler);
    void setVisibleBlocks(const QVector<bool>& visibleBlocks);
    void setFoldHandler(const std::function<void(int)>& handler);
    void setContextMenuHook(const std::function<void(QMenu*, int)>& hook);
    int foldedCount(int blockNumber) const;
    bool expandFoldAt(int blockNumber);
    void setCopyHandler(const std::function<void(int)>& handler);
    void setFocusHandler(const std::function<void()>& handler);
    void setCopyAction(int blockNumber, bool enabled, const QString& toolTip);
    void setCopyActions(const QVector<CopyMarker>& markers);
    void setCopyName(const QString& name);
    QToolButton* copyButton() const;
    void placeCopy();

    int blockCenterY(int blockNumber) const;
    int blockTopY(int blockNumber) const;
    int blockBottomY(int blockNumber) const;
    bool blockVerticalSpan(int firstBlock, int lastBlock, int* topY, int* bottomY,
                           bool* hasValidBlock = nullptr) const;
    bool visibleBlockRange(int* firstOut, int* lastOut) const;
    void paintLineArea(QPaintEvent* event);
    void handleLineAreaClick(const QPoint& pos);
    void handleLineAreaHover(const QPoint& pos);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void setLineWidth();

    LineArea* lineNumberArea_;
    QToolButton* copyButton_;
    QString copyName_;
    QString copyAccessibleName_;
    QIcon copyIcon_;
    QVector<QToolButton*> extraCopyButtons_;
    QVector<CopyMarker> copyMarkers_;
    QVector<quint64> sourceLines_;
    QVector<int> foldedRunLengths_;
    QMap<int, quint64> bookmarks_;
    QSet<quint64> manualAlignmentLines_;
    std::function<void(int)> foldActivated_;
    std::function<void(int)> copyActivated_;
    std::function<bool(quint64)> manualAlignmentTargetActivated_;
    std::function<void(quint64)> bookmarkToggleActivated_;
    std::function<bool()> escapeHandler_;
    std::function<void()> focusActivated_;
    std::function<void(QMenu*, int)> contextMenuHook_;
    std::function<void()> layoutChanged_;
    QVector<quint8> lineEndings_;
    quint64 cachedMaxSourceLine_ = 0;
    quint64 pendingAlignSourceFirst_ = 0;
    quint64 pendingAlignSourceLast_ = 0;
    int hoveredAlignBlock_ = -1;
    int lastLineAreaWidth_ = -1;
    quint8 defaultLineEnding_ = textwindow::LineEndingNone;
    bool showLineEndings_ = false;
    bool lineNumbersVisible_ = true;
    bool emptySide_ = false;
    bool pendingAlignTargetMode_ = false;
};

#endif // BFC_TEXTPREVIEWEDIT_H
