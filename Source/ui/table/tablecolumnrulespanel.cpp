#include "tablecolumnrulespanel.h"

#include "i18n.h"
#include "sessionrulesdialog.h"
#include "smoothscroll.h"
#include "tablesheetcoordinator.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDialog>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QVBoxLayout>

#include <algorithm>

namespace {

enum ColIdx {
    ColName = 0,
    ColKey = 1,
    ColUnimportant = 2,
    ColIgnored = 3,
    ColType = 4,
    ColTolerance = 5,
    ColRelTolerance = 6
};

QString kindDisplayName(int kind)
{
    switch (kind) {
    case TableSheetCoordinator::TextKind: return i18n::tr("文本");
    case TableSheetCoordinator::NumberKind: return i18n::tr("数字");
    case TableSheetCoordinator::DateKind: return i18n::tr("日期时间");
    default: return i18n::tr("自动");
    }
}

QString kindCanonicalToken(int kind)
{
    switch (kind) {
    case TableSheetCoordinator::TextKind: return QStringLiteral("text");
    case TableSheetCoordinator::NumberKind: return QStringLiteral("number");
    case TableSheetCoordinator::DateKind: return QStringLiteral("datetime");
    default: return QString();
    }
}

QSet<int> parseOneBasedIntList(const QString& raw)
{
    QSet<int> out;
    QString s = raw.trimmed();
    s.replace(QLatin1Char(';'), QLatin1Char(','));
    s.replace(QLatin1Char(' '), QLatin1Char(','));
    const QStringList parts = s.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        bool ok = false;
        const int v = part.toInt(&ok);
        if (ok && v >= 1 && v <= 4096) out.insert(v - 1);
    }
    return out;
}

QString formatOneBasedList(const QList<int>& colsZeroBased)
{
    QList<int> sorted = colsZeroBased;
    std::sort(sorted.begin(), sorted.end());
    QStringList parts;
    parts.reserve(sorted.size());
    for (int c : sorted) parts.append(QString::number(c + 1));
    return parts.join(QLatin1Char(','));
}

class ColumnTypeDelegate : public QStyledItemDelegate {
public:
    explicit ColumnTypeDelegate(QObject* parent = nullptr) : QStyledItemDelegate(parent) {}

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex&) const override
    {
        auto* combo = new QComboBox(parent);
        combo->addItem(kindDisplayName(TableSheetCoordinator::AutoKind), TableSheetCoordinator::AutoKind);
        combo->addItem(kindDisplayName(TableSheetCoordinator::TextKind), TableSheetCoordinator::TextKind);
        combo->addItem(kindDisplayName(TableSheetCoordinator::NumberKind), TableSheetCoordinator::NumberKind);
        combo->addItem(kindDisplayName(TableSheetCoordinator::DateKind), TableSheetCoordinator::DateKind);
        return combo;
    }

    void setEditorData(QWidget* editor, const QModelIndex& index) const override
    {
        auto* combo = qobject_cast<QComboBox*>(editor);
        if (!combo) return;
        const int kind = index.data(Qt::UserRole).toInt();
        const int idx = combo->findData(kind);
        combo->setCurrentIndex(idx >= 0 ? idx : 0);
    }

    void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override
    {
        auto* combo = qobject_cast<QComboBox*>(editor);
        if (!combo || !model) return;
        const int kind = combo->currentData().toInt();
        model->setData(index, kind, Qt::UserRole);
        model->setData(index, kindDisplayName(kind), Qt::DisplayRole);
    }
};

void configureVisualTable(QTableView* view, int minH, int maxH)
{
    view->setAlternatingRowColors(true);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    view->setEditTriggers(QAbstractItemView::DoubleClicked
                          | QAbstractItemView::EditKeyPressed
                          | QAbstractItemView::SelectedClicked);
    view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    view->verticalHeader()->setVisible(false);
    view->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    view->verticalHeader()->setDefaultSectionSize(26);
    view->horizontalHeader()->setHighlightSections(false);
    view->setMinimumHeight(minH);
    view->setMaximumHeight(maxH);
    smoothscroll::install(view);
}

} // namespace

