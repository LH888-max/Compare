#include "foldertreecontroller.h"

#include "folderresultmodel.h"
#include "foldersyncpanel.h"
#include "folderwidgets.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "toastwidget.h"
#include "i18n.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QSet>
#include <QTableView>
#include <QToolButton>

using namespace foldercommon;

namespace {

constexpr const char* kFolderDragMime = "application/x-compare-folder-rows";

class FolderCrossSideDragFilter final : public QObject {
public:
    FolderCrossSideDragFilter(QWidget* tokenOwner,
                              QTableView* leftView,
                              QTableView* rightView,
                              std::function<bool()> isBusyFn,
                              std::function<void(int, int, bool)> onDropFn,
                              QObject* parent)
        : QObject(parent),
          tokenOwner_(tokenOwner),
          leftView_(leftView),
          rightView_(rightView),
          isBusyFn_(std::move(isBusyFn)),
          onDropFn_(std::move(onDropFn))
    {
        for (QTableView* view : {leftView_, rightView_}) {
            view->viewport()->installEventFilter(this);
        }
    }

protected:
    int parseOwnDragSide(const QMimeData* mime) const
    {
        if (!mime || !tokenOwner_ || !mime->hasFormat(QString::fromLatin1(kFolderDragMime))) return 0;
        const QByteArray raw = mime->data(QString::fromLatin1(kFolderDragMime));
        const int sep = raw.indexOf(':');
        if (sep <= 0) return 0;
        bool ptrOk = false;
        const quintptr token = raw.left(sep).toULongLong(&ptrOk);
        if (!ptrOk || token != reinterpret_cast<quintptr>(tokenOwner_.data())) return 0;
        const int srcSide = raw.mid(sep + 1).toInt();
        return (srcSide == 1 || srcSide == 2) ? srcSide : 0;
    }

    bool isBusy() const { return isBusyFn_ && isBusyFn_(); }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        QTableView* view = nullptr;
        int side = 0;
        if (leftView_ && watched == leftView_->viewport()) {
            view = leftView_;
            side = 1;
        } else if (rightView_ && watched == rightView_->viewport()) {
            view = rightView_;
            side = 2;
        } else {
            return QObject::eventFilter(watched, event);
        }

