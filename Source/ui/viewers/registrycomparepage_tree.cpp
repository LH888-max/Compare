#include "registrycomparepage.h"
#include "registrycomparepage_model.h"
#include "registrytreemodel.h"

#include "apptheme.h"
#include "emptystateoverlay.h"
#include "pairedresultview.h"
#include "registryreport.h"
#include "regsnapshot.h"
#include "smoothscroll.h"
#include "toastwidget.h"
#include "workflowux.h"
#include "i18n.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QTableView>
#include <QTreeView>
#include <QVBoxLayout>

void RegistryComparePage::initTreeView()
{
    treeModel_ = new RegistryTreeModel(this);
    treeModel_->setObjectName(QStringLiteral("registryTreeModel"));
    treeView_->setObjectName(QStringLiteral("registryTreeView"));
    treeView_->setModel(treeModel_);
    treeView_->setUniformRowHeights(true);
    treeView_->setAlternatingRowColors(false);
    treeView_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    treeView_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    smoothscroll::install(treeView_);
    const QFontMetrics fm(treeView_->font());
    treeView_->header()->setStretchLastSection(false);
    treeView_->header()->setMinimumSectionSize(72);
    treeView_->header()->setSectionResizeMode(QHeaderView::Interactive);
    treeView_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    treeView_->setColumnWidth(1, qMax(124, fm.horizontalAdvance(i18n::tr("类型和数据已修改")) + 24));
    const int typeW = qMax(118, fm.horizontalAdvance(QStringLiteral("REG_EXPAND_SZ")) + 20);
    treeView_->setColumnWidth(2, typeW);
    treeView_->setColumnWidth(3, 180);
    treeView_->setColumnWidth(4, typeW);
    treeView_->setColumnWidth(5, 180);
    workflowux::persistHeaderWidths(treeView_->header(), QStringLiteral("registry_tree_hdr"));

    treeView_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(treeView_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const QModelIndex idx = treeView_->indexAt(pos);
        if (idx.isValid()) treeView_->setCurrentIndex(idx);
        QMenu menu(this);
        QAction* copyKey = menu.addAction(i18n::tr("复制注册表键路径"));
        connect(copyKey, &QAction::triggered, this, [this]() { copyCurrentSelection(true); });
        QAction* copyVals = menu.addAction(i18n::tr("复制左右值对照"));
        connect(copyVals, &QAction::triggered, this, [this]() { copyCurrentSelection(false); });
        if (exportPatchButton_ && exportPatchButton_->isEnabled()) {
            menu.addSeparator();
            menu.addAction(exportPatchAction_);
        }
        if (QFileInfo::exists(inputPath(false))) {
            QAction* revealLeft = menu.addAction(i18n::tr("在资源管理器中显示左侧 .reg 文件"));
            connect(revealLeft, &QAction::triggered, this, [this]() { workflowux::revealInExplorer(inputPath(false)); });
        }
        if (QFileInfo::exists(inputPath(true))) {
            QAction* revealRight = menu.addAction(i18n::tr("在资源管理器中显示右侧 .reg 文件"));
            connect(revealRight, &QAction::triggered, this, [this]() { workflowux::revealInExplorer(inputPath(true)); });
        }
        menu.exec(treeView_->viewport()->mapToGlobal(pos));
    });

    if (treeView_->selectionModel()) {
        connect(treeView_->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
                [this](const QModelIndex& cur, const QModelIndex&) {
            if (syncingSelection_ || !cur.isValid()) return;
            syncPairedRowFromTreeIndex(cur);
        });
    }
    if (table_ && table_->selectionModel()) {
        connect(table_->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
                [this](const QModelIndex& cur, const QModelIndex&) {
            if (syncingSelection_ || !treeView_->isVisible() || !cur.isValid()) return;
            const QString id = cur.siblingAtColumn(0).data(Qt::UserRole).toString();
            if (!id.isEmpty()) selectTreeIdentity(id);
        });
    }
}

void RegistryComparePage::rebuildTreeView()
{
    if (!treeModel_ || !treeView_) return;
    treeModel_->rebuild(result_.ok ? &result_ : nullptr, filterMode_, quickFilterEdit_->text());
    expandTreeSafely();
}

void RegistryComparePage::expandTreeSafely()
{
    if (!treeModel_ || !treeView_) return;
    constexpr int kMaxAutoExpandNodes = 2000;
    if (treeModel_->totalNodeCount() <= kMaxAutoExpandNodes) {
        treeView_->expandAll();
    } else {
        treeView_->expandToDepth(2);
    }
}

