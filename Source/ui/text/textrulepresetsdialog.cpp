#include "textrulepresetsdialog.h"
#include "apptheme_tokens.h"
#include "preferencesbus.h"
#include "toggleswitch.h"
#include "i18n.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QSplitter>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QVBoxLayout>


TextRulePresetsDialog::TextRulePresetsDialog(const QString& currentPatterns,
                                             QWidget* parent,
                                             const GrammarImportanceConfig& grammar,
                                             textlexer::Language language)
    : QDialog(parent),
      language_(language == textlexer::Language::Plain ? textlexer::Language::Cpp : language),
      presets_(textcompare::builtinUnimportantPresets())
{
    setObjectName(QStringLiteral("textRulePresetsDialog"));
    setWindowTitle(i18n::tr("语法元素与不重要文本规则"));
    PreferencesBus::bindHelpShortcut(this, QStringLiteral("cookbook_filters"), QStringLiteral("text_presets"));
    setWindowModality(Qt::WindowModal);
    resize(820, 560);

    const QStringList existing = textcompare::splitIgnorePatternString(currentPatterns);
    QSet<QString> existingSet(existing.cbegin(), existing.cend());
    QSet<QString> presetPatterns;

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* hintLabel = new QLabel(
        i18n::tr("勾选语法元素或常用不重要文本规则，也可补充自定义正则表达式（以英文分号 ; 分隔）。命中的语法元素与文本片段将降级为次要差异。"),
        this);
    hintLabel->setProperty("role", QStringLiteral("mutedHint"));
    hintLabel->setWordWrap(true);
    root->addWidget(hintLabel);

    auto* grammarHeader = new QLabel(
        i18n::tr("语法元素重要性（开启表示视为不重要 · 当前语法：%1）").arg(textlexer::languageName(language_)),
        this);
    grammarHeader->setProperty("role", QStringLiteral("groupHeader"));
    root->addWidget(grammarHeader);

    auto* grammarBox = new QFrame(this);
    grammarBox->setObjectName(QStringLiteral("ruleGrammarGroupBox"));
    grammarBox->setProperty("unifiedGroup", true);
    auto* grammarLayout = new QHBoxLayout(grammarBox);
    grammarLayout->setContentsMargins(14, 10, 14, 10);
    grammarLayout->setSpacing(14);
    ignoreCommentsCheck_ = new ToggleSwitch(i18n::tr("注释"), grammarBox);
    ignoreCommentsCheck_->setObjectName(QStringLiteral("ruleGrammarCommentsCheck"));
    ignoreCommentsCheck_->setChecked(grammar.ignoreComments);
    ignoreStringsCheck_ = new ToggleSwitch(i18n::tr("字符串"), grammarBox);
    ignoreStringsCheck_->setObjectName(QStringLiteral("ruleGrammarStringsCheck"));
    ignoreStringsCheck_->setChecked(grammar.ignoreStrings);
    ignoreNumbersCheck_ = new ToggleSwitch(i18n::tr("数字"), grammarBox);
    ignoreNumbersCheck_->setObjectName(QStringLiteral("ruleGrammarNumbersCheck"));
    ignoreNumbersCheck_->setChecked(grammar.ignoreNumbers);
    ignoreIdentifiersCheck_ = new ToggleSwitch(i18n::tr("标识符"), grammarBox);
    ignoreIdentifiersCheck_->setObjectName(QStringLiteral("ruleGrammarIdentifiersCheck"));
    ignoreIdentifiersCheck_->setChecked(grammar.ignoreIdentifiers);
    ignorePreprocessorCheck_ = new ToggleSwitch(i18n::tr("预处理"), grammarBox);
    ignorePreprocessorCheck_->setObjectName(QStringLiteral("ruleGrammarPreprocessorCheck"));
    ignorePreprocessorCheck_->setChecked(grammar.ignorePreprocessor);
    grammarLayout->addWidget(ignoreCommentsCheck_);
    grammarLayout->addWidget(ignoreStringsCheck_);
    grammarLayout->addWidget(ignoreNumbersCheck_);
    grammarLayout->addWidget(ignoreIdentifiersCheck_);
    grammarLayout->addWidget(ignorePreprocessorCheck_);
    grammarLayout->addStretch(1);
    root->addWidget(grammarBox);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);

    presetList_ = new QListWidget(this);
    presetList_->setObjectName(QStringLiteral("rulePresetsList"));
    presetList_->setMinimumWidth(268);
    presetList_->setSpacing(2);
    for (int i = 0; i < presets_.size(); ++i) {
        const auto& preset = presets_.at(i);
        presetPatterns.insert(preset.pattern);
        auto* item = new QListWidgetItem(
            i18n::tr("[%1] %2").arg(preset.category, preset.name), presetList_);
        item->setSizeHint(QSize(0, 30));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(existingSet.contains(preset.pattern) ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole, i);
        item->setToolTip(preset.description);
    }
    splitter->addWidget(presetList_);

    auto* rightPanel = new QWidget(this);
    auto* rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(8);

    descLabel_ = new QLabel(this);
    descLabel_->setObjectName(QStringLiteral("rulePresetDescLabel"));
    descLabel_->setWordWrap(true);
    rightLayout->addWidget(descLabel_);

    rightLayout->addWidget(new QLabel(i18n::tr("附加自定义正则（分号分隔）："), this));
    customPatternsEdit_ = new QLineEdit(this);
    customPatternsEdit_->setObjectName(QStringLiteral("ruleCustomPatternsEdit"));
    QStringList customOnly;
    for (const QString& pat : existing) {
        if (!presetPatterns.contains(pat)) {
            customOnly.append(pat);
        }
    }
    customPatternsEdit_->setText(customOnly.join(QStringLiteral("; ")));
    rightLayout->addWidget(customPatternsEdit_);

    rightLayout->addWidget(new QLabel(i18n::tr("实时命中预览（蓝色=不重要语法元素，琥珀色=不重要正则片段）："), this));
    sampleInputEdit_ = new QPlainTextEdit(this);
    sampleInputEdit_->setObjectName(QStringLiteral("ruleSamplePreviewEdit"));
    QStringList sampleLines;
    sampleLines.append(QStringLiteral("#include <vector> // header comment"));
    sampleLines.append(QStringLiteral("int retryCount = 42; const char* tag = \"v6.7\"; /* block */"));
    for (const auto& preset : presets_) {
        sampleLines.append(preset.sampleText);
    }
    sampleInputEdit_->setPlainText(sampleLines.join(QLatin1Char('\n')));
    rightLayout->addWidget(sampleInputEdit_, 1);

    matchSummaryLabel_ = new QLabel(this);
    matchSummaryLabel_->setObjectName(QStringLiteral("ruleMatchSummaryLabel"));
    rightLayout->addWidget(matchSummaryLabel_);

    splitter->addWidget(rightPanel);
    splitter->setStretchFactor(0, 2);
    splitter->setStretchFactor(1, 3);
    root->addWidget(splitter, 1);

    auto* bottomRow = new QHBoxLayout;
    auto* clearAllBtn = new QPushButton(i18n::tr("全部取消勾选"), this);
    clearAllBtn->setObjectName(QStringLiteral("rulePresetsClearButton"));
    connect(clearAllBtn, &QPushButton::clicked, this, [this]() {
        presetList_->blockSignals(true);
        for (int i = 0; i < presetList_->count(); ++i) {
            presetList_->item(i)->setCheckState(Qt::Unchecked);
        }
        presetList_->blockSignals(false);
        ignoreCommentsCheck_->setChecked(false);
        ignoreStringsCheck_->setChecked(false);
        ignoreNumbersCheck_->setChecked(false);
        ignoreIdentifiersCheck_->setChecked(false);
        ignorePreprocessorCheck_->setChecked(false);
        customPatternsEdit_->clear();
        updateLivePreview();
    });
    bottomRow->addWidget(clearAllBtn);
    bottomRow->addStretch(1);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(i18n::tr("应用规则"));
    buttons->button(QDialogButtonBox::Ok)->setProperty("primaryAction", true);
    buttons->button(QDialogButtonBox::Cancel)->setText(i18n::tr("取消"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    bottomRow->addWidget(buttons);
    root->addLayout(bottomRow);

    connect(ignoreCommentsCheck_, &QCheckBox::toggled, this, &TextRulePresetsDialog::updateLivePreview);
    connect(ignoreStringsCheck_, &QCheckBox::toggled, this, &TextRulePresetsDialog::updateLivePreview);
    connect(ignoreNumbersCheck_, &QCheckBox::toggled, this, &TextRulePresetsDialog::updateLivePreview);
    connect(ignoreIdentifiersCheck_, &QCheckBox::toggled, this, &TextRulePresetsDialog::updateLivePreview);
    connect(ignorePreprocessorCheck_, &QCheckBox::toggled, this, &TextRulePresetsDialog::updateLivePreview);
    connect(presetList_, &QListWidget::currentRowChanged,
            this, &TextRulePresetsDialog::onPresetSelectionChanged);
    connect(presetList_, &QListWidget::itemChanged,
            this, &TextRulePresetsDialog::onPresetCheckChanged);
    connect(customPatternsEdit_, &QLineEdit::textChanged,
            this, &TextRulePresetsDialog::updateLivePreview);
    connect(sampleInputEdit_, &QPlainTextEdit::textChanged,
            this, &TextRulePresetsDialog::updateLivePreview);

    if (presetList_->count() > 0) {
        presetList_->setCurrentRow(0);
    }
    updateLivePreview();
}

TextRulePresetsDialog::GrammarImportanceConfig TextRulePresetsDialog::grammarConfig() const
{
    GrammarImportanceConfig cfg;
    cfg.ignoreComments = ignoreCommentsCheck_ && ignoreCommentsCheck_->isChecked();
    cfg.ignoreStrings = ignoreStringsCheck_ && ignoreStringsCheck_->isChecked();
    cfg.ignoreNumbers = ignoreNumbersCheck_ && ignoreNumbersCheck_->isChecked();
    cfg.ignoreIdentifiers = ignoreIdentifiersCheck_ && ignoreIdentifiersCheck_->isChecked();
    cfg.ignorePreprocessor = ignorePreprocessorCheck_ && ignorePreprocessorCheck_->isChecked();
    return cfg;
}

unsigned int TextRulePresetsDialog::currentGrammarMask() const
{
    unsigned int mask = textlexer::GrammarIgnoreNone;
    if (ignoreCommentsCheck_ && ignoreCommentsCheck_->isChecked()) mask |= textlexer::GrammarIgnoreComments;
    if (ignoreStringsCheck_ && ignoreStringsCheck_->isChecked()) mask |= textlexer::GrammarIgnoreStrings;
    if (ignoreNumbersCheck_ && ignoreNumbersCheck_->isChecked()) mask |= textlexer::GrammarIgnoreNumbers;
    if (ignoreIdentifiersCheck_ && ignoreIdentifiersCheck_->isChecked()) mask |= textlexer::GrammarIgnoreIdentifiers;
    if (ignorePreprocessorCheck_ && ignorePreprocessorCheck_->isChecked()) mask |= textlexer::GrammarIgnorePreprocessor;
    return mask;
}

QStringList TextRulePresetsDialog::collectActivePatterns() const
{
    QStringList active;
    for (int i = 0; i < presetList_->count(); ++i) {
        if (presetList_->item(i)->checkState() == Qt::Checked) {
            const int idx = presetList_->item(i)->data(Qt::UserRole).toInt();
            if (idx >= 0 && idx < presets_.size()) {
                active.append(presets_.at(idx).pattern);
            }
        }
    }
    const QStringList custom = textcompare::splitIgnorePatternString(
        customPatternsEdit_->text());
    return textcompare::splitIgnorePatternString(
        textcompare::mergeIgnorePatterns(active, custom));
}

QString TextRulePresetsDialog::resultPatternString() const
{
    return collectActivePatterns().join(QStringLiteral("; "));
}

void TextRulePresetsDialog::onPresetSelectionChanged()
{
    const int row = presetList_->currentRow();
    if (row < 0 || row >= presets_.size()) {
        descLabel_->clear();
        return;
    }
    const auto& p = presets_.at(row);
    descLabel_->setText(
        i18n::tr("说明：%1\n正则：%2").arg(p.description, p.pattern));
}

void TextRulePresetsDialog::onPresetCheckChanged()
{
    updateLivePreview();
}

void TextRulePresetsDialog::updateLivePreview()
{
    const QStringList active = collectActivePatterns();
    const unsigned int grammarMask = currentGrammarMask();
    const QString sample = sampleInputEdit_->toPlainText();
    QString regexErr;
    const QVector<textcompare::InlineDifferenceRange> spans =
        textcompare::findUnimportantSpans(sample, active, &regexErr);

    const bool dark = apptheme::isDarkPalette(this);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    QList<QTextEdit::ExtraSelection> sels;
    int grammarHits = 0;
    if (grammarMask != textlexer::GrammarIgnoreNone) {
        QTextCharFormat gFmt;
        gFmt.setBackground(tk.accentSoft);
        gFmt.setForeground(tk.accentText);
        textlexer::LexState st = textlexer::LexState::Normal;
        const QStringList lines = sample.split(QLatin1Char('\n'));
        int lineOffset = 0;
        for (const QString& ln : lines) {
            const QVector<textlexer::GrammarSpan> gSpans =
                textlexer::findIgnoredGrammarSpans(language_, ln, grammarMask, st, &st);
            for (const auto& gs : gSpans) {
                QTextEdit::ExtraSelection s;
                s.format = gFmt;
                s.cursor = QTextCursor(sampleInputEdit_->document());
                s.cursor.setPosition(lineOffset + gs.start);
                s.cursor.setPosition(lineOffset + gs.start + gs.length, QTextCursor::KeepAnchor);
                sels.append(s);
                ++grammarHits;
            }
            lineOffset += ln.size() + 1;
        }
    }

    QTextCharFormat fmt;
    const QColor warnTint(tk.warning.red(), tk.warning.green(), tk.warning.blue(), dark ? 80 : 56);
    fmt.setBackground(apptheme::blendOver(warnTint, tk.surface));
    fmt.setForeground(tk.textPrimary);
    for (const auto& sp : spans) {
        QTextEdit::ExtraSelection s;
        s.format = fmt;
        s.cursor = QTextCursor(sampleInputEdit_->document());
        s.cursor.setPosition(sp.start);
        s.cursor.setPosition(sp.start + sp.length, QTextCursor::KeepAnchor);
        sels.append(s);
    }
    sampleInputEdit_->setExtraSelections(sels);

    if (!regexErr.isEmpty()) {
        matchSummaryLabel_->setText(regexErr);
    } else if (active.isEmpty() && grammarMask == textlexer::GrammarIgnoreNone) {
        matchSummaryLabel_->setText(i18n::tr("当前未启用任何语法元素或不重要文本正则规则。"));
    } else {
        matchSummaryLabel_->setText(
            i18n::tr("已启用 %1 条正则规则，命中 %2 处语法元素、%3 处正则不重要片段。")
                .arg(active.size()).arg(grammarHits).arg(spans.size()));
    }
}
