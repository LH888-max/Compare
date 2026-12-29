#include "windowdroprouter.h"

#include "compareworkspace.h"
#include "dropoverlay.h"
#include "iworkflowpage.h"
#include "workflowrouter.h"
#include "workflowux.h"
#include "i18n.h"

#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QStackedWidget>
#include <QUrl>
#include <QWidget>

#include <algorithm>
#include <optional>

namespace {


IWorkflowPage* contractOf(QWidget* page)
{
    return page ? dynamic_cast<IWorkflowPage*>(page) : nullptr;
}

bool isDocExt(const QString& path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QLatin1String("docx") || ext == QLatin1String("pdf");
}

bool isTableNativeExt(const QString& path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QLatin1String("csv") || ext == QLatin1String("tsv")
        || ext == QLatin1String("tab") || ext == QLatin1String("txt")
        || ext == QLatin1String("html") || ext == QLatin1String("htm")
        || ext == QLatin1String("xlsx") || ext == QLatin1String("xlsm")
        || ext == QLatin1String("ods");
}

bool tryExtractSvnDiffPaths(const QStringList& args, QStringList* outPair)
{
    // Subversion diff-cmd invokes: [-u] -L <label1> -L <label2> <leftFile> <rightFile>
    if (args.size() < 6) {
        return false;
    }
    bool sawSvnFlag = false;
    QStringList positional;
    for (int i = 0; i < args.size(); ++i) {
        const QString& a = args.at(i);
        if (a == QLatin1String("-L") || a == QLatin1String("--label")) {
            sawSvnFlag = true;
            ++i; // Skip label value
            continue;
        }
        if (a == QLatin1String("-u") || a == QLatin1String("-U")
            || a.startsWith(QLatin1String("-u")) || a.startsWith(QLatin1String("-x"))) {
            sawSvnFlag = true;
            continue;
        }
        positional.append(a);
    }
    if (!sawSvnFlag || positional.size() != 2) {
        return false;
    }
    if (outPair) {
        *outPair = positional;
    }
    return true;
}

bool tryExtractSvnMergePaths(const QStringList& args, QStringList* outMergeTuple)
{
    // Subversion merge-tool-cmd invokes 5 args: <base> <theirs> <mine> <merged> <wcPath>
    if (args.size() != 5) {
        return false;
    }
    if (args.first().startsWith(QLatin1Char('-'))) {
        return false;
    }
    const QFileInfo baseInfo(args.at(0));
    const QFileInfo theirsInfo(args.at(1));
    const QFileInfo mineInfo(args.at(2));
    if (!baseInfo.exists() || !theirsInfo.exists() || !mineInfo.exists()) {
        return false;
    }
    if (!baseInfo.isFile() || !theirsInfo.isFile() || !mineInfo.isFile()) {
        return false;
    }
    if (outMergeTuple) {
        // openLocalPaths expects: {left (mine), right (theirs), base, output (merged)}
        *outMergeTuple = {args.at(2), args.at(1), args.at(0), args.at(3)};
    }
    return true;
}

} // namespace

WindowDropRouter::WindowDropRouter(Callbacks callbacks)
    : callbacks_(std::move(callbacks))
{
}

IWorkflowPage* WindowDropRouter::dropWorkflowPage(QWidget* target, const QWidget* owner)
{
    QWidget* current = target;
    while (current && current != owner) {
        if (auto* page = dynamic_cast<IWorkflowPage*>(current)) {
            return page;
        }
        current = current->parentWidget();
    }
    return nullptr;
}

bool WindowDropRouter::handleDragEnterEvent(QWidget* owner,
                                            QStackedWidget* stack,
                                            DropOverlay* overlay,
                                            QDragEnterEvent* event) const
{
    auto* wf = contractOf(stack ? stack->currentWidget() : nullptr);
    if (wf && wf->rejectBusyDrop()) {
        event->ignore();
        return false;
    }
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        if (overlay && stack && owner) {
            const QPoint local = stack->mapFromGlobal(owner->mapToGlobal(event->position().toPoint()));
            QRect targetRect;
            if (QWidget* ovParent = overlay->parentWidget()) {
                targetRect = QRect(ovParent->mapFromGlobal(stack->mapToGlobal(QPoint(0, 0))), stack->size());
            }
            overlay->showForPosition(local, event->mimeData()->urls().size(),
                                     (wf && wf->maxDropCount() == 3) ? 3 : 2, targetRect);
        }
        return true;
    }
    event->ignore();
    return false;
}