void RegistryComparePage::selectTreeIdentity(const QString& identity)
{
    if (!treeModel_ || !treeView_ || identity.isEmpty()) return;
    const QModelIndex idx = treeModel_->indexForIdentity(identity);
    if (!idx.isValid()) return;
    syncingSelection_ = true;
    treeView_->setCurrentIndex(idx);
    treeView_->scrollTo(idx, QAbstractItemView::PositionAtCenter);
    syncingSelection_ = false;
}

void RegistryComparePage::syncPairedRowFromTreeIndex(const QModelIndex& idx)
{
    if (!idx.isValid() || !model_ || !pairedResults_) return;
    const QString identity = idx.siblingAtColumn(0).data(Qt::UserRole).toString();
    if (identity.isEmpty()) return;
    for (int r = 0; r < model_->rowCount(); ++r) {
        if (model_->index(r, 0).data(Qt::UserRole).toString() == identity) {
            syncingSelection_ = true;
            pairedResults_->selectRow(r);
            syncingSelection_ = false;
            return;
        }
    }
}

void RegistryComparePage::copyCurrentSelection(bool keyOnly)
{
    QString keyCol;
    QString leftVal;
    QString rightVal;
    if (treeView_ && treeView_->isVisible()) {
        const QModelIndex cur = treeView_->currentIndex();
        if (!cur.isValid()) return;
        keyCol = cur.siblingAtColumn(0).data(Qt::UserRole + 1).toString();
        leftVal = cur.siblingAtColumn(3).data(Qt::DisplayRole).toString();
        rightVal = cur.siblingAtColumn(5).data(Qt::DisplayRole).toString();
    } else if (table_ && model_) {
        const int row = table_->currentIndex().row();
        if (row < 0 || row >= model_->rowCount()) return;
        keyCol = model_->index(row, 1).data(Qt::DisplayRole).toString();
        leftVal = model_->index(row, 3).data(Qt::DisplayRole).toString();
        rightVal = model_->index(row, 5).data(Qt::DisplayRole).toString();
    }
    if (keyCol.isEmpty()) return;
    if (QClipboard* cb = QApplication::clipboard()) {
        if (keyOnly || (leftVal.isEmpty() && rightVal.isEmpty())) {
            cb->setText(keyCol);
            ToastWidget::showToast(this, i18n::tr("已复制注册表键路径到剪贴板"));
        } else {
            cb->setText(QStringLiteral("%1\t%2\t%3").arg(keyCol, leftVal, rightVal));
            ToastWidget::showToast(this, i18n::tr("已复制注册表值对照到剪贴板"));
        }
    }
}

void RegistryComparePage::exportPatch()
{
    if (!result_.ok || result_.differences.isEmpty()) {
        statusLabel_->setText(i18n::tr("当前没有可导出为 .reg 补丁的差异项。"));
        return;
    }
    int leftOnlyCount = 0;
    int rightOnlyCount = 0;
    int modifiedCount = 0;
    for (const auto& d : result_.differences) {
        if (d.kind == registrycompare::LeftOnly) ++leftOnlyCount;
        else if (d.kind == registrycompare::RightOnly) ++rightOnlyCount;
        else if (d.kind == registrycompare::Modified) ++modifiedCount;
    }

    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("registryExportPatchDialog"));
    dlg.setWindowTitle(i18n::tr("导出 .reg 补丁"));
    dlg.resize(500, 260);
    auto* lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(16, 14, 16, 14);
    lay->setSpacing(10);

    auto* summaryCard = new QFrame(&dlg);
    summaryCard->setProperty("unifiedGroup", true);
    auto* sumLay = new QVBoxLayout(summaryCard);
    sumLay->setContentsMargins(12, 10, 12, 10);
    sumLay->setSpacing(4);
    auto* sumTitle = new QLabel(
        i18n::tr("补丁差异量化摘要（共 %1 项差异）").arg(result_.differences.size()), summaryCard);
    QFont bf = sumTitle->font();
    bf.setBold(true);
    sumTitle->setFont(bf);
    auto* sumBody = new QLabel(
        i18n::tr("仅左侧：%1 项   ·   仅右侧：%2 项   ·   类型/数据修改：%3 项")
            .arg(leftOnlyCount).arg(rightOnlyCount).arg(modifiedCount),
        summaryCard);
    sumBody->setProperty("role", QStringLiteral("mutedHint"));
    sumBody->setWordWrap(true);
    sumLay->addWidget(sumTitle);
    sumLay->addWidget(sumBody);
    lay->addWidget(summaryCard);

    auto* r2lRadio = new QRadioButton(
        i18n::tr("应用右侧到左侧（将左侧更新为右侧：新增 %1、修改 %2、删除 %3）")
            .arg(rightOnlyCount).arg(modifiedCount).arg(leftOnlyCount),
        &dlg);
    r2lRadio->setObjectName(QStringLiteral("registryPatchRightToLeft"));
    r2lRadio->setChecked(true);
    auto* l2rRadio = new QRadioButton(
        i18n::tr("应用左侧到右侧（将右侧更新为左侧：新增 %1、修改 %2、删除 %3）")
            .arg(leftOnlyCount).arg(modifiedCount).arg(rightOnlyCount),
        &dlg);
    l2rRadio->setObjectName(QStringLiteral("registryPatchLeftToRight"));
    lay->addWidget(r2lRadio);
    lay->addWidget(l2rRadio);

    auto* safeHint = new QLabel(
        i18n::tr("安全提示：此操作仅生成标准 Windows 注册表 .reg 补丁文件供审阅，绝不会自动写入本机系统注册表。"),
        &dlg);
    safeHint->setProperty("role", QStringLiteral("mutedHint"));
    safeHint->setWordWrap(true);
    lay->addWidget(safeHint);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    btns->button(QDialogButtonBox::Ok)->setText(i18n::tr("选择保存位置..."));
    btns->button(QDialogButtonBox::Ok)->setProperty("primaryAction", true);
    btns->button(QDialogButtonBox::Cancel)->setText(i18n::tr("取消"));
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    lay->addWidget(btns);

    if (dlg.exec() != QDialog::Accepted) return;
    const bool applyRightToLeft = r2lRadio->isChecked();
    const QString path = QFileDialog::getSaveFileName(
        this, i18n::tr("保存 .reg 补丁"), QStringLiteral("registry_patch.reg"),
        i18n::tr("注册表文件 (*.reg)"));
    if (path.isEmpty()) return;
    QString error;
    if (!registrycompare::exportRegistryPatch(result_.differences, applyRightToLeft, path, &error)) {
        QMessageBox::warning(this, i18n::tr("导出失败"), error);
        return;
    }
    const QString msg = i18n::tr("已导出 .reg 补丁到 ") + path;
    statusLabel_->setText(msg);
    ToastWidget::showToast(this, msg);
}