        switch (event->type()) {
        case QEvent::MouseButtonPress: {
            auto* me = static_cast<QMouseEvent*>(event);
            deferredSingleRow_ = -1;
            if (me->button() == Qt::LeftButton && !isBusy()) {
                const QModelIndex idx = view->indexAt(me->position().toPoint());
                if (idx.isValid()) {
                    pressSide_ = side;
                    pressRow_ = idx.row();
                    pressPos_ = me->position().toPoint();
                    const bool multiSel = view->selectionModel()
                        && view->selectionModel()->selectedRows().size() > 1;
                    wasAlreadySelected_ = view->selectionModel()
                        && view->selectionModel()->isRowSelected(idx.row(), QModelIndex());
                    if (wasAlreadySelected_ && multiSel && me->modifiers() == Qt::NoModifier) {
                        deferredSingleRow_ = idx.row();
                        return true;
                    }
                    return false;
                }
            }
            pressSide_ = 0;
            pressRow_ = -1;
            return false;
        }
        case QEvent::MouseButtonRelease: {
            const int pendingRow = deferredSingleRow_;
            deferredSingleRow_ = -1;
            pressSide_ = 0;
            pressRow_ = -1;
            if (pendingRow >= 0 && view->model() && pendingRow < view->model()->rowCount()) {
                view->selectRow(pendingRow);
                return true;
            }
            return false;
        }
        case QEvent::MouseMove: {
            auto* me = static_cast<QMouseEvent*>(event);
            if (!(me->buttons() & Qt::LeftButton) || pressSide_ != side
                || pressRow_ < 0 || isBusy()) {
                return false;
            }
            const QPoint delta = me->position().toPoint() - pressPos_;
            const int dist = QApplication::startDragDistance();
            const bool horizontalIntent = qAbs(delta.x()) >= dist && qAbs(delta.x()) >= qAbs(delta.y());
            if (!wasAlreadySelected_ && !horizontalIntent) return false;
            if (delta.manhattanLength() < dist) return false;
            pressSide_ = 0;
            pressRow_ = -1;
            deferredSingleRow_ = -1;

            QPointer<QTableView> targetView = (side == 1) ? rightView_ : leftView_;
            if (!targetView || !targetView->viewport() || !tokenOwner_) return true;
            const bool prevViewDrop = targetView->acceptDrops();
            const bool prevVpDrop = targetView->viewport()->acceptDrops();
            targetView->setAcceptDrops(true);
            targetView->viewport()->setAcceptDrops(true);
            auto* mime = new QMimeData;
            mime->setData(QString::fromLatin1(kFolderDragMime),
                          QByteArray::number(reinterpret_cast<quintptr>(tokenOwner_.data()))
                              + ':' + QByteArray::number(side));
            auto* drag = new QDrag(view);
            drag->setMimeData(mime);
            drag->exec(Qt::CopyAction | Qt::MoveAction, Qt::CopyAction);
            if (targetView) {
                targetView->setAcceptDrops(prevViewDrop);
                if (targetView->viewport()) {
                    targetView->viewport()->setAcceptDrops(prevVpDrop);
                }
            }
            return true;
        }
        case QEvent::DragEnter:
        case QEvent::DragMove: {
            auto* de = static_cast<QDragMoveEvent*>(event);
            const int srcSide = parseOwnDragSide(de->mimeData());
            if (srcSide == 0 || srcSide == side || isBusy()) {
                de->ignore();
                return false;
            }
            const bool moveIntent = (de->modifiers() & Qt::ShiftModifier) != 0;
            de->setDropAction(moveIntent ? Qt::MoveAction : Qt::CopyAction);
            de->accept();
            return true;
        }
        case QEvent::Drop: {
            auto* de = static_cast<QDropEvent*>(event);
            const int srcSide = parseOwnDragSide(de->mimeData());
            if (srcSide == 0 || srcSide == side || isBusy()) {
                de->ignore();
                return false;
            }
            const bool moveIntent = (de->modifiers() & Qt::ShiftModifier) != 0;
            de->setDropAction(moveIntent ? Qt::MoveAction : Qt::CopyAction);
            de->accept();
            if (tokenOwner_ && onDropFn_) {
                QPointer<QObject> guard(this);
                auto cb = onDropFn_;
                QMetaObject::invokeMethod(
                    tokenOwner_,
                    [guard, cb, srcSide, side, moveIntent]() {
                        if (guard) cb(srcSide, side, moveIntent);
                    },
                    Qt::QueuedConnection);
            }
            return true;
        }
        default:
            return QObject::eventFilter(watched, event);
        }
    }

private:
    QPointer<QWidget> tokenOwner_;
    QPointer<QTableView> leftView_;
    QPointer<QTableView> rightView_;
    std::function<bool()> isBusyFn_;
    std::function<void(int, int, bool)> onDropFn_;
    int pressSide_ = 0;
    int pressRow_ = -1;
    int deferredSingleRow_ = -1;
    QPoint pressPos_;
    bool wasAlreadySelected_ = false;
};

} // namespace

FolderTreeController::FolderTreeController(QObject* parent)
    : QObject(parent),
      model_(new FolderResultModel(&entries_, this))
{
    model_->setObjectName(QStringLiteral("folderResultsModel"));
}

void FolderTreeController::attachWidgets(const FolderTreeWidgets& widgets)
{
    ui_ = widgets;
}