bool WindowDropRouter::handleDragMoveEvent(QWidget* owner,
                                           QStackedWidget* stack,
                                           DropOverlay* overlay,
                                           QDragMoveEvent* event) const
{
    auto* wf = contractOf(stack ? stack->currentWidget() : nullptr);
    if (wf && wf->rejectBusyDrop()) {
        if (overlay) overlay->hideOverlay();
        event->ignore();
        return false;
    }
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        if (overlay && stack && owner) {
            const QPoint local = stack->mapFromGlobal(owner->mapToGlobal(event->position().toPoint()));
            QRect targetRect;
            if (QWidget* ovParent = overlay->parentWidget()) {
                targetRect = QRect(ovParent->mapFromGlobal(stack->mapToGlobal(QPoint(0, 0))), stack->size());
            }
            overlay->showForPosition(local, event->mimeData()->urls().size(),
                                     (wf && wf->maxDropCount() == 3) ? 3 : 2, targetRect);
        }
        return true;
    }
    event->ignore();
    return false;
}

bool WindowDropRouter::handleDropEvent(QWidget* owner,
                                       QStackedWidget* stack,
                                       DropOverlay* overlay,
                                       QDropEvent* event) const
{
    if (overlay) overlay->hideOverlay();
    if (!event->mimeData()->hasUrls()) {
        event->ignore();
        return false;
    }
    auto* wf = contractOf(stack ? stack->currentWidget() : nullptr);
    if (wf && wf->rejectBusyDrop()) {
        event->ignore();
        return false;
    }
    QVariantList urls;
    for (const QUrl& url : event->mimeData()->urls()) {
        urls.append(QVariant::fromValue(url));
    }
    event->acceptProposedAction();
    handleDrop(urls, owner, owner, stack, event->position());
    return true;
}

bool WindowDropRouter::handleWidgetDragDropFilter(QWidget* target,
                                                  QWidget* owner,
                                                  QStackedWidget* stack,
                                                  DropOverlay* overlay,
                                                  QEvent* event) const
{
    if (!event) {
        return false;
    }
    const QEvent::Type evType = event->type();
    if (evType != QEvent::DragEnter && evType != QEvent::DragMove
        && evType != QEvent::Drop && evType != QEvent::DragLeave) {
        return false;
    }

    IWorkflowPage* wfPage = dropWorkflowPage(target, owner);
    if (!wfPage && stack) {
        wfPage = contractOf(stack->currentWidget());
    }

    if (evType == QEvent::DragEnter || evType == QEvent::DragMove
        || evType == QEvent::Drop) {
        auto* drop = static_cast<QDropEvent*>(event);
        if (drop->mimeData()->hasUrls() && wfPage && wfPage->rejectBusyDrop()) {
            drop->ignore();
            return true;
        }
    }

    auto overlayHostFor = [wfPage, stack]() -> QWidget* {
        if (auto* pageWidget = dynamic_cast<QWidget*>(wfPage)) {
            if (!stack || !stack->isAncestorOf(pageWidget)) return pageWidget;
        }
        return stack;
    };
    auto showOverlayAt = [&](const QPointF& pos, int urlCount) {
        if (!overlay) return;
        QWidget* host = overlayHostFor();
        if (!host) return;
        const QPoint local = host->mapFromGlobal(target->mapToGlobal(pos.toPoint()));
        QRect targetRect;
        if (QWidget* ovParent = overlay->parentWidget()) {
            targetRect = QRect(ovParent->mapFromGlobal(host->mapToGlobal(QPoint(0, 0))), host->size());
        }
        overlay->showForPosition(local, urlCount, (wfPage && wfPage->maxDropCount() == 3) ? 3 : 2, targetRect);
    };

    if (event->type() == QEvent::DragEnter) {
        auto* drag = static_cast<QDragEnterEvent*>(event);
        if (drag->mimeData()->hasUrls()) {
            drag->acceptProposedAction();
            showOverlayAt(drag->position(), drag->mimeData()->urls().size());
            if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("可以在当前页面释放本地文件或文件夹。"), 0);
            return true;
        }
    } else if (event->type() == QEvent::DragMove) {
        auto* drag = static_cast<QDragMoveEvent*>(event);
        if (drag->mimeData()->hasUrls()) {
            drag->acceptProposedAction();
            showOverlayAt(drag->position(), drag->mimeData()->urls().size());
            if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("松开以载入比较输入。"), 0);
            return true;
        }
    } else if (event->type() == QEvent::Drop) {
        auto* drop = static_cast<QDropEvent*>(event);
        if (overlay) overlay->hideOverlay();
        if (drop->mimeData()->hasUrls()) {
            QVariantList urls;
            for (const QUrl& url : drop->mimeData()->urls()) {
                urls.append(QVariant::fromValue(url));
            }
            handleDrop(urls, target, owner, stack, drop->position());
            drop->acceptProposedAction();
            return true;
        }
    } else if (event->type() == QEvent::DragLeave) {
        if (overlay) overlay->hideOverlay();
        if (callbacks_.showStatus) callbacks_.showStatus(QString(), -1);
    }
    return false;
}

