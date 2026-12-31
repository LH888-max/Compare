#include "structuredtreepanel.h"
#include "apptheme_tokens.h"

#include "semanticdiffmodel.h"
#include "i18n.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPalette>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QStyle>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

namespace {

constexpr int kMaxUndoBatches = 100;


QString formatShortName(textcompare::StructuredFormat format)
{
    switch (format) {
    case textcompare::StructuredFormat::Json: return QStringLiteral("JSON");
    case textcompare::StructuredFormat::Yaml: return QStringLiteral("YAML");
    case textcompare::StructuredFormat::Toml: return QStringLiteral("TOML");
    case textcompare::StructuredFormat::Xml:  return QStringLiteral("XML");
    case textcompare::StructuredFormat::Ini:  return QStringLiteral("INI");
    default: return i18n::tr("结构化");
    }
}

} // namespace

void StructuredTreePanel::rebuildDiff(bool expandDiffNodes)
{
    const QString prevPath = selectedPath();
    diffResult_ = semantic::diffDocuments(leftDoc_, rightDoc_);
    diffPaths_.clear();
    if (diffResult_.ok) {
        semantic::collectDiffPaths(diffResult_.root, &diffPaths_);
    }
    model_->setSource(&diffResult_, filterMode_, searchEdit_->text());
    if (expandDiffNodes) {
        expandDiffs();
    } else if (model_->rowCount() > 0) {
        treeView_->expand(model_->index(0, 0));
    }
    if (!prevPath.isEmpty()) {
        const QModelIndex idx = model_->indexForPath(prevPath);
        if (idx.isValid()) treeView_->setCurrentIndex(idx);
    }
    if (!diffPaths_.isEmpty()) {
        currentDiffIdx_ = qBound(0, currentDiffIdx_, diffPaths_.size() - 1);
    } else {
        currentDiffIdx_ = -1;
    }
    updateSummaryAndButtons();
    updateSelectionDetails();
}

void StructuredTreePanel::applyFilterAndSearch()
{
    model_->setSource(&diffResult_, filterMode_, searchEdit_->text());
    constexpr int kMaxAutoExpand = 2000;
    int nodeCount = 0;
    std::function<void(const QModelIndex&)> countNodes = [&](const QModelIndex& parent) {
        if (nodeCount > kMaxAutoExpand) return;
        const int rows = model_->rowCount(parent);
        for (int r = 0; r < rows && nodeCount <= kMaxAutoExpand; ++r) {
            ++nodeCount;
            countNodes(model_->index(r, 0, parent));
        }
    };
    countNodes(QModelIndex());
    if ((!searchEdit_->text().trimmed().isEmpty() || filterMode_ != FilterAll)
        && nodeCount <= kMaxAutoExpand) {
        treeView_->expandAll();
    } else {
        expandDiffs();
    }
    updateSelectionDetails();
}

void StructuredTreePanel::setFilterMode(FilterMode mode)
{
    filterMode_ = mode;
    for (int i = 0; i < 5; ++i) {
        if (filterButtons_[i]) filterButtons_[i]->setChecked(i == static_cast<int>(mode));
    }
    applyFilterAndSearch();
}

void StructuredTreePanel::stepDiff(int delta)
{
    if (diffPaths_.isEmpty()) {
        emit statusMessage(i18n::tr("当前没有语义差异可跳转。"));
        return;
    }
    if (currentDiffIdx_ < 0) {
        currentDiffIdx_ = delta >= 0 ? 0 : (diffPaths_.size() - 1);
    } else {
        currentDiffIdx_ = (currentDiffIdx_ + delta + diffPaths_.size()) % diffPaths_.size();
    }
    const auto& steps = diffPaths_.at(currentDiffIdx_);
    QModelIndex idx = model_->indexForSteps(steps);
    if (!idx.isValid() && filterMode_ != FilterAll) {
        setFilterMode(FilterAll);
        idx = model_->indexForSteps(steps);
    }
    if (idx.isValid()) {
        QModelIndex p = idx.parent();
        while (p.isValid()) {
            treeView_->expand(p);
            p = p.parent();
        }
        treeView_->setCurrentIndex(idx);
        treeView_->scrollTo(idx, QAbstractItemView::PositionAtCenter);
        emit statusMessage(i18n::tr("差异 %1 / %2：%3")
                               .arg(currentDiffIdx_ + 1)
                               .arg(diffPaths_.size())
                               .arg(selectedPath()));
    }
}

