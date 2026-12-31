#include "folderbatchrenamedialog.h"
#include "apptheme_tokens.h"
#include "folderrename.h"
#include "folderresultmodel.h"
#include "preferencesbus.h"
#include "toggleswitch.h"
#include "i18n.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>


BatchRenameDialog::BatchRenameDialog(const QVector<foldercompare::FolderEntry>& entries,
                                     bool onRight,
                                     const QString& leftRoot,
                                     const QString& rightRoot,
                                     QWidget* parent)
    : QDialog(parent),
      entries_(entries),
      onRight_(onRight),
      leftRoot_(leftRoot),
      rightRoot_(rightRoot)
{
    setObjectName(QStringLiteral("batchRenameDialog"));
    setWindowTitle(onRight ? i18n::tr("批量重命名右侧文件") : i18n::tr("批量重命名左侧文件"));
    PreferencesBus::bindHelpShortcut(this, QStringLiteral("folder_compare"), QStringLiteral("batch_rename"));
    setWindowModality(Qt::WindowModal);
    resize(720, 480);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* rulesHeader = new QLabel(i18n::tr("重命名规则"), this);
    rulesHeader->setProperty("role", QStringLiteral("groupHeader"));
    root->addWidget(rulesHeader);

    auto* rulesBox = new QFrame(this);
    rulesBox->setProperty("unifiedGroup", true);
    auto* form = new QGridLayout(rulesBox);
    form->setContentsMargins(14, 12, 14, 12);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(8);

    findEdit_ = new QLineEdit(rulesBox);
    findEdit_->setObjectName(QStringLiteral("batchRenameFind"));
    findEdit_->setPlaceholderText(i18n::tr("要查找的文本或正则"));
    replaceEdit_ = new QLineEdit(rulesBox);
    replaceEdit_->setObjectName(QStringLiteral("batchRenameReplace"));
    replaceEdit_->setPlaceholderText(i18n::tr("替换为"));
    regexCheck_ = new ToggleSwitch(i18n::tr("使用正则"), rulesBox);
    regexCheck_->setObjectName(QStringLiteral("batchRenameRegex"));
    caseCheck_ = new ToggleSwitch(i18n::tr("区分大小写"), rulesBox);
    caseCheck_->setObjectName(QStringLiteral("batchRenameCaseSensitive"));

    prefixEdit_ = new QLineEdit(rulesBox);
    prefixEdit_->setObjectName(QStringLiteral("batchRenamePrefix"));
    prefixEdit_->setPlaceholderText(i18n::tr("前缀"));
    suffixEdit_ = new QLineEdit(rulesBox);
    suffixEdit_->setObjectName(QStringLiteral("batchRenameSuffix"));
    suffixEdit_->setPlaceholderText(i18n::tr("后缀（扩展名前）"));

    caseCombo_ = new QComboBox(rulesBox);
    caseCombo_->setObjectName(QStringLiteral("batchRenameCase"));
    caseCombo_->addItems({i18n::tr("保持大小写"), i18n::tr("全部小写"), i18n::tr("全部大写")});
    includeExtCheck_ = new ToggleSwitch(i18n::tr("包含扩展名"), rulesBox);
    includeExtCheck_->setObjectName(QStringLiteral("batchRenameIncludeExt"));

    numberCheck_ = new ToggleSwitch(i18n::tr("追加序号"), rulesBox);
    numberCheck_->setObjectName(QStringLiteral("batchRenameNumber"));
    startSpin_ = new QSpinBox(rulesBox);
    startSpin_->setObjectName(QStringLiteral("batchRenameStart"));
    startSpin_->setRange(0, 999999);
    startSpin_->setValue(1);
    startSpin_->setPrefix(i18n::tr("起始 "));
    widthSpin_ = new QSpinBox(rulesBox);
    widthSpin_->setObjectName(QStringLiteral("batchRenameWidth"));
    widthSpin_->setRange(1, 6);
    widthSpin_->setValue(3);
    widthSpin_->setPrefix(i18n::tr("位数 "));

    form->addWidget(new QLabel(i18n::tr("查找："), rulesBox), 0, 0);
    form->addWidget(findEdit_, 0, 1);
    form->addWidget(new QLabel(i18n::tr("替换："), rulesBox), 0, 2);
    form->addWidget(replaceEdit_, 0, 3);
    form->addWidget(regexCheck_, 0, 4);
    form->addWidget(caseCheck_, 0, 5);

    form->addWidget(new QLabel(i18n::tr("前缀："), rulesBox), 1, 0);
    form->addWidget(prefixEdit_, 1, 1);
    form->addWidget(new QLabel(i18n::tr("后缀："), rulesBox), 1, 2);
    form->addWidget(suffixEdit_, 1, 3);
    form->addWidget(caseCombo_, 1, 4);
    form->addWidget(includeExtCheck_, 1, 5);

    auto* seqRow = new QHBoxLayout();
    seqRow->setSpacing(10);
    seqRow->addWidget(numberCheck_);
    seqRow->addWidget(startSpin_);
    seqRow->addWidget(widthSpin_);
    seqRow->addStretch();
    form->addLayout(seqRow, 2, 0, 1, 6);
    root->addWidget(rulesBox);

    previewTable_ = new QTableWidget(0, 4, this);
    previewTable_->setObjectName(QStringLiteral("batchRenamePreview"));
    previewTable_->setHorizontalHeaderLabels(
        {i18n::tr("相对路径"), i18n::tr("原文件名"), i18n::tr("新文件名"), i18n::tr("状态")});
    previewTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    previewTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    previewTable_->verticalHeader()->setVisible(false);
    previewTable_->horizontalHeader()->setStretchLastSection(true);
    previewTable_->setColumnWidth(0, 220);
    previewTable_->setColumnWidth(1, 160);
    previewTable_->setColumnWidth(2, 180);
    root->addWidget(previewTable_, 1);

    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName(QStringLiteral("batchRenameStatus"));
    statusLabel_->setWordWrap(true);
    root->addWidget(statusLabel_);

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    cancelBtn_ = new QPushButton(i18n::tr("取消"), this);
    acceptBtn_ = new QPushButton(i18n::tr("执行重命名"), this);
    acceptBtn_->setObjectName(QStringLiteral("batchRenameAccept"));
    acceptBtn_->setProperty("primaryAction", true);
    acceptBtn_->setDefault(true);
    btnRow->addWidget(cancelBtn_);
    btnRow->addWidget(acceptBtn_);
    root->addLayout(btnRow);

    const auto refresh = [this]() { updatePreview(); };
    connect(findEdit_, &QLineEdit::textChanged, this, refresh);
    connect(replaceEdit_, &QLineEdit::textChanged, this, refresh);
    connect(prefixEdit_, &QLineEdit::textChanged, this, refresh);
    connect(suffixEdit_, &QLineEdit::textChanged, this, refresh);
    connect(regexCheck_, &QCheckBox::toggled, this, refresh);
    connect(caseCheck_, &QCheckBox::toggled, this, refresh);
    connect(includeExtCheck_, &QCheckBox::toggled, this, refresh);
    connect(numberCheck_, &QCheckBox::toggled, this, refresh);
    connect(caseCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, refresh);
    connect(startSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, refresh);
    connect(widthSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, refresh);
    connect(cancelBtn_, &QPushButton::clicked, this, &QDialog::reject);
    connect(acceptBtn_, &QPushButton::clicked, this, &QDialog::accept);
    updatePreview();
}

