#ifndef BFC_EXTERNALCONVERTERDIALOG_H
#define BFC_EXTERNALCONVERTERDIALOG_H

#include "externalconverter.h"

#include <QDialog>
#include <QVector>

class QLabel;
class QPushButton;
class QTableWidget;

namespace comparetask { class AsyncTaskHost; }

class ExternalConverterDialog : public QDialog {
    Q_OBJECT

public:
    explicit ExternalConverterDialog(QWidget* parent = nullptr);

    QVector<externalconverter::Rule> rules() const;

private slots:
    void addRuleRow();
    void removeSelectedRows();
    void testSelectedRule();
    void saveAndAccept();

private:
    void appendRow(const externalconverter::Rule& rule);
    QVector<externalconverter::Rule> collectRules() const;

    QTableWidget* table_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QPushButton* testBtn_ = nullptr;
    comparetask::AsyncTaskHost* taskHost_ = nullptr;
};

#endif // BFC_EXTERNALCONVERTERDIALOG_H
