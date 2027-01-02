#include "sessionfolderrulesdialog.h"

#include "i18n.h"
#include "sessionrulesdialog.h"
#include "toggleswitch.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

QComboBox* makeTriStateCombo(const QString& inheritHint, QWidget* parent)
{
    auto* combo = new QComboBox(parent);
    combo->addItem(inheritHint, -1);
    combo->addItem(i18n::tr("开启（覆盖父级）"), 1);
    combo->addItem(i18n::tr("关闭（覆盖父级）"), 0);
    return combo;
}

void setTriStateValue(QComboBox* combo, const std::optional<bool>& val)
{
    if (!combo) return;
    const int target = !val.has_value() ? -1 : (*val ? 1 : 0);
    const int idx = combo->findData(target);
    combo->setCurrentIndex(idx >= 0 ? idx : 0);
}

std::optional<bool> readTriStateValue(const QComboBox* combo)
{
    if (!combo) return std::nullopt;
    const int data = combo->currentData().toInt();
    if (data < 0) return std::nullopt;
    return data != 0;
}

QString triStateHint(const std::optional<bool>& parentVal)
{
    if (!parentVal.has_value()) {
        return i18n::tr("继承（使用默认）");
    }
    return *parentVal ? i18n::tr("继承父级（当前：开启）") : i18n::tr("继承父级（当前：关闭）");
}

QString summarizeConfig(const sessionfoldertree::FolderRuleConfig& cfg)
{
    QStringList parts;
    if (cfg.includePatterns.has_value()) {
        parts.append(i18n::tr("包含：%1").arg(cfg.includePatterns->isEmpty() ? i18n::tr("（空）") : *cfg.includePatterns));
    }
    if (cfg.excludePatterns.has_value()) {
        parts.append(i18n::tr("排除：%1").arg(cfg.excludePatterns->isEmpty() ? i18n::tr("（空）") : *cfg.excludePatterns));
    }
    if (cfg.includeHidden.has_value()) {
        parts.append(*cfg.includeHidden ? i18n::tr("包含隐藏文件") : i18n::tr("排除隐藏文件"));
    }
    if (cfg.exactContent.has_value()) {
        parts.append(*cfg.exactContent ? i18n::tr("按内容精确比较") : i18n::tr("快速时间戳/大小比较"));
    }
    if (cfg.ignoreWhitespace.has_value()) {
        parts.append(*cfg.ignoreWhitespace ? i18n::tr("忽略空白") : i18n::tr("区分空白"));
    }
    if (cfg.ignoreCase.has_value()) {
        parts.append(*cfg.ignoreCase ? i18n::tr("忽略大小写") : i18n::tr("区分大小写"));
    }
    if (cfg.ignoreComments.has_value()) {
        parts.append(*cfg.ignoreComments ? i18n::tr("忽略注释") : i18n::tr("比较注释"));
    }
    if (cfg.ignoreRegex.has_value()) {
        parts.append(i18n::tr("忽略正则：%1").arg(*cfg.ignoreRegex));
    }
    if (cfg.numericTolerance.has_value()) {
        parts.append(i18n::tr("表格容差：%1").arg(QString::number(*cfg.numericTolerance, 'g', 10)));
    }
    return parts.join(QStringLiteral(" · "));
}

} // namespace

