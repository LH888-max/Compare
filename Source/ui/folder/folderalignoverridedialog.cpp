#include "folderalignoverridedialog.h"
#include "preferencesbus.h"
#include "i18n.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

FolderAlignOverrideDialog::FolderAlignOverrideDialog(
    const QVector<foldercompare::AlignmentOverrideRule>& rules,
    QWidget* parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("folderAlignOverrideDialog"));
    setWindowTitle(i18n::tr("文件夹对齐覆盖规则"));
    PreferencesBus::bindHelpShortcut(this, QStringLiteral("folder_compare"), QStringLiteral("align_with"));
    setWindowModality(Qt::WindowModal);
    resize(740, 460);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* hint = new QLabel(
        i18n::tr("按从上到下顺序将未精确匹配的左侧文件映射到右侧文件名或路径。"
               "规则不含“/”时仅匹配文件名；正则支持 $1/$2 捕获组，通配符支持 */?。"),
        this);
    hint->setProperty("role", QStringLiteral("mutedHint"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto* toolRow = new QHBoxLayout;
    toolRow->setSpacing(6);
    auto* addBtn = new QPushButton(i18n::tr("新增规则"), this);
    addBtn->setObjectName(QStringLiteral("alignAddRuleButton"));
    auto* delBtn = new QPushButton(i18n::tr("删除所选"), this);
    auto* upBtn = new QPushButton(i18n::tr("上移"), this);
    auto* downBtn = new QPushButton(i18n::tr("下移"), this);
    auto* presetBtn = new QPushButton(i18n::tr("常用预设"), this);
    presetBtn->setProperty("menuButton", true);
    auto* presetMenu = new QMenu(presetBtn);
    for (const auto& preset : foldercompare::builtinAlignmentPresets()) {
        const QString title = QStringLiteral("%1  →  %2  (%3)")
                                  .arg(preset.leftPattern,
                                       preset.rightTemplate,
                                       preset.useRegex ? i18n::tr("正则") : i18n::tr("通配符"));
        connect(presetMenu->addAction(title), &QAction::triggered, this, [this, preset]() {
            appendRow(preset);
            updateTestPreview();
        });
    }
    presetBtn->setMenu(presetMenu);
    toolRow->addWidget(addBtn);
    toolRow->addWidget(delBtn);
    toolRow->addWidget(upBtn);
    toolRow->addWidget(downBtn);
    toolRow->addWidget(presetBtn);
    toolRow->addStretch();
    root->addLayout(toolRow);

    table_ = new QTableWidget(0, 4, this);
    table_->setObjectName(QStringLiteral("alignRulesTable"));
    table_->setHorizontalHeaderLabels(
        {i18n::tr("启用"), i18n::tr("左侧匹配模式"), i18n::tr("右侧映射目标"), i18n::tr("正则")});
    table_->verticalHeader()->setVisible(false);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    root->addWidget(table_, 1);

    auto* testRow = new QHBoxLayout;
    testRow->setSpacing(6);
    testRow->addWidget(new QLabel(i18n::tr("实时测试左侧路径："), this));
    testInputEdit_ = new QLineEdit(this);
    testInputEdit_->setObjectName(QStringLiteral("alignTestInput"));
    testInputEdit_->setPlaceholderText(i18n::tr("例如：sub/report_v1.json 或 notes_old.txt"));
    testResultLabel_ = new QLabel(i18n::tr("映射结果：—"), this);
    testResultLabel_->setObjectName(QStringLiteral("alignTestResult"));
    testRow->addWidget(testInputEdit_, 1);
    testRow->addWidget(testResultLabel_, 1);
    root->addLayout(testRow);

    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName(QStringLiteral("alignStatusLabel"));
    statusLabel_->setWordWrap(true);
    root->addWidget(statusLabel_);

    auto* btnRow = new QHBoxLayout;
    btnRow->addStretch();
    auto* cancelBtn = new QPushButton(i18n::tr("取消"), this);
    okButton_ = new QPushButton(i18n::tr("确定并应用"), this);
    okButton_->setObjectName(QStringLiteral("alignOkButton"));
    okButton_->setProperty("primaryAction", true);
    okButton_->setDefault(true);
    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(okButton_);
    root->addLayout(btnRow);

    for (const auto& rule : rules) {
        appendRow(rule);
    }

    connect(addBtn, &QPushButton::clicked, this, &FolderAlignOverrideDialog::addRuleRow);
    connect(delBtn, &QPushButton::clicked, this, &FolderAlignOverrideDialog::removeSelectedRows);
    connect(upBtn, &QPushButton::clicked, this, [this]() { moveSelectedRow(-1); });
    connect(downBtn, &QPushButton::clicked, this, [this]() { moveSelectedRow(1); });
    connect(table_, &QTableWidget::cellChanged, this, &FolderAlignOverrideDialog::updateTestPreview);
    connect(testInputEdit_, &QLineEdit::textChanged, this, &FolderAlignOverrideDialog::updateTestPreview);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(okButton_, &QPushButton::clicked, this, &FolderAlignOverrideDialog::validateAndAccept);

    updateTestPreview();
}

void FolderAlignOverrideDialog::appendRow(const foldercompare::AlignmentOverrideRule& rule)
{
    const int row = table_->rowCount();
    table_->blockSignals(true);
    table_->insertRow(row);

    auto* enableItem = new QTableWidgetItem();
    enableItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    enableItem->setCheckState(rule.enabled ? Qt::Checked : Qt::Unchecked);
    table_->setItem(row, 0, enableItem);

    table_->setItem(row, 1, new QTableWidgetItem(rule.leftPattern));
    table_->setItem(row, 2, new QTableWidgetItem(rule.rightTemplate));

    auto* regexItem = new QTableWidgetItem();
    regexItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    regexItem->setCheckState(rule.useRegex ? Qt::Checked : Qt::Unchecked);
    table_->setItem(row, 3, regexItem);

    table_->blockSignals(false);
}

void FolderAlignOverrideDialog::addRuleRow()
{
    foldercompare::AlignmentOverrideRule r;
    r.leftPattern = QStringLiteral("*_old.*");
    r.rightTemplate = QStringLiteral("*_new.*");
    r.useRegex = false;
    r.enabled = true;
    appendRow(r);
    const int row = table_->rowCount() - 1;
    table_->selectRow(row);
    table_->editItem(table_->item(row, 1));
    updateTestPreview();
}

void FolderAlignOverrideDialog::removeSelectedRows()
{
    QList<int> rows;
    for (const QModelIndex& idx : table_->selectionModel()->selectedRows()) {
        rows.append(idx.row());
    }
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (int row : rows) {
        table_->removeRow(row);
    }
    updateTestPreview();
}

void FolderAlignOverrideDialog::moveSelectedRow(int delta)
{
    const int row = table_->currentRow();
    const int target = row + delta;
    if (row < 0 || target < 0 || target >= table_->rowCount()) return;
    QVector<foldercompare::AlignmentOverrideRule> list = collectRules();
    if (row >= list.size() || target >= list.size()) return;
    std::swap(list[row], list[target]);
    table_->blockSignals(true);
    table_->setRowCount(0);
    table_->blockSignals(false);
    for (const auto& r : list) appendRow(r);
    table_->selectRow(target);
    updateTestPreview();
}

QVector<foldercompare::AlignmentOverrideRule> FolderAlignOverrideDialog::collectRules() const
{
    QVector<foldercompare::AlignmentOverrideRule> out;
    out.reserve(table_->rowCount());
    for (int r = 0; r < table_->rowCount(); ++r) {
        foldercompare::AlignmentOverrideRule rule;
        if (auto* it = table_->item(r, 0)) rule.enabled = (it->checkState() == Qt::Checked);
        if (auto* it = table_->item(r, 1)) rule.leftPattern = it->text().trimmed();
        if (auto* it = table_->item(r, 2)) rule.rightTemplate = it->text().trimmed();
        if (auto* it = table_->item(r, 3)) rule.useRegex = (it->checkState() == Qt::Checked);
        out.append(rule);
    }
    return out;
}

QVector<foldercompare::AlignmentOverrideRule> FolderAlignOverrideDialog::rules() const
{
    QVector<foldercompare::AlignmentOverrideRule> out;
    for (const auto& r : collectRules()) {
        if (!r.leftPattern.isEmpty() && !r.rightTemplate.isEmpty()) {
            out.append(r);
        }
    }
    return out;
}

void FolderAlignOverrideDialog::updateTestPreview()
{
    foldercompare::AlignmentOverrideMatcher matcher;
    QString err;
    if (!matcher.compile(collectRules(), &err)) {
        statusLabel_->setText(err);
        okButton_->setEnabled(false);
        testResultLabel_->setText(i18n::tr("映射结果：规则存在错误"));
        return;
    }
    okButton_->setEnabled(true);
    statusLabel_->setText(
        i18n::tr("已启用 %1 条有效对齐覆盖规则。").arg(matcher.ruleCount()));
    const QString sample = testInputEdit_->text().trimmed();
    if (sample.isEmpty()) {
        testResultLabel_->setText(i18n::tr("映射结果：—"));
        return;
    }
    const QString mapped = matcher.mapLeftPath(sample);
    testResultLabel_->setText(
        mapped.isEmpty()
            ? i18n::tr("映射结果：未命中规则")
            : i18n::tr("映射结果：%1").arg(mapped));
}

void FolderAlignOverrideDialog::validateAndAccept()
{
    foldercompare::AlignmentOverrideMatcher matcher;
    QString err;
    if (!matcher.compile(collectRules(), &err)) {
        statusLabel_->setText(err);
        return;
    }
    accept();
}
