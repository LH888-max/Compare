#ifndef BFC_SESSIONFOLDERRULESDIALOG_H
#define BFC_SESSIONFOLDERRULESDIALOG_H

#include "sessionfoldertree.h"

#include <QDialog>
#include <QString>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;

class SessionFolderRulesDialog final : public QDialog {
    Q_OBJECT

public:
    explicit SessionFolderRulesDialog(const QString& folderPath,
                                      QWidget* parent = nullptr);

    sessionfoldertree::FolderRuleConfig configuredRules() const;
    bool cleared() const { return cleared_; }

private:
    void populateFromConfig(const sessionfoldertree::FolderRuleConfig& own,
                            const sessionfoldertree::FolderRuleConfig& parentEff);
    void clearAllFields();

    QString folderPath_;
    sessionfoldertree::FolderRuleConfig originalOwn_;
    bool cleared_ = false;

    QLabel* inheritedSummaryLabel_ = nullptr;
    QCheckBox* includePatternsCheck_ = nullptr;
    QLineEdit* includePatternsEdit_ = nullptr;
    QCheckBox* excludePatternsCheck_ = nullptr;
    QLineEdit* excludePatternsEdit_ = nullptr;
    QComboBox* includeHiddenCombo_ = nullptr;
    QComboBox* exactContentCombo_ = nullptr;
    QComboBox* ignoreWhitespaceCombo_ = nullptr;
    QComboBox* ignoreCaseCombo_ = nullptr;
    QComboBox* ignoreCommentsCombo_ = nullptr;
    QCheckBox* ignoreRegexCheck_ = nullptr;
    QLineEdit* ignoreRegexEdit_ = nullptr;
    QCheckBox* numericToleranceCheck_ = nullptr;
    QDoubleSpinBox* numericToleranceSpin_ = nullptr;
    QPushButton* clearBtn_ = nullptr;
};

#endif // BFC_SESSIONFOLDERRULESDIALOG_H