void RegistryComparePage::promptLiveKey(bool rightSide)
{
    if (busy()) return;
    QDialog picker(this);
    picker.setObjectName(QStringLiteral("registryLiveKeyPickerDialog"));
    picker.setWindowTitle(rightSide ? i18n::tr("选择右侧本机注册表键（只读快照）")
                                    : i18n::tr("选择左侧本机注册表键（只读快照）"));
    picker.resize(520, 170);

    auto* layout = new QVBoxLayout(&picker);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);
    auto* hint = new QLabel(
        i18n::tr("输入或选择要读取的本机 Windows 注册表键路径（例如 HKCU\\Software\\...）。\n"
             "提示：本功能严格只读抓取快照用于差异对比与 .reg 补丁导出，绝不修改系统注册表。"),
        &picker);
    hint->setProperty("role", QStringLiteral("mutedHint"));
    hint->setWordWrap(true);
    auto* keyCombo = new QComboBox(&picker);
    keyCombo->setObjectName(QStringLiteral("registryLiveKeyInput"));
    keyCombo->setEditable(true);
    keyCombo->addItems({
        QStringLiteral("HKCU\\Software"),
        QStringLiteral("HKCU\\Environment"),
        QStringLiteral("HKLM\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall"),
        QStringLiteral("HKCU\\Control Panel\\Desktop")
    });
    const QString existing = (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
    if (regsnapshot::isLiveRegistryPath(existing)) {
        keyCombo->setCurrentText(existing);
    }

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &picker);
    buttons->button(QDialogButtonBox::Ok)->setText(i18n::tr("确定（只读）"));
    buttons->button(QDialogButtonBox::Ok)->setProperty("primaryAction", true);
    buttons->button(QDialogButtonBox::Cancel)->setText(i18n::tr("取消"));
    connect(buttons, &QDialogButtonBox::accepted, &picker, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &picker, &QDialog::reject);

    layout->addWidget(hint);
    layout->addWidget(keyCombo);
    layout->addWidget(buttons);

    if (picker.exec() != QDialog::Accepted) return;
    const QString chosen = keyCombo->currentText().trimmed();
    QString canonicalRoot;
    QString subKey;
    QString err;
    if (!regsnapshot::parseLiveRegistryPath(chosen, &canonicalRoot, &subKey, &err)) {
        QMessageBox::warning(this, i18n::tr("注册表路径无效"), err);
        return;
    }
    const QString normalized = subKey.isEmpty()
        ? (QStringLiteral("reg://") + canonicalRoot)
        : (QStringLiteral("reg://") + canonicalRoot + QLatin1Char('\\') + subKey);
    (rightSide ? rightEdit_ : leftEdit_)->setText(normalized);
    if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) {
        startCompare();
    } else {
        statusLabel_->setText(i18n::tr("已指定本机只读注册表路径：%1").arg(normalized));
    }
}
