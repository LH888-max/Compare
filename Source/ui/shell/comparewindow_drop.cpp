#include "comparewindow_internal.h"
#include "workflowrouter.h"

using namespace comparewindow_detail;

bool CompareWindow::openRoutedFiles(const QString& leftPath,
                                    const QString& rightPath,
                                    const QString& sourceName,
                                    const QString& parentId,
                                    const QString& relPath)
{
    const auto finishChild = [this, &parentId, &relPath, &leftPath, &rightPath]() {
        if (!parentId.isEmpty()) {
            bindChild(activeSessionIndex(), parentId, relPath, leftPath, rightPath);
        }
    };
    const bool singleSide = leftPath.isEmpty() != rightPath.isEmpty();
    const QString workflowId = routeForFiles(leftPath, rightPath);
    if (singleSide) {
        const bool isRight = leftPath.isEmpty();
        const QString& targetPath = isRight ? rightPath : leftPath;
        if (workflowId == QLatin1String("text")) {
            openSession(QStringLiteral("text"));
            if (auto* wf = workflowContract(workflowStack_->currentWidget())) {
                wf->previewWorkflowSingleSide(isRight, targetPath);
                finishChild();
                showStatus(text("已从") + sourceName + text("打开单侧文本内容预览。"), 6000);
                return true;
            }
        }
        if (workflowId == QLatin1String("image")) {
            openSession(QStringLiteral("image"));
            if (auto* wf = workflowContract(workflowStack_->currentWidget())) {
                wf->previewWorkflowSingleSide(isRight, targetPath);
                finishChild();
                showStatus(text("已从") + sourceName + text("打开单侧图像预览。"), 6000);
                return true;
            }
        }
        openSession(QStringLiteral("binary"));
        if (auto* wf = workflowContract(workflowStack_->currentWidget())) {
            wf->previewWorkflowSingleSide(isRight, targetPath);
            finishChild();
            wf->setDropStatus(text("已从") + sourceName + text("打开单侧二进制预览。"));
            return true;
        }
        return false;
    }
    if (workflowId != QLatin1String("binary")) {
        openSession(workflowId);
        QWidget* page = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        if (page) {
            auto setPath = [page](const QString& name, const QString& path) {
                if (QLineEdit* edit = page->findChild<QLineEdit*>(name)) {
                    edit->setText(path);
                    return true;
                }
                if (QComboBox* combo = page->findChild<QComboBox*>(name)) {
                    combo->setCurrentText(path);
                    return true;
                }
                return false;
            };
            const bool leftSet = setPath(workflowId + QStringLiteral("LeftPath"), leftPath);
            const bool rightSet = setPath(workflowId + QStringLiteral("RightPath"), rightPath);
            if (leftSet && rightSet) {
                startWorkflowCompare(page);
                finishChild();
                showStatus(text("已从") + sourceName
                               + text("按类型自动打开两个文件并开始比较。"), 6000);
                return true;
            }
        }
    }

    openSession(QStringLiteral("binary"));
    if (auto* wf = workflowContract(workflowStack_->currentWidget())) {
        finishChild();
        wf->setDropStatus(text("已从") + sourceName
                          + text("载入两个文件，正在自动比较。"));
        wf->openWorkflowPair(leftPath, rightPath, true);
        return true;
    }
    return false;
}

void CompareWindow::openDroppedUrls(const QVariantList& urls)
{
    handleDrop(urls, this);
}