TableColumnRulesPanel::TableColumnRulesPanel(const BackingControls& backing, QWidget* parent)
    : QWidget(parent),
      backing_(backing)
{
    setObjectName(QStringLiteral("tableColumnRulesPanel"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(10);

    for (QWidget* w : {static_cast<QWidget*>(backing_.keyColumnSpin),
                       static_cast<QWidget*>(backing_.additionalKeyColumnsEdit),
                       static_cast<QWidget*>(backing_.ignoredColumnsEdit),
                       static_cast<QWidget*>(backing_.unimportantColumnsEdit),
                       static_cast<QWidget*>(backing_.columnMappingEdit),
                       static_cast<QWidget*>(backing_.columnRulesEdit)}) {
        if (w) {
            w->setParent(this);
            w->hide();
        }
    }

    // Card 1: Visual Column Rules Table
    auto* colBox = new QWidget(this);
    auto* colLay = new QVBoxLayout(colBox);
    colLay->setContentsMargins(0, 0, 0, 0);
    colLay->setSpacing(6);

    columnsModel_ = new QStandardItemModel(0, 7, this);
    columnsModel_->setHorizontalHeaderLabels({
        i18n::tr("列"),
        i18n::tr("关键列"),
        i18n::tr("不重要"),
        i18n::tr("忽略"),
        i18n::tr("类型"),
        i18n::tr("绝对容差"),
        i18n::tr("相对容差")
    });
    columnsTable_ = new QTableView(colBox);
    columnsTable_->setObjectName(QStringLiteral("tableColumnRulesTable"));
    columnsTable_->setModel(columnsModel_);
    columnsTable_->setItemDelegateForColumn(ColType, new ColumnTypeDelegate(columnsTable_));
    configureVisualTable(columnsTable_, 120, 188);
    columnsTable_->horizontalHeader()->setSectionResizeMode(ColName, QHeaderView::Stretch);
    for (int col : {ColKey, ColUnimportant, ColIgnored}) {
        columnsTable_->horizontalHeader()->setSectionResizeMode(col, QHeaderView::Fixed);
        columnsTable_->setColumnWidth(col, 54);
    }
    columnsTable_->horizontalHeader()->setSectionResizeMode(ColType, QHeaderView::Fixed);
    columnsTable_->setColumnWidth(ColType, 80);
    columnsTable_->horizontalHeader()->setSectionResizeMode(ColTolerance, QHeaderView::Fixed);
    columnsTable_->setColumnWidth(ColTolerance, 80);
    columnsTable_->horizontalHeader()->setSectionResizeMode(ColRelTolerance, QHeaderView::Fixed);
    columnsTable_->setColumnWidth(ColRelTolerance, 80);
    colLay->addWidget(columnsTable_);

    auto* colBtns = new QHBoxLayout;
    colBtns->setContentsMargins(0, 0, 0, 0);
    colBtns->setSpacing(6);
    addColBtn_ = new QPushButton(i18n::tr("添加列"), colBox);
    addColBtn_->setObjectName(QStringLiteral("tableAddColumnRuleButton"));
    addColBtn_->setProperty("compactAction", true);
    resetColsBtn_ = new QPushButton(i18n::tr("清空列规则"), colBox);
    resetColsBtn_->setObjectName(QStringLiteral("tableResetAllColumnRulesButton"));
    resetColsBtn_->setProperty("compactAction", true);
    auto* colHint = new QLabel(i18n::tr("勾选关键列可自动对齐行；双击类型或单列容差可为该列单独设规则"), colBox);
    colHint->setProperty("role", QStringLiteral("mutedHint"));
    colBtns->addWidget(addColBtn_);
    colBtns->addWidget(resetColsBtn_);
    colBtns->addSpacing(6);
    colBtns->addWidget(colHint, 1);
    colLay->addLayout(colBtns);

    root->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("列角色、类型与容差"), {colBox}, this));

    // Card 2: Visual Header Mapping Table
    auto* mapBox = new QWidget(this);
    auto* mapLay = new QVBoxLayout(mapBox);
    mapLay->setContentsMargins(0, 0, 0, 0);
    mapLay->setSpacing(6);

    mappingModel_ = new QStandardItemModel(0, 2, this);
    mappingModel_->setHorizontalHeaderLabels({i18n::tr("左侧列名"), i18n::tr("对应右侧列名")});
    mappingTable_ = new QTableView(mapBox);
    mappingTable_->setObjectName(QStringLiteral("tableColumnMappingTable"));
    mappingTable_->setModel(mappingModel_);
    configureVisualTable(mappingTable_, 76, 118);
    mappingTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    mappingTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    mapLay->addWidget(mappingTable_);

    auto* mapBtns = new QHBoxLayout;
    mapBtns->setContentsMargins(0, 0, 0, 0);
    mapBtns->setSpacing(6);
    addMapBtn_ = new QPushButton(i18n::tr("添加映射"), mapBox);
    addMapBtn_->setObjectName(QStringLiteral("tableAddColumnMappingButton"));
    addMapBtn_->setProperty("compactAction", true);
    removeMapBtn_ = new QPushButton(i18n::tr("删除选中"), mapBox);
    removeMapBtn_->setObjectName(QStringLiteral("tableRemoveColumnMappingButton"));
    removeMapBtn_->setProperty("compactAction", true);
    auto* mapHint = new QLabel(i18n::tr("开启「按表头名称对齐列」时，将左右异名列对应为同一列"), mapBox);
    mapHint->setProperty("role", QStringLiteral("mutedHint"));
    mapBtns->addWidget(addMapBtn_);
    mapBtns->addWidget(removeMapBtn_);
    mapBtns->addSpacing(6);
    mapBtns->addWidget(mapHint, 1);
    mapLay->addLayout(mapBtns);

    root->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("跨名列映射"), {mapBox}, this));

    connect(addColBtn_, &QPushButton::clicked, this, &TableColumnRulesPanel::addNextColumnRow);
    connect(resetColsBtn_, &QPushButton::clicked, this, &TableColumnRulesPanel::resetAllColumnRules);
    connect(addMapBtn_, &QPushButton::clicked, this, [this]() { addMappingRow(QString(), QString(), true); });
    connect(removeMapBtn_, &QPushButton::clicked, this, &TableColumnRulesPanel::removeSelectedMappingRows);

    connect(columnsModel_, &QStandardItemModel::itemChanged, this, &TableColumnRulesPanel::onColumnItemChanged);
    connect(mappingModel_, &QStandardItemModel::itemChanged, this, [this](QStandardItem*) { flushMappingsToBacking(); });

    const auto syncColsFromBacking = [this]() {
        if (!syncingCols_) loadColumnsFromBacking();
    };
    if (backing_.keyColumnSpin) {
        connect(backing_.keyColumnSpin, qOverload<int>(&QSpinBox::valueChanged), this, syncColsFromBacking);
    }
    for (QLineEdit* edit : {backing_.additionalKeyColumnsEdit, backing_.ignoredColumnsEdit,
                            backing_.unimportantColumnsEdit, backing_.columnRulesEdit}) {
        if (edit) connect(edit, &QLineEdit::textChanged, this, syncColsFromBacking);
    }
    if (backing_.columnMappingEdit) {
        connect(backing_.columnMappingEdit, &QLineEdit::textChanged, this, [this]() {
            if (!syncingMaps_) loadMappingsFromBacking();
        });
    }
    if (backing_.ignoredColumnsEdit) {
        backing_.ignoredColumnsEdit->installEventFilter(this);
        setControlsEnabled(backing_.ignoredColumnsEdit->isEnabled());
    }
    if (auto* parentDlg = qobject_cast<QDialog*>(parent)) {
        connect(parentDlg, &QDialog::rejected, this, [this]() {
            loadColumnsFromBacking();
            loadMappingsFromBacking();
        });
    }

    loadColumnsFromBacking();
    loadMappingsFromBacking();
}

