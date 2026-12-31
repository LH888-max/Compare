#include "archivecomparepage.h"
#include "workflowux.h"

#include "archiveresultmodel.h"
#include "workflowux.h"
#include "archivetreemodel.h"
#include "workflowux.h"
#include "emptystateoverlay.h"
#include "workflowux.h"
#include "i18n.h"
#include "workflowux.h"

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QTreeView>


void ArchiveComparePage::applyPreferences()
{
    workflowux::refreshPagePreferences(this);
    if (treeView_ && treeView_->viewport()) {
        treeView_->viewport()->update();
    }
}

void ArchiveComparePage::initTreeModel()
{
    treeModel_ = new ArchiveTreeModel(this);
    treeView_->setModel(treeModel_);
}

void ArchiveComparePage::selectTreeDiffIndex(int diffIdx)
{
    if (!treeModel_ || !treeView_) return;
    const QModelIndex idx = treeModel_->indexForDiffIndex(diffIdx);
    if (idx.isValid()) {
        treeView_->setCurrentIndex(idx);
        treeView_->scrollTo(idx, QAbstractItemView::PositionAtCenter);
    }
}

void ArchiveComparePage::expandTreeSafely()
{
    if (!treeModel_ || !treeView_) return;
    constexpr int kMaxAutoExpandNodes = 2000;
    if (treeModel_->totalNodeCount() <= kMaxAutoExpandNodes) {
        treeView_->expandAll();
    } else {
        treeView_->expandToDepth(2);
        if (statusLabel_) {
            statusLabel_->setText(
                i18n::tr("归档节点较多（共 %1 项），为保持界面流畅已展开前 3 层。").arg(treeModel_->totalNodeCount()));
        }
    }
}

void ArchiveComparePage::rebuildTreeView()
{
    if (!treeModel_) return;
    if (treeEmptyOverlay_) treeEmptyOverlay_->setVisible(differences_.isEmpty());
    const QString needle = quickFilterEdit_->text().trimmed();
    const int filter = filterCombo_->currentIndex();
    treeModel_->rebuild(differences_, filter, needle);
    constexpr int kMaxAutoExpandNodes = 2000;
    if (treeModel_->totalNodeCount() <= kMaxAutoExpandNodes) {
        treeView_->expandAll();
    } else {
        treeView_->expandToDepth(0);
    }
}