QVector<int> FolderTreeController::indicesUnderDir(const QString& dirRel) const
{
    QVector<int> matched;
    const QString norm = QDir::fromNativeSeparators(dirRel.trimmed());
    if (norm.isEmpty()) return matched;
    const QString prefix = norm.endsWith(QLatin1Char('/')) ? norm : (norm + QLatin1Char('/'));
    for (int i = 0; i < entries_.size(); ++i) {
        const foldercompare::FolderEntry& entry = entries_.at(i);
        if (entry.isDirectory || !model_->matchesEntry(entry)) continue;
        const QString rel = QDir::fromNativeSeparators(entry.relativePath);
        if (rel.startsWith(prefix, Qt::CaseInsensitive)) {
            matched.append(i);
        }
    }
    return matched;
}

QVector<int> FolderTreeController::selectedIndices() const
{
    QVector<int> result;
    if (!ui_.table || !ui_.table->selectionModel()) return result;
    QSet<int> seen;
    const QModelIndexList selectedRows = ui_.table->selectionModel()->selectedRows();
    for (const QModelIndex& index : selectedRows) {
        const int entryIndex = index.data(Qt::UserRole).toInt();
        if (entryIndex >= 0 && entryIndex < entries_.size()) {
            const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
            if (entry.isDirectory) {
                const QVector<int> children = indicesUnderDir(entry.relativePath);
                for (int childIdx : children) {
                    if (!seen.contains(childIdx)) {
                        seen.insert(childIdx);
                        result.append(childIdx);
                    }
                }
            } else if (!seen.contains(entryIndex)) {
                seen.insert(entryIndex);
                result.append(entryIndex);
            }
            continue;
        }
        const QString dirRel = index.data(Qt::UserRole + 2).toString();
        if (!dirRel.isEmpty()) {
            const QVector<int> children = indicesUnderDir(dirRel);
            for (int childIdx : children) {
                if (!seen.contains(childIdx)) {
                    seen.insert(childIdx);
                    result.append(childIdx);
                }
            }
        }
    }
    return result;
}

FolderTreeFileItem FolderTreeController::findFile(const QString& leftPath,
                                                  const QString& rightPath) const
{
    const QString normLeft = QDir::fromNativeSeparators(leftPath.trimmed());
    const QString normRight = QDir::fromNativeSeparators(rightPath.trimmed());
    for (const foldercompare::FolderEntry& entry : std::as_const(entries_)) {
        if (entry.isDirectory) continue;
        const QString eLeft = QDir::fromNativeSeparators(entry.leftPath.trimmed());
        const QString eRight = QDir::fromNativeSeparators(entry.rightPath.trimmed());
        if (QString::compare(eLeft, normLeft, Qt::CaseInsensitive) == 0
            && QString::compare(eRight, normRight, Qt::CaseInsensitive) == 0) {
            return {QDir::fromNativeSeparators(entry.relativePath),
                    entry.leftPath, entry.rightPath, entry.status};
        }
    }
    return {};
}

FolderTreeFileItem FolderTreeController::findByRel(const QString& relPath) const
{
    const QString normRel = QDir::fromNativeSeparators(relPath.trimmed());
    if (normRel.isEmpty()) return {};
    for (const foldercompare::FolderEntry& entry : std::as_const(entries_)) {
        if (entry.isDirectory) continue;
        if (QString::compare(QDir::fromNativeSeparators(entry.relativePath),
                             normRel, Qt::CaseInsensitive) == 0) {
            return {QDir::fromNativeSeparators(entry.relativePath),
                    entry.leftPath, entry.rightPath, entry.status};
        }
    }
    return {};
}