SessionFolderRulesDialog::SessionFolderRulesDialog(const QString& folderPath, QWidget* parent)
    : QDialog(parent),
      folderPath_(folderPath),
      originalOwn_(sessionfoldertree::readOwnFolderRules(folderPath))
{
    setObjectName(QStringLiteral("sessionFolderRulesDialog"));
    setWindowTitle(i18n::tr("分组规则与继承 — %1").arg(folderPath_));
    setMinimumWidth(520);

    const QString parentPath = sessionfoldertree::parentFolderPath(folderPath_);
    QStringList parentContributors;
    const sessionfoldertree::FolderRuleConfig parentEff = parentPath.isEmpty()
        ? sessionfoldertree::FolderRuleConfig{}
        : sessionfoldertree::effectiveFolderConfig(parentPath, &parentContributors);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(12);

    auto* intro = new QLabel(
        i18n::tr("此分组下的所有子分组与会话默认自动继承以下规则（子分组或会话的显式配置优先生效）。"),
        this);
    intro->setWordWrap(true);
    intro->setProperty("role", QStringLiteral("mutedHint"));
    root->addWidget(intro);

    inheritedSummaryLabel_ = new QLabel(this);
    inheritedSummaryLabel_->setObjectName(QStringLiteral("sessionFolderInheritedSummary"));
    inheritedSummaryLabel_->setWordWrap(true);
    inheritedSummaryLabel_->setProperty("role", QStringLiteral("mutedHint"));
    if (!parentEff.isEmpty()) {
        inheritedSummaryLabel_->setText(
            i18n::tr("当前继承自父分组（%1）：%2")
                .arg(parentContributors.join(QStringLiteral(" → ")), summarizeConfig(parentEff)));
    } else {
        inheritedSummaryLabel_->setText(i18n::tr("上级分组未设置规则，未勾选的项将保留会话自身配置。"));
    }
    root->addWidget(inheritedSummaryLabel_);

    // Filter card
    auto* filterHost = new QWidget(this);
    auto* filterForm = new QFormLayout(filterHost);
    filterForm->setContentsMargins(0, 0, 0, 0);
    filterForm->setSpacing(8);

    auto makeOptionalLineRow = [&](const QString& checkText,
                                   const QString& placeholder,
                                   QCheckBox*& checkOut,
                                   QLineEdit*& editOut) {
        auto* row = new QWidget(filterHost);
        auto* lay = new QHBoxLayout(row);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(8);
        checkOut = new ToggleSwitch(checkText, row);
        editOut = new QLineEdit(row);
        editOut->setPlaceholderText(placeholder);
        editOut->setEnabled(false);
        connect(checkOut, &QCheckBox::toggled, editOut, &QWidget::setEnabled);
        lay->addWidget(checkOut);
        lay->addWidget(editOut, 1);
        return row;
    };

    filterForm->addRow(
        makeOptionalLineRow(i18n::tr("包含过滤"),
                            i18n::tr("例如：*.cpp;*.h;*.json"),
                            includePatternsCheck_, includePatternsEdit_));
    includePatternsCheck_->setObjectName(QStringLiteral("folderRuleIncludeCheck"));
    includePatternsEdit_->setObjectName(QStringLiteral("folderRuleIncludeEdit"));

    filterForm->addRow(
        makeOptionalLineRow(i18n::tr("排除过滤"),
                            i18n::tr("例如：*.log;*.obj;node_modules;build"),
                            excludePatternsCheck_, excludePatternsEdit_));
    excludePatternsCheck_->setObjectName(QStringLiteral("folderRuleExcludeCheck"));
    excludePatternsEdit_->setObjectName(QStringLiteral("folderRuleExcludeEdit"));

    includeHiddenCombo_ = makeTriStateCombo(triStateHint(parentEff.includeHidden), filterHost);
    includeHiddenCombo_->setObjectName(QStringLiteral("folderRuleIncludeHiddenCombo"));
    filterForm->addRow(i18n::tr("隐藏文件："), includeHiddenCombo_);

    root->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("文件夹过滤规则"), {filterHost}, this));

    // Comparison rules card
    auto* cmpHost = new QWidget(this);
    auto* cmpForm = new QFormLayout(cmpHost);
    cmpForm->setContentsMargins(0, 0, 0, 0);
    cmpForm->setSpacing(8);

    exactContentCombo_ = makeTriStateCombo(triStateHint(parentEff.exactContent), cmpHost);
    exactContentCombo_->setObjectName(QStringLiteral("folderRuleExactContentCombo"));
    cmpForm->addRow(i18n::tr("按内容精确比较："), exactContentCombo_);

    ignoreWhitespaceCombo_ = makeTriStateCombo(triStateHint(parentEff.ignoreWhitespace), cmpHost);
    ignoreWhitespaceCombo_->setObjectName(QStringLiteral("folderRuleIgnoreWhitespaceCombo"));
    cmpForm->addRow(i18n::tr("忽略空白差异："), ignoreWhitespaceCombo_);

    ignoreCaseCombo_ = makeTriStateCombo(triStateHint(parentEff.ignoreCase), cmpHost);
    ignoreCaseCombo_->setObjectName(QStringLiteral("folderRuleIgnoreCaseCombo"));
    cmpForm->addRow(i18n::tr("忽略大小写："), ignoreCaseCombo_);

    ignoreCommentsCombo_ = makeTriStateCombo(triStateHint(parentEff.ignoreComments), cmpHost);
    ignoreCommentsCombo_->setObjectName(QStringLiteral("folderRuleIgnoreCommentsCombo"));
    cmpForm->addRow(i18n::tr("忽略注释："), ignoreCommentsCombo_);

    cmpForm->addRow(
        makeOptionalLineRow(i18n::tr("忽略正则"),
                            i18n::tr("文本/文件夹规则比较时忽略的正则表达式"),
                            ignoreRegexCheck_, ignoreRegexEdit_));
    ignoreRegexCheck_->setObjectName(QStringLiteral("folderRuleIgnoreRegexCheck"));
    ignoreRegexEdit_->setObjectName(QStringLiteral("folderRuleIgnoreRegexEdit"));

    auto* tolRow = new QWidget(cmpHost);
    auto* tolLay = new QHBoxLayout(tolRow);
    tolLay->setContentsMargins(0, 0, 0, 0);
    tolLay->setSpacing(8);
    numericToleranceCheck_ = new ToggleSwitch(i18n::tr("表格数值绝对容差"), tolRow);
    numericToleranceCheck_->setObjectName(QStringLiteral("folderRuleNumericToleranceCheck"));
    numericToleranceSpin_ = new QDoubleSpinBox(tolRow);
    numericToleranceSpin_->setObjectName(QStringLiteral("folderRuleNumericToleranceSpin"));
    numericToleranceSpin_->setDecimals(8);
    numericToleranceSpin_->setRange(0.0, 1.0e9);
    numericToleranceSpin_->setSingleStep(0.0001);
    numericToleranceSpin_->setEnabled(false);
    connect(numericToleranceCheck_, &QCheckBox::toggled, numericToleranceSpin_, &QWidget::setEnabled);
    tolLay->addWidget(numericToleranceCheck_);
    tolLay->addWidget(numericToleranceSpin_, 1);
    cmpForm->addRow(tolRow);

    root->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("比较规则（适用于文件夹/文本/表格会话）"), {cmpHost}, this));

    // Bottom buttons
    auto* btnRow = new QHBoxLayout();
    clearBtn_ = new QPushButton(i18n::tr("清空本分组规则"), this);
    clearBtn_->setObjectName(QStringLiteral("folderRuleClearButton"));
    connect(clearBtn_, &QPushButton::clicked, this, &SessionFolderRulesDialog::clearAllFields);
    btnRow->addWidget(clearBtn_);
    btnRow->addStretch(1);

    auto* box = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Save, this);
    if (QPushButton* saveBtn = box->button(QDialogButtonBox::Save)) {
        saveBtn->setText(i18n::tr("保存规则"));
        saveBtn->setProperty("primaryAction", true);
    }
    if (QPushButton* cancelBtn = box->button(QDialogButtonBox::Cancel)) {
        cancelBtn->setText(i18n::tr("取消"));
    }
    connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    btnRow->addWidget(box);
    root->addLayout(btnRow);

    populateFromConfig(originalOwn_, parentEff);
}

