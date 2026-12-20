#include "externalconverterdialog.h"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QUuid>
#include <QVBoxLayout>

namespace {
inline QString trUtf8(const char* s) { return QString::fromUtf8(s); }
}

ExternalConverterDialog::ExternalConverterDialog(QWidget* parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("externalConverterDialog"));
    setWindowTitle(trUtf8("外部文件转换器 (External Conversion)"));
    resize(820, 460);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(8);

    auto* hint = new QLabel(
        trUtf8("按文件掩码调用外部命令行程序，将任意格式预处理为纯文本后再比较（只读）。\n"
               "占位符：%s = 源文件路径；%t = 可选临时输出文件路径（省略 %t 时直接读取标准输出 stdout）。"),
        this);
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto* toolRow = new QHBoxLayout;
    toolRow->setSpacing(6);
    auto* addBtn = new QPushButton(trUtf8("新增转换器"), this);
    addBtn->setObjectName(QStringLiteral("extConvAddButton"));
    auto* delBtn = new QPushButton(trUtf8("删除所选"), this);
    auto* testBtn = new QPushButton(trUtf8("测试所选规则..."), this);
    auto* presetBtn = new QPushButton(trUtf8("示例模板 ▾"), this);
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
        {trUtf8("启用"), trUtf8("名称"), trUtf8("文件掩码"), trUtf8("转换命令行"), trUtf8("超时(秒)")});
    table_->verticalHeader()->setVisible(false);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Interactive);
    table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    table_->setColumnWidth(1, 150);
    table_->setColumnWidth(2, 130);
    root->addWidget(table_, 1);

    statusLabel_ = new QLabel(trUtf8("提示：修改保存后，重新比较匹配的文件即可生效。"), this);
    statusLabel_->setWordWrap(true);
    root->addWidget(statusLabel_);

    auto* btnRow = new QHBoxLayout;
    btnRow->addStretch();
    auto* cancelBtn = new QPushButton(trUtf8("取消"), this);
    auto* okBtn = new QPushButton(trUtf8("保存"), this);
    okBtn->setObjectName(QStringLiteral("extConvSaveButton"));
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
    r.name = trUtf8("自定义转换器");
    r.masks = {QStringLiteral("*.custom")};
    r.command = QStringLiteral("cmd /c type \"%s\"");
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
            rule.timeoutMs = ok ? qBound(1000, sec * 1000, 120000) : 15000;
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
    const int row = table_->currentRow();
    if (row < 0) {
        statusLabel_->setText(trUtf8("请先选中一条要测试的外部转换器规则。"));
        return;
    }
    externalconverter::Rule rule;
    if (auto* it = table_->item(row, 1)) rule.name = it->text().trimmed();
    if (auto* it = table_->item(row, 2)) rule.masks = externalconverter::parseMaskString(it->text());
    if (auto* it = table_->item(row, 3)) rule.command = it->text().trimmed();
    if (auto* it = table_->item(row, 4)) {
        bool ok = false;
        const int sec = it->text().trimmed().toInt(&ok);
        rule.timeoutMs = ok ? qBound(1000, sec * 1000, 120000) : 15000;
    }
    if (rule.command.isEmpty()) {
        statusLabel_->setText(trUtf8("当前规则命令行为空，无法测试。"));
        return;
    }
    const QString filePath = QFileDialog::getOpenFileName(this, trUtf8("选择测试源文件"));
    if (filePath.isEmpty()) return;

    QString output;
    QString err;
    if (!externalconverter::runRule(rule, filePath, &output, &err)) {
        statusLabel_->setText(err);
        QMessageBox::warning(this, trUtf8("转换测试失败"), err);
        return;
    }
    const QString preview = output.left(400);
    statusLabel_->setText(trUtf8("测试成功：输出 %1 个字符。").arg(output.size()));
    QMessageBox::information(this,
                             trUtf8("转换测试成功"),
                             trUtf8("共输出 %1 个字符，前段预览：\n\n%2")
                                 .arg(output.size())
                                 .arg(preview));
}

void ExternalConverterDialog::saveAndAccept()
{
    externalconverter::setRules(collectRules());
    accept();
}