FolderTreeFileItem FolderTreeController::stepDiffFile(const QString& currentRel, int dir) const
{
    if (!model_ || dir == 0) return {};
    const QString normCur = QDir::fromNativeSeparators(currentRel.trimmed());
    int curRow = -1;
    QVector<QPair<int, FolderTreeFileItem>> diffs;
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int entryIndex = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (entryIndex < 0 || entryIndex >= entries_.size()) continue;
        const foldercompare::FolderEntry& e = entries_.at(entryIndex);
        if (e.isDirectory || (e.leftPath.isEmpty() && e.rightPath.isEmpty())) continue;
        const QString eRel = QDir::fromNativeSeparators(e.relativePath);
        if (!normCur.isEmpty() && QString::compare(eRel, normCur, Qt::CaseInsensitive) == 0) {
            curRow = r;
        }
        if (e.status != foldercompare::Equal) {
            diffs.append({r, {eRel, e.leftPath, e.rightPath, e.status}});
        }
    }
    if (diffs.isEmpty()) return {};
    if (curRow < 0) return dir > 0 ? diffs.first().second : diffs.last().second;
    if (dir > 0) {
        for (const auto& pair : std::as_const(diffs)) {
            if (pair.first > curRow) return pair.second;
        }
        return {};
    }
    for (int i = diffs.size() - 1; i >= 0; --i) {
        if (diffs.at(i).first < curRow) return diffs.at(i).second;
    }
    return {};
}

bool FolderTreeController::selectRel(const QString& relPath)
{
    if (!model_ || !ui_.pairedResults) return false;
    const QString normRel = QDir::fromNativeSeparators(relPath.trimmed());
    if (normRel.isEmpty()) return false;
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int entryIndex = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (entryIndex < 0 || entryIndex >= entries_.size()) continue;
        const foldercompare::FolderEntry& e = entries_.at(entryIndex);
        if (!e.isDirectory
            && QString::compare(QDir::fromNativeSeparators(e.relativePath),
                                normRel, Qt::CaseInsensitive) == 0) {
            return ui_.pairedResults->selectRow(r);
        }
    }
    return false;
}

void FolderTreeController::diffPos(const QString& currentRel, int* pos, int* total) const
{
    int p = 0;
    int t = 0;
    const QString normCur = QDir::fromNativeSeparators(currentRel.trimmed());
    if (model_) {
        for (int r = 0; r < model_->rowCount(); ++r) {
            const int entryIndex = model_->index(r, 0).data(Qt::UserRole).toInt();
            if (entryIndex < 0 || entryIndex >= entries_.size()) continue;
            const foldercompare::FolderEntry& e = entries_.at(entryIndex);
            if (e.isDirectory || e.status == foldercompare::Equal
                || (e.leftPath.isEmpty() && e.rightPath.isEmpty())) {
                continue;
            }
            ++t;
            if (!normCur.isEmpty()
                && QString::compare(QDir::fromNativeSeparators(e.relativePath),
                                    normCur, Qt::CaseInsensitive) == 0) {
                p = t;
            }
        }
    }
    if (pos) *pos = p;
    if (total) *total = t;
}

int FolderTreeController::selectNewer(bool rightSide, qint64 tolMs, bool ignoreDst)
{
    if (!ui_.table || !ui_.table->selectionModel() || !model_) return 0;
    ui_.table->clearSelection();
    int matched = 0;
    const foldercompare::EntryStatus wanted = rightSide
        ? foldercompare::RightNewer : foldercompare::LeftNewer;
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int idx = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (idx < 0 || idx >= entries_.size()) continue;
        const foldercompare::FolderEntry& e = entries_.at(idx);
        if (e.isDirectory) continue;
        bool isNewer = (e.status == wanted);
        if (!isNewer && e.status == foldercompare::Different
            && e.leftModifiedMs >= 0 && e.rightModifiedMs >= 0) {
            const qint64 delta = foldercompare::effectiveTimeDeltaMs(
                e.leftModifiedMs, e.rightModifiedMs, tolMs, ignoreDst);
            isNewer = rightSide ? (delta < -tolMs) : (delta > tolMs);
        }
        if (isNewer) {
            ui_.table->selectionModel()->select(
                model_->index(r, 0),
                QItemSelectionModel::Select | QItemSelectionModel::Rows);
            ++matched;
        }
    }
    if (ui_.statusLabel) {
        ui_.statusLabel->setText(
            i18n::tr("已选中 %1 个%2较新文件。").arg(matched).arg(rightSide ? i18n::tr("右侧") : i18n::tr("左侧")));
    }
    emit copyButtonsUpdateRequested();
    return matched;
}

