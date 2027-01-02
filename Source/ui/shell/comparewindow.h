#ifndef COMPAREWINDOW_H
#define COMPAREWINDOW_H

#include "compareworkspace.h"

#include <QJsonObject>
#include <QMainWindow>
#include <QPointer>
#include <QPoint>
#include <QPointF>
#include <QSet>
#include <QStringList>
#include <QVariant>
#include <functional>
#include <memory>

class DropOverlay;
class ExternalChangeBanner;
namespace comparetask {
class FileWatchService;
}
class FolderChildNavigator;
class IWorkflowPage;
class PersistentAlertStack;
class SessionRecoveryController;
class QCloseEvent;
class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QEvent;
class QLabel;
class QResizeEvent;
class QShowEvent;
class QStackedWidget;
class QTabBar;
class QTimer;
class QWidget;
class SplitSessionView;
class TabSessionStore;
class TitleBar;
class ToastWidget;
class WindowDropRouter;
class WindowMenuActionBinder;
class WindowSessionController;

class CompareWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit CompareWindow(QWidget* parent = nullptr);
    ~CompareWindow() override;

    QVariantList savedSessionEntries(bool allowDiskRead = true) const;
    QVariantList savedEntries() const;
    QStringList allSessionFolders() const;
    void runPostFirstFrameInit();
    bool isDarkTheme() const;
    QString themeMode() const;
    void setThemeMode(const QString& mode);
    void openCmdPalette();
    bool checkActiveExternalChanges();
    bool openStartupArguments(const QStringList& arguments);
    bool openExplorerComparison(const QStringList& paths);
    bool saveCurrentSessionFile(const QString& path, bool saveAsCopy, QString* error);
    bool exportCurrentSessionScript(const QString& path, QString* error);
    bool loadSessionFile(const QString& path, QString* error);
    bool renameSavedSession(int index, const QString& title, QString* error);
    bool removeSavedSession(int index, QString* error);
    bool lockSaved(int index, bool locked, QString* error);
    bool saveWorkspaceFile(const QString& path, QString* error);
    bool loadWorkspaceFile(const QString& path, QString* error);
    void launchWorkflow(const QString& workflowId);
    void openDroppedUrls(const QVariantList& urls);
    void openHomeSession(const QString& group, int index);
    void editHomeSession(const QString& group, int index);
    void renameHomeSession(int index, const QString& title);
    void promptHomeSessionFolder(int index);
    void setHomeSessionFolder(int index, const QString& folder);
    void setHomeSessionInheritRules(int index, bool inherit);
    void promptCreateHomeSessionFolder(const QString& parentPath = QString());
    bool createHomeSessionFolder(const QString& folderPath, QString* error = nullptr);
    void promptRenameHomeSessionFolder(const QString& folderPath);
    bool moveHomeSessionFolder(const QString& sourceFolderPath, const QString& targetParentPath);
    void promptDeleteHomeSessionFolder(const QString& folderPath);
    void editHomeSessionFolderRules(const QString& folderPath);
    void togglePinHomeSession(int index);
    int openHomeSessionFolder(const QString& folderPath);
    void removeHomeSession(int index);
    void lockHome(int index, bool locked);
    void showWorkbench();
    bool isActiveWorkflowBusy() const;
    bool mergeToolOutputSaved() const { return mergeToolOutputSaved_; }
    void resetToWorkbenchForHarness();
    CompareWindow* openNewWindow();
    bool saveActiveSessionAsDefault();
    bool resetActiveSessionDefault();
    bool tryRestoreRecoveryWorkspace(QString* error = nullptr);
    bool toggleSplitSession(int index = -1);
    bool isSplitViewActive() const;
    bool detachSessionToNewWindow(int index, const QPoint& globalPos = QPoint());

signals:
    void homeListsChanged();
    void themeChanged();