void TableColumnRulesPanel::setHeaders(const QStringList& headerA, const QStringList& headerB)
{
    headerA_ = headerA;
    headerB_ = headerB;
    loadColumnsFromBacking();
}

void TableColumnRulesPanel::setControlsEnabled(bool enabled)
{
    for (QWidget* w : {static_cast<QWidget*>(columnsTable_), static_cast<QWidget*>(addColBtn_),
                       static_cast<QWidget*>(resetColsBtn_), static_cast<QWidget*>(mappingTable_),
                       static_cast<QWidget*>(addMapBtn_), static_cast<QWidget*>(removeMapBtn_)}) {
        if (w) w->setEnabled(enabled);
    }
}

bool TableColumnRulesPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == backing_.ignoredColumnsEdit && event && event->type() == QEvent::EnabledChange) {
        setControlsEnabled(backing_.ignoredColumnsEdit->isEnabled());
    }
    return QWidget::eventFilter(watched, event);
}

QString TableColumnRulesPanel::columnDisplayLabel(int colZeroBased) const
{
    const QString num = QStringLiteral("#%1").arg(colZeroBased + 1);
    const QString a = colZeroBased < headerA_.size() ? headerA_.at(colZeroBased).trimmed() : QString();
    const QString b = colZeroBased < headerB_.size() ? headerB_.at(colZeroBased).trimmed() : QString();
    if (!a.isEmpty() && !b.isEmpty() && a != b) {
        return QStringLiteral("%1 · %2 ↔ %3").arg(num, a, b);
    }
    if (!a.isEmpty()) return QStringLiteral("%1 · %2").arg(num, a);
    if (!b.isEmpty()) return QStringLiteral("%1 · %2").arg(num, b);
    return i18n::tr("列 %1").arg(colZeroBased + 1);
}