int FolderTreeController::selectOrphans(bool rightSide)
{
    if (!ui_.table || !ui_.table->selectionModel() || !model_) return 0;
    ui_.table->clearSelection();
    int matched = 0;
    const foldercompare::EntryStatus wanted = rightSide
        ? foldercompare::RightOnly : foldercompare::LeftOnly;
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int idx = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (idx < 0 || idx >= entries_.size()) continue;
        const foldercompare::FolderEntry& e = entries_.at(idx);
        if (e.status == wanted) {
            ui_.table->selectionModel()->select(
                model_->index(r, 0),
                QItemSelectionModel::Select | QItemSelectionModel::Rows);
            ++matched;
        }
    }
    if (ui_.statusLabel) {
        ui_.statusLabel->setText(
            i18n::tr("已选中 %1 个仅%2存在的项。").arg(matched).arg(rightSide ? i18n::tr("右侧") : i18n::tr("左侧")));
    }
    emit copyButtonsUpdateRequested();
    return matched;
}

int FolderTreeController::selectDifferences()
{
    if (!ui_.table || !ui_.table->selectionModel() || !model_) return 0;
    ui_.table->clearSelection();
    int matched = 0;
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int idx = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (idx < 0 || idx >= entries_.size()) continue;
        const foldercompare::FolderEntry& e = entries_.at(idx);
        if (foldercompare::isDifferentStatus(e.status)) {
            ui_.table->selectionModel()->select(
                model_->index(r, 0),
                QItemSelectionModel::Select | QItemSelectionModel::Rows);
            ++matched;
        }
    }
    if (ui_.statusLabel) {
        ui_.statusLabel->setText(i18n::tr("已选中 %1 个差异项。").arg(matched));
    }
    emit copyButtonsUpdateRequested();
    return matched;
}

int FolderTreeController::selectAllNewer(qint64 tolMs, bool ignoreDst)
{
    if (!ui_.table || !ui_.table->selectionModel() || !model_) return 0;
    ui_.table->clearSelection();
    int matched = 0;
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int idx = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (idx < 0 || idx >= entries_.size()) continue;
        const foldercompare::FolderEntry& e = entries_.at(idx);
        if (e.isDirectory) continue;
        bool isNewer = (e.status == foldercompare::LeftNewer || e.status == foldercompare::RightNewer);
        if (!isNewer && e.status == foldercompare::Different
            && e.leftModifiedMs >= 0 && e.rightModifiedMs >= 0) {
            const qint64 delta = foldercompare::effectiveTimeDeltaMs(
                e.leftModifiedMs, e.rightModifiedMs, tolMs, ignoreDst);
            isNewer = qAbs(delta) > tolMs;
        }
        if (isNewer) {
            ui_.table->selectionModel()->select(
                model_->index(r, 0),
                QItemSelectionModel::Select | QItemSelectionModel::Rows);
            ++matched;
        }
    }
    if (ui_.statusLabel) {
        ui_.statusLabel->setText(i18n::tr("已选中 %1 个较新文件。").arg(matched));
    }
    emit copyButtonsUpdateRequested();
    return matched;
}

int FolderTreeController::selectAllOrphans()
{
    if (!ui_.table || !ui_.table->selectionModel() || !model_) return 0;
    ui_.table->clearSelection();
    int matched = 0;
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int idx = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (idx < 0 || idx >= entries_.size()) continue;
        const foldercompare::FolderEntry& e = entries_.at(idx);
        if (e.status == foldercompare::LeftOnly || e.status == foldercompare::RightOnly) {
            ui_.table->selectionModel()->select(
                model_->index(r, 0),
                QItemSelectionModel::Select | QItemSelectionModel::Rows);
            ++matched;
        }
    }
    if (ui_.statusLabel) {
        ui_.statusLabel->setText(i18n::tr("已选中 %1 个仅单侧存在的项。").arg(matched));
    }
    emit copyButtonsUpdateRequested();
    return matched;
}

