#ifndef PAIREDRESULTVIEW_H
#define PAIREDRESULTVIEW_H

#include <QList>
#include <QWidget>

class QAbstractItemModel;
class QLabel;
class QPushButton;
class QTableView;
class ResponsiveCommandBar;

class PairedResultView : public QWidget {
    Q_OBJECT

public:
    static constexpr int BadgeRole = Qt::UserRole + 10;
    enum StatusBadge {
        NoBadge = 0,
        DiffBadge = 1,
        EqualBadge = 2,
        LeftBadge = 3,
        RightBadge = 4,
        WarnBadge = 5
    };

    explicit PairedResultView(QWidget* parent = 0);

    void setModel(QAbstractItemModel* model);
    void setSideTitles(const QString& leftTitle, const QString& rightTitle);
    void setVisibleColumns(const QList<int>& leftColumns,
                           const QList<int>& rightColumns);
    void setDifferenceRole(int role);
    void setEmptyText(const QString& emptyStateText);
    void refreshNavigation();
    void selectFirstDifference();
    bool selectRow(int row);
    void attachNav(ResponsiveCommandBar* bar);

    QPushButton* nextButton() const { return nextButton_; }
    QPushButton* previousButton() const { return previousButton_; }
    QLabel* positionLabel() const { return navigationLabel_; }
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

    QWidget* navRow_;
    QWidget* titleRow_;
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
