#include "foldercomparedialog_internal.h"

#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPointer>

using namespace foldercomparedialog_detail;

namespace {

constexpr const char* kFolderDragMime = "application/x-compare-folder-rows";

bool isVirtualPath(const QString& path)
{
    if (path.isEmpty()) return false;
    const int hashPos = path.indexOf(QLatin1Char('#'));
    if (hashPos > 0 && foldercompare::isSnapshotPath(path.left(hashPos))) {
        return true;
    }
    const int bangPos = path.indexOf(QLatin1Char('!'));
    if (bangPos > 0 && archivecompare::isSupportedArchivePath(path.left(bangPos))) {
        return true;
    }
    return false;
}

class FolderCrossSideDragFilter final : public QObject {
public:
    FolderCrossSideDragFilter(FolderCompareDialog* dialog,
                              QTableView* leftView,
                              QTableView* rightView)
        : QObject(dialog),
          dialog_(dialog),
          leftView_(leftView),
          rightView_(rightView)
    {
        for (QTableView* view : {leftView_, rightView_}) {
            view->viewport()->installEventFilter(this);
        }
    }

protected:
    int parseOwnDragSide(const QMimeData* mime) const
    {
        if (!mime || !mime->hasFormat(QString::fromLatin1(kFolderDragMime))) return 0;
        const QByteArray raw = mime->data(QString::fromLatin1(kFolderDragMime));
        const int sep = raw.indexOf(':');
        if (sep <= 0) return 0;
        bool ptrOk = false;
        const quintptr token = raw.left(sep).toULongLong(&ptrOk);
        if (!ptrOk || token != reinterpret_cast<quintptr>(dialog_)) return 0;
        const int srcSide = raw.mid(sep + 1).toInt();
        return (srcSide == 1 || srcSide == 2) ? srcSide : 0;
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        QTableView* view = nullptr;
        int side = 0;
        if (watched == leftView_->viewport()) {
            view = leftView_;
            side = 1;
        } else if (watched == rightView_->viewport()) {
            view = rightView_;
            side = 2;
        } else {
            return QObject::eventFilter(watched, event);
        }

        switch (event->type()) {
        case QEvent::MouseButtonPress: {
            auto* me = static_cast<QMouseEvent*>(event);
            deferredSingleRow_ = -1;
            if (me->button() == Qt::LeftButton && !dialog_->busy()) {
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
                        return true; // Preserve multi-row selection for cross-side drag.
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
                || pressRow_ < 0 || dialog_->busy()) {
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
            if (!targetView || !targetView->viewport()) return true;
            const bool prevViewDrop = targetView->acceptDrops();
            const bool prevVpDrop = targetView->viewport()->acceptDrops();
            targetView->setAcceptDrops(true);
            targetView->viewport()->setAcceptDrops(true);
            auto* mime = new QMimeData;
            mime->setData(QString::fromLatin1(kFolderDragMime),
                          QByteArray::number(reinterpret_cast<quintptr>(dialog_))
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
            if (srcSide == 0 || srcSide == side || dialog_->busy()) {
                de->ignore();
                return false;
            }
            const bool moveIntent = (de->keyboardModifiers() & Qt::ShiftModifier) != 0;
            de->setDropAction(moveIntent ? Qt::MoveAction : Qt::CopyAction);
            de->accept();
            return true;
        }
        case QEvent::Drop: {
            auto* de = static_cast<QDropEvent*>(event);
            const int srcSide = parseOwnDragSide(de->mimeData());
            if (srcSide == 0 || srcSide == side || dialog_->busy()) {
                de->ignore();
                return false;
            }
            const bool moveIntent = (de->keyboardModifiers() & Qt::ShiftModifier) != 0;
            de->setDropAction(moveIntent ? Qt::MoveAction : Qt::CopyAction);
            de->accept();
            QMetaObject::invokeMethod(
                dialog_,
                [dlg = dialog_, srcSide, side, moveIntent]() {
                    dlg->handleCrossSideDrop(srcSide, side, moveIntent);
                },
                Qt::QueuedConnection);
            return true;
        }
        default:
            return QObject::eventFilter(watched, event);
        }
    }

private:
    FolderCompareDialog* dialog_ = nullptr;
    QTableView* leftView_ = nullptr;
    QTableView* rightView_ = nullptr;
    int pressSide_ = 0;
    int pressRow_ = -1;
    int deferredSingleRow_ = -1;
    QPoint pressPos_;
    bool wasAlreadySelected_ = false;
};

} // namespace

void FolderCompareDialog::installCrossSideDragDrop()
{
    if (!dragDropFilter_ && table_ && pairedResults_ && pairedResults_->rightView()) {
        dragDropFilter_ = new FolderCrossSideDragFilter(this, table_, pairedResults_->rightView());
    }
}

bool FolderCompareDialog::handleCrossSideDrop(int sourceSide, int targetSide, bool moveAction)
{
    if (busy() || sourceSide == targetSide || (sourceSide != 1 && sourceSide != 2)
        || (targetSide != 1 && targetSide != 2)) {
        return false;
    }
    const bool toRight = (sourceSide == 1 && targetSide == 2);
    if (moveAction) {
        if (toRight) moveRightSide();
        else moveLeftSide();
    } else {
        if (toRight) copyRightSide();
        else copyLeftSide();
    }
    return true;
}

bool FolderCompareDialog::applyQuickExclude(const QString& pattern)
{
    const QString cleaned = pattern.trimmed();
    if (busy() || cleaned.isEmpty()) return false;

    QStringList existing = splitPatterns(excludeEdit_->text());
    bool alreadyPresent = false;
    for (const QString& item : existing) {
        if (item.compare(cleaned, Qt::CaseInsensitive) == 0) {
            alreadyPresent = true;
            break;
        }
    }
    if (!alreadyPresent) {
        existing.append(cleaned);
        excludeEdit_->setText(existing.join(QLatin1Char(';')));
    }

    const foldercompare::FolderCompareOptions opts = buildCurrentCompareOptions();
    QVector<foldercompare::FolderEntry> kept;
    kept.reserve(entries_.size());
    int hiddenCount = 0;
    for (const foldercompare::FolderEntry& entry : entries_) {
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
    if (syncPanel_->isVisible()) updateSyncPreview();
    statusLabel_->setText(
        text("已排除“%1”，隐藏 %2 项（剩余 %3 项）。")
            .arg(cleaned).arg(hiddenCount).arg(entries_.size()));
    logView_->appendPlainText(
        QDateTime::currentDateTime().toString(text("HH:mm:ss "))
        + statusLabel_->text());
    return true;
}

bool FolderCompareDialog::setSubfolderAsBase(const QString& dirRel)
{
    if (busy()) return false;
    QString cleanRel = QDir::fromNativeSeparators(dirRel).trimmed();
    while (cleanRel.startsWith(QLatin1Char('/'))) cleanRel.remove(0, 1);
    while (cleanRel.endsWith(QLatin1Char('/'))) cleanRel.chop(1);
    if (cleanRel.isEmpty() || leftRoot_.isEmpty() || rightRoot_.isEmpty()) return false;
    if (foldercompare::isSnapshotPath(leftRoot_) || foldercompare::isSnapshotPath(rightRoot_)) {
        statusLabel_->setText(text("目录快照暂不支持将子目录设为基准文件夹。"));
        return false;
    }

    const QString newLeft = QDir::cleanPath(QDir(leftRoot_).filePath(cleanRel));
    const QString newRight = QDir::cleanPath(QDir(rightRoot_).filePath(cleanRel));
    if (!QFileInfo(newLeft).isDir() || !QFileInfo(newRight).isDir()) {
        statusLabel_->setText(text("该子目录仅存在于单侧，无法设为双侧基准文件夹。"));
        return false;
    }

    if (baseAnchorLeft_.isEmpty() || baseAnchorRight_.isEmpty()) {
        baseAnchorLeft_ = QDir::cleanPath(leftRoot_);
        baseAnchorRight_ = QDir::cleanPath(rightRoot_);
        baseSubSegments_.clear();
    }
    const QStringList extra = cleanRel.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString& seg : extra) {
        baseSubSegments_.append(seg);
    }

    leftEdit_->setText(newLeft);
    rightEdit_->setText(newRight);
    startCompare();
    return true;
}

bool FolderCompareDialog::navigateToBaseLevel(int levelIndex)
{
    if (busy() || baseAnchorLeft_.isEmpty() || baseAnchorRight_.isEmpty()) return false;
    if (levelIndex < 0 || levelIndex > baseSubSegments_.size()) return false;
    if (levelIndex == baseSubSegments_.size()) return true;

    const QStringList nextSegments = baseSubSegments_.mid(0, levelIndex);
    const QString subRel = nextSegments.join(QLatin1Char('/'));
    const QString targetLeft = subRel.isEmpty()
        ? baseAnchorLeft_
        : QDir::cleanPath(QDir(baseAnchorLeft_).filePath(subRel));
    const QString targetRight = subRel.isEmpty()
        ? baseAnchorRight_
        : QDir::cleanPath(QDir(baseAnchorRight_).filePath(subRel));
    if (!QFileInfo(targetLeft).isDir() || !QFileInfo(targetRight).isDir()) {
        statusLabel_->setText(text("目标基准文件夹已不存在。"));
        return false;
    }
    baseSubSegments_ = nextSegments;
    leftEdit_->setText(targetLeft);
    rightEdit_->setText(targetRight);
    startCompare();
    return true;
}

bool FolderCompareDialog::navigateParentBase()
{
    if (busy()) return false;
    if (!baseSubSegments_.isEmpty()) {
        return navigateToBaseLevel(baseSubSegments_.size() - 1);
    }
    if (leftRoot_.isEmpty() || rightRoot_.isEmpty()
        || foldercompare::isSnapshotPath(leftRoot_)
        || foldercompare::isSnapshotPath(rightRoot_)) {
        return false;
    }
    QDir lDir(leftRoot_);
    QDir rDir(rightRoot_);
    const QString oldL = QDir::cleanPath(lDir.absolutePath());
    const QString oldR = QDir::cleanPath(rDir.absolutePath());
    if (!lDir.cdUp() || !rDir.cdUp()) {
        return false;
    }
    const QString parentL = QDir::cleanPath(lDir.absolutePath());
    const QString parentR = QDir::cleanPath(rDir.absolutePath());
    if (parentL.compare(oldL, Qt::CaseInsensitive) == 0
        && parentR.compare(oldR, Qt::CaseInsensitive) == 0) {
        return false;
    }
    baseAnchorLeft_ = parentL;
    baseAnchorRight_ = parentR;
    baseSubSegments_.clear();
    leftEdit_->setText(parentL);
    rightEdit_->setText(parentR);
    startCompare();
    return true;
}

void FolderCompareDialog::updateBreadcrumbBar()
{
    if (!breadcrumbBar_) return;
    if (leftRoot_.isEmpty() || rightRoot_.isEmpty()) {
        breadcrumbBar_->setPathTrail(QString(), {}, false);
        return;
    }
    const QString cleanL = QDir::cleanPath(leftRoot_);
    const QString cleanR = QDir::cleanPath(rightRoot_);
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
    const QString rootLabel = dirLabel(baseAnchorLeft_) + text(" ↔ ") + dirLabel(baseAnchorRight_);
    bool canGoUp = !baseSubSegments_.isEmpty();
    if (!canGoUp && !foldercompare::isSnapshotPath(cleanL) && !foldercompare::isSnapshotPath(cleanR)) {
        QDir lDir(cleanL);
        QDir rDir(cleanR);
        canGoUp = lDir.cdUp() && rDir.cdUp();
    }
    breadcrumbBar_->setPathTrail(rootLabel, baseSubSegments_, canGoUp);
}

bool FolderCompareDialog::beginInlineRename(int row, bool onRight)
{
    if (busy() || !model_ || row < 0 || row >= model_->rowCount()) return false;
    const QModelIndex idx0 = model_->index(row, 0);
    const int entryIndex = idx0.data(Qt::UserRole).toInt();
    if (entryIndex < 0 || entryIndex >= entries_.size()) {
        return false;
    }
    const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
    if (entry.isDirectory) return false;
    const QString targetPath = onRight ? entry.rightPath : entry.leftPath;
    if (targetPath.isEmpty() || isVirtualPath(targetPath)) {
        statusLabel_->setText(text("当前侧没有可原地重命名的本地文件。"));
        return false;
    }
    QTableView* view = onRight ? pairedResults_->rightView() : table_;
    if (!view) return false;
    model_->armInlineEdit(row, onRight ? 2 : 1);
    const QModelIndex editIdx = model_->index(row, 1);
    view->setFocus();
    view->setCurrentIndex(editIdx);
    view->edit(editIdx);
    if (!view->viewport() || !view->viewport()->findChild<QLineEdit*>()) {
        model_->disarmInlineEdit();
        return false;
    }
    return true;
}

void FolderCompareDialog::commitInlineRename(int entryIndex, bool onRight, const QString& newName)
{
    if (busy() || entryIndex < 0 || entryIndex >= entries_.size()) return;
    const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
    if (entry.isDirectory) return;
    const QString source = onRight ? entry.rightPath : entry.leftPath;
    if (source.isEmpty() || isVirtualPath(source)) return;
    const QString currentName = QFileInfo(source).fileName();
    const QString trimmed = newName.trimmed();
    if (trimmed.isEmpty() || trimmed == currentName) return;

    QString nameError;
    if (!folderrename::isValidName(trimmed, &nameError)) {
        statusLabel_->setText(text("重命名失败：") + nameError);
        QMessageBox::warning(this, text("文件名无效"), nameError);
        return;
    }
    folderoperation::Plan plan;
    plan.leftRoot = leftRoot_;
    plan.rightRoot = rightRoot_;
    folderoperation::Operation op;
    op.type = folderoperation::RenameFile;
    op.sourcePath = source;
    op.destinationPath = QFileInfo(source).dir().filePath(trimmed);
    op.relativePath = entry.relativePath;
    plan.operations.append(op);
    startOperationPlan(plan, QString(), false, true);
}

void FolderCompareDialog::populateContextMenu(QMenu& menu, int row, int viewSide)
{
    const auto ensureRowSelected = [this](int targetRow) {
        if (!table_->selectionModel()) return;
        for (const QModelIndex& sel : table_->selectionModel()->selectedRows()) {
            if (sel.row() == targetRow) return;
        }
        pairedResults_->selectRow(targetRow);
    };
    const QModelIndex idx = model_->index(row, 0);
    const int entryIndex = idx.isValid() ? idx.data(Qt::UserRole).toInt() : -1;
    if (entryIndex < 0) {
        const QString dirRel = idx.isValid() ? idx.data(Qt::UserRole + 2).toString() : QString();
        if (dirRel.isEmpty()) return;
        const QVector<int> dirEntries = indicesUnderDir(dirRel);
        int leftCount = 0;
        int rightCount = 0;
        for (int ei : dirEntries) {
            if (!entries_.at(ei).leftPath.isEmpty()) ++leftCount;
            if (!entries_.at(ei).rightPath.isEmpty()) ++rightCount;
        }
        const QString leftDir = QDir(leftRoot_).filePath(dirRel);
        const QString rightDir = QDir(rightRoot_).filePath(dirRel);
        QAction* setBaseAct = menu.addAction(text("设为基准文件夹"));
        setBaseAct->setEnabled(!busy() && QFileInfo(leftDir).isDir() && QFileInfo(rightDir).isDir());
        connect(setBaseAct, &QAction::triggered, this, [this, dirRel]() {
            setSubfolderAsBase(dirRel);
        });
        QAction* toggleAct = menu.addAction(text("展开 / 折叠此目录 (Space)"));
        connect(toggleAct, &QAction::triggered, this, [this, row]() {
            if (model_->toggleDirectory(row)) pairedResults_->refreshNavigation();
        });
        QAction* refreshDirAct = menu.addAction(text("局部刷新此目录"));
        refreshDirAct->setEnabled(!busy());
        connect(refreshDirAct, &QAction::triggered, this, [this, dirRel]() {
            refreshRelativePaths({}, {dirRel});
        });
        menu.addSeparator();
        QAction* toRightAct = menu.addAction(text("复制目录到右侧"));
        toRightAct->setEnabled(!busy() && leftCount > 0);
        connect(toRightAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
            ensureRowSelected(row);
            copyRightSide();
        });
        QAction* toLeftAct = menu.addAction(text("复制目录到左侧"));
        toLeftAct->setEnabled(!busy() && rightCount > 0);
        connect(toLeftAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
            ensureRowSelected(row);
            copyLeftSide();
        });
        QString cleanDirRel = QDir::fromNativeSeparators(dirRel).trimmed();
        while (cleanDirRel.startsWith(QLatin1Char('/'))) cleanDirRel.remove(0, 1);
        while (cleanDirRel.endsWith(QLatin1Char('/'))) cleanDirRel.chop(1);
        QAction* excludeDirAct = menu.addAction(
            cleanDirRel.isEmpty()
                ? text("排除此目录...")
                : text("排除此目录 (%1)").arg(cleanDirRel));
        excludeDirAct->setEnabled(!busy() && !cleanDirRel.isEmpty());
        connect(excludeDirAct, &QAction::triggered, this, [this, cleanDirRel]() {
            applyQuickExclude(cleanDirRel + QLatin1Char('/'));
        });
        menu.addSeparator();
        QAction* renLeftAct = menu.addAction(text("批量重命名左侧目录文件..."));
        renLeftAct->setEnabled(!busy() && leftCount > 0);
        connect(renLeftAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
            ensureRowSelected(row);
            renameSelectedLeft();
        });
        QAction* renRightAct = menu.addAction(text("批量重命名右侧目录文件..."));
        renRightAct->setEnabled(!busy() && rightCount > 0);
        connect(renRightAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
            ensureRowSelected(row);
            renameSelectedRight();
        });
        QAction* touchDirAct = menu.addAction(text("批量修改时间与属性 (Touch)..."));
        touchDirAct->setEnabled(!busy() && (leftCount > 0 || rightCount > 0));
        connect(touchDirAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
            ensureRowSelected(row);
            touchSelected();
        });
        menu.addSeparator();
        menu.addAction(text("展开全部目录"), this, [this]() {
            model_->expandAll();
            pairedResults_->refreshNavigation();
        });
        menu.addAction(text("折叠全部目录"), this, [this]() {
            model_->collapseAll();
            pairedResults_->refreshNavigation();
        });
        const QString revealDir = (viewSide == 2 && QFileInfo::exists(rightDir))
            ? rightDir : (QFileInfo::exists(leftDir) ? leftDir : rightDir);
        QAction* revealAct = menu.addAction(text("在资源管理器中显示"));
        revealAct->setEnabled(!revealDir.isEmpty() && QFileInfo::exists(revealDir));
        connect(revealAct, &QAction::triggered, this, [revealDir]() {
            QProcess::startDetached(QStringLiteral("explorer.exe"),
                                    {QDir::toNativeSeparators(revealDir)});
        });
        return;
    }
    if (entryIndex >= entries_.size()) return;
    const foldercompare::FolderEntry entry = entries_.at(entryIndex);
    if (entry.isDirectory || (entry.leftPath.isEmpty() && entry.rightPath.isEmpty())) return;
    QAction* openAct = menu.addAction(text("打开比较 / 查看内容 (Enter)"));
    connect(openAct, &QAction::triggered, this, [this, row]() { openSelectedFile(row, 1); });
    QAction* openTextAct = menu.addAction(text("以文本方式打开"));
    connect(openTextAct, &QAction::triggered, this, [this, entry]() {
        bool ls = false, rs = false;
        QString err;
        const QString rl = resolveVirtualPath(entry.leftPath, &ls, &err);
        if (!err.isEmpty()) { statusLabel_->setText(err); return; }
        const QString rr = resolveVirtualPath(entry.rightPath, &rs, &err);
        if (!err.isEmpty()) { statusLabel_->setText(err); return; }
        emit openAsTextRequested(rl, rr);
    });
    QAction* refreshFileAct = menu.addAction(text("局部刷新此文件"));
    refreshFileAct->setEnabled(!busy() && !isVirtualPath(entry.leftPath) && !isVirtualPath(entry.rightPath));
    connect(refreshFileAct, &QAction::triggered, this, [this, entry]() {
        refreshRelativePaths({entry.relativePath}, {});
    });
    menu.addSeparator();
    QAction* toRightAct = menu.addAction(text("复制到右侧 (Ctrl+Alt+Right)"));
    toRightAct->setEnabled(!busy() && !entry.leftPath.isEmpty());
    connect(toRightAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        copyRightSide();
    });
    QAction* toLeftAct = menu.addAction(text("复制到左侧 (Ctrl+Alt+Left)"));
    toLeftAct->setEnabled(!busy() && !entry.rightPath.isEmpty());
    connect(toLeftAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        copyLeftSide();
    });
    QAction* moveRightAct = menu.addAction(text("移动到右侧"));
    moveRightAct->setEnabled(!busy() && !entry.leftPath.isEmpty());
    connect(moveRightAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        moveRightSide();
    });
    QAction* moveLeftAct = menu.addAction(text("移动到左侧"));
    moveLeftAct->setEnabled(!busy() && !entry.rightPath.isEmpty());
    connect(moveLeftAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        moveLeftSide();
    });
    QAction* delLeftAct = menu.addAction(text("删除左侧选中项..."));
    delLeftAct->setEnabled(!busy() && !entry.leftPath.isEmpty());
    connect(delLeftAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        deleteSelectedLeft();
    });
    QAction* delRightAct = menu.addAction(text("删除右侧选中项..."));
    delRightAct->setEnabled(!busy() && !entry.rightPath.isEmpty());
    connect(delRightAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        deleteSelectedRight();
    });
    menu.addSeparator();
    const QFileInfo relInfo(entry.relativePath);
    QAction* excludeFileAct = menu.addAction(text("排除此文件 (%1)").arg(relInfo.fileName()));
    excludeFileAct->setEnabled(!busy());
    connect(excludeFileAct, &QAction::triggered, this, [this, relInfo]() {
        applyQuickExclude(relInfo.fileName());
    });
    if (!relInfo.suffix().isEmpty()) {
        const QString extPat = QStringLiteral("*.") + relInfo.suffix();
        QAction* excludeExtAct = menu.addAction(text("排除所有 %1 文件").arg(extPat));
        excludeExtAct->setEnabled(!busy());
        connect(excludeExtAct, &QAction::triggered, this, [this, extPat]() {
            applyQuickExclude(extPat);
        });
    }
    const bool sideHasLocal = (viewSide == 2)
        ? (!entry.rightPath.isEmpty() && !isVirtualPath(entry.rightPath))
        : (!entry.leftPath.isEmpty() && !isVirtualPath(entry.leftPath));
    QAction* inlineRenAct = menu.addAction(text("原地重命名 (F2)"));
    inlineRenAct->setEnabled(!busy() && sideHasLocal);
    connect(inlineRenAct, &QAction::triggered, this, [this, row, viewSide]() {
        beginInlineRename(row, viewSide == 2);
    });
    QAction* renAct = menu.addAction(viewSide == 2 ? text("重命名右侧...") : text("重命名左侧..."));
    renAct->setEnabled(!busy() && sideHasLocal);
    connect(renAct, &QAction::triggered, this, [this, row, viewSide, ensureRowSelected]() {
        ensureRowSelected(row);
        renameSelected(viewSide == 2);
    });
    QAction* touchAct = menu.addAction(text("修改时间与属性 (Touch)..."));
    touchAct->setEnabled(!busy());
    connect(touchAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        touchSelected();
    });
    const QString revealPath = (viewSide == 2 && !entry.rightPath.isEmpty())
        ? entry.rightPath : (!entry.leftPath.isEmpty() ? entry.leftPath : entry.rightPath);
    QAction* revealAct = menu.addAction(text("在资源管理器中显示"));
    revealAct->setEnabled(!revealPath.isEmpty() && !isVirtualPath(revealPath));
    connect(revealAct, &QAction::triggered, this, [revealPath]() {
        QProcess::startDetached(QStringLiteral("explorer.exe"),
                                {QStringLiteral("/select,") + QDir::toNativeSeparators(revealPath)});
    });
}