void StructuredTreePanel::expandDiffs()
{
    treeView_->collapseAll();
    QVector<QModelIndex> toExpand;
    model_->collectDiffExpandIndexes(&toExpand);
    for (const QModelIndex& idx : toExpand) {
        treeView_->expand(idx);
    }
    if (model_->rowCount() > 0) {
        treeView_->expand(model_->index(0, 0));
    }
}

void StructuredTreePanel::collapseAll()
{
    treeView_->collapseAll();
    if (model_->rowCount() > 0) {
        treeView_->expand(model_->index(0, 0));
    }
}

bool StructuredTreePanel::mergeSelected(bool leftToRight)
{
    if (!diffResult_.ok) return false;
    QVector<QVector<semantic::PathStep>> selectedSteps;
    QString firstPath;
    const QModelIndexList rows = treeView_->selectionModel()->selectedRows(0);
    for (const QModelIndex& idx : rows) {
        const semantic::DiffNode* n = model_->nodeForIndex(idx);
        if (n) {
            selectedSteps.append(n->steps);
            if (firstPath.isEmpty()) firstPath = n->path;
        }
    }
    if (selectedSteps.isEmpty()) {
        const semantic::DiffNode* cur = model_->nodeForIndex(treeView_->currentIndex());
        if (cur) {
            selectedSteps.append(cur->steps);
            firstPath = cur->path;
        }
    }
    if (selectedSteps.isEmpty()) {
        emit statusMessage(i18n::tr("请先在语义树中选中要合并的节点。"));
        return false;
    }

    semantic::Document& target = leftToRight ? rightDoc_ : leftDoc_;
    const semantic::Document& source = leftToRight ? leftDoc_ : rightDoc_;

    QVector<QVector<semantic::PathStep>> ordered;
    semantic::sortMergeStepsSafe(selectedSteps, target, source, &ordered);

    HistoryBatch batch;
    batch.prevLeftDirty = leftDirty_;
    batch.prevRightDirty = rightDirty_;

    QString lastErr;
    int applied = 0;
    for (const auto& steps : ordered) {
        PatchOp op;
        op.onRightSide = leftToRight;
        op.steps = steps;
        semantic::captureNodeAtSteps(target, steps, &op.beforeSnap);
        semantic::CapturedNode srcSnap;
        semantic::captureNodeAtSteps(source, steps, &srcSnap);
        if (op.beforeSnap.existed && !srcSnap.existed) op.kind = PatchOp::Delete;
        else if (!op.beforeSnap.existed && srcSnap.existed) op.kind = PatchOp::Insert;
        else op.kind = PatchOp::Replace;
        if (!semantic::applySubtreeMerge(&target, source, steps, &lastErr)) {
            // Roll back partial batch so state stays atomic
            for (int r = batch.ops.size() - 1; r >= 0; --r) {
                const PatchOp& rop = batch.ops.at(r);
                const bool replaceInPlace = (rop.kind == PatchOp::Replace);
                semantic::applyCapturedNode(&target, rop.steps, rop.beforeSnap, replaceInPlace);
            }
            emit statusMessage(i18n::tr("节点合并失败：") + lastErr);
            return false;
        }
        if (op.kind != PatchOp::Delete) {
            semantic::captureNodeAtSteps(target, steps, &op.afterSnap);
        } else {
            op.afterSnap.existed = false;
        }
        batch.ops.append(std::move(op));
        ++applied;
    }

    if (leftToRight) rightDirty_ = true;
    else leftDirty_ = true;
    batch.nextLeftDirty = leftDirty_;
    batch.nextRightDirty = rightDirty_;
    undoStack_.append(std::move(batch));
    if (undoStack_.size() > kMaxUndoBatches) undoStack_.removeFirst();
    redoStack_.clear();

    rebuildDiff(true);
    emit dirtyChanged(leftDirty_, rightDirty_);
    const QString label = applied > 1
        ? i18n::tr("%1 个节点").arg(applied)
        : firstPath;
    emit statusMessage(i18n::tr("已将 %1 从%2合并到%3（可点击“撤销”还原，点击“%4”写入磁盘）。")
                           .arg(label)
                           .arg(leftToRight ? i18n::tr("左侧") : i18n::tr("右侧"))
                           .arg(leftToRight ? i18n::tr("右侧") : i18n::tr("左侧"))
                           .arg(leftToRight ? i18n::tr("保存右") : i18n::tr("保存左")));
    return true;
}

