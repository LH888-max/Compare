#ifndef PAIREDRESULTVIEW_H
#define PAIREDRESULTVIEW_H

#include <QList>
#include <QWidget>

class QAbstractItemModel;
class QLabel;
class QPushButton;
class QTableView;

class PairedResultView : public QWidget {
    Q_OBJECT

public:
    explicit PairedResultView(QWidget* parent = 0);

    void setModel(QAbstractItemModel* model);
    void setSideTitles(const QString& leftTitle, const QString& rightTitle);
    void setVisibleColumns(const QList<int>& leftColumns,
                           const QList<int>& rightColumns);
    void setDifferenceRole(int role);
    void setEmptyStateText(const QString& emptyStateText);
    void refreshNavigation();
    void selectFirstDifference();

    QTableView* leftView() const;
    QTableView* rightView() const;

signals:
    void rowActivated(int row, int column);

private slots:
    void selectPreviousDifference();
    void selectNextDifference();
    void updateNavigationLabel();

private:
    void selectDifference(int direction);
    QList<int> differenceRows() const;

    QLabel* leftTitle_;
    QLabel* rightTitle_;
    QLabel* navigationLabel_;
    QPushButton* previousButton_;
    QPushButton* nextButton_;
    QTableView* leftView_;
    QTableView* rightView_;
    QWidget* overview_;
    QAbstractItemModel* model_;
    int differenceRole_;
    bool resultAvailable_;
};

#endif // PAIREDRESULTVIEW_H