int TableColumnRulesPanel::desiredColumnCount() const
{
    int count = qMax(qMax(headerA_.size(), headerB_.size()), manualColumnCount_);
    if (backing_.keyColumnSpin && backing_.keyColumnSpin->value() > count) {
        count = backing_.keyColumnSpin->value();
    }
    for (QLineEdit* edit : {backing_.additionalKeyColumnsEdit, backing_.ignoredColumnsEdit, backing_.unimportantColumnsEdit}) {
        if (!edit) continue;
        for (int col : parseOneBasedIntList(edit->text())) {
            count = qMax(count, col + 1);
        }
    }
    if (backing_.columnRulesEdit) {
        const QStringList tokens = backing_.columnRulesEdit->text().split(QLatin1Char(';'), Qt::SkipEmptyParts);
        for (const QString& token : tokens) {
            bool ok = false;
            const int colOne = token.section(QLatin1Char(':'), 0, 0).trimmed().toInt(&ok);
            if (ok && colOne >= 1 && colOne <= 4096) count = qMax(count, colOne);
        }
    }
    return qBound(4, count, 512);
}

void TableColumnRulesPanel::appendColumnRow(int colZeroBased, bool key, bool unimp, bool ignored, int kind,
                                            const QString& tol, const QString& relTol)
{
    auto* nameItem = new QStandardItem(columnDisplayLabel(colZeroBased));
    nameItem->setEditable(false);
    nameItem->setData(colZeroBased, Qt::UserRole);

    auto makeCheck = [](bool checked) {
        auto* item = new QStandardItem();
        item->setCheckable(true);
        item->setEditable(false);
        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
        return item;
    };

    auto* typeItem = new QStandardItem(kindDisplayName(kind));
    typeItem->setData(kind, Qt::UserRole);
    typeItem->setEditable(true);

    auto* tolItem = new QStandardItem(tol);
    tolItem->setEditable(true);

    auto* relTolItem = new QStandardItem(relTol);
    relTolItem->setEditable(true);

    columnsModel_->appendRow({nameItem, makeCheck(key), makeCheck(unimp), makeCheck(ignored), typeItem, tolItem, relTolItem});
}

void TableColumnRulesPanel::loadColumnsFromBacking()
{
    if (!columnsModel_) return;
    syncingCols_ = true;
    columnsModel_->removeRows(0, columnsModel_->rowCount());

    QSet<int> keys;
    if (backing_.keyColumnSpin && backing_.keyColumnSpin->value() > 0) {
        keys.insert(backing_.keyColumnSpin->value() - 1);
    }
    if (backing_.additionalKeyColumnsEdit) {
        keys.unite(parseOneBasedIntList(backing_.additionalKeyColumnsEdit->text()));
    }
    const QSet<int> ignored = backing_.ignoredColumnsEdit ? parseOneBasedIntList(backing_.ignoredColumnsEdit->text()) : QSet<int>();
    const QSet<int> unimp = backing_.unimportantColumnsEdit ? parseOneBasedIntList(backing_.unimportantColumnsEdit->text()) : QSet<int>();
    const QString rulesRaw = backing_.columnRulesEdit ? backing_.columnRulesEdit->text() : QString();

    const int count = desiredColumnCount();
    for (int c = 0; c < count; ++c) {
        int kind = TableSheetCoordinator::AutoKind;
        const QString tol = TableSheetCoordinator::ruleToleranceText(rulesRaw, c, &kind);
        const QString relTol = TableSheetCoordinator::ruleRelativeToleranceText(rulesRaw, c);
        appendColumnRow(c, keys.contains(c), unimp.contains(c) && !keys.contains(c) && !ignored.contains(c),
                        ignored.contains(c) && !keys.contains(c), kind, tol, relTol);
    }
    syncingCols_ = false;
}

