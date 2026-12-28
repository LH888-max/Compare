#ifndef WINDOWDROPROUTER_H
#define WINDOWDROPROUTER_H

#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <functional>

class DropOverlay;
class IWorkflowPage;
class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QStackedWidget;
class QWidget;

class WindowDropRouter {
public:
    struct Callbacks {
        std::function<bool()> hasRunningTask;
        std::function<void(const QString&, int)> showStatus;
        std::function<bool(const QString&, QString*)> loadWorkspaceFile;
        std::function<bool(const QString&, QString*)> loadSessionFile;
        std::function<void(const QString&)> openSession;
        std::function<void()> showFolderCompare;
        std::function<bool()> openStartupPage;
        std::function<QWidget*()> currentPage;
        std::function<int()> activeSessionIndex;
        std::function<QString()> activeSessionWorkflowId;
        std::function<QWidget*()> activeSessionPage;
        std::function<bool(const QString&, const QString&, const QString&)> openRoutedFiles;
        QObject* mergeSavedReceiver = nullptr;
        std::function<void(const QString&)> onMergeOutputSaved;
    };

    explicit WindowDropRouter(Callbacks callbacks);

    static IWorkflowPage* dropWorkflowPage(QWidget* target, const QWidget* owner);

    bool handleDragEnterEvent(QWidget* owner,
                              QStackedWidget* stack,
                              DropOverlay* overlay,
                              QDragEnterEvent* event) const;
    bool handleDragMoveEvent(QWidget* owner,
                             QStackedWidget* stack,
                             DropOverlay* overlay,
                             QDragMoveEvent* event) const;
    bool handleDropEvent(QWidget* owner,
                         QStackedWidget* stack,
                         DropOverlay* overlay,
                         QDropEvent* event) const;
    bool handleWidgetDragDropFilter(QWidget* target,
                                    QWidget* owner,
                                    QStackedWidget* stack,
                                    DropOverlay* overlay,
                                    QEvent* event) const;

    bool openStartupArguments(const QStringList& arguments) const;
    bool openExplorerComparison(const QStringList& paths) const;
    bool openLocalPaths(const QStringList& paths, const QString& sourceName) const;
    void openDroppedPath(const QString& path, bool rightSide) const;
    void handleDrop(const QVariantList& urls,
                    QWidget* target,
                    QWidget* owner,
                    QStackedWidget* stack,
                    const QPointF& dropPosition = QPointF(-1, -1)) const;

private:
    Callbacks callbacks_;
};

#endif // WINDOWDROPROUTER_H
