#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <QDialog>
#include <QVector>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QSlider;
class QStackedWidget;

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget* parent = 0);

public slots:
    void accept() override;

private:
    void saveAppearanceSettings();
    void saveFormatSettings();
    void resetFormatChecks();
    void updateFontPreview();

    QListWidget* navList_;
    QStackedWidget* pageStack_;
    QComboBox* themeCombo_;
    QComboBox* accentCombo_;
    QComboBox* startupCombo_;
    QCheckBox* classicMenuCheck_;
    QComboBox* monoFamilyCombo_;
    QSlider* monoSizeSlider_;
    QLabel* monoSizeLabel_;
    QPlainTextEdit* fontPreview_;
    QVector<QCheckBox*> formatChecks_;
    QVector<QString> formatIds_;
};

#endif // SETTINGSDIALOG_H