void CompareWindow::openDroppedPath(const QString& path, bool rightSide)
{
    const QString normalized = QDir::toNativeSeparators(path);
    const QFileInfo info(normalized);
    if (!info.exists() || (!info.isFile() && !info.isDir())) {
        const QString msg = text("拖放路径不存在或不是普通文件/文件夹：") + normalized;
        showStatus(msg);
        return;
    }

    QWidget* page = workflowStack_ ? workflowStack_->currentWidget() : 0;
    if (auto* wf = workflowContract(page)) {
        if (wf->handleDropPaths({normalized}, page, QPointF(-1, -1), rightSide)) {
            return;
        }
    }
    const QString pageName = page ? page->objectName() : QString();
    QString workflowPrefix;
    if (pageName.endsWith(QStringLiteral("WorkflowPage"))) {
        workflowPrefix = pageName.left(pageName.size()
                                       - QStringLiteral("WorkflowPage").size());
    }
    if (page && !workflowPrefix.isEmpty()) {
        if (!info.isDir()) {
            const QString leftName = workflowPrefix + QStringLiteral("LeftPath");
            const QString rightName = workflowPrefix + QStringLiteral("RightPath");
            auto setPath = [page](const QString& name, const QString& value) {
                if (QLineEdit* edit = page->findChild<QLineEdit*>(name)) {
                    edit->setText(value);
                    return true;
                }
                if (QComboBox* combo = page->findChild<QComboBox*>(name)) {
                    combo->setCurrentText(value);
                    return true;
                }
                return false;
            };
            const QString sideName = rightSide ? rightName : leftName;
            const bool pathSet = setPath(sideName, normalized);
            if (pathSet) {
                const bool leftReady = (page->findChild<QLineEdit*>(leftName)
                                        && !page->findChild<QLineEdit*>(leftName)->text().trimmed().isEmpty())
                    || (page->findChild<QComboBox*>(leftName)
                        && !page->findChild<QComboBox*>(leftName)->currentText().trimmed().isEmpty());
                const bool rightReady = (page->findChild<QLineEdit*>(rightName)
                                         && !page->findChild<QLineEdit*>(rightName)->text().trimmed().isEmpty())
                    || (page->findChild<QComboBox*>(rightName)
                        && !page->findChild<QComboBox*>(rightName)->currentText().trimmed().isEmpty());
                if (leftReady && rightReady) {
                    startWorkflowCompare(page);
                }
                return;
            }
        }
    }

    if (info.isDir()) {
        showFolderCompare();
        page = workflowStack_->currentWidget();
        auto* folderPage = folderParentContract(page);
        if (!folderPage) {
            showStatus(text("当前页面无法接收文件夹拖放。"));
            return;
        }
        folderPage->handleDropPaths({normalized}, nullptr, QPointF(-1, -1), rightSide);
        return;
    }

    if (activeSessionIndex() < 0
        || sessions_.at(activeSessionIndex()).workflowId != QLatin1String("binary")
        || workflowStack_->currentWidget() != sessions_.at(activeSessionIndex()).page) {
        openSession(QStringLiteral("binary"));
    }
    if (auto* wf = workflowContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr)) {
        wf->handleDropPaths({normalized}, nullptr, QPointF(-1, -1), rightSide);
    }
}

void CompareWindow::handleDrop(const QVariantList& urls, QWidget* target,
                               const QPointF& dropPosition)
{
    IWorkflowPage* wf = dropWorkflowPage(target, this);
    if (!wf && workflowStack_) {
        wf = workflowContract(workflowStack_->currentWidget());
    }
    if (wf && wf->rejectBusyDrop()) {
        return;
    }
    const auto showDropStatus = [this, wf](const QString& message) {
        if (wf) {
            wf->setDropStatus(message);
        } else {
            showStatus(message);
        }
    };
    if (urls.isEmpty()) {
        showDropStatus(text("拖放内容中没有本地文件或文件夹。"));
        return;
    }
    const int maxDropCount = wf ? wf->maxDropCount() : 2;
    if (urls.size() > maxDropCount) {
        showDropStatus(maxDropCount == 3
                           ? text("三方合并一次最多拖放三个本地文件或文件夹。")
                           : text("一次拖放最多只能比较两个本地文件或文件夹。"));
        return;
    }

    const bool isTextPage = wf && wf->workflowId() == QLatin1String("text");
    QStringList paths;
    for (const QVariant& value : urls) {
        QUrl url = value.toUrl();
        if (!url.isValid()) {
            url = QUrl(value.toString());
        }
        if (!url.isLocalFile()) {
            showDropStatus(text("拖放只支持本地文件或文件夹。"));
            return;
        }
        const QString path = QDir::toNativeSeparators(url.toLocalFile());
        const QFileInfo info(path);
        if (!info.exists() || (!info.isFile() && !info.isDir())) {
            showDropStatus(isTextPage ? text("拖放项目不存在或不是普通文件/文件夹。")
                                      : text("拖放路径不存在或不是普通文件/文件夹：") + path);
            return;
        }
        paths.append(path);
    }

    if (wf && wf->handleDropPaths(paths, target, dropPosition)) {
        return;
    }

    bool rightSide = false;
    bool hasSide = false;
    if (target) {
        QWidget* cur = target;
        while (cur && cur != this) {
            const QString name = cur->objectName();
            if (name.contains(QStringLiteral("right"), Qt::CaseInsensitive)) {
                rightSide = true;
                hasSide = true;
                break;
            }
            if (name.contains(QStringLiteral("left"), Qt::CaseInsensitive)) {
                rightSide = false;
                hasSide = true;
                break;
            }
            cur = cur->parentWidget();
        }
    }
    if (!hasSide && target && dropPosition.x() >= 0 && dropPosition.y() >= 0) {
        const QPoint globalPoint = target->mapToGlobal(dropPosition.toPoint());
        QWidget* page = target;
        while (page && page != this
               && !page->objectName().endsWith(QStringLiteral("WorkflowPage"))) {
            page = page->parentWidget();
        }
        if (!page || page == this) {
            page = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        }
        if (page) {
            if (const auto resolved = workflowux::resolveDropSide(page, globalPoint, {}, {})) {
                rightSide = *resolved;
                hasSide = true;
            }
        }
    }

    if (paths.size() == 1) {
        openDroppedPath(paths.constFirst(), hasSide && rightSide);
        return;
    }
    const QFileInfo first(paths.at(0));
    const QFileInfo second(paths.at(1));
    if (first.isDir() != second.isDir()) {
        showDropStatus(text("拖放的两个项目必须同为文件或同为文件夹。"));
        return;
    }

    QWidget* page = workflowStack_ ? workflowStack_->currentWidget() : 0;
    const QString pageName = page ? page->objectName() : QString();
    QString workflowPrefix;
    if (pageName.endsWith(QStringLiteral("WorkflowPage"))) {
        workflowPrefix = pageName.left(pageName.size()
                                       - QStringLiteral("WorkflowPage").size());
    }
    if (!workflowPrefix.isEmpty() && workflowPrefix != QLatin1String("binary")) {
        auto setPath = [page](const QString& name, const QString& path) {
            if (QLineEdit* edit = page->findChild<QLineEdit*>(name)) {
                edit->setText(path);
                return true;
            }
            if (QComboBox* combo = page->findChild<QComboBox*>(name)) {
                combo->setCurrentText(path);
                return true;
            }
            return false;
        };
        const bool leftSet = setPath(workflowPrefix + QStringLiteral("LeftPath"), paths.at(0));
        const bool rightSet = setPath(workflowPrefix + QStringLiteral("RightPath"), paths.at(1));
        if (leftSet && rightSet) {
            if (!startWorkflowCompare(page)) {
                showStatus(text("当前比较页面无法自动开始比较。"));
            }
            return;
        }
    }
    openLocalPaths(paths, text("比较页拖放"));
}