void SessionFolderRulesDialog::populateFromConfig(const sessionfoldertree::FolderRuleConfig& own,
                                                  const sessionfoldertree::FolderRuleConfig& parentEff)
{
    if (own.includePatterns.has_value()) {
        includePatternsCheck_->setChecked(true);
        includePatternsEdit_->setText(*own.includePatterns);
    } else if (parentEff.includePatterns.has_value()) {
        includePatternsEdit_->setPlaceholderText(i18n::tr("继承父级：%1").arg(*parentEff.includePatterns));
    }

    if (own.excludePatterns.has_value()) {
        excludePatternsCheck_->setChecked(true);
        excludePatternsEdit_->setText(*own.excludePatterns);
    } else if (parentEff.excludePatterns.has_value()) {
        excludePatternsEdit_->setPlaceholderText(i18n::tr("继承父级：%1").arg(*parentEff.excludePatterns));
    }

    setTriStateValue(includeHiddenCombo_, own.includeHidden);
    setTriStateValue(exactContentCombo_, own.exactContent);
    setTriStateValue(ignoreWhitespaceCombo_, own.ignoreWhitespace);
    setTriStateValue(ignoreCaseCombo_, own.ignoreCase);
    setTriStateValue(ignoreCommentsCombo_, own.ignoreComments);

    if (own.ignoreRegex.has_value()) {
        ignoreRegexCheck_->setChecked(true);
        ignoreRegexEdit_->setText(*own.ignoreRegex);
    } else if (parentEff.ignoreRegex.has_value()) {
        ignoreRegexEdit_->setPlaceholderText(i18n::tr("继承父级：%1").arg(*parentEff.ignoreRegex));
    }

    if (own.numericTolerance.has_value()) {
        numericToleranceCheck_->setChecked(true);
        numericToleranceSpin_->setValue(*own.numericTolerance);
    } else if (parentEff.numericTolerance.has_value()) {
        numericToleranceSpin_->setValue(*parentEff.numericTolerance);
    }
}