void BatchRenameDialog::updatePreview()
{
    folderrename::Rule rule;
    rule.find = findEdit_->text();
    rule.replace = replaceEdit_->text();
    rule.useRegex = regexCheck_->isChecked();
    rule.caseSensitive = caseCheck_->isChecked();
    rule.prefix = prefixEdit_->text();
    rule.suffix = suffixEdit_->text();
    rule.caseMode = static_cast<folderrename::CaseMode>(caseCombo_->currentIndex());
    rule.addNumber = numberCheck_->isChecked();
    rule.startNumber = startSpin_->value();
    rule.numberWidth = widthSpin_->value();
    rule.includeExt = includeExtCheck_->isChecked();

    startSpin_->setEnabled(rule.addNumber);
    widthSpin_->setEnabled(rule.addNumber);

    QVector<folderrename::Item> items;
    QString error;
    const bool valid = folderrename::buildPlan(
        entries_, onRight_, leftRoot_, rightRoot_, rule, &items, &plan_, &error);

    previewTable_->setRowCount(items.size());
    const bool dark = apptheme::isDarkPalette(this);
    for (int i = 0; i < items.size(); ++i) {
        const folderrename::Item& item = items.at(i);
        previewTable_->setItem(i, 0, new QTableWidgetItem(item.relativePath));
        previewTable_->setItem(i, 1, new QTableWidgetItem(item.oldName));
        previewTable_->setItem(i, 2, new QTableWidgetItem(item.newName));
        const QString state = !item.error.isEmpty()
            ? item.error
            : (item.changed ? i18n::tr("待重命名") : i18n::tr("无变化"));
        auto* stateItem = new QTableWidgetItem(state);
        if (!item.error.isEmpty()) {
            stateItem->setForeground(apptheme::tokens(dark).dangerText);
        } else if (item.changed) {
            stateItem->setForeground(apptheme::tokens(dark).accent);
        }
        previewTable_->setItem(i, 3, stateItem);
    }

    if (valid) {
        statusLabel_->setText(
            i18n::tr("共 %1 个文件，其中 %2 个将被重命名；目标已存在时会停止，不会覆盖。")
                .arg(items.size()).arg(plan_.operations.size()));
        acceptBtn_->setEnabled(true);
    } else {
        statusLabel_->setText(error);
        acceptBtn_->setEnabled(false);
    }
}
