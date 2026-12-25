#ifndef BFC_ARCHIVEPASSWORDDIALOG_H
#define BFC_ARCHIVEPASSWORDDIALOG_H

#include <QDialog>
#include <QString>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;

class ArchivePasswordDialog : public QDialog {
    Q_OBJECT

public:
    explicit ArchivePasswordDialog(const QString& archivePath,
                                   const QString& errorMessage = QString(),
                                   QWidget* parent = nullptr);
    ~ArchivePasswordDialog() override;

    QString password() const;

    static bool promptPassword(QWidget* parent,
                               const QString& archivePath,
                               const QString& errorMessage,
                               QString* passwordOut);

private:
    void clearSensitiveInput();

    QLabel* targetLabel_ = nullptr;
    QLabel* errorLabel_ = nullptr;
    QLineEdit* passwordEdit_ = nullptr;
    QCheckBox* revealCheck_ = nullptr;
    QPushButton* okButton_ = nullptr;
};

#endif // BFC_ARCHIVEPASSWORDDIALOG_H
