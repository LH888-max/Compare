#ifndef BFC_FOLDERBATCHRENAMEDIALOG_H
#define BFC_FOLDERBATCHRENAMEDIALOG_H

#include "foldercomparer.h"
#include "folderoperation.h"

#include <QDialog>
#include <QString>
#include <QVector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

class BatchRenameDialog final : public QDialog {
public:
    BatchRenameDialog(const QVector<foldercompare::FolderEntry>& entries,
                      bool onRight,
                      const QString& leftRoot,
                      const QString& rightRoot,
                      QWidget* parent);

    const folderoperation::Plan& plan() const { return plan_; }

private:
    void updatePreview();

    QVector<foldercompare::FolderEntry> entries_;
    bool onRight_ = false;
    QString leftRoot_;
    QString rightRoot_;
    folderoperation::Plan plan_;
    QLineEdit* findEdit_ = nullptr;
    QLineEdit* replaceEdit_ = nullptr;
    QLineEdit* prefixEdit_ = nullptr;
    QLineEdit* suffixEdit_ = nullptr;
    QCheckBox* regexCheck_ = nullptr;
    QCheckBox* caseCheck_ = nullptr;
    QCheckBox* includeExtCheck_ = nullptr;
    QCheckBox* numberCheck_ = nullptr;
    QComboBox* caseCombo_ = nullptr;
    QSpinBox* startSpin_ = nullptr;
    QSpinBox* widthSpin_ = nullptr;
    QTableWidget* previewTable_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QPushButton* cancelBtn_ = nullptr;
    QPushButton* acceptBtn_ = nullptr;
};

#endif // BFC_FOLDERBATCHRENAMEDIALOG_H
