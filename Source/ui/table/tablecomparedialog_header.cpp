#include "tablecomparedialog.h"
#include "tablegridview.h"
#include "tablehelpers.h"
#include "tableresultmodel.h"
#include "pairedresultview.h"

#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QSet>
#include <QSpinBox>
#include <QTableView>
#include <QTimer>

#include <algorithm>

using tableui::text;

namespace {

enum ColumnKind { AutoKind = 0, TextKind = 1, NumberKind = 2, DateKind = 3 };

QString joinColumns(const QList<int>& columns)
{
    QList<int> sorted = columns;
    std::sort(sorted.begin(), sorted.end());
    QStringList parts;
    for (int col : sorted) parts.append(QString::number(col + 1));
    return parts.join(QLatin1Char(','));
}

int columnFromToken(const QString& token)
{
    bool ok = false;
    const int value = token.section(QLatin1Char(':'), 0, 0).trimmed().toInt(&ok);
    return ok && value > 0 && value <= 4096 ? value - 1 : -1;
}

int ruleKind(const QString& raw, int column)
{
    for (const QString& token : raw.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString part = token.trimmed();
        if (columnFromToken(part) != column) continue;
        const QString kind = part.section(QLatin1Char(':'), 1, 1).trimmed().toLower();
        if (kind == QStringLiteral("text")) return TextKind;
        if (kind == QStringLiteral("number")) return NumberKind;
        if (kind == QStringLiteral("datetime")) return DateKind;
    }
    return AutoKind;
}

QString kindName(int kind)
{
    if (kind == TextKind) return QStringLiteral("text");
    if (kind == NumberKind) return QStringLiteral("number");
    if (kind == DateKind) return QStringLiteral("datetime");
    return QString();
}

} // namespace

bool TableCompareDialog::setDataColumnIgnored(int columnIndex, bool ignored, bool triggerRecompare)
{
    if (busy() || columnIndex < 0 || columnIndex > 4095) return false;
    QVector<int> keys;
    QString error;
    if (!parseKeyColumns(&keys, &error)) {
        statusLabel_->setText(error);
        return false;
    }
    if (keyColumnSpin_->value() > 0) keys.prepend(keyColumnSpin_->value() - 1);
    if (ignored && keys.contains(columnIndex)) {
        statusLabel_->setText(text("关键列不能同时设为忽略列。"));
        return false;
    }
    QSet<int> cols;
    if (!parseIgnoredColumns(keys, &cols, &error)) {
        statusLabel_->setText(error);
        return false;
    }
    if (ignored) cols.insert(columnIndex);
    else cols.remove(columnIndex);
    ignoredColumnsEdit_->setText(joinColumns(QList<int>(cols.begin(), cols.end())));
    if (triggerRecompare && canRecompare()
        && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        startCompare();
    }
    return true;
}

bool TableCompareDialog::setPrimaryKeyColumn(int columnIndex, bool triggerRecompare)
{
    if (busy() || columnIndex < 0 || columnIndex > 4095) return false;
    QVector<int> extra;
    QString error;
    if (!parseKeyColumns(&extra, &error)) {
        statusLabel_->setText(error);
        return false;
    }
    extra.removeAll(columnIndex);
    additionalKeyColumnsEdit_->setText(joinColumns(QList<int>(extra.begin(), extra.end())));
    if (!setDataColumnIgnored(columnIndex, false, false)) return false;
    keyColumnSpin_->setValue(columnIndex + 1);
    if (triggerRecompare && canRecompare()
        && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        startCompare();
    }
    return true;
}

bool TableCompareDialog::setAdditionalKeyColumn(int columnIndex, bool enabled, bool triggerRecompare)
{
    if (busy() || columnIndex < 0 || columnIndex > 4095) return false;
    QVector<int> extra;
    QString error;
    if (!parseKeyColumns(&extra, &error)) {
        statusLabel_->setText(error);
        return false;
    }
    if (enabled && keyColumnSpin_->value() == columnIndex + 1) {
        statusLabel_->setText(text("该列已是主关键列。"));
        return false;
    }
    if (enabled) {
        if (!setDataColumnIgnored(columnIndex, false, false)) return false;
        if (!extra.contains(columnIndex)) extra.append(columnIndex);
    } else {
        extra.removeAll(columnIndex);
    }
    additionalKeyColumnsEdit_->setText(joinColumns(QList<int>(extra.begin(), extra.end())));
    if (triggerRecompare && canRecompare()
        && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        startCompare();
    }
    return true;
}

bool TableCompareDialog::setColumnRuleType(int columnIndex, int kind, bool triggerRecompare)
{
    if (busy() || columnIndex < 0 || columnIndex > 4095
        || kind < AutoKind || kind > DateKind) {
        return false;
    }
    const QStringList raw = columnRulesEdit_->text().split(QLatin1Char(';'), Qt::SkipEmptyParts);
    QStringList kept;
    QString old;
    for (const QString& token : raw) {
        const QString part = token.trimmed();
        if (part.isEmpty()) continue;
        if (columnFromToken(part) == columnIndex) old = part;
        else kept.append(part);
    }
    if (kind != AutoKind) {
        QString rule = QString::number(columnIndex + 1) + QLatin1Char(':') + kindName(kind);
        const QStringList fields = old.split(QLatin1Char(':'));
        if (fields.size() >= 3) {
            bool ok = false;
            const QString tolerance = fields.at(2).trimmed();
            if (kind == NumberKind && fields.at(1).trimmed().toLower() == QStringLiteral("number")) {
                const double value = tolerance.toDouble(&ok);
                if (ok && value >= 0.0) rule += QLatin1Char(':') + tolerance;
            } else if (kind == DateKind && fields.at(1).trimmed().toLower() == QStringLiteral("datetime")) {
                const qlonglong value = tolerance.toLongLong(&ok);
                if (ok && value >= 0) rule += QLatin1Char(':') + tolerance;
            }
        }
        kept.append(rule);
    }
    if (kept.join(QLatin1Char(';')) != columnRulesEdit_->text().trimmed()) {
        columnRulesEdit_->setText(kept.join(QLatin1Char(';')));
    }
    if (triggerRecompare && canRecompare()
        && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        startCompare();
    }
    return true;
}

