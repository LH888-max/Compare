#ifndef BFC_TEXTMERGEWIDGETS_H
#define BFC_TEXTMERGEWIDGETS_H

#include "textcomparer.h"

#include <QAbstractTableModel>
#include <QColor>
#include <QHash>
#include <QPlainTextEdit>
#include <QRect>
#include <QVector>
#include <QWidget>

class QEvent;
class QMouseEvent;
class QPaintEvent;
class QResizeEvent;

enum class MergeLineTag : quint8 {
    Normal = 0,
    LeftDiff = 1,
    BaseDiff = 2,
    RightDiff = 3,
    BothDiff = 4,
    Conflict = 5,
    Manual = 6,
    AutoMerged = 7
};

struct OutputLineMeta {
    MergeLineTag tag = MergeLineTag::Normal;
    int sectionIndex = -1;
    bool sectionFirstLine = false;
    bool clickable = false;
};

class MergeCodeEdit;

class MergeLineGutter : public QWidget {
    Q_OBJECT

public:
    explicit MergeLineGutter(MergeCodeEdit* editor);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    MergeCodeEdit* editor_;
};

class MergeCodeEdit : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit MergeCodeEdit(QWidget* parent = nullptr);

    void setSourceBarEnabled(bool enabled);
    bool sourceBarEnabled() const { return sourceBarEnabled_; }
    void setHasBaseSource(bool hasBase);
    bool hasBaseSource() const { return hasBaseSource_; }

    void setLineDiffTags(const QVector<MergeLineTag>& tags);
    void setInlineDiffRanges(const QHash<int, QVector<textcompare::InlineDifferenceRange>>& ranges);
    void setOutputLineMetas(const QVector<OutputLineMeta>& metas);
    int sectionIndexAtBlock(int blockNumber) const;
    int trackedSectionIndexAtBlock(int blockNumber) const;
    MergeLineTag outputTagAtBlock(int blockNumber) const;
    void setActiveHighlightRange(int startLine0, int endLine0);
    void setActiveCharRange(int startPos, int endPos);
    void clearActiveHighlight();
    void setProvenanceHighlight(int startLine0, int endLine0, int role);
    void clearProvenanceHighlight();
    int provenanceStartLine() const;
    int provenanceEndLine() const;
    int provenanceRole() const;
    bool visibleBlockRange(int* firstOut, int* lastOut) const;
    bool blockVerticalSpan(int firstBlock, int lastBlock, int* topY, int* bottomY,
                           bool* hasValidBlock = nullptr) const;
    QRect inlineConflictPillRect(int blockNumber, int choiceCode) const;
    int visibleInlineConflictPillCount() const;
    void setAnchorLines(const QVector<int>& lines0);
    void setSearchHighlight(int startPos, int endPos);
    void clearSearchHighlight();
    void refreshViewportHighlights();

    int gutterWidth() const;
    int lineNumberColumnWidth() const;
    int sourceBarColumnWidth() const { return 13; }
    QRect sourceBarCellRect(int blockNumber, int column) const;
    int hitTestBlock(int y) const;
    int hitTestSourceColumn(int x) const;
    MergeLineGutter* gutterWidget() const { return gutter_; }

    void paintGutter(QPaintEvent* event);
    void handleGutterHover(const QPoint& pos);
    void handleGutterPress(QMouseEvent* event);
    void handleGutterLeave();

signals:
    // column: 0 = Left, 1 = Base, 2 = Right, -1 = Cycle (clicked line number of clickable section)
    void gutterSourceClicked(int blockNumber, int column);
    void gutterContextMenuRequested(int blockNumber, const QPoint& globalPos);
    // choiceCode: 0 = Base, 1 = Left, 2 = Right, 3 = Both (L+R), 4 = Both (R+L)
    void conflictInlineActionClicked(int blockNumber, int choiceCode);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    struct InlinePillSpec {
        int choiceCode = 1;
        QString label;
        QRect rect;
    };

    QVector<InlinePillSpec> inlineConflictPillsForBlock(const QTextBlock& block, int topY, int lineH) const;
    bool hitTestInlineConflictPill(const QPoint& pos, int* blockOut, int* choiceOut, QString* tipOut) const;
    void updateGutterWidth();
    QColor diffTintFor(MergeLineTag tag, bool dark) const;
    QColor barColorFor(int col, bool dark) const;

    MergeLineGutter* gutter_;
    bool sourceBarEnabled_ = false;
    bool hasBaseSource_ = true;
    QVector<MergeLineTag> lineTags_;
    QHash<int, QVector<textcompare::InlineDifferenceRange>> inlineDiffRanges_;
    QVector<OutputLineMeta> outputMetas_;
    int activeStartLine_ = -1;
    int activeEndLine_ = -1;
    int activeCharStart_ = -1;
    int activeCharEnd_ = -1;
    int provenanceStartLine_ = -1;
    int provenanceEndLine_ = -1;
    int provenanceRole_ = -1;
    QVector<int> anchorLines_;
    int searchStartPos_ = -1;
    int searchEndPos_ = -1;
    int hoverBlock_ = -1;
    int hoverCol_ = -2;
    int hoverPillBlock_ = -1;
    int hoverPillChoice_ = -1;
};

#include <functional>

class QGridLayout;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSplitter;
class QWidget;

struct MergeConflictTableRow {
    int number = 0;
    quint64 baseStartLine = 0;
    quint64 baseEndLine = 0;
    int outputStartLine = 0;
    int outputEndLine = 0;
};

class MergeConflictTableModel final : public QAbstractTableModel {
    Q_OBJECT

public:
    explicit MergeConflictTableModel(QObject* parent = nullptr);

    void setRows(QVector<MergeConflictTableRow> rows);
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    QVector<MergeConflictTableRow> rows_;
};

namespace textmergewidgets {
QWidget* createPathField(const QString& badge,
                         const QString& toolTip,
                         QLineEdit* edit,
                         QPushButton* button,
                         QWidget* parent,
                         QWidget* extraControl = nullptr);
QWidget* createSourcePane(const QString& title,
                          QPlainTextEdit* editor,
                          QWidget* parent,
                          QWidget* headerTrailing = nullptr,
                          QWidget* headerExtra = nullptr,
                          QWidget* trailingWidget = nullptr);
void updatePathGridStretch(QGridLayout* pathLayout, QSplitter* sourceSplitter);
} // namespace textmergewidgets

#endif // BFC_TEXTMERGEWIDGETS_H
