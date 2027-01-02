#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include "apptheme_tokens.h"

#include <QDialog>
#include <QVector>

class ColorSwatchWidget;
class QCheckBox;
class QComboBox;
class QEvent;
class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QStackedWidget;
class QTableWidget;
class SettingsIntegrationPage;

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget* parent = 0);
    ~SettingsDialog() override;

signals:
    void languageRestartRequested();

public slots:
    void accept() override;
    void reject() override;

protected:
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void saveAppearanceSettings();
    void saveFormatSettings();
    void savePaletteAndShortcuts();
    void resetFormatChecks();
    void refreshSessionDefaultsTable();
    void updateFontPreview();
    void checkShortcutConflicts();
    bool previewPaletteDark() const;
    void refreshPaletteSwatches();
    void reloadFromPreferences();
    void rollbackLivePreview(bool synchronousNotify);
    void openPalettePicker(int index);
    void ensureFontFamiliesLoaded();
    static const QVector<apptheme::DiffColorRole>& orderedDiffRoles();

    QListWidget* navList_;
    QLineEdit* navSearchEdit_ = nullptr;
    QStringList navKeywords_;
    apptheme::Mode initialThemeMode_ = apptheme::Mode::System;
    apptheme::AccentMode initialAccentMode_ = apptheme::AccentMode::Brand;
    bool livePreviewActive_ = false;
    bool reloadingPreferences_ = false;
    QStackedWidget* pageStack_;
    QComboBox* themeCombo_;
    QComboBox* accentCombo_;
    QComboBox* languageCombo_ = nullptr;
    QCheckBox* smoothScrollCheck_ = nullptr;
    QCheckBox* classicMenuCheck_ = nullptr;
    QCheckBox* singleInstanceCheck_ = nullptr;
    QCheckBox* autoReloadCheck_ = nullptr;
    QComboBox* startupCombo_;
    QComboBox* monoFamilyCombo_;
    bool fontFamiliesLoaded_ = false;
    QSlider* monoSizeSlider_;
    QLabel* monoSizeLabel_;
    QPlainTextEdit* fontPreview_;
    QVector<QCheckBox*> formatChecks_;
    QVector<QLineEdit*> formatMaskEdits_;
    QVector<QString> formatIds_;
    QTableWidget* defaultsTable_ = nullptr;
    QPushButton* clearAllDefaultsBtn_ = nullptr;
    QVector<QColor> pendingDiffColorsLight_;
    QVector<QColor> pendingDiffColorsDark_;
    bool paletteDirtyLight_ = false;
    bool paletteDirtyDark_ = false;
    QVector<QPushButton*> paletteSwatches_;
    QVector<ColorSwatchWidget*> paletteColorPreviews_;
    QTableWidget* shortcutTable_ = nullptr;
    QVector<QKeySequenceEdit*> shortcutEdits_;
    QVector<QString> shortcutIds_;
    QLabel* shortcutConflictLabel_ = nullptr;
    SettingsIntegrationPage* integrationPage_ = nullptr;
};

#endif // SETTINGSDIALOG_H
