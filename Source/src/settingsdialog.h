#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <QDialog>
#include <QVector>

class QCheckBox;

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget* parent = 0);

public slots:
    void accept() override;

private:
    void saveFormatSettings();
    void resetFormatChecks();

    QVector<QCheckBox*> formatChecks_;
    QVector<QString> formatIds_;
};

#endif // SETTINGSDIALOG_H