void StructuredTreePanel::undo()
{
    if (undoStack_.isEmpty()) return;
    HistoryBatch batch = undoStack_.takeLast();
    for (int i = batch.ops.size() - 1; i >= 0; --i) {
        const PatchOp& op = batch.ops.at(i);
        semantic::Document& target = op.onRightSide ? rightDoc_ : leftDoc_;
        const bool replaceInPlace = (op.kind == PatchOp::Replace);
        semantic::applyCapturedNode(&target, op.steps, op.beforeSnap, replaceInPlace);
    }
    leftDirty_ = batch.prevLeftDirty;
    rightDirty_ = batch.prevRightDirty;
    redoStack_.append(std::move(batch));
    if (redoStack_.size() > kMaxUndoBatches) redoStack_.removeFirst();
    rebuildDiff(true);
    emit dirtyChanged(leftDirty_, rightDirty_);
    emit statusMessage(i18n::tr("已撤销上一步语义合并操作。"));
}

void StructuredTreePanel::redo()
{
    if (redoStack_.isEmpty()) return;
    HistoryBatch batch = redoStack_.takeLast();
    for (const PatchOp& op : batch.ops) {
        semantic::Document& target = op.onRightSide ? rightDoc_ : leftDoc_;
        const bool replaceInPlace = (op.kind == PatchOp::Replace);
        const semantic::CapturedNode emptySnap;
        const semantic::CapturedNode& targetSnap = (op.kind == PatchOp::Delete) ? emptySnap : op.afterSnap;
        semantic::applyCapturedNode(&target, op.steps, targetSnap, replaceInPlace);
    }
    leftDirty_ = batch.nextLeftDirty;
    rightDirty_ = batch.nextRightDirty;
    undoStack_.append(std::move(batch));
    if (undoStack_.size() > kMaxUndoBatches) undoStack_.removeFirst();
    rebuildDiff(true);
    emit dirtyChanged(leftDirty_, rightDirty_);
    emit statusMessage(i18n::tr("已重做语义合并操作。"));
}

void StructuredTreePanel::updateSummaryAndButtons()
{
    const bool ok = diffResult_.ok;
    if (ok) {
        if (diffResult_.totalLeafDiffs == 0) {
            summaryLabel_->setText(i18n::tr("语义完全相同"));
        } else {
            summaryLabel_->setText(
                i18n::tr("差异 %1 · 修改 %2 · 仅左 %3 · 仅右 %4")
                    .arg(diffResult_.totalLeafDiffs)
                    .arg(diffResult_.modifiedCount)
                    .arg(diffResult_.leftOnlyCount)
                    .arg(diffResult_.rightOnlyCount));
        }
    } else {
        summaryLabel_->setText(i18n::tr("未能解析"));
    }
    const bool hasDiff = ok && !diffPaths_.isEmpty();
    prevDiffBtn_->setEnabled(hasDiff);
    nextDiffBtn_->setEnabled(hasDiff);
    expandDiffBtn_->setEnabled(ok);
    collapseAllBtn_->setEnabled(ok);
    undoBtn_->setEnabled(!undoStack_.isEmpty());
    redoBtn_->setEnabled(!redoStack_.isEmpty());
    saveLeftBtn_->setEnabled(ok && leftDirty_);
    saveRightBtn_->setEnabled(ok && rightDirty_);
    updateSelectionDetails();
}

void StructuredTreePanel::updateSelectionDetails()
{
    const int selCount = treeView_->selectionModel()
        ? treeView_->selectionModel()->selectedRows(0).size() : 0;
    const semantic::DiffNode* node = model_->nodeForIndex(treeView_->currentIndex());
    const bool hasNode = ((node != nullptr || selCount > 0) && diffResult_.ok);
    mergeL2RBtn_->setEnabled(hasNode);
    mergeR2LBtn_->setEnabled(hasNode);
    if (selCount > 1) {
        pathEdit_->setText(i18n::tr("已选中 %1 个节点").arg(selCount));
    } else {
        pathEdit_->setText(node ? node->path : QString());
    }
    copyPathBtn_->setEnabled(node != nullptr && !node->path.isEmpty());
}