void FolderCompareDialog::applyFilter(int)
{
    refreshTable();
    for (int i = 0; i < 3; ++i) filterActions_[i]->setChecked(filterCombo_->currentIndex() == i);
    if (!entries_.isEmpty()) {
        statusLabel_->setText(text("当前显示 ")
                              + QString::number(model_->visibleFileCount())
                              + text(" / ")
                              + QString::number(entries_.size())
                              + text(" 个结果。"));
    }
}

void FolderCompareDialog::refreshTable()
{
    model_->setFilter(filterCombo_->currentIndex());
    pairedResults_->setEmptyText(
        !entries_.isEmpty() && filterCombo_->currentIndex() != 0 && model_->rowCount() == 0
            ? text("当前筛选没有匹配结果")
            : text("没有可显示的比较结果"));
    pairedResults_->refreshNavigation();
    if (statusSpine_) statusSpine_->update();
    updateCopyButtons();
}

QVector<int> FolderCompareDialog::indicesUnderDir(const QString& dirRel) const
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

QVector<int> FolderCompareDialog::selectedIndices() const
{
    QVector<int> result;
    if (!table_->selectionModel()) return result;
    QSet<int> seen;
    const QModelIndexList selectedRows = table_->selectionModel()->selectedRows();
    for (const QModelIndex& index : selectedRows) {
        const int entryIndex = index.data(Qt::UserRole).toInt();
        if (entryIndex >= 0 && entryIndex < entries_.size()) {
            const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
            if (entry.isDirectory) {
                for (int childIdx : indicesUnderDir(entry.relativePath)) {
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
            for (int childIdx : indicesUnderDir(dirRel)) {
                if (!seen.contains(childIdx)) {
                    seen.insert(childIdx);
                    result.append(childIdx);
                }
            }
        }
    }
    return result;
}

int FolderCompareDialog::selectNewer(bool rightSide)
{
    if (!table_ || !table_->selectionModel() || !model_) return 0;
    table_->clearSelection();
    int matched = 0;
    const foldercompare::EntryStatus wanted = rightSide
        ? foldercompare::RightNewer : foldercompare::LeftNewer;
    const qint64 tolMs = syncToleranceMs();
    const bool ignoreDst = ignoreDstCheck_ && ignoreDstCheck_->isChecked();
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
            table_->selectionModel()->select(
                model_->index(r, 0),
                QItemSelectionModel::Select | QItemSelectionModel::Rows);
            ++matched;
        }
    }
    statusLabel_->setText(
        text("已选中 %1 个%2较新文件。").arg(matched).arg(rightSide ? text("右侧") : text("左侧")));
    updateCopyButtons();
    return matched;
}

int FolderCompareDialog::selectOrphans(bool rightSide)
{
    if (!table_ || !table_->selectionModel() || !model_) return 0;
    table_->clearSelection();
    int matched = 0;
    const foldercompare::EntryStatus wanted = rightSide
        ? foldercompare::RightOnly : foldercompare::LeftOnly;
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int idx = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (idx < 0 || idx >= entries_.size()) continue;
        const foldercompare::FolderEntry& e = entries_.at(idx);
        if (e.status == wanted) {
            table_->selectionModel()->select(
                model_->index(r, 0),
                QItemSelectionModel::Select | QItemSelectionModel::Rows);
            ++matched;
        }
    }
    statusLabel_->setText(
        text("已选中 %1 个%2孤立项。").arg(matched).arg(rightSide ? text("右侧") : text("左侧")));
    updateCopyButtons();
    return matched;
}