void TableCompareDialog::showColumnsMenu(const QPoint& globalPos, bool rightPane, int dataColumn)
{
    QMenu menu(this);
    if (gridMode_ && gridView_ && gridView_->dataColumnCount() > 0) {
        const int column = dataColumn >= 0 && dataColumn < gridView_->dataColumnCount() ? dataColumn : -1;
        auto scheduleCompare = [this]() {
            QTimer::singleShot(0, this, [this]() {
                if (canRecompare() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
                    startCompare();
                }
            });
        };
        if (column >= 0) {
            menu.addAction(gridView_->headerFor(column, rightPane))->setEnabled(false);
            const int primary = keyColumnSpin_->value() - 1;
            QAction* primaryAct = menu.addAction(text("设为主关键列"));
            primaryAct->setCheckable(true);
            primaryAct->setChecked(primary == column);
            connect(primaryAct, &QAction::triggered, this, [this, column, primary, scheduleCompare](bool checked) {
                if (checked == (primary == column)) return;
                if (setPrimaryKeyColumn(column, false)) scheduleCompare();
            });
            QVector<int> extra;
            QString error;
            const bool extraOk = parseKeyColumns(&extra, &error);
            QAction* extraAct = menu.addAction(text("加入附加关键列"));
            extraAct->setCheckable(true);
            extraAct->setEnabled(extraOk);
            extraAct->setChecked(extraOk && extra.contains(column));
            connect(extraAct, &QAction::triggered, this, [this, column, scheduleCompare](bool checked) {
                if (setAdditionalKeyColumn(column, checked, false)) scheduleCompare();
            });
            QSet<int> ignored;
            const bool ignoredOk = parseIgnoredColumns(QVector<int>{}, &ignored, &error);
            QAction* ignoreAct = menu.addAction(text("忽略本列"));
            ignoreAct->setCheckable(true);
            ignoreAct->setEnabled(ignoredOk);
            ignoreAct->setChecked(ignoredOk && ignored.contains(column));
            connect(ignoreAct, &QAction::triggered, this, [this, column, scheduleCompare](bool checked) {
                if (setDataColumnIgnored(column, checked, false)) scheduleCompare();
            });
            QMenu* typeMenu = menu.addMenu(text("列数据类型"));
            auto* group = new QActionGroup(typeMenu);
            group->setExclusive(true);
            const int currentKind = ruleKind(columnRulesEdit_->text(), column);
            const QStringList titles{text("自动识别"), text("文本"), text("数值"), text("日期时间")};
            for (int kind = AutoKind; kind <= DateKind; ++kind) {
                QAction* act = typeMenu->addAction(titles.at(kind));
                act->setCheckable(true);
                act->setChecked(currentKind == kind);
                group->addAction(act);
                connect(act, &QAction::triggered, this, [this, column, kind, scheduleCompare]() {
                    if (ruleKind(columnRulesEdit_->text(), column) == kind) return;
                    if (setColumnRuleType(column, kind, false)) scheduleCompare();
                });
            }
            menu.addSeparator();
        }
        menu.addAction(text("双栏网格显示列"))->setEnabled(false);
        for (int col = 0; col < gridView_->dataColumnCount(); ++col) {
            QAction* act = menu.addAction(gridView_->headerFor(col, rightPane));
            act->setCheckable(true);
            act->setChecked(!gridView_->isColumnHidden(col));
            connect(act, &QAction::toggled, this, [this, col](bool visible) {
                gridView_->setColumnHidden(col, !visible);
            });
        }
        menu.addSeparator();
        QAction* sortAct = menu.addAction(text("按关键列排序后对比"));
        sortAct->setCheckable(true);
        sortAct->setChecked(sortCheck_->isChecked());
        connect(sortAct, &QAction::triggered, this, [this, scheduleCompare](bool checked) {
            if (sortCheck_->isChecked() == checked) return;
            sortCheck_->setChecked(checked);
            scheduleCompare();
        });
        QAction* resetAct = menu.addAction(text("恢复默认列宽与显示"));
        connect(resetAct, &QAction::triggered, this, &TableCompareDialog::resetColumnLayout);
        menu.exec(globalPos);
        return;
    }

    QTableView* view = rightPane ? pairedResults_->rightView() : pairedResults_->leftView();
    const QList<int> columns = rightPane ? QList<int>{2, 4, 6, 8, 10}
                                         : QList<int>{0, 1, 3, 5, 6, 7, 9};
    menu.addAction(text(rightPane ? "右侧面板显示列" : "左侧面板显示列"))->setEnabled(false);
    menu.addSeparator();
    for (int col : columns) {
        const QString title = model_->headerData(col, Qt::Horizontal).toString();
        QAction* act = menu.addAction(title);
        act->setCheckable(true);
        act->setChecked(!view->isColumnHidden(col));
        connect(act, &QAction::toggled, this, [view, col](bool visible) {
            view->setColumnHidden(col, !visible);
        });
    }
    menu.addSeparator();
    QAction* resetAct = menu.addAction(text("恢复默认列顺序与显示"));
    connect(resetAct, &QAction::triggered, this, &TableCompareDialog::resetColumnLayout);
    menu.exec(globalPos);
}