void CompareWindow::openFolderFiles(const QString& leftPath, const QString& rightPath)
{
    QWidget* folderWidget = qobject_cast<QWidget*>(sender());
    if (!folderParentContract(folderWidget) && workflowStack_) {
        folderWidget = workflowStack_->currentWidget();
    }
    IWorkflowPage* folder = folderParentContract(folderWidget);
    QString parentId;
    QString relPath;
    if (folder && folderWidget) {
        for (const OpenSession& s : sessions_) {
            if (s.page == folderWidget) {
                parentId = s.sessionId;
                break;
            }
        }
        const WorkflowChildItem item = folder->findChildByPaths(leftPath, rightPath);
        relPath = item.relPath;
    }
    if (relPath.isEmpty()) {
        const QString p = !leftPath.isEmpty() ? leftPath : rightPath;
        relPath = QFileInfo(p).fileName();
    }
    if (!parentId.isEmpty() && !relPath.isEmpty()) {
        const int existing = childIndex(parentId, relPath);
        if (existing >= 0) {
            activateSession(existing);
            showStatus(text("已切换到已打开的子会话：%1").arg(sessions_.at(existing).title), 5000);
            return;
        }
    }

    openRoutedFiles(leftPath, rightPath, text("文件夹比较"), parentId, relPath);
}

void CompareWindow::openFolderAsText(const QString& leftPath, const QString& rightPath)
{
    QWidget* folderWidget = qobject_cast<QWidget*>(sender());
    if (!folderParentContract(folderWidget) && workflowStack_) {
        folderWidget = workflowStack_->currentWidget();
    }
    IWorkflowPage* folder = folderParentContract(folderWidget);
    QString parentId;
    QString relPath;
    if (folder && folderWidget) {
        for (const OpenSession& s : sessions_) {
            if (s.page == folderWidget) { parentId = s.sessionId; break; }
        }
        relPath = folder->findChildByPaths(leftPath, rightPath).relPath;
    }
    if (relPath.isEmpty()) relPath = QFileInfo(!leftPath.isEmpty() ? leftPath : rightPath).fileName();
    openSession(QStringLiteral("text"));
    auto* wf = workflowContract(workflowStack_->currentWidget());
    if (!wf) return;
    if (leftPath.isEmpty() != rightPath.isEmpty()) {
        const bool isRight = leftPath.isEmpty();
        wf->previewWorkflowSingleSide(isRight, isRight ? rightPath : leftPath);
    } else {
        wf->openWorkflowPair(leftPath, rightPath, true);
    }
    if (!parentId.isEmpty()) bindChild(activeSessionIndex(), parentId, relPath, leftPath, rightPath);
}

void CompareWindow::openArchiveFiles(const QString& leftPath, const QString& rightPath)
{
    openRoutedFiles(leftPath, rightPath, text("压缩包比较"));
}

void CompareWindow::openTextOffsets(const QString& leftPath,
                                    const QString& rightPath,
                                    quint64 offsetA,
                                    quint64 offsetB)
{
    openSession(QStringLiteral("binary"));
    if (auto* wf = workflowContract(workflowStack_->currentWidget())) {
        wf->openWorkflowAtOffsets(leftPath, rightPath, offsetA, offsetB);
    }
}

