#ifndef BFC_TABLECOLUMNRULESPANEL_H
#define BFC_TABLECOLUMNRULESPANEL_H

#include <QStringList>
#include <QWidget>

class QLineEdit;
class QPushButton;
class QSpinBox;
class QStandardItem;
class QStandardItemModel;
class QTableView;

// Visual BC5-style column management and header-mapping panel for TableComparePage.
// Stays bidirectionally synced with hidden backing controls so SessionRulesDialog
// snapshot/cancel, TableSheetCoordinator, and session persistence remain a single source of truth.
class TableColumnRulesPanel : public QWidget {
    Q_OBJECT

public:
    struct BackingControls {
        QSpinBox* keyColumnSpin = nullptr;
        QLineEdit* additionalKeyColumnsEdit = nullptr;
        QLineEdit* ignoredColumnsEdit = nullptr;
        QLineEdit* unimportantColumnsEdit = nullptr;
        QLineEdit* columnMappingEdit = nullptr;
        QLineEdit* columnRulesEdit = nullptr;
    };

    explicit TableColumnRulesPanel(const BackingControls& backing, QWidget* parent = nullptr);

    void setHeaders(const QStringList& headerA, const QStringList& headerB);
    void setControlsEnabled(bool enabled);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void loadColumnsFromBacking();
    void flushColumnsToBacking();
    void onColumnItemChanged(QStandardItem* item);
    void appendColumnRow(int colZeroBased, bool key, bool unimp, bool ignored, int kind,
                         const QString& tol, const QString& relTol = QString());
    void addNextColumnRow();
    void resetAllColumnRules();

    void loadMappingsFromBacking();
    void flushMappingsToBacking();
    void addMappingRow(const QString& leftCol = QString(), const QString& rightCol = QString(), bool beginEdit = false);
    void removeSelectedMappingRows();

    QString columnDisplayLabel(int colZeroBased) const;
    int desiredColumnCount() const;

    BackingControls backing_;
    QStringList headerA_;
    QStringList headerB_;
    int manualColumnCount_ = 0;

    QTableView* columnsTable_ = nullptr;
    QStandardItemModel* columnsModel_ = nullptr;
    QPushButton* addColBtn_ = nullptr;
    QPushButton* resetColsBtn_ = nullptr;

    QTableView* mappingTable_ = nullptr;
    QStandardItemModel* mappingModel_ = nullptr;
    QPushButton* addMapBtn_ = nullptr;
    QPushButton* removeMapBtn_ = nullptr;

    bool syncingCols_ = false;
    bool syncingMaps_ = false;
};

#endif // BFC_TABLECOLUMNRULESPANEL_H