bool WindowDropRouter::openStartupArguments(const QStringList& arguments) const
{
    if (arguments.isEmpty()) {
        return callbacks_.openStartupPage ? callbacks_.openStartupPage() : false;
    }
    if (arguments.size() == 1) {
        const QString path = QDir::toNativeSeparators(arguments.constFirst());
        if (path.endsWith(QStringLiteral(".bfcworkspace"), Qt::CaseInsensitive)) {
            if (callbacks_.hasRunningTask && callbacks_.hasRunningTask()) {
                if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("当前任务正在运行，暂无法替换整个工作区。"), 0);
                return false;
            }
            QString error;
            if (!callbacks_.loadWorkspaceFile || !callbacks_.loadWorkspaceFile(path, &error)) {
                if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("无法从启动参数载入工作区：") + error, 0);
                return false;
            }
            if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("已从启动参数恢复完整工作区：") + path, 10000);
            return true;
        }
        if (path.endsWith(QStringLiteral(".bfcsession"), Qt::CaseInsensitive)) {
            QString error;
            if (!callbacks_.loadSessionFile || !callbacks_.loadSessionFile(path, &error)) {
                if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("无法从启动参数载入会话：") + error, 0);
                return false;
            }
            if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("已从启动参数载入会话：") + path, 10000);
            return true;
        }
        const QFileInfo singleInfo(path);
        if (singleInfo.exists() && (singleInfo.isFile() || singleInfo.isDir())) {
            openDroppedPath(path, false);
            if (callbacks_.showStatus) {
                callbacks_.showStatus(
                    singleInfo.isDir()
                        ? i18n::tr("已载入左侧文件夹：%1，请拖入或选择右侧文件夹开始对比。").arg(path)
                        : i18n::tr("已载入左侧文件：%1，可粘贴剪贴板或拖入右侧文件开始对比。").arg(path),
                    8000);
            }
            return true;
        }
        if (callbacks_.showStatus) {
            callbacks_.showStatus(i18n::tr("启动参数指向的路径不存在，请传入有效的本地文件、文件夹、会话或工作区文件。"), 0);
        }
        return false;
    }
    if ((arguments.size() == 4 || arguments.size() == 5)
        && arguments.at(0) == QLatin1String("--merge")) {
        return openLocalPaths(arguments.mid(1), i18n::tr("启动参数"));
    }
    QStringList svnPair;
    if (tryExtractSvnDiffPaths(arguments, &svnPair)) {
        return openLocalPaths(svnPair, i18n::tr("SVN 对比"));
    }
    QStringList svnMerge;
    if (tryExtractSvnMergePaths(arguments, &svnMerge)) {
        return openLocalPaths(svnMerge, i18n::tr("SVN 合并"));
    }
    if (arguments.size() != 2 && arguments.size() != 3) {
        if (callbacks_.showStatus) {
            callbacks_.showStatus(i18n::tr("启动参数只支持本地文件/文件夹、.bfcsession 会话、.bfcworkspace 工作区或 Git/SVN 外部工具参数。"), 0);
        }
        return false;
    }
    return openLocalPaths(arguments, i18n::tr("启动参数"));
}

bool WindowDropRouter::openExplorerComparison(const QStringList& paths) const
{
    return openLocalPaths(paths, i18n::tr("资源管理器"));
}