void SessionFolderRulesDialog::clearAllFields()
{
    cleared_ = true;
    includePatternsCheck_->setChecked(false);
    includePatternsEdit_->clear();
    excludePatternsCheck_->setChecked(false);
    excludePatternsEdit_->clear();
    setTriStateValue(includeHiddenCombo_, std::nullopt);
    setTriStateValue(exactContentCombo_, std::nullopt);
    setTriStateValue(ignoreWhitespaceCombo_, std::nullopt);
    setTriStateValue(ignoreCaseCombo_, std::nullopt);
    setTriStateValue(ignoreCommentsCombo_, std::nullopt);
    ignoreRegexCheck_->setChecked(false);
    ignoreRegexEdit_->clear();
    numericToleranceCheck_->setChecked(false);
    numericToleranceSpin_->setValue(0.0);
}

sessionfoldertree::FolderRuleConfig SessionFolderRulesDialog::configuredRules() const
{
    sessionfoldertree::FolderRuleConfig cfg;
    if (!cleared_) {
        cfg.workflowOverrides = originalOwn_.workflowOverrides;
    }
    if (includePatternsCheck_->isChecked()) cfg.includePatterns = includePatternsEdit_->text().trimmed();
    if (excludePatternsCheck_->isChecked()) cfg.excludePatterns = excludePatternsEdit_->text().trimmed();
    cfg.includeHidden = readTriStateValue(includeHiddenCombo_);
    cfg.exactContent = readTriStateValue(exactContentCombo_);
    cfg.ignoreWhitespace = readTriStateValue(ignoreWhitespaceCombo_);
    cfg.ignoreCase = readTriStateValue(ignoreCaseCombo_);
    cfg.ignoreComments = readTriStateValue(ignoreCommentsCombo_);
    if (ignoreRegexCheck_->isChecked()) cfg.ignoreRegex = ignoreRegexEdit_->text().trimmed();
    if (numericToleranceCheck_->isChecked()) cfg.numericTolerance = numericToleranceSpin_->value();
    return cfg;
}
