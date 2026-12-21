#ifndef BFC_FOLDERALIGNOVERRIDEDIALOG_H
#define BFC_FOLDERALIGNOVERRIDEDIALOG_H

#include "folderalignoverride.h"

#include <QDialog>
#include <QVector>

class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

class FolderAlignOverrideDialog : public QDialog {
    Q_OBJECT

public:
    explicit FolderAlignOverrideDialog(const QVector<foldercompare::AlignmentOverrideRule>& rules,
                                       QWidget* parent = nullptr);

    QVector<foldercompare::AlignmentOverrideRule> rules() const;

private slots:
    void addRuleRow();
    void removeSelectedRows();
    void moveSelectedRow(int delta);
    void updateTestPreview();
    void validateAndAccept();

private:
    void appendRow(const foldercompare::AlignmentOverrideRule& rule);
    QVector<foldercompare::AlignmentOverrideRule> collectRules() const;

    QTableWidget* table_ = nullptr;
    QLineEdit* testInputEdit_ = nullptr;
    QLabel* testResultLabel_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QPushButton* okButton_ = nullptr;
};

#endif // BFC_FOLDERALIGNOVERRIDEDIALOG_H
