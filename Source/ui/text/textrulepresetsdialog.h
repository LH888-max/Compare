#ifndef TEXTRULEPRESETSDIALOG_H
#define TEXTRULEPRESETSDIALOG_H

#include "textlexer.h"
#include "textrulepresets.h"

#include <QDialog>
#include <QString>
#include <QStringList>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;

struct TextRuleGrammarImportanceConfig {
    bool ignoreComments = false;
    bool ignoreStrings = false;
    bool ignoreNumbers = false;
    bool ignoreIdentifiers = false;
    bool ignorePreprocessor = false;
};

class TextRulePresetsDialog : public QDialog {
    Q_OBJECT

public:
    using GrammarImportanceConfig = TextRuleGrammarImportanceConfig;

    explicit TextRulePresetsDialog(const QString& currentPatterns,
                                   QWidget* parent = nullptr,
                                   const GrammarImportanceConfig& grammar = GrammarImportanceConfig(),
                                   textlexer::Language language = textlexer::Language::Cpp);

    QString resultPatternString() const;
    GrammarImportanceConfig grammarConfig() const;

private slots:
    void onPresetSelectionChanged();
    void onPresetCheckChanged();
    void updateLivePreview();

private:
    QStringList collectActivePatterns() const;
    unsigned int currentGrammarMask() const;

    textlexer::Language language_ = textlexer::Language::Cpp;
    QVector<textcompare::UnimportantRulePreset> presets_;
    QCheckBox* ignoreCommentsCheck_ = nullptr;
    QCheckBox* ignoreStringsCheck_ = nullptr;
    QCheckBox* ignoreNumbersCheck_ = nullptr;
    QCheckBox* ignoreIdentifiersCheck_ = nullptr;
    QCheckBox* ignorePreprocessorCheck_ = nullptr;
    QListWidget* presetList_ = nullptr;
    QLabel* descLabel_ = nullptr;
    QLineEdit* customPatternsEdit_ = nullptr;
    QPlainTextEdit* sampleInputEdit_ = nullptr;
    QLabel* matchSummaryLabel_ = nullptr;
};

#endif // TEXTRULEPRESETSDIALOG_H