void StructuredTreePanel::copyTextToClipboard(const QString& value, const QString& label)
{
    if (value.isEmpty()) return;
    if (QClipboard* cb = QApplication::clipboard()) {
        cb->setText(value);
        emit statusMessage(i18n::tr("已复制%1：%2").arg(label, value.left(80)));
    }
}

void StructuredTreePanel::showContextMenu(const QPoint& pos)
{
    const QModelIndex idx = treeView_->indexAt(pos);
    if (!idx.isValid()) return;
    if (!treeView_->selectionModel()->isRowSelected(idx.row(), idx.parent())) {
        treeView_->setCurrentIndex(idx);
    }
    const semantic::DiffNode* node = model_->nodeForIndex(idx);
    if (!node) return;
    const int selCount = treeView_->selectionModel()->selectedRows(0).size();

    QMenu menu(this);
    QAction* actL2R = menu.addAction(selCount > 1
        ? i18n::tr("将选中的 %1 个节点合并到右侧 (A→B)").arg(selCount)
        : i18n::tr("将当前节点/子树合并到右侧 (A→B)"));
    actL2R->setEnabled(diffResult_.ok);
    connect(actL2R, &QAction::triggered, this, [this]() { mergeSelected(true); });

    QAction* actR2L = menu.addAction(selCount > 1
        ? i18n::tr("将选中的 %1 个节点合并到左侧 (B→A)").arg(selCount)
        : i18n::tr("将当前节点/子树合并到左侧 (B→A)"));
    actR2L->setEnabled(diffResult_.ok);
    connect(actR2L, &QAction::triggered, this, [this]() { mergeSelected(false); });

    menu.addSeparator();
    QAction* actCopyPath = menu.addAction(i18n::tr("复制路径 (JSONPath / XPath)"));
    connect(actCopyPath, &QAction::triggered, this, [this, path = node->path]() {
        copyTextToClipboard(path, i18n::tr("路径"));
    });
    QAction* actCopyL = menu.addAction(i18n::tr("复制左侧值"));
    actCopyL->setEnabled(!node->leftValue.isEmpty());
    connect(actCopyL, &QAction::triggered, this, [this, v = node->leftValue]() {
        copyTextToClipboard(v, i18n::tr("左侧值"));
    });
    QAction* actCopyR = menu.addAction(i18n::tr("复制右侧值"));
    actCopyR->setEnabled(!node->rightValue.isEmpty());
    connect(actCopyR, &QAction::triggered, this, [this, v = node->rightValue]() {
        copyTextToClipboard(v, i18n::tr("右侧值"));
    });
    menu.addSeparator();
    QAction* actExpDiff = menu.addAction(i18n::tr("展开所有差异节点"));
    connect(actExpDiff, &QAction::triggered, this, &StructuredTreePanel::expandDiffs);
    QAction* actExpAll = menu.addAction(i18n::tr("全部展开"));
    connect(actExpAll, &QAction::triggered, this, [this]() {
        if (!treeView_ || !model_) return;
        constexpr int kMaxAutoExpand = 2000;
        int nodeCount = 0;
        std::function<void(const QModelIndex&)> countNodes = [&](const QModelIndex& parent) {
            if (nodeCount > kMaxAutoExpand) return;
            const int rows = model_->rowCount(parent);
            for (int r = 0; r < rows && nodeCount <= kMaxAutoExpand; ++r) {
                ++nodeCount;
                countNodes(model_->index(r, 0, parent));
            }
        };
        countNodes(QModelIndex());
        if (nodeCount <= kMaxAutoExpand) {
            treeView_->expandAll();
        } else {
            treeView_->expandToDepth(2);
            emit statusMessage(i18n::tr("结构化节点超过 2,000 项，为保持流畅已展开前 3 层。"));
        }
    });
    QAction* actCol = menu.addAction(i18n::tr("全部折叠"));
    connect(actCol, &QAction::triggered, this, &StructuredTreePanel::collapseAll);

    menu.exec(treeView_->viewport()->mapToGlobal(pos));
}
