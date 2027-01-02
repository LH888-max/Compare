#ifndef PAIREDRESULTVIEW_H
#define PAIREDRESULTVIEW_H

#include <QList>
#include <QWidget>

#include <functional>

class QAbstractItemModel;
class QLabel;
class QMenu;
class QPushButton;
class QSplitter;
class QTableView;
class ResponsiveCommandBar;

class PairedResultView : public QWidget {
    Q_OBJECT

public:
    static constexpr int BadgeRole = Qt::UserRole + 10;
    static constexpr int MissingSideRole = Qt::UserRole + 11;
    static constexpr int SpineSymbolRole = Qt::UserRole + 12;
    static constexpr int SpineKindRole = Qt::UserRole + 13;
    static constexpr int OverviewColorRole = Qt::UserRole + 14;
    using MenuHook = std::function<void(QMenu&, int row, int viewSide)>;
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
    void setEmptyText(const QString& emptyStateText);
    void setEmptyOverlayEnabled(bool enabled);
    void setResultAvailable(bool available);
    void setTotalDifferenceCount(int total);
    void refreshNavigation();
    void selectFirstDifference();
    bool selectRow(int row);
    void setMenuHook(MenuHook hook);
    void setBeforeNavigateHook(std::function<bool()> hook);
    void setCenterWidget(QWidget* widget);
    void setSplitRatio(int leftWeight, int rightWeight);
    void persistLayout(const QString& keyPrefix);
    void attachNav(ResponsiveCommandBar* bar);
    void setShortcutsEnabled(bool enabled);

    QPushButton* nextButton() const { return nextButton_; }
    QPushButton* previousButton() const { return previousButton_; }
    QLabel* positionLabel() const { return navigationLabel_; }
    QTableView* leftView() const;
    QTableView* rightView() const;
    QSplitter* splitter() const { return splitter_; }

signals:
    void rowActivated(int row, int column);

public slots:
    void selectPreviousDifference();
    void selectNextDifference();

private slots:
    void updateNavigationLabel();

private:
    void selectDifference(int direction);
    void rebuildDifferenceRows();
    const QList<int>& differenceRows() const;

    QWidget* navRow_;
    QWidget* titleRow_;
    QLabel* leftTitle_;
    QLabel* rightTitle_;
    QLabel* navigationLabel_;
    QPushButton* previousButton_;
    QPushButton* nextButton_;
    QTableView* leftView_;
    QTableView* rightView_;
    QSplitter* splitter_ = nullptr;
    QWidget* centerWidget_ = nullptr;
    QWidget* overview_;
    QAbstractItemModel* model_;
    MenuHook menuHook_;
    std::function<bool()> beforeNavigateHook_;
    QList<int> differenceRows_;
    int differenceRole_;
    int totalDifferenceCount_ = -1;
    bool resultAvailable_;
};

#endif // PAIREDRESULTVIEW_H
