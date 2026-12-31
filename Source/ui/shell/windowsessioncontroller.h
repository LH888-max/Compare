#ifndef BFC_WINDOWSESSIONCONTROLLER_H
#define BFC_WINDOWSESSIONCONTROLLER_H

#include "compareworkspace.h"

#include <QJsonObject>
#include <QPoint>
#include <QString>
#include <functional>

class FolderChildNavigator;
class QMainWindow;
class QStackedWidget;
class QWidget;
class SplitSessionView;
class TabSessionStore;
class WindowMenuActionBinder;

class WindowSessionController {
public:
    struct Callbacks {
        std::function<QStackedWidget*()> workflowStack;
        std::function<SplitSessionView*()> splitView;
        std::function<WindowMenuActionBinder*()> menuBinder;
        std::function<FolderChildNavigator*()> childNav;
        std::function<QWidget*()> workbenchPage;
        std::function<bool()> isOnWorkflowPage;
        std::function<void(const QString&)> openSession;
        std::function<QWidget*(const QString&)> createWorkflowPage;
        std::function<void(const QString&, QWidget*)> embedWorkflowPage;
        std::function<void(const QString&, const QString&, const QString&,
                           QWidget*, const QJsonObject&, bool, bool, const QString&)> addSession;
        std::function<bool(int)> activateSession;
        std::function<void(int)> closeSession;
        std::function<void()> clearOpenSessions;
        std::function<void(int)> updateSessionTab;
        std::function<void()> showWorkbench;
        std::function<void()> showSettings;
        std::function<void(const QString&, int)> showStatus;
        std::function<bool(QWidget*)> startWorkflowCompare;
        std::function<QWidget*()> focusedOrPrimaryWorkflowPage;
        std::function<void(QWidget*)> destroyDetachedPage;
        std::function<void(const QString&, const QString&, const QJsonObject&,
                           bool, const QString&, const QPoint&)> spawnDetachedWindow;
    };

    WindowSessionController(QMainWindow* owner, TabSessionStore* store, Callbacks callbacks);

    bool openStartup();
    bool saveCurrentSessionFile(const QString& path, bool saveAsCopy, QString* error);
    bool exportCurrentSessionScript(const QString& path, QString* error);
    bool loadSessionFile(const QString& path, QString* error);
    bool saveWorkspaceFile(const QString& path, QString* error);
    bool applyWorkspace(const bincompare::CompareWorkspace& workspace, QString* error);
    bool loadWorkspaceFile(const QString& path, QString* error);

    void renameHomeSession(int index, const QString& title);
    void removeHomeSession(int index);
    void lockHome(int index, bool locked);
    void setHomeSessionInheritRules(int index, bool inherit);
    void promptHomeSessionFolder(int index);
    void promptCreateHomeSessionFolder(const QString& parentPath = QString());
    void promptRenameHomeSessionFolder(const QString& folderPath);
    bool moveHomeSessionFolder(const QString& sourceFolderPath, const QString& targetParentPath);
    void promptDeleteHomeSessionFolder(const QString& folderPath);
    void editHomeSessionFolderRules(const QString& folderPath);
    int openHomeSessionFolder(const QString& folderPath);
    void launchWorkflow(const QString& workflowId);
    void openHomeSession(const QString& group, int index);
    void editHomeSession(const QString& group, int index);

    bool toggleSplitSession(int index);
    QString sessionDisplayTitle(int index) const;
    bool detachSessionToNewWindow(int index, const QPoint& globalPos);

    void saveSession();
    void saveSessionAs();
    void exportSessionScript();
    void saveActiveOrSession();
    void loadSession();
    void lockSession(bool locked);
    void saveWorkspaceAs();
    void loadWorkspace();
    bool saveActiveSessionAsDefault();
    bool resetActiveSessionDefault();

    bool openRoutedFiles(const QString& leftPath,
                         const QString& rightPath,
                         const QString& sourceName,
                         const QString& parentId = QString(),
                         const QString& relPath = QString());
    void openFolderFiles(QWidget* senderPage, const QString& leftPath, const QString& rightPath);
    void openFolderAsText(QWidget* senderPage, const QString& leftPath, const QString& rightPath);
    void openFolderAsTextAtLine(QWidget* senderPage,
                                const QString& leftPath,
                                const QString& rightPath,
                                bool rightSide,
                                quint64 line1Based);
    void openArchiveFiles(const QString& leftPath, const QString& rightPath);
    void openTextOffsets(const QString& leftPath,
                         const QString& rightPath,
                         quint64 offsetA,
                         quint64 offsetB);

private:
    QMainWindow* owner_ = nullptr;
    TabSessionStore* store_ = nullptr;
    Callbacks cb_;
};

#endif // BFC_WINDOWSESSIONCONTROLLER_H