bool WindowDropRouter::openLocalPaths(const QStringList& paths, const QString& sourceName) const
{
    if (paths.size() == 3 || paths.size() == 4) {
        const QString leftPath = QDir::toNativeSeparators(paths.at(0));
        const QString rightPath = QDir::toNativeSeparators(paths.at(1));
        const QString basePath = QDir::toNativeSeparators(paths.at(2));
        const QString outputPath = paths.size() == 4 ? QDir::toNativeSeparators(paths.at(3)) : QString();
        const QFileInfo leftInfo(leftPath);
        const QFileInfo rightInfo(rightPath);
        const QFileInfo baseInfo(basePath);
        const bool baseOptionalMissing = (paths.size() == 4) && !baseInfo.exists() && leftInfo.isFile() && rightInfo.isFile();
        if ((!baseInfo.exists() && !baseOptionalMissing) || !leftInfo.exists() || !rightInfo.exists()) {
            if (callbacks_.showStatus) callbacks_.showStatus(sourceName + i18n::tr("路径不存在，请重新选择三个本地项目。"), 0);
            return false;
        }
        if (baseInfo.isDir() && leftInfo.isDir() && rightInfo.isDir()) {
            if (callbacks_.openSession) callbacks_.openSession(workflowid::id(workflowid::kFolderMerge));
            QWidget* cur = callbacks_.currentPage ? callbacks_.currentPage() : nullptr;
            if (auto* merge = dynamic_cast<IMergeWorkflowPage*>(cur)) {
                merge->startWorkflowThreeWayMerge(
                    basePath, leftPath, rightPath, outputPath,
                    callbacks_.mergeSavedReceiver, callbacks_.onMergeOutputSaved);
                if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("已从") + sourceName + i18n::tr("打开三方文件夹合并并开始分析。"), 6000);
                return true;
            }
            return false;
        }
        if ((baseInfo.isFile() || baseOptionalMissing) && leftInfo.isFile() && rightInfo.isFile()) {
            if (callbacks_.openSession) callbacks_.openSession(workflowid::id(workflowid::kTextMerge));
            QWidget* cur = callbacks_.currentPage ? callbacks_.currentPage() : nullptr;
            if (auto* merge = dynamic_cast<IMergeWorkflowPage*>(cur)) {
                merge->startWorkflowThreeWayMerge(
                    baseOptionalMissing ? QString() : basePath, leftPath, rightPath, outputPath,
                    callbacks_.mergeSavedReceiver, callbacks_.onMergeOutputSaved);
                if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("已从") + sourceName + i18n::tr("打开三方文本合并并开始合并。"), 6000);
                return true;
            }
            return false;
        }
        if (callbacks_.showStatus) callbacks_.showStatus(sourceName + i18n::tr("项目类型不一致：请使用三个文件，或三个文件夹。"), 0);
        return false;
    }

    if (paths.size() != 2) {
        if (callbacks_.showStatus) callbacks_.showStatus(sourceName + i18n::tr("需要两个或三个本地文件，或两个或三个本地文件夹。"), 0);
        return false;
    }

    const QString leftPath = QDir::toNativeSeparators(paths.at(0));
    const QString rightPath = QDir::toNativeSeparators(paths.at(1));
    const QFileInfo leftInfo(leftPath);
    const QFileInfo rightInfo(rightPath);
    if (!leftInfo.exists() || !rightInfo.exists()) {
        if (callbacks_.showStatus) callbacks_.showStatus(sourceName + i18n::tr("路径不存在，请重新选择两个本地项目。"), 0);
        return false;
    }

    if (leftInfo.isDir() && rightInfo.isDir()) {
        QWidget* cur = callbacks_.currentPage ? callbacks_.currentPage() : nullptr;
        auto* folder = contractOf(cur);
        const bool canReuseCurrent = folder && dynamic_cast<IFolderChildHost*>(cur) && !folder->rejectBusyDrop();
        if (!canReuseCurrent) {
            if (callbacks_.openSession) {
                callbacks_.openSession(workflowid::id(workflowid::kFolder));
            } else if (callbacks_.showFolderCompare) {
                callbacks_.showFolderCompare();
            }
            cur = callbacks_.currentPage ? callbacks_.currentPage() : nullptr;
            folder = contractOf(cur);
        }
        if (!folder || !dynamic_cast<IFolderChildHost*>(cur) || folder->rejectBusyDrop()) {
            return false;
        }
        folder->handleDropPaths({leftPath, rightPath}, nullptr, QPointF(-1, -1), std::nullopt);
        return true;
    }

    if (leftInfo.isFile() && rightInfo.isFile()) {
        return callbacks_.openRoutedFiles && callbacks_.openRoutedFiles(leftPath, rightPath, sourceName);
    }

    if (callbacks_.showStatus) callbacks_.showStatus(sourceName + i18n::tr("项目类型不一致：请使用两个文件，或两个文件夹。"), 0);
    return false;
}