void FolderTreeController::applyFilter(int)
{
    refreshTable();
    const int curIdx = ui_.filterCombo ? ui_.filterCombo->currentIndex() : 0;
    for (int i = 0; i < 8; ++i) {
        if (ui_.filterActions[i] && ui_.filterCombo) {
            ui_.filterActions[i]->setChecked(curIdx == i);
        }
    }
    if (ui_.activeFilterBadge && ui_.filterCombo) {
        const bool isAdv = curIdx >= 3 && curIdx < ui_.filterCombo->count();
        ui_.activeFilterBadge->setProperty("bfcCommandHidden", !isAdv);
        ui_.activeFilterBadge->setVisible(isAdv);
        if (isAdv) {
            ui_.activeFilterBadge->setText(ui_.filterCombo->itemText(curIdx) + QStringLiteral(" ×"));
            ui_.activeFilterBadge->setChecked(true);
        }
        for (QWidget* p = ui_.activeFilterBadge->parentWidget(); p; p = p->parentWidget()) {
            if (auto* bar = qobject_cast<ResponsiveCommandBar*>(p)) {
                bar->refreshLayout();
                break;
            }
        }
    }
    if (!entries_.isEmpty() && ui_.statusLabel) {
        ui_.statusLabel->setText(i18n::tr("当前显示 ")
                                 + QString::number(model_->visibleFileCount())
                                 + i18n::tr(" / ")
                                 + QString::number(entries_.size())
                                 + i18n::tr(" 个结果。"));
    }
}

void FolderTreeController::refreshTable()
{
    const int filterIdx = ui_.filterCombo ? ui_.filterCombo->currentIndex() : 0;
    model_->setFilter(filterIdx);
    if (ui_.pairedResults) {
        ui_.pairedResults->setEmptyText(
            !entries_.isEmpty() && filterIdx != 0 && model_->rowCount() == 0
                ? i18n::tr("当前筛选没有匹配结果")
                : i18n::tr("没有可显示的比较结果"));
        ui_.pairedResults->refreshNavigation();
    }
    if (ui_.statusSpine) ui_.statusSpine->update();
    emit copyButtonsUpdateRequested();
}

bool FolderTreeController::applyQuickExclude(
    const QString& pattern,
    bool isBusy,
    const std::function<foldercompare::FolderCompareOptions()>& buildOptions,
    const std::function<void()>& updateSyncPreviewCb)
{
    const QString cleaned = pattern.trimmed();
    if (isBusy || cleaned.isEmpty() || !ui_.excludeEdit) return false;

    QStringList existing = splitPatterns(ui_.excludeEdit->text());
    bool alreadyPresent = false;
    for (const QString& item : std::as_const(existing)) {
        if (item.compare(cleaned, Qt::CaseInsensitive) == 0) {
            alreadyPresent = true;
            break;
        }
    }
    if (!alreadyPresent) {
        existing.append(cleaned);
        ui_.excludeEdit->setText(existing.join(QLatin1Char(';')));
    }

    const foldercompare::FolderCompareOptions opts = buildOptions ? buildOptions() : foldercompare::FolderCompareOptions{};
    QVector<foldercompare::FolderEntry> kept;
    kept.reserve(entries_.size());
    int hiddenCount = 0;
    for (const foldercompare::FolderEntry& entry : std::as_const(entries_)) {
        QString rel = QDir::fromNativeSeparators(entry.relativePath);
        while (rel.endsWith(QLatin1Char('/'))) rel.chop(1);
        const bool keep = entry.isDirectory
            ? (!foldercompare::shouldExcludeDirectory(opts, rel)
               && foldercompare::shouldIncludePath(opts, rel))
            : foldercompare::shouldIncludePath(opts, rel);
        if (keep) {
            kept.append(entry);
        } else {
            ++hiddenCount;
        }
    }
    model_->replaceEntries(kept);
    refreshTable();
    if (ui_.syncPanel && ui_.syncPanel->isVisible() && updateSyncPreviewCb) {
        updateSyncPreviewCb();
    }
    const QString msg = i18n::tr("已排除“%1”，隐藏 %2 项（剩余 %3 项）。")
        .arg(cleaned).arg(hiddenCount).arg(entries_.size());
    if (ui_.statusLabel) ui_.statusLabel->setText(msg);
    if (ui_.pairedResults) ToastWidget::showToast(ui_.pairedResults, msg);
    if (ui_.logView) {
        ui_.logView->appendPlainText(QDateTime::currentDateTime().toString(i18n::tr("HH:mm:ss ")) + msg);
    }
    return true;
}