void TableColumnRulesPanel::onColumnItemChanged(QStandardItem* item)
{
    if (syncingCols_ || !item || !columnsModel_) return;
    const int row = item->row();
    const int col = item->column();
    syncingCols_ = true;
    if (col == ColKey && item->checkState() == Qt::Checked) {
        columnsModel_->item(row, ColUnimportant)->setCheckState(Qt::Unchecked);
        columnsModel_->item(row, ColIgnored)->setCheckState(Qt::Unchecked);
    } else if (col == ColUnimportant && item->checkState() == Qt::Checked) {
        columnsModel_->item(row, ColKey)->setCheckState(Qt::Unchecked);
        columnsModel_->item(row, ColIgnored)->setCheckState(Qt::Unchecked);
    } else if (col == ColIgnored && item->checkState() == Qt::Checked) {
        columnsModel_->item(row, ColKey)->setCheckState(Qt::Unchecked);
        columnsModel_->item(row, ColUnimportant)->setCheckState(Qt::Unchecked);
    } else if (col == ColTolerance || col == ColRelTolerance) {
        const QString tol = item->text().trimmed();
        auto* typeItem = columnsModel_->item(row, ColType);
        if (!tol.isEmpty() && typeItem && typeItem->data(Qt::UserRole).toInt() == TableSheetCoordinator::AutoKind) {
            typeItem->setData(TableSheetCoordinator::NumberKind, Qt::UserRole);
            typeItem->setText(kindDisplayName(TableSheetCoordinator::NumberKind));
        }
    } else if (col == ColType) {
        const int kind = item->data(Qt::UserRole).toInt();
        if (kind == TableSheetCoordinator::AutoKind || kind == TableSheetCoordinator::TextKind) {
            columnsModel_->item(row, ColTolerance)->setText(QString());
            columnsModel_->item(row, ColRelTolerance)->setText(QString());
        } else if (kind == TableSheetCoordinator::DateKind) {
            columnsModel_->item(row, ColRelTolerance)->setText(QString());
        }
    }
    syncingCols_ = false;
    flushColumnsToBacking();
}

void TableColumnRulesPanel::flushColumnsToBacking()
{
    if (syncingCols_ || !columnsModel_) return;
    QList<int> keys, unimp, ignored;
    QStringList ruleTokens;
    for (int r = 0; r < columnsModel_->rowCount(); ++r) {
        const int colIdx = columnsModel_->item(r, ColName)->data(Qt::UserRole).toInt();
        if (columnsModel_->item(r, ColKey)->checkState() == Qt::Checked) keys.append(colIdx);
        else if (columnsModel_->item(r, ColIgnored)->checkState() == Qt::Checked) ignored.append(colIdx);
        else if (columnsModel_->item(r, ColUnimportant)->checkState() == Qt::Checked) unimp.append(colIdx);

        const int kind = columnsModel_->item(r, ColType)->data(Qt::UserRole).toInt();
        const QString tol = columnsModel_->item(r, ColTolerance)->text().trimmed();
        const QString relTol = columnsModel_->item(r, ColRelTolerance)->text().trimmed();
        const QString tokenKind = kindCanonicalToken(kind);
        if (!tokenKind.isEmpty()) {
            QString token = QStringLiteral("%1:%2").arg(colIdx + 1).arg(tokenKind);
            if (kind == TableSheetCoordinator::NumberKind) {
                if (!tol.isEmpty() || !relTol.isEmpty()) {
                    token += QLatin1Char(':') + (tol.isEmpty() ? QStringLiteral("0") : tol);
                    if (!relTol.isEmpty()) token += QLatin1Char(':') + relTol;
                }
            } else if (kind == TableSheetCoordinator::DateKind && !tol.isEmpty()) {
                token += QLatin1Char(':') + tol;
            }
            ruleTokens.append(token);
        }
    }

    syncingCols_ = true;
    const int primaryKeyOneBased = keys.isEmpty() ? 0 : (keys.first() + 1);
    QList<int> extraKeys = keys.size() > 1 ? keys.mid(1) : QList<int>();
    if (backing_.keyColumnSpin && backing_.keyColumnSpin->value() != primaryKeyOneBased) {
        backing_.keyColumnSpin->setValue(primaryKeyOneBased);
    }
    const QString extraText = formatOneBasedList(extraKeys);
    if (backing_.additionalKeyColumnsEdit && backing_.additionalKeyColumnsEdit->text() != extraText) {
        backing_.additionalKeyColumnsEdit->setText(extraText);
    }
    const QString ignText = formatOneBasedList(ignored);
    if (backing_.ignoredColumnsEdit && backing_.ignoredColumnsEdit->text() != ignText) {
        backing_.ignoredColumnsEdit->setText(ignText);
    }
    const QString unimpText = formatOneBasedList(unimp);
    if (backing_.unimportantColumnsEdit && backing_.unimportantColumnsEdit->text() != unimpText) {
        backing_.unimportantColumnsEdit->setText(unimpText);
    }
    const QString rulesText = ruleTokens.join(QStringLiteral("; "));
    if (backing_.columnRulesEdit && backing_.columnRulesEdit->text() != rulesText) {
        backing_.columnRulesEdit->setText(rulesText);
    }
    syncingCols_ = false;
}

