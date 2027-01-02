#ifndef TABLEGRIDVIEW_H
#define TABLEGRIDVIEW_H

#include "tablegridmodel.h"

#include <QWidget>

#include <memory>

class EmptyStateOverlay;
class QFrame;
class QLabel;
class QSplitter;
class QTableView;
class QToolButton;
class TableOverviewBar;

class TableGridView : public QWidget {
    Q_OBJECT

public:
    explicit TableGridView(QWidget* parent = nullptr);

    void setResults(const QVector<tablecompare::TableDifference>& differences,
                    const QVector<tablecompare::TableDifference>& equalRows,
                    const QStringList& headerA,
                    const QStringList& headerB,
                    const QVector<int>& rightColumnOrder,
                    const QSet<int>& ignoredColumns,
                    const QSet<int>& unimportantColumns,
                    bool leftEditable,
                    bool rightEditable,
                    const std::shared_ptr<tablecompare::TableTextArena>& arena = {});
    void clearResults();
    void setFilter(int filter);
    void setIgnoreMinorDifferences(bool ignore);
    void setSearchText(const QString& keyword);
    void setHighlightNullToken(bool enabled);
    void setEditHint(const QString& hint);
    void setBusy(bool busy);
    void setDirtyBuffer(const std::shared_ptr<TableDirtyBuffer>& buffer);
    void refreshDirtyOverlays();
    void setPendingDirtyCount(int count);

    void sortBySection(int section, Qt::SortOrder order, bool rightSide = false);
    void clearSort();
    int sortSection() const;
    Qt::SortOrder sortOrder() const;

    int rowCount() const;
    int totalRowsForMode() const;
    int dataColumnCount() const;
    int currentRow() const;
    int currentDataColumn() const;
    const tablecompare::TableDifference* differenceAtRow(int visualRow) const;
    std::optional<TableGridDataset::RowRef> rowRefAt(int visualRow) const;
    QString displayedCellValue(int visualRow, int dataCol, bool rightSide) const;
    quint64 computeInsertRowForSide(int visualRow, bool rightSide, bool hasHeader) const;
    QString headerFor(int logicalCol, bool rightSide) const;
    bool isColumnHidden(int dataCol) const;
    void setColumnHidden(int dataCol, bool hidden);
    QVector<int> hiddenDataColumns() const;
    void setHiddenDataColumns(const QSet<int>& hiddenDataCols);
    void showAllColumns();
    void showOnlyDiffColumns();
    QVector<int> dataColumnOrder() const;
    void setDataColumnOrder(const QVector<int>& dataOrder);
    bool moveDataColumn(int fromVisualDataIdx, int toVisualDataIdx);
    void resetColumnLayout();
    void setKeyColumns(const QSet<int>& keyDataCols);
    void setFreezeKeyColumns(bool enabled);
    bool isFreezeKeyColumnsEnabled() const { return freezeKeyColumns_; }
    int frozenColumnCount() const;
    bool beginInCellEdit(bool rightSide, int visualRow, int dataCol,
                         const QString& fullInitialText = QString());

    QList<int> differenceRows() const;
    QList<int> offscreenDiffColumns(bool rightOfViewport) const;
    bool jumpToDiffColumn(int direction);
    bool selectRow(int visualRow, bool focusChangedColumn = false);
    void selectFirstDifference();
    void selectNextDifference();
    void selectPreviousDifference();

    void showWriteError(const QString& message);
    void clearWriteError();

    QTableView* leftView() const { return leftView_; }
    QTableView* rightView() const { return rightView_; }
    QTableView* leftFrozenView() const { return leftFrozenView_; }
    QTableView* rightFrozenView() const { return rightFrozenView_; }
    TableGridModel* leftModel() const { return leftModel_; }
    TableGridModel* rightModel() const { return rightModel_; }
    QToolButton* copyCellLtoRButton() const { return copyCellLtoRButton_; }
    QToolButton* copyCellRtoLButton() const { return copyCellRtoLButton_; }
    QToolButton* copyRowLtoRButton() const { return copyRowLtoRButton_; }
    QToolButton* copyRowRtoLButton() const { return copyRowRtoLButton_; }
    QToolButton* freezeKeyColsButton() const { return freezeKeyColsButton_; }
    TableOverviewBar* overviewBar() const { return overviewBar_; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

signals:
    void cellEditRequested(bool rightSide,
                           int visualRow,
                           int dataCol,
                           const QString& newValue);
    void fullCellEditRequested(bool rightSide, int visualRow, int dataCol);
    void copyCellRequested(int visualRow, int dataCol, bool leftToRight);
    void copyRowRequested(int visualRow, bool leftToRight);
    void deleteRowRequested(int visualRow, bool rightSide);
    void ignoreColumnRequested(int dataCol);
    void toggleUnimportantColumnRequested(int dataCol, bool unimportant);
    void currentRowChanged(int visualRow);
    void headerMenuRequested(const QPoint& globalPos, bool rightSide, int dataColumn);
    void columnLayoutChanged();
    void saveEditsRequested();

private:
    void configurePane(QTableView* view, TableGridModel* model, bool rightSide);
    void configureFrozenPane(QTableView* mainView, QTableView* frozenView,
                             TableGridModel* model, bool rightSide);
    void handleHeaderSectionClicked(bool fromRight, int logicalIndex);
    void syncSortIndicators();
    void handleHeaderSectionMoved(bool fromRight, int logicalIndex, int oldVisualIndex, int newVisualIndex);
    void applyStoredColumnLayout();
    void refreshFrozenColumns();
    void updateFrozenGeometry();
    QList<int> effectiveFrozenModelColumns() const;
    void syncSelectionFrom(bool fromRight);
    void updateActionButtons();
    void showCellContextMenu(QTableView* sourceView, bool rightSide, const QPoint& pos);
    void copySelectionToClipboard(QTableView* view) const;
    void selectDifference(int direction);
    void applyDefaultColumnWidths();
    void applySampledRowHeights();
    void syncOverview();
    void syncOverviewViewport();
    void updateOffscreenDiffColumns();

    std::shared_ptr<TableGridDataset> dataset_;
    TableGridModel* leftModel_;
    TableGridModel* rightModel_;
    QWidget* actionBar_ = nullptr;
    QToolButton* copyCellLtoRButton_;
    QToolButton* copyCellRtoLButton_;
    QToolButton* copyRowLtoRButton_;
    QToolButton* copyRowRtoLButton_;
    QToolButton* prevDiffColButton_ = nullptr;
    QToolButton* nextDiffColButton_ = nullptr;
    QToolButton* freezeKeyColsButton_ = nullptr;
    QToolButton* saveEditsButton_ = nullptr;
    QLabel* editHintLabel_;
    QFrame* errorBanner_;
    QLabel* errorBannerLabel_;
    TableOverviewBar* overviewBar_ = nullptr;
    EmptyStateOverlay* emptyOverlay_ = nullptr;
    QSplitter* splitter_;
    QTableView* leftView_;
    QTableView* rightView_;
    QTableView* leftFrozenView_ = nullptr;
    QTableView* rightFrozenView_ = nullptr;
    QSet<int> keyDataColumns_;
    QSet<int> persistedHiddenDataCols_;
    QVector<int> userColumnOrder_;
    bool freezeKeyColumns_ = false;
    bool syncingScroll_ = false;
    bool syncingSelection_ = false;
    bool syncingResize_ = false;
    bool syncingMove_ = false;
    bool syncingSplitter_ = false;
    bool userDraggedSplitter_ = false;
};

#endif // TABLEGRIDVIEW_H