void WindowDropRouter::openDroppedPath(const QString& path, bool rightSide) const
{
    const QString normalized = QDir::toNativeSeparators(path);
    const QFileInfo info(normalized);
    if (!info.exists() || (!info.isFile() && !info.isDir())) {
        if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("拖放路径不存在或不是普通文件/文件夹：") + normalized, 0);
        return;
    }
    QWidget* page = callbacks_.currentPage ? callbacks_.currentPage() : nullptr;
    const bool currentBusy = page && contractOf(page) && contractOf(page)->isBusy();
    if (!currentBusy) {
        if (auto* wf = contractOf(page)) {
            if (wf->handleDropPaths({normalized}, page, QPointF(-1, -1), rightSide)) {
                return;
            }
        }
    }
    if (info.isDir()) {
        if (currentBusy && callbacks_.openSession) {
            callbacks_.openSession(workflowid::id(workflowid::kFolder));
        } else if (callbacks_.showFolderCompare) {
            callbacks_.showFolderCompare();
        }
        page = callbacks_.currentPage ? callbacks_.currentPage() : nullptr;
        auto* folderPage = contractOf(page);
        if (!folderPage || !dynamic_cast<IFolderChildHost*>(page)) {
            if (callbacks_.showStatus) callbacks_.showStatus(i18n::tr("当前页面无法接收文件夹拖放。"), 0);
            return;
        }
        folderPage->handleDropPaths({normalized}, nullptr, QPointF(-1, -1), rightSide);
        return;
    }
    const QString routed = workflowrouter::routeFiles(normalized, QString());
    const QString targetWorkflow = bincompare::supportsWorkspace(routed)
        ? routed : workflowid::id(workflowid::kBinary);
    const int activeIdx = callbacks_.activeSessionIndex ? callbacks_.activeSessionIndex() : -1;
    const QString activeWf = callbacks_.activeSessionWorkflowId ? callbacks_.activeSessionWorkflowId() : QString();
    QWidget* activePage = callbacks_.activeSessionPage ? callbacks_.activeSessionPage() : nullptr;
    const bool activeBusy = activePage && contractOf(activePage) && contractOf(activePage)->isBusy();
    if (activeIdx < 0 || activeWf != targetWorkflow || page != activePage || activeBusy) {
        if (callbacks_.openSession) callbacks_.openSession(targetWorkflow);
    }
    page = callbacks_.currentPage ? callbacks_.currentPage() : nullptr;
    if (auto* wf = contractOf(page)) {
        wf->handleDropPaths({normalized}, nullptr, QPointF(-1, -1), rightSide);
    }
}