void TableColumnRulesPanel::addNextColumnRow()
{
    if (!columnsModel_ || columnsModel_->rowCount() >= 512) return;
    const int nextCol = columnsModel_->rowCount();
    manualColumnCount_ = nextCol + 1;
    syncingCols_ = true;
    appendColumnRow(nextCol, false, false, false, TableSheetCoordinator::AutoKind, QString());
    syncingCols_ = false;
    columnsTable_->scrollToBottom();
}

void TableColumnRulesPanel::resetAllColumnRules()
{
    syncingCols_ = true;
    if (backing_.keyColumnSpin) backing_.keyColumnSpin->setValue(0);
    if (backing_.additionalKeyColumnsEdit) backing_.additionalKeyColumnsEdit->clear();
    if (backing_.ignoredColumnsEdit) backing_.ignoredColumnsEdit->clear();
    if (backing_.unimportantColumnsEdit) backing_.unimportantColumnsEdit->clear();
    if (backing_.columnRulesEdit) backing_.columnRulesEdit->clear();
    syncingCols_ = false;
    loadColumnsFromBacking();
}

void TableColumnRulesPanel::addMappingRow(const QString& leftCol, const QString& rightCol, bool beginEdit)
{
    const bool prev = syncingMaps_;
    syncingMaps_ = true;
    auto* lItem = new QStandardItem(leftCol);
    lItem->setEditable(true);
    auto* rItem = new QStandardItem(rightCol);
    rItem->setEditable(true);
    const int row = mappingModel_->rowCount();
    mappingModel_->appendRow({lItem, rItem});
    syncingMaps_ = prev;
    if (beginEdit) {
        const QModelIndex idx = mappingModel_->index(row, 0);
        mappingTable_->setCurrentIndex(idx);
        mappingTable_->edit(idx);
    }
}

void TableColumnRulesPanel::removeSelectedMappingRows()
{
    if (!mappingTable_ || !mappingTable_->selectionModel()) return;
    QModelIndexList rows = mappingTable_->selectionModel()->selectedRows();
    if (rows.isEmpty()) return;
    std::sort(rows.begin(), rows.end(), [](const QModelIndex& a, const QModelIndex& b) {
        return a.row() > b.row();
    });
    syncingMaps_ = true;
    for (const QModelIndex& idx : std::as_const(rows)) {
        mappingModel_->removeRow(idx.row());
    }
    syncingMaps_ = false;
    flushMappingsToBacking();
}

void TableColumnRulesPanel::loadMappingsFromBacking()
{
    if (!backing_.columnMappingEdit || !mappingModel_) return;
    syncingMaps_ = true;
    mappingModel_->removeRows(0, mappingModel_->rowCount());
    const QStringList entries = backing_.columnMappingEdit->text().split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& raw : entries) {
        const int eq = raw.indexOf(QLatin1Char('='));
        if (eq > 0) {
            const QString left = raw.left(eq).trimmed();
            const QString right = raw.mid(eq + 1).trimmed();
            if (!left.isEmpty() || !right.isEmpty()) addMappingRow(left, right, false);
        }
    }
    syncingMaps_ = false;
}

void TableColumnRulesPanel::flushMappingsToBacking()
{
    if (syncingMaps_ || !backing_.columnMappingEdit || !mappingModel_) return;
    QStringList parts;
    for (int r = 0; r < mappingModel_->rowCount(); ++r) {
        const QString left = mappingModel_->item(r, 0)->text().trimmed();
        const QString right = mappingModel_->item(r, 1)->text().trimmed();
        if (!left.isEmpty() && !right.isEmpty()) {
            parts.append(left + QLatin1Char('=') + right);
        }
    }
    syncingMaps_ = true;
    backing_.columnMappingEdit->setText(parts.join(QStringLiteral("; ")));
    syncingMaps_ = false;
}
