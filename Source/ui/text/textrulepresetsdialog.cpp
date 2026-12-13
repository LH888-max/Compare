#include "textrulepresetsdialog.h"

#include <QDialogButtonBox>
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

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

} // namespace

TextRulePresetsDialog::TextRulePresetsDialog(const QString& currentPatterns,
                                             QWidget* parent)
    : QDialog(parent),
      presets_(textcompare::builtinUnimportantPresets())
{
    setObjectName(QStringLiteral("textRulePresetsDialog"));
    setWindowTitle(text("不重要文本规则预设"));
    resize(780, 480);

    const QStringList existing = textcompare::splitIgnorePatternString(currentPatterns);
    QSet<QString> existingSet(existing.cbegin(), existing.cend());
    QSet<QString> presetPatterns;

    auto* root = new QVBoxLayout(this);
    root->setSpacing(10);

    auto* hintLabel = new QLabel(
        text("勾选常用不重要文本规则，或补充自定义正则表达式（多条规则以英文分号 ; 分隔）。命中的片段将降级为次要差异。"),
        this);
    hintLabel->setWordWrap(true);
    root->addWidget(hintLabel);

    auto* splitter = new QSplitter(Qt::Horizontal, this);

    presetList_ = new QListWidget(this);
    presetList_->setObjectName(QStringLiteral("rulePresetsList"));
    for (int i = 0; i < presets_.size(); ++i) {
        const auto& preset = presets_.at(i);
        presetPatterns.insert(preset.pattern);
        auto* item = new QListWidgetItem(
            text("[%1] %2").arg(preset.category, preset.name), presetList_);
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

    rightLayout->addWidget(new QLabel(text("附加自定义正则（分号分隔）："), this));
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

    rightLayout->addWidget(new QLabel(text("实时命中预览（高亮部分将被视为不重要文本）："), this));
    sampleInputEdit_ = new QPlainTextEdit(this);
    sampleInputEdit_->setObjectName(QStringLiteral("ruleSamplePreviewEdit"));
    QStringList sampleLines;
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
    auto* clearAllBtn = new QPushButton(text("全部取消勾选"), this);
    clearAllBtn->setObjectName(QStringLiteral("rulePresetsClearButton"));
    connect(clearAllBtn, &QPushButton::clicked, this, [this]() {
        presetList_->blockSignals(true);
        for (int i = 0; i < presetList_->count(); ++i) {
            presetList_->item(i)->setCheckState(Qt::Unchecked);
        }
        presetList_->blockSignals(false);
        customPatternsEdit_->clear();
        updateLivePreview();
    });
    bottomRow->addWidget(clearAllBtn);
    bottomRow->addStretch(1);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(text("应用规则"));
    buttons->button(QDialogButtonBox::Cancel)->setText(text("取消"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    bottomRow->addWidget(buttons);
    root->addLayout(bottomRow);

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
        text("说明：%1\n正则：%2").arg(p.description, p.pattern));
}

void TextRulePresetsDialog::onPresetCheckChanged()
{
    updateLivePreview();
}

void TextRulePresetsDialog::updateLivePreview()
{
    const QStringList active = collectActivePatterns();
    const QString sample = sampleInputEdit_->toPlainText();
    QString regexErr;
    const QVector<textcompare::InlineDifferenceRange> spans =
        textcompare::findUnimportantSpans(sample, active, &regexErr);

    QList<QTextEdit::ExtraSelection> sels;
    QTextCharFormat fmt;
    fmt.setBackground(QColor(255, 224, 130));
    fmt.setForeground(QColor(80, 48, 0));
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
    } else if (active.isEmpty()) {
        matchSummaryLabel_->setText(text("当前未启用任何不重要文本正则规则。"));
    } else {
        matchSummaryLabel_->setText(
            text("已启用 %1 条规则，在示例文本中命中 %2 处不重要片段。")
                .arg(active.size()).arg(spans.size()));
    }
}