void FolderTreeController::updateBreadcrumbBar(const QString& leftRoot, const QString& rightRoot)
{
    if (!ui_.breadcrumbBar) return;
    if (leftRoot.isEmpty() || rightRoot.isEmpty()) {
        ui_.breadcrumbBar->setPathTrail(QString(), {}, false);
        return;
    }
    const QString cleanL = QDir::cleanPath(leftRoot);
    const QString cleanR = QDir::cleanPath(rightRoot);
    const QString expectedL = baseSubSegments_.isEmpty()
        ? baseAnchorLeft_
        : QDir::cleanPath(QDir(baseAnchorLeft_).filePath(baseSubSegments_.join(QLatin1Char('/'))));
    const QString expectedR = baseSubSegments_.isEmpty()
        ? baseAnchorRight_
        : QDir::cleanPath(QDir(baseAnchorRight_).filePath(baseSubSegments_.join(QLatin1Char('/'))));
    if (baseAnchorLeft_.isEmpty()
        || cleanL.compare(expectedL, Qt::CaseInsensitive) != 0
        || cleanR.compare(expectedR, Qt::CaseInsensitive) != 0) {
        baseAnchorLeft_ = cleanL;
        baseAnchorRight_ = cleanR;
        baseSubSegments_.clear();
    }
    const auto dirLabel = [](const QString& path) {
        const QString name = QDir(path).dirName();
        return name.isEmpty() ? QDir::toNativeSeparators(path) : name;
    };
    const QString rootLabel = dirLabel(baseAnchorLeft_) + i18n::tr(" ↔ ") + dirLabel(baseAnchorRight_);
    bool canGoUp = !baseSubSegments_.isEmpty();
    if (!canGoUp && !foldercompare::isSnapshotPath(cleanL) && !foldercompare::isSnapshotPath(cleanR)) {
        QDir lDir(cleanL);
        QDir rDir(cleanR);
        canGoUp = lDir.cdUp() && rDir.cdUp();
    }
    ui_.breadcrumbBar->setPathTrail(rootLabel, baseSubSegments_, canGoUp);
}

std::optional<QPair<QString, QString>> FolderTreeController::resolveSubfolderBase(
    const QString& dirRel,
    const QString& leftRoot,
    const QString& rightRoot,
    bool isBusy)
{
    if (isBusy) return std::nullopt;
    QString cleanRel = QDir::fromNativeSeparators(dirRel).trimmed();
    while (cleanRel.startsWith(QLatin1Char('/'))) cleanRel.remove(0, 1);
    while (cleanRel.endsWith(QLatin1Char('/'))) cleanRel.chop(1);
    if (cleanRel.isEmpty() || leftRoot.isEmpty() || rightRoot.isEmpty()) return std::nullopt;
    if (foldercompare::isSnapshotPath(leftRoot) || foldercompare::isSnapshotPath(rightRoot)) {
        if (ui_.statusLabel) ui_.statusLabel->setText(i18n::tr("目录快照暂不支持将子目录设为基准文件夹。"));
        return std::nullopt;
    }

    const QString newLeft = QDir::cleanPath(QDir(leftRoot).filePath(cleanRel));
    const QString newRight = QDir::cleanPath(QDir(rightRoot).filePath(cleanRel));
    if (!QFileInfo(newLeft).isDir() || !QFileInfo(newRight).isDir()) {
        if (ui_.statusLabel) ui_.statusLabel->setText(i18n::tr("该子目录仅存在于单侧，无法设为双侧基准文件夹。"));
        return std::nullopt;
    }

    if (baseAnchorLeft_.isEmpty() || baseAnchorRight_.isEmpty()) {
        baseAnchorLeft_ = QDir::cleanPath(leftRoot);
        baseAnchorRight_ = QDir::cleanPath(rightRoot);
        baseSubSegments_.clear();
    }
    const QStringList extra = cleanRel.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString& seg : extra) {
        baseSubSegments_.append(seg);
    }
    return QPair<QString, QString>{newLeft, newRight};
}