void WindowDropRouter::handleDrop(const QVariantList& urls,
                                  QWidget* target,
                                  QWidget* owner,
                                  QStackedWidget* stack,
                                  const QPointF& dropPosition) const
{
    IWorkflowPage* wf = dropWorkflowPage(target, owner);
    if (!wf && stack) {
        wf = contractOf(stack->currentWidget());
    }
    if (wf && wf->rejectBusyDrop()) {
        return;
    }
    const auto showDropStatus = [this, wf](const QString& message) {
        if (wf) wf->setDropStatus(message);
        else if (callbacks_.showStatus) callbacks_.showStatus(message, 0);
    };
    if (urls.isEmpty()) {
        showDropStatus(i18n::tr("拖放内容中没有本地文件或文件夹。"));
        return;
    }
    const int maxDropCount = wf ? wf->maxDropCount() : 3;
    if (urls.size() > maxDropCount) {
        showDropStatus(maxDropCount == 3
                           ? i18n::tr("三方合并一次最多拖放三个本地文件或文件夹。")
                           : i18n::tr("一次拖放最多只能比较两个本地文件或文件夹。"));
        return;
    }

    const bool isTextPage = wf && wf->workflowId() == QLatin1String(workflowid::kText);
    QStringList paths;
    for (const QVariant& value : urls) {
        QUrl url = value.toUrl();
        if (!url.isValid()) url = QUrl(value.toString());
        if (!url.isLocalFile()) {
            showDropStatus(i18n::tr("拖放只支持本地文件或文件夹。"));
            return;
        }
        const QString path = QDir::toNativeSeparators(url.toLocalFile());
        const QFileInfo info(path);
        if (!info.exists() || (!info.isFile() && !info.isDir())) {
            showDropStatus(isTextPage ? i18n::tr("拖放项目不存在或不是普通文件/文件夹。")
                                      : i18n::tr("拖放路径不存在或不是普通文件/文件夹：") + path);
            return;
        }
        paths.append(path);
    }

    if (wf && (paths.size() == 2 || paths.size() == 3)) {
        const bool allDirs = std::all_of(paths.cbegin(), paths.cend(),
                                         [](const QString& p) { return QFileInfo(p).isDir(); });
        const bool allFiles = std::all_of(paths.cbegin(), paths.cend(),
                                          [](const QString& p) { return QFileInfo(p).isFile(); });
        const QString activeId = wf->workflowId();
        const bool isFolderWorkflow = activeId == QLatin1String(workflowid::kFolder)
            || activeId == QLatin1String(workflowid::kFolderSync)
            || activeId == QLatin1String(workflowid::kFolderMerge);
        if (allDirs) {
            const bool dirCompatible = (paths.size() == 3)
                ? (activeId == QLatin1String(workflowid::kFolderMerge)) : isFolderWorkflow;
            if (!dirCompatible) {
                openLocalPaths(paths, i18n::tr("跨类拖放"));
                return;
            }
        } else if (allFiles) {
            if (paths.size() == 3) {
                if (activeId != QLatin1String(workflowid::kTextMerge)
                    && !std::any_of(paths.cbegin(), paths.cend(), isDocExt)) {
                    openLocalPaths(paths, i18n::tr("跨类拖放"));
                    return;
                }
            } else if (isFolderWorkflow) {
                openLocalPaths(paths, i18n::tr("跨类拖放"));
                return;
            } else if (activeId != QLatin1String("binary")) {
                const QString routed = workflowrouter::routeFiles(paths.at(0), paths.at(1));
                const bool anyDoc = isDocExt(paths.at(0)) || isDocExt(paths.at(1));
                const bool compatible = (routed == activeId)
                    || (activeId == QLatin1String("table")
                        && isTableNativeExt(paths.at(0)) && isTableNativeExt(paths.at(1)))
                    || (activeId == QLatin1String("merge")
                        && routed == QLatin1String("text") && !anyDoc);
                if (!compatible) {
                    openLocalPaths(paths, i18n::tr("跨类拖放"));
                    return;
                }
            }
        }
    }

    if (wf && wf->handleDropPaths(paths, target, dropPosition)) {
        return;
    }

    bool rightSide = false;
    bool hasSide = false;
    if (target) {
        QWidget* cur = target;
        while (cur && cur != owner) {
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
        while (page && page != owner
               && !page->objectName().endsWith(QStringLiteral("WorkflowPage"))) {
            page = page->parentWidget();
        }
        if (!page || page == owner) {
            page = stack ? stack->currentWidget() : nullptr;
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
    if (paths.size() == 3) {
        const QFileInfo first(paths.at(0));
        const QFileInfo second(paths.at(1));
        const QFileInfo third(paths.at(2));
        if (first.isDir() != second.isDir() || first.isDir() != third.isDir()) {
            showDropStatus(i18n::tr("拖放的三个项目必须同为文件或同为文件夹。"));
            return;
        }
        openLocalPaths(paths, i18n::tr("主页拖放"));
        return;
    }
    const QFileInfo first(paths.at(0));
    const QFileInfo second(paths.at(1));
    if (first.isDir() != second.isDir()) {
        showDropStatus(i18n::tr("拖放的两个项目必须同为文件或同为文件夹。"));
        return;
    }
    openLocalPaths(paths, i18n::tr("比较页拖放"));
}