protected:
    bool event(QEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void saveSession();
    void saveSessionAs();
    void exportSessionScript();
    void saveActiveOrSession();
    void loadSession();
    void lockSession(bool locked);
    void saveWorkspaceAs();
    void loadWorkspace();
    void showSettings();
    void promptLosslessLanguageRestart();
    void showCmdPalette();
    void openFolderFiles(const QString& leftPath, const QString& rightPath);
    void openFolderAsText(const QString& leftPath, const QString& rightPath);
    void openFolderAsTextAtLine(const QString& leftPath, const QString& rightPath, bool rightSide, quint64 line1Based);
    void openArchiveFiles(const QString& leftPath, const QString& rightPath);
    void openTextOffsets(const QString& leftPath,
                         const QString& rightPath,
                         quint64 offsetA,
                         quint64 offsetB);
    void printActivePage(bool exportPdf = false);

private:
    void initSubObjects();
    void initWorkspaceShell();
    bool isOnWorkflowPage() const;
    QWidget* createWorkflowPage(const QString& workflowId);
    void embedWorkflowPage(const QString& workflowId, QWidget* page);
    void openSession(const QString& workflowId);
    void addSession(const QString& sessionId,
                    const QString& workflowId,
                    const QString& title,
                    QWidget* page,
                    const QJsonObject& state,
                    bool activate,
                    bool locked = false,
                    const QString& savedPath = QString());
    bool activateSession(int index);
    void closeSession(int index);
    void closeSessionsBatch(const QStringList& sessionIds);
    void moveSession(int from, int to);
    void trackDirty(const QString& sessionId, const QString& workflowId, QWidget* page);
    void updateSessionTab(int index);
    void focusSession(int index);
    void clearOpenSessions();
    void activateWorkflowPage(const QString& workflowId, const QString& title, QWidget* page);
    bool startWorkflowCompare(QWidget* page);
    void focusPrimaryInput();
    bool applyWorkspace(const bincompare::CompareWorkspace& workspace, QString* error);
    void finishClose();
    bool openStartup();
    bool openRoutedFiles(const QString& leftPath,
                         const QString& rightPath,
                         const QString& sourceName,
                         const QString& parentId = QString(),
                         const QString& relPath = QString());
    void ensureNativeFrame();
    void syncMenus();
    void showToast(const QString& message,
                   const QString& actionText = QString(),
                   std::function<void()> onAction = {});
    void updateTabSpinners();
    void showStatus(const QString& message, int timeoutMs = 0);
    void clearStatus();
    QLabel* activeStatusLabel() const;
    void applyStyle();
    void applyPreferencesToVisiblePages();
    void refreshExternalFileSnapshot(const QString& sessionId);
    void scheduleExternalFileSnapshot(const QString& sessionId);
    void onLiveSessionPathsChanged(const QString& sessionId, const QStringList& changedPaths);
    void suppressLiveWatchBriefly(const QString& sessionId, qint64 durationMs = 700);
    QWidget* focusedOrPrimaryWorkflowPage() const;
    QString sessionDisplayTitle(int index) const;
    static void destroyDetachedPage(QWidget* page, QObject* disconnectReceiver = nullptr);

    TabSessionStore* store_ = nullptr;
    WindowMenuActionBinder* menuBinder_ = nullptr;
    std::unique_ptr<FolderChildNavigator> childNav_;
    std::unique_ptr<WindowDropRouter> dropRouter_;
    std::unique_ptr<WindowSessionController> sessionCtrl_;
    SessionRecoveryController* recovery_ = nullptr;

    bool tabTearDragging_ = false;
    int tabTearIndex_ = -1;
    QPoint tabTearPressPos_;
    TitleBar* titleBar_ = nullptr;
    QTabBar* sessionTabs_ = nullptr;
    QStackedWidget* workflowStack_ = nullptr;
    SplitSessionView* splitView_ = nullptr;
    QWidget* workbenchPage_ = nullptr;
    bool synchronizingSessionTabs_ = false;
    bool suppressSingleCloseToast_ = false;
    bool restoringSessionState_ = false;
    bool closePending_ = false;
    bool losslessRestarting_ = false;
    bool nativeStyleApplied_ = false;
    bool postFirstFrameDone_ = false;
    bool mergeToolOutputSaved_ = false;
    bool applyingStyle_ = false;
    int lastAppliedDark_ = -1;
    quint64 lastAppliedStyleVersion_ = 0;
    DropOverlay* dropOverlay_ = nullptr;
    PersistentAlertStack* persistentAlerts_ = nullptr;
    ExternalChangeBanner* externalChangeBanner_ = nullptr;
    comparetask::FileWatchService* fileWatchService_ = nullptr;
    QHash<QString, qint64> liveWatchSuppressUntilMs_;
    QHash<QString, QStringList> pendingLiveChanges_;
    ToastWidget* toastWidget_ = nullptr;
    QTimer* tabSpinnerTimer_ = nullptr;
    int tabSpinnerAngle_ = 0;
    QSet<QString> busySpinnerSessionIds_;
    QTimer* externalCheckTimer_ = nullptr;
    QTimer* externalSnapshotTimer_ = nullptr;
    QSet<QString> pendingExternalSnapshotIds_;
    QTimer* statusRestoreTimer_ = nullptr;
    QPointer<QLabel> savedStatusLabel_;
    QString savedStatusText_;
    QString transientStatusText_;
};

#endif // COMPAREWINDOW_H