std::optional<QPair<QString, QString>> FolderTreeController::resolveBaseLevel(int levelIndex, bool isBusy)
{
    if (isBusy || baseAnchorLeft_.isEmpty() || baseAnchorRight_.isEmpty()) return std::nullopt;
    if (levelIndex < 0 || levelIndex > baseSubSegments_.size()) return std::nullopt;
    if (levelIndex == baseSubSegments_.size()) return std::nullopt;

    const QStringList nextSegments = baseSubSegments_.mid(0, levelIndex);
    const QString subRel = nextSegments.join(QLatin1Char('/'));
    const QString targetLeft = subRel.isEmpty()
        ? baseAnchorLeft_
        : QDir::cleanPath(QDir(baseAnchorLeft_).filePath(subRel));
    const QString targetRight = subRel.isEmpty()
        ? baseAnchorRight_
        : QDir::cleanPath(QDir(baseAnchorRight_).filePath(subRel));
    if (!QFileInfo(targetLeft).isDir() || !QFileInfo(targetRight).isDir()) {
        if (ui_.statusLabel) ui_.statusLabel->setText(i18n::tr("目标基准文件夹已不存在。"));
        return std::nullopt;
    }
    baseSubSegments_ = nextSegments;
    return QPair<QString, QString>{targetLeft, targetRight};
}

std::optional<QPair<QString, QString>> FolderTreeController::resolveParentBase(
    const QString& leftRoot,
    const QString& rightRoot,
    bool isBusy)
{
    if (isBusy) return std::nullopt;
    if (!baseSubSegments_.isEmpty()) {
        return resolveBaseLevel(baseSubSegments_.size() - 1, isBusy);
    }
    if (leftRoot.isEmpty() || rightRoot.isEmpty()
        || foldercompare::isSnapshotPath(leftRoot)
        || foldercompare::isSnapshotPath(rightRoot)) {
        return std::nullopt;
    }
    QDir lDir(leftRoot);
    QDir rDir(rightRoot);
    const QString oldL = QDir::cleanPath(lDir.absolutePath());
    const QString oldR = QDir::cleanPath(rDir.absolutePath());
    if (!lDir.cdUp() || !rDir.cdUp()) {
        return std::nullopt;
    }
    const QString parentL = QDir::cleanPath(lDir.absolutePath());
    const QString parentR = QDir::cleanPath(rDir.absolutePath());
    if (parentL.compare(oldL, Qt::CaseInsensitive) == 0
        && parentR.compare(oldR, Qt::CaseInsensitive) == 0) {
        return std::nullopt;
    }
    baseAnchorLeft_ = parentL;
    baseAnchorRight_ = parentR;
    baseSubSegments_.clear();
    return QPair<QString, QString>{parentL, parentR};
}

void FolderTreeController::installCrossSideDragDrop(
    QWidget* dragTokenOwner,
    const std::function<bool()>& isBusyFn,
    const std::function<void(int, int, bool)>& onDropFn)
{
    if (!dragDropFilter_ && ui_.table && ui_.pairedResults && ui_.pairedResults->rightView()) {
        dragDropFilter_ = new FolderCrossSideDragFilter(
            dragTokenOwner, ui_.table, ui_.pairedResults->rightView(), isBusyFn, onDropFn, this);
    }
}
