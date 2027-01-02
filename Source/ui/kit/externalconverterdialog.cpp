#include "externalconverterdialog.h"
#include "asynctaskhost.h"
#include "preferencesbus.h"
#include "i18n.h"

#include <QFileDialog>
#include <memory>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QUuid>
#include <QVBoxLayout>

ExternalConverterDialog::ExternalConverterDialog(QWidget* parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("externalConverterDialog"));
    setWindowTitle(i18n::tr("外部文件转换器"));
    PreferencesBus::bindHelpShortcut(this, QStringLiteral("text_compare"), QStringLiteral("converters"));
    setWindowModality(Qt::WindowModal);
    resize(820, 460);
    taskHost_ = new comparetask::AsyncTaskHost(this);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* hint = new QLabel(
        i18n::tr("按文件掩码调用外部命令行程序，将任意格式预处理为纯文本后再比较（只读）。\n"
               "直接调用程序时可使用 %s（源文件）与可选 %t（临时输出文件）；"
               "若调用 PowerShell 等脚本解释器，请使用环境变量 $env:COMPARE_INPUT_FILE 与 $env:COMPARE_OUTPUT_FILE 避免文件名注入。"),
        this);
    hint->setProperty("role", QStringLiteral("mutedHint"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto* toolRow = new QHBoxLayout;
    toolRow->setSpacing(6);
    auto* addBtn = new QPushButton(i18n::tr("新增转换器"), this);
    addBtn->setObjectName(QStringLiteral("extConvAddButton"));
    auto* delBtn = new QPushButton(i18n::tr("删除所选"), this);
    testBtn_ = new QPushButton(i18n::tr("测试所选规则..."), this);
    auto* testBtn = testBtn_;
    auto* presetBtn = new QPushButton(i18n::tr("示例模板"), this);
    presetBtn->setProperty("menuButton", true);
    auto* presetMenu = new QMenu(presetBtn);
    for (const auto& preset : externalconverter::samplePresets()) {
        connect(presetMenu->addAction(preset.name), &QAction::triggered, this, [this, preset]() {
            externalconverter::Rule copy = preset;
            copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            appendRow(copy);
        });
    }
    presetBtn->setMenu(presetMenu);
    toolRow->addWidget(addBtn);
    toolRow->addWidget(delBtn);
    toolRow->addWidget(testBtn);
    toolRow->addWidget(presetBtn);
    toolRow->addStretch();
    root->addLayout(toolRow);

    table_ = new QTableWidget(0, 5, this);
    table_->setObjectName(QStringLiteral("extConvTable"));
    table_->setHorizontalHeaderLabels(
        {i18n::tr("启用"), i18n::tr("名称"), i18n::tr("文件掩码"), i18n::tr("转换命令行"), i18n::tr("超时(秒)")});
    table_->verticalHeader()->setVisible(false);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Interactive);
    table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Fixed);
    table_->setColumnWidth(0, 56);
    table_->setColumnWidth(1, 150);
    table_->setColumnWidth(2, 130);
    table_->setColumnWidth(4, 84);
    root->addWidget(table_, 1);

    statusLabel_ = new QLabel(i18n::tr("提示：修改保存后，重新比较匹配的文件即可生效。"), this);
    statusLabel_->setWordWrap(true);
    root->addWidget(statusLabel_);

    auto* btnRow = new QHBoxLayout;
    btnRow->addStretch();
    auto* cancelBtn = new QPushButton(i18n::tr("取消"), this);
    auto* okBtn = new QPushButton(i18n::tr("保存"), this);
    okBtn->setObjectName(QStringLiteral("extConvSaveButton"));
    okBtn->setProperty("primaryAction", true);
    okBtn->setDefault(true);
    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(okBtn);
    root->addLayout(btnRow);

    for (const auto& r : externalconverter::rules()) {
        appendRow(r);
    }

    connect(addBtn, &QPushButton::clicked, this, &ExternalConverterDialog::addRuleRow);
    connect(delBtn, &QPushButton::clicked, this, &ExternalConverterDialog::removeSelectedRows);
    connect(testBtn, &QPushButton::clicked, this, &ExternalConverterDialog::testSelectedRule);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(okBtn, &QPushButton::clicked, this, &ExternalConverterDialog::saveAndAccept);
}

void ExternalConverterDialog::appendRow(const externalconverter::Rule& rule)
{
    const int row = table_->rowCount();
    table_->insertRow(row);

    auto* enableItem = new QTableWidgetItem();
    enableItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    enableItem->setCheckState(rule.enabled ? Qt::Checked : Qt::Unchecked);
    enableItem->setData(Qt::UserRole, rule.id);
    table_->setItem(row, 0, enableItem);

    table_->setItem(row, 1, new QTableWidgetItem(rule.name));
    table_->setItem(row, 2, new QTableWidgetItem(rule.masks.join(QLatin1Char(';'))));
    table_->setItem(row, 3, new QTableWidgetItem(rule.command));
    table_->setItem(row, 4, new QTableWidgetItem(QString::number(qMax(1, rule.timeoutMs / 1000))));
}

