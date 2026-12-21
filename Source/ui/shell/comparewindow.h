#ifndef COMPAREWINDOW_H
#define COMPAREWINDOW_H

#include "compareworkspace.h"
#include "workflowux.h"

#include <QMainWindow>
#include <QPointer>
#include <QPointF>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <functional>

class DropOverlay;
class IWorkflowPage;
class QAction;
class QCloseEvent;
class QDragEnterEvent;
class QDragLeaveEvent;
class QDropEvent;
class QEvent;
class QLabel;
class QMenu;
class QMenuBar;
class QResizeEvent;
class QShowEvent;
class QStackedWidget;
class QTabBar;
class QTimer;
class QWidget;
class TitleBar;
class ToastWidget;

namespace bincompare {
struct WorkflowSession;
}

class CompareWindow : public QMainWindow {
    Q_OBJECT
    Q_PROPERTY(QVariantList savedSessionEntries READ savedSessionEntries NOTIFY homeListsChanged)
    Q_PROPERTY(QVariantList savedEntries READ savedEntries NOTIFY homeListsChanged)
    Q_PROPERTY(bool darkTheme READ isDarkTheme NOTIFY themeChanged)
    Q_PROPERTY(QString themeMode READ themeMode NOTIFY themeChanged)
    Q_PROPERTY(QString accentHex READ accentHex NOTIFY themeChanged)
    Q_PROPERTY(QString accentSoftHex READ accentSoftHex NOTIFY themeChanged)
    Q_PROPERTY(QString accentFgHex READ accentFgHex NOTIFY themeChanged)

public:
    explicit CompareWindow(QWidget* parent = 0);
    ~CompareWindow();

    QVariantList savedSessionEntries() const;
    QVariantList savedEntries() const;
    bool isDarkTheme() const;
    QString themeMode() const;
    QString accentHex() const;
    QString accentSoftHex() const;
    QString accentFgHex() const;
    Q_INVOKABLE void setThemeMode(const QString& mode);
    Q_INVOKABLE void openCmdPalette();
    bool openStartupArguments(const QStringList& arguments);
    bool openExplorerComparison(const QStringList& paths);
    bool saveCurrentSessionFile(const QString& path,
                                bool saveAsCopy,
                                QString* error);
    bool exportCurrentSessionScript(const QString& path, QString* error);
    bool loadSessionFile(const QString& path, QString* error);
    bool renameSavedSession(int index, const QString& title, QString* error);
    bool removeSavedSession(int index, QString* error);
    bool lockSaved(int index, bool locked, QString* error);
    bool saveWorkspaceFile(const QString& path, QString* error);
    bool loadWorkspaceFile(const QString& path, QString* error);
    Q_INVOKABLE void launchWorkflow(const QString& workflowId);
    Q_INVOKABLE void openDroppedUrls(const QVariantList& urls);
    Q_INVOKABLE void openHomeSession(const QString& group, int index);
    Q_INVOKABLE void editHomeSession(const QString& group, int index);
    Q_INVOKABLE void renameHomeSession(int index, const QString& title);
    Q_INVOKABLE void promptHomeSessionFolder(int index);
    Q_INVOKABLE void setHomeSessionFolder(int index, const QString& folder);
    Q_INVOKABLE void togglePinHomeSession(int index);
    Q_INVOKABLE int openHomeSessionFolder(const QString& folderPath);
    Q_INVOKABLE void removeHomeSession(int index);
    Q_INVOKABLE void lockHome(int index, bool locked);
    Q_INVOKABLE void showWorkbench();
    Q_INVOKABLE CompareWindow* openNewWindow();
    Q_INVOKABLE bool saveActiveSessionAsDefault();
    Q_INVOKABLE bool resetActiveSessionDefault();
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
    void showFolderCompare();
    void showTextCompare();
    void showClipboardCompare();
    void showTextMerge();
    void showFolderMerge();
    void showImageCompare();
    void showArchiveCompare();
    void showTableCompare();
    void showExecutableCompare();
    void showMediaCompare();
    void showRegistryCompare();
    void openFolderFiles(const QString& leftPath, const QString& rightPath);
    void openFolderAsText(const QString& leftPath, const QString& rightPath);
    void openArchiveFiles(const QString& leftPath, const QString& rightPath);
    void openTextOffsets(const QString& leftPath,
                         const QString& rightPath,
                         quint64 offsetA,
                         quint64 offsetB);
    void showSettings();
    void updateFormatActions();
    void openDroppedPath(const QString& path, bool rightSide);
    void handleDrop(const QVariantList& urls, QWidget* target,
                    const QPointF& dropPosition = QPointF(-1, -1));
    void showCmdPalette();
    void stepChildFile(int dir);
    void gotoParentFolder();
    void copyChildAndNext(bool toRight);
    void printActivePage(bool exportPdf = false);

private:
    struct OpenSession {
        QString sessionId;
        QString workflowId;
        QString title;
        QWidget* page = nullptr;
        IWorkflowPage* contract = nullptr;
        QJsonObject state;
        QJsonObject baselineState;
        QString focusObjectName;
        QString savedPath;
        QString parentId;
        QString relPath;
        bool locked = false;
        bool dirty = false;
        bool trackParamDirty = false;
    };

