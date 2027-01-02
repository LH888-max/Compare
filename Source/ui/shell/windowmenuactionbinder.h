#ifndef WINDOWMENUACTIONBINDER_H
#define WINDOWMENUACTIONBINDER_H

#include "tabsessionstore.h"
#include "shellstatus.h"

#include <QObject>
#include <QPoint>
#include <QString>
#include <QVariantList>
#include <QVector>
#include <functional>

class QAction;
class QMainWindow;
class QMenu;
class QMenuBar;
class QTabBar;
class QWidget;
class TitleBar;

class WindowMenuActionBinder : public QObject {
    Q_OBJECT

public:
    struct Callbacks {
        std::function<void()> saveSession;
        std::function<void()> saveSessionAs;
        std::function<void()> exportSessionScript;
        std::function<void()> saveActiveOrSession;
        std::function<void()> loadSession;
        std::function<void(bool)> lockSession;
        std::function<void()> saveWorkspaceAs;
        std::function<void()> loadWorkspace;
        std::function<void()> saveActiveSessionAsDefault;
        std::function<void()> resetActiveSessionDefault;
        std::function<void(const QString&)> launchWorkflow;
        std::function<void()> showWorkbench;
        std::function<void()> showSettings;
        std::function<void()> showCmdPalette;
        std::function<void()> openNewWindow;
        std::function<void(int)> activateSession;
        std::function<void(int)> closeSession;
        std::function<void(const QStringList&)> closeSessionsBatch;
        std::function<void(int)> detachSession;
        std::function<void(int)> toggleSplitSession;
        std::function<bool()> isSplitViewActive;
        std::function<void()> newTab;
        std::function<void()> closeActiveTab;
        std::function<void(int)> cycleTab;
        std::function<void()> recompareActive;
        std::function<void()> dispatchViewRecompare;
        std::function<void()> focusPrimaryInput;
        std::function<void(bool)> printActivePage;
        std::function<void(int)> stepChildFile;
        std::function<void()> gotoParentFolder;
        std::function<void(bool)> copyChildAndNext;
        std::function<void(const QString&)> setThemeMode;
        std::function<void(const QString&, int)> openHomeSession;
        std::function<void(const QString&)> showToast;
        std::function<void()> syncChildActions;
        std::function<void()> updateSessionDefaultActions;
    };

    WindowMenuActionBinder(QMainWindow* owner, TabSessionStore* store, Callbacks callbacks);

    void buildMenusAndShortcuts();
    void ensureMenuIconsLoaded();
    void bindTitleBarMenus(TitleBar* titleBar);
    void clearClassicMenuBar();
    void syncMenus(QWidget* currentPage, QWidget* workbenchPage, TitleBar* titleBar);
    void applyClassicMenuVisibility();
    void updateFormatActions();
    void updateSessionDefaultActions(bool onWorkflow, const QString& workflowId, bool running);
    void updateChildActions(bool hasParent, bool canCopyRight, bool canCopyLeft);
    void updateActiveSessionMenuState(bool onWorkbench,
                                      bool hasActive,
                                      bool locked,
                                      bool hasSavedPath,
                                      bool running);
    void setViewActions(const QString& workflowId, QWidget* page);
    void applyPreferences();

    void openCmdPalette(bool onWorkflow);
    void showTabContextMenu(QTabBar* sessionTabs, const QPoint& pos);

    const workflowux::AppMenus& appMenus() const { return appMenus_; }
    QMenuBar* classicMenuBar() const { return classicMenuBar_; }
    QAction* viewRecompareAction() const { return viewRecompareAction_; }
    QAction* lockSessionAction() const { return lockSessionAction_; }

private:
    static bool hasVisibleAction(const QMenu* menu);
    void registerMenuShortcuts(QMenu* menu);

    QMainWindow* owner_ = nullptr;
    TabSessionStore* store_ = nullptr;
    Callbacks callbacks_;

    workflowux::AppMenus appMenus_;
    QAction* saveSessionAction_ = nullptr;
    QAction* saveSessionAsAction_ = nullptr;
    QAction* exportScriptAction_ = nullptr;
    QAction* loadSessionAction_ = nullptr;
    QAction* lockSessionAction_ = nullptr;
    QAction* saveSessionDefaultAction_ = nullptr;
    QAction* resetSessionDefaultAction_ = nullptr;
    QAction* saveWorkspaceAction_ = nullptr;
    QAction* loadWorkspaceAction_ = nullptr;
    QAction* binaryCompareAction_ = nullptr;
    QAction* folderCompareAction_ = nullptr;
    QAction* textCompareAction_ = nullptr;
    QAction* clipboardCompareAction_ = nullptr;
    QAction* textMergeAction_ = nullptr;
    QAction* folderMergeAction_ = nullptr;
    QAction* imageCompareAction_ = nullptr;
    QAction* archiveCompareAction_ = nullptr;
    QAction* tableCompareAction_ = nullptr;
    QAction* executableCompareAction_ = nullptr;
    QAction* mediaCompareAction_ = nullptr;
    QAction* registryCompareAction_ = nullptr;
    QAction* workbenchAction_ = nullptr;
    QAction* viewRecompareAction_ = nullptr;
    QAction* nextFileAction_ = nullptr;
    QAction* prevFileAction_ = nullptr;
    QAction* parentDirAction_ = nullptr;
    QAction* copyRightNextAction_ = nullptr;
    QAction* copyLeftNextAction_ = nullptr;
    QAction* settingsAction_ = nullptr;
    QAction* helpAction_ = nullptr;
    QAction* aboutAction_ = nullptr;
    QMenuBar* classicMenuBar_ = nullptr;
    TitleBar* titleBar_ = nullptr;
    QMenu* mainMenuPopup_ = nullptr;
    QMenu* newSessionMenu_ = nullptr;
    QVector<QMenu*> defaultMenus_;
    QVector<QAction*> homeMenuSeparators_;
    bool onWorkbench_ = true;
    bool menuIconsLoaded_ = false;
};

#endif // WINDOWMENUACTIONBINDER_H
