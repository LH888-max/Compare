#ifndef TEXTRULEPRESETSDIALOG_H
#define TEXTRULEPRESETSDIALOG_H

#include "textrulepresets.h"

#include <QDialog>
#include <QString>
#include <QStringList>

class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;

class TextRulePresetsDialog : public QDialog {
    Q_OBJECT

public:
    explicit TextRulePresetsDialog(const QString& currentPatterns,
                                   QWidget* parent = nullptr);

    QString resultPatternString() const;

private slots:
    void onPresetSelectionChanged();
    void onPresetCheckChanged();
    void updateLivePreview();

private:
    QStringList collectActivePatterns() const;

    QVector<textcompare::UnimportantRulePreset> presets_;
    QListWidget* presetList_ = nullptr;
    QLabel* descLabel_ = nullptr;
    QLineEdit* customPatternsEdit_ = nullptr;
    QPlainTextEdit* sampleInputEdit_ = nullptr;
    QLabel* matchSummaryLabel_ = nullptr;
};

#endif // TEXTRULEPRESETSDIALOG_H