void ExternalConverterDialog::addRuleRow()
{
    externalconverter::Rule r;
    r.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    r.name = i18n::tr("自定义转换器");
    r.masks = {QStringLiteral("*.custom")};
    r.command = QStringLiteral("powershell -NoProfile -Command \"Get-Content -LiteralPath $env:COMPARE_INPUT_FILE\"");
    r.timeoutMs = 15000;
    r.enabled = true;
    appendRow(r);
    const int row = table_->rowCount() - 1;
    table_->selectRow(row);
    table_->editItem(table_->item(row, 1));
}

void ExternalConverterDialog::removeSelectedRows()
{
    QList<int> rows;
    for (const QModelIndex& idx : table_->selectionModel()->selectedRows()) {
        rows.append(idx.row());
    }
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (int row : rows) {
        table_->removeRow(row);
    }
}

QVector<externalconverter::Rule> ExternalConverterDialog::collectRules() const
{
    QVector<externalconverter::Rule> out;
    out.reserve(table_->rowCount());
    for (int r = 0; r < table_->rowCount(); ++r) {
        externalconverter::Rule rule;
        if (auto* it = table_->item(r, 0)) {
            rule.enabled = (it->checkState() == Qt::Checked);
            rule.id = it->data(Qt::UserRole).toString();
        }
        if (rule.id.isEmpty()) rule.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (auto* it = table_->item(r, 1)) rule.name = it->text().trimmed();
        if (auto* it = table_->item(r, 2)) rule.masks = externalconverter::parseMaskString(it->text());
        if (auto* it = table_->item(r, 3)) rule.command = it->text().trimmed();
        if (auto* it = table_->item(r, 4)) {
            bool ok = false;
            const int sec = it->text().trimmed().toInt(&ok);
            rule.timeoutMs = ok ? qBound(1, sec, 120) * 1000 : 15000;
        }
        if (!rule.masks.isEmpty() && !rule.command.isEmpty()) {
            out.append(rule);
        }
    }
    return out;
}

QVector<externalconverter::Rule> ExternalConverterDialog::rules() const
{
    return collectRules();
}

void ExternalConverterDialog::testSelectedRule()
{
    if (taskHost_ && taskHost_->isRunning()) {
        statusLabel_->setText(i18n::tr("正在执行转换测试，请稍候..."));
        return;
    }
    const int row = table_->currentRow();
    if (row < 0) {
        statusLabel_->setText(i18n::tr("请先选中一条要测试的外部转换器规则。"));
        return;
    }
    externalconverter::Rule rule;
    if (auto* it = table_->item(row, 1)) rule.name = it->text().trimmed();
    if (auto* it = table_->item(row, 2)) rule.masks = externalconverter::parseMaskString(it->text());
    if (auto* it = table_->item(row, 3)) rule.command = it->text().trimmed();
    if (auto* it = table_->item(row, 4)) {
        bool ok = false;
        const int sec = it->text().trimmed().toInt(&ok);
        rule.timeoutMs = ok ? qBound(1, sec, 120) * 1000 : 15000;
    }
    if (rule.command.isEmpty()) {
        statusLabel_->setText(i18n::tr("当前规则命令行为空，无法测试。"));
        return;
    }
    const QString filePath = QFileDialog::getOpenFileName(this, i18n::tr("选择测试源文件"));
    if (filePath.isEmpty()) return;

    auto outputPtr = std::make_shared<QString>();
    if (testBtn_) testBtn_->setEnabled(false);
    statusLabel_->setText(i18n::tr("正在后台运行外部转换器测试..."));
    taskHost_->start(
        [rule, filePath, outputPtr](const std::atomic_bool& cancel,
                                    const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome res;
            QString err;
            res.ok = externalconverter::runRule(
                rule, filePath, outputPtr.get(), &err,
                [&cancel]() { return cancel.load(std::memory_order_relaxed); });
            res.canceled = cancel.load(std::memory_order_relaxed);
            res.error = err;
            return res;
        },
        [this, outputPtr](const comparetask::AsyncTaskOutcome& res) {
            if (testBtn_) testBtn_->setEnabled(true);
            if (res.canceled) {
                statusLabel_->setText(i18n::tr("转换测试已取消。"));
                return;
            }
            if (!res.ok) {
                statusLabel_->setText(res.error);
                QMessageBox::warning(this, i18n::tr("转换测试失败"), res.error);
                return;
            }
            const QString preview = outputPtr->left(400);
            statusLabel_->setText(i18n::tr("测试成功：输出 %1 个字符。").arg(outputPtr->size()));
            QMessageBox::information(this,
                                     i18n::tr("转换测试成功"),
                                     i18n::tr("共输出 %1 个字符，前段预览：\n\n%2")
                                         .arg(outputPtr->size())
                                         .arg(preview));
        });
}

void ExternalConverterDialog::saveAndAccept()
{
    externalconverter::setRules(collectRules());
    accept();
}