    QWidget* createWorkflowPage(const QString& workflowId);
    QString workflowTitle(const QString& workflowId) const;
    QString nextSessionTitle(const QString& workflowId) const;
    int sessionIndex(const QString& sessionId) const;
    int activeSessionIndex() const;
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
    void moveSession(int from, int to);
    void captureSessionState(int index);
    void trackDirty(const QString& sessionId,
                    const QString& workflowId,
                    QWidget* page);
    void setSessionDirty(const QString& sessionId);
    void updateSessionTab(int index);
    bool taskRunning(const OpenSession& session) const;
    bool pageHasUnsavedEdits(const OpenSession& session) const;
    bool hasBlockingParamDirty(const OpenSession& session) const;
    void focusSession(OpenSession& session);
    void clearOpenSessions();
    void activateWorkflowPage(const QString& workflowId,
                              const QString& title,
                              QWidget* page);
    bool startWorkflowCompare(QWidget* page);
    bincompare::CompareWorkspace currentWorkspace();
    bool validateWorkspaceForWindow(const bincompare::CompareWorkspace& workspace,
                                    QString* error) const;
    QJsonObject workflowState(const QString& workflowId, QWidget* page) const;
    bool applyWorkflowState(const QString& workflowId,
                            QWidget* page,
                            const QJsonObject& state,
                            QString* error);
    bool validateWorkspaceEntry(const bincompare::WorkspaceEntry& entry,
                                QString* error) const;
    bool applyWorkspace(const bincompare::CompareWorkspace& workspace, QString* error);
    bool hasRunningTask() const;
    void cancelTasks();
    void finishClose();
    void showBinaryWorkspace();
    bool openStartup();
    bool openLocalPaths(const QStringList& paths, const QString& sourceName);
    bool openRoutedFiles(const QString& leftPath,
                         const QString& rightPath,
                         const QString& sourceName,
                         const QString& parentId = QString(),
                         const QString& relPath = QString());
    int childIndex(const QString& parentId, const QString& relPath) const;
    QString routeForFiles(const QString& leftPath, const QString& rightPath) const;
    QString childTitle(const QString& leftPath,
                       const QString& rightPath,
                       const QString& relPath) const;
    void bindChild(int index,
                   const QString& parentId,
                   const QString& relPath,
                   const QString& leftPath,
                   const QString& rightPath);
    void detachChildren(const QString& parentId,
                        const QWidget* keepExisting = nullptr);
    void initSessionDefaultActions(QMenu* sessionMenu);
    void updateSessionDefaultActions();
    void syncChildActions();
    bool confirmLeaveEdits(const OpenSession& session,
                           const QString& title,
                           const QString& prompt,
                           const QString& saveText,
                           const QString& discardText);
    bool loadChildFile(int index,
                       const QString& parentId,
                       const QString& relPath,
                       const QString& leftPath,
                       const QString& rightPath);
    QStringList rememberedSessionPaths() const;
    void rememberSession(const QString& path);
    void forgetSession(const QString& path);
    bool currentBinaryState(QJsonObject* state) const;
    bool currentAutoSession(QString* workflowId, QString* title, QJsonObject* state) const;
    bool autoSavedSessionState(QJsonObject* state) const;
    QVariantMap workflowSessionEntry(const bincompare::WorkflowSession& session,
                                     const QString& path,
                                     bool available,
                                     int sourceIndex) const;
    bool applyBinarySessionState(const QJsonObject& state,
                                 const QString& statusText);
    bool applyAutoSessionState(const QString& workflowId,
                               const QJsonObject& state,
                               const QString& statusText,
                               bool autoCompare);
    void saveAutoSession();
    void ensureNativeFrame();
    void syncMenus();
    void openQuickSwitch();
    void showToast(const QString& message,
                   const QString& actionText = QString(),
                   std::function<void()> onAction = {});
    void updateTabSpinners();
    void showStatus(const QString& message, int timeoutMs = 0);
    void clearStatus();
    QLabel* activeStatusLabel() const;
    void setViewActions(const QString& workflowId, QWidget* page);
    void dispatchViewAction(const QString& commandId);
    void applyStyle();

    bool tabTearDragging_ = false;
    int tabTearIndex_ = -1;
    QPoint tabTearPressPos_;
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
    TitleBar* titleBar_ = nullptr;
    QMenuBar* classicMenuBar_ = nullptr;
    QMenu* mainMenuPopup_ = nullptr;
    QMenu* newSessionMenu_ = nullptr;
    QVector<QMenu*> defaultMenus_;
    QTabBar* sessionTabs_ = nullptr;
    QStackedWidget* workflowStack_ = nullptr;
    QWidget* workbenchPage_ = nullptr;
    QVector<OpenSession> sessions_;
    QString activeSessionId_;
    bool synchronizingSessionTabs_ = false;
    bool restoringSessionState_ = false;
    bool closePending_ = false;
    bool nativeStyleApplied_ = false;
    DropOverlay* dropOverlay_ = nullptr;
    ToastWidget* toastWidget_ = nullptr;
    QTimer* tabSpinnerTimer_ = nullptr;
    int tabSpinnerAngle_ = 0;
    QTimer* statusRestoreTimer_ = nullptr;
    QPointer<QLabel> savedStatusLabel_;
    QString savedStatusText_;
    QString transientStatusText_;
};

#endif // COMPAREWINDOW_H
