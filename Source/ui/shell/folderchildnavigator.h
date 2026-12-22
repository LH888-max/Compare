#ifndef FOLDERCHILDNAVIGATOR_H
#define FOLDERCHILDNAVIGATOR_H

#include "tabsessionstore.h"

#include <QString>
#include <functional>

class IFolderChildHost;
class IWorkflowPage;
class QMenuBar;
class QStackedWidget;
class QWidget;

class FolderChildNavigator {
public:
    struct ActionState {
        bool hasParent = false;
        bool canCopyRight = false;
        bool canCopyLeft = false;
    };

    struct Callbacks {
        std::function<bool()> isOnWorkflowPage;
        std::function<void(const QString&, int)> showStatus;
        std::function<bool(int)> activateSession;
        std::function<QWidget*(const QString&)> createWorkflowPage;
        std::function<void(const QString&, const QString&, QWidget*)> trackDirty;
        std::function<void(const QString&, const QString&, QWidget*)> activateWorkflowPage;
        std::function<void(int)> updateSessionTab;
        std::function<void(const QString&)> setWindowTitle;
        std::function<void(const ActionState&)> onChildActionsChanged;
        std::function<void()> clearClassicMenuBar;
    };

    FolderChildNavigator(TabSessionStore* store, Callbacks callbacks);

    static IFolderChildHost* folderHost(QWidget* page);
    static const IFolderChildHost* folderHost(const QWidget* page);
    static QString routeForFiles(const QString& leftPath, const QString& rightPath);
    static QString childTitle(const QString& leftPath,
                              const QString& rightPath,
                              const QString& relPath);

    ActionState computeActionState() const;
    void syncChildActions() const;
    bool confirmLeaveEdits(QWidget* parent,
                           const TabSessionStore::OpenSession& session,
                           const QString& title,
                           const QString& prompt,
                           const QString& saveText,
                           const QString& discardText) const;

    bool loadChildFile(int index,
                       const QString& parentId,
                       const QString& relPath,
                       const QString& leftPath,
                       const QString& rightPath,
                       QStackedWidget* stack);
    void stepChildFile(int dir, QWidget* parent, QStackedWidget* stack);
    void gotoParentFolder();
    void copyChildAndNext(bool toRight, QWidget* parent, QStackedWidget* stack);
    void bindChild(int index,
                   const QString& parentId,
                   const QString& relPath,
                   const QString& leftPath,
                   const QString& rightPath);
    void detachChildren(const QString& parentId, const QWidget* keepExisting = nullptr);

private:
    TabSessionStore* store_ = nullptr;
    Callbacks callbacks_;
};

#endif // FOLDERCHILDNAVIGATOR_H
