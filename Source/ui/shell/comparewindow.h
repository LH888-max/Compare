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
class FolderChildNavigator;
class IWorkflowPage;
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

class CompareWindow : public QMainWindow {
    Q_OBJECT
    Q_PROPERTY(QVariantList savedSessionEntries READ savedSessionEntries NOTIFY homeListsChanged)
    Q_PROPERTY(QVariantList savedEntries READ savedEntries NOTIFY homeListsChanged)
    Q_PROPERTY(bool darkTheme READ isDarkTheme NOTIFY themeChanged)
    Q_PROPERTY(QString themeMode READ themeMode NOTIFY themeChanged)
    Q_PROPERTY(QString accentHex READ accentHex NOTIFY themeChanged)
    Q_PROPERTY(QString accentSoftHex READ accentSoftHex NOTIFY themeChanged)
    Q_PROPERTY(QString accentFgHex READ accentFgHex NOTIFY themeChanged)
    Q_PROPERTY(QVariantMap themeTokens READ themeTokens NOTIFY themeChanged)

public:
    explicit CompareWindow(QWidget* parent = nullptr);
    ~CompareWindow() override;

    QVariantList savedSessionEntries() const;
    QVariantList savedEntries() const;
    bool isDarkTheme() const;
    QString themeMode() const;
    QString accentHex() const;
    QString accentSoftHex() const;
    QString accentFgHex() const;
    QVariantMap themeTokens() const;
    Q_INVOKABLE void setThemeMode(const QString& mode);
    Q_INVOKABLE void openCmdPalette();
    Q_INVOKABLE bool checkActiveExternalChanges();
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
    Q_INVOKABLE bool toggleSplitSession(int index = -1);
    Q_INVOKABLE bool isSplitViewActive() const;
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
    void showCmdPalette();
    void openFolderFiles(const QString& leftPath, const QString& rightPath);
    void openFolderAsText(const QString& leftPath, const QString& rightPath);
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
    QWidget* focusedOrPrimaryWorkflowPage() const;
    QString sessionDisplayTitle(int index) const;
    static void destroyDetachedPage(QWidget* page, QObject* disconnectReceiver = nullptr);

    TabSessionStore* store_ = nullptr;
    WindowMenuActionBinder* menuBinder_ = nullptr;
    std::unique_ptr<FolderChildNavigator> childNav_;
    std::unique_ptr<WindowDropRouter> dropRouter_;

    bool tabTearDragging_ = false;
    int tabTearIndex_ = -1;
    QPoint tabTearPressPos_;
    TitleBar* titleBar_ = nullptr;
    QTabBar* sessionTabs_ = nullptr;
    QStackedWidget* workflowStack_ = nullptr;
    SplitSessionView* splitView_ = nullptr;
    QWidget* workbenchPage_ = nullptr;
    bool synchronizingSessionTabs_ = false;
    bool restoringSessionState_ = false;
    bool closePending_ = false;
    bool nativeStyleApplied_ = false;
    DropOverlay* dropOverlay_ = nullptr;
    ExternalChangeBanner* externalChangeBanner_ = nullptr;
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
