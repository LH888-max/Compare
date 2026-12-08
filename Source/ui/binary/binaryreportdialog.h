#ifndef BINARYREPORTDIALOG_H
#define BINARYREPORTDIALOG_H

#include "binaryreport.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QModelIndex;
class QSortFilterProxyModel;
class QTableView;

class BinaryReportDialog : public QDialog {
    Q_OBJECT

public:
    explicit BinaryReportDialog(const binaryreport::Data& data, QWidget* parent = 0);
    ~BinaryReportDialog() override;

signals:
    void differenceActivated(int index);

private slots:
    void applyFilter(int index);
    void activateCurrentDifference(const QModelIndex& index);
    void exportHtml();
    void exportJson();
    void exportCsv();
    void printPreview();
    void exportPdf();

private:
    void exportReport(const QString& extension, const QString& filter);

    binaryreport::Data data_;
    QComboBox* filterCombo_;
    QLabel* visibleCountLabel_;
    QSortFilterProxyModel* proxyModel_;
    QTableView* table_;
};

#endif // BINARYREPORTDIALOG_H
