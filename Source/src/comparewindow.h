#ifndef COMPAREWINDOW_H
#define COMPAREWINDOW_H

#include "filecomparer.h"
#include "binaryreport.h"
#include "compareworkspace.h"
#include "workflowux.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QMainWindow>
#include <QPointer>
#include <QPointF>
#include <QStringList>
#include <QVariant>
#include <QVector>

class CompareThread;
class DiffOverviewWidget;
class FileReplaceThread;
class FileSearchThread;
class FolderCompareDialog;
class HexViewWidget;
class QAction;
class QCheckBox;
class QCloseEvent;
class QDragEnterEvent;
class QDropEvent;
class QEvent;
class QLabel;
class QLineEdit;
class QMenu;
class QMenuBar;
class QProgressBar;
class QPushButton;
class QShowEvent;
class QStackedWidget;
class QTabBar;
class QTemporaryDir;
class QTimer;
class QWidget;
class TitleBar;

namespace bincompare {
struct CompareSession;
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
    Q_INVOKABLE void removeHomeSession(int index);
    Q_INVOKABLE void lockHome(int index, bool locked);
    Q_INVOKABLE void showWorkbench();
    Q_INVOKABLE CompareWindow* openNewWindow();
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
    void dropEvent(QDropEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void browseLeftFile();
    void browseRightFile();
    void saveSession();
    void saveSessionAs();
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
    void startCompare();
    void cancelCompare();
    void swapSides();
    void jumpToOffset();
    void showReport();
    void exportReport();
    void showSettings();
    void updateFormatActions();
    void openDroppedPath(const QString& path, bool rightSide);
    void handleDrop(const QVariantList& urls, QWidget* target,
                                  const QPointF& dropPosition = QPointF(-1, -1));
    void findBytes();
    void findNext();
    void findPrevious();
    void replaceSearchResult();
    void replaceSearch();
    void toggleBookmark();
    void previousBookmark();
    void nextBookmark();
    void clearBookmarks();
    void saveLeftEdits();
    void saveRightEdits();
    void insertSelectedByte();
    void deleteSelectedByte();
    void undoActiveEdit();
    void redoActiveEdit();
    void binaryContentEdited();
    void startRecompare();
    void updateCompareProgress(quint64 totalBytes,
                               quint64 bytesCompared,
                               quint64 differencesFound);
    void compareCompleted(quint64 totalBytes,
                          quint64 bytesCompared,
                          bool equal,
                          bool sizeDifferent,
                          bool maxDifferencesReached,
                          const QVector<bincompare::DifferenceRange>& differences);
    void compareCanceled(quint64 totalBytes,
                         quint64 bytesCompared,
                         const QVector<bincompare::DifferenceRange>& differences);
    void compareFailed(const QString& error,
                       quint64 totalBytes,
                       quint64 bytesCompared,
                       const QVector<bincompare::DifferenceRange>& differences);
    void showDifference(int index);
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
        QWidget* page;
        QJsonObject state;
        QJsonObject baselineState;
        QString focusObjectName;
        QString savedPath;
        QString parentId;
        QString relPath;
        bool locked;
        bool dirty;
    };

    void setRunning(bool running);
    bool buildCompareOptions(bincompare::CompareOptions* options, QString* error) const;
    bool parseU64(const QLineEdit* edit, const QString& name, quint64* value, QString* error) const;
    void updateLabels(quint64 totalBytes, quint64 bytesCompared, quint64 differencesFound);
    void setBinaryInfo();
    void refreshBinary(bool autoCompare);
    void updateDifferenceOverview(quint64 totalBytes);
    void updateHexDiffs();
    quint64 mapAtoB(quint64 logicalOffset) const;
    quint64 mapBtoA(quint64 logicalOffset) const;
    void saveHexEdits(HexViewWidget* view, const QString& sideName);
    void invalidateEdit();
    void launchCompareThread(const QString& pathA, const QString& pathB);
    HexViewWidget* activeHexView() const;
    void showBytes(const bincompare::DifferenceRange& range);
    void showOffset(quint64 logicalOffset,
                    bool highlightLeft = false,
                    bool highlightRight = false,
                    quint64 highlightOffset = 0,
                    quint64 highlightLength = 0,
                    quint64 currentLength = 1);
    void beginSearch(bool repeat, bool backwards);
    bool parseHexPattern(const QString& input, QByteArray* pattern, QString* error) const;
    bool parseHexSearchPattern(const QString& input,
                               QByteArray* pattern,
                               QByteArray* mask,
                               QString* error) const;
    QString formatHexOffset(quint64 value) const;
    QString formatBytes(quint64 bytes) const;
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
    bool textDirty(const OpenSession& session) const;
    void focusSession(OpenSession& session);
    void clearOpenSessions();
    void resetBinary(const OpenSession& session);
    void wireHexViewPair(HexViewWidget* left, HexViewWidget* right);
    void saveBinaryTabContext(const QString& sessionId);
    void switchBinaryTabContext(const OpenSession& session);
    void destroyBinaryTabContext(const QString& sessionId);
    void updateHexDataInspector(HexViewWidget* source = nullptr);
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
    bool validateWorkspaceEntry(
        const bincompare::WorkspaceEntry& entry,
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
                        const FolderCompareDialog* keepExisting = nullptr);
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
    bool currentBinarySession(bincompare::CompareSession* session) const;
    bool autoSavedSession(bincompare::CompareSession* session) const;
    QVariantMap sessionEntry(const bincompare::CompareSession& session,
                             const QString& title,
                             const QString& path,
                             bool available,
                             int sourceIndex = 0) const;
    QVariantMap workflowSessionEntry(
        const bincompare::WorkflowSession& session,
        const QString& path,
        bool available,
        int sourceIndex) const;
    bool applyBinarySession(const bincompare::CompareSession& session,
                            const QString& statusText);
    void saveAutoSession();
    bool readWorkflowSessionFile(const QString& path,
                                 bincompare::WorkflowSession* session,
                                 bool* legacy,
                                 QString* error) const;
    void showBinaryMenu(bool visible);
    void ensureNativeFrame();
    void syncMenus();
    void setClassicMenu(bool enabled);
    void openQuickSwitch();
    void showStatus(const QString& message, int timeoutMs = 0);
    void clearStatus();
    QLabel* activeStatusLabel() const;
    void setViewActions(const QString& workflowId, QWidget* page);
    void dispatchViewAction(const QString& commandId);
    void applyStyle();
    binaryreport::Data currentReportData() const;

    QLineEdit* leftFileEdit_;
    QLineEdit* rightFileEdit_;
    QLineEdit* leftStartEdit_;
    QLineEdit* rightStartEdit_;
    QLineEdit* compareLengthEdit_;
    QLineEdit* lineBytesEdit_;
    QLineEdit* blockSizeEdit_;
    QLineEdit* maxDiffEdit_;
    QCheckBox* showAllDiffCheck_;
    QCheckBox* stopAtMaxCheck_;
    QPushButton* leftFileButton_;
    QPushButton* rightFileButton_;
    QPushButton* startButton_;
    QAction* binaryStartAction_ = nullptr;
    QAction* binaryCancelAction_ = nullptr;
    QPushButton* cancelButton_;
    QProgressBar* progressBar_;
    QLabel* statusLabel_;
    QLabel* comparedLabel_;
    QLabel* speedLabel_;
    QLabel* diffCountLabel_;
    QLabel* elapsedLabel_;
    QLabel* leftPaneInfoLabel_;
    QLabel* rightPaneInfoLabel_;
    DiffOverviewWidget* diffOverview_;
    QStackedWidget* leftHexStack_ = nullptr;
    QStackedWidget* rightHexStack_ = nullptr;
    HexViewWidget* leftHexEdit_;
    HexViewWidget* rightHexEdit_;
    HexViewWidget* defaultLeftHexEdit_ = nullptr;
    HexViewWidget* defaultRightHexEdit_ = nullptr;
    HexViewWidget* lastInspectedHex_ = nullptr;
    QWidget* hexInspectorBar_ = nullptr;
    QToolButton* hexInspectorEndianBtn_ = nullptr;
    QLabel* hexInspectorLabel_ = nullptr;
    bool hexInspectorBigEndian_ = false;

    struct BinaryTabContext {
        HexViewWidget* leftHex = nullptr;
        HexViewWidget* rightHex = nullptr;
        QVector<bincompare::DifferenceRange> differences;
        QString lastLeftPath;
        QString lastRightPath;
        QString statusText;
        binaryreport::Status lastReportStatus = binaryreport::Running;
        quint64 currentLogicalOffset = 0;
        quint64 lastTotalBytes = 0;
        bool hasCurrentLogicalOffset = false;
        bool differencesOnly = false;
        bool lastMaxDifferencesReached = false;
        QVector<quint64> bookmarks;
    };
    QHash<QString, BinaryTabContext> binaryTabs_;
    bool tabTearDragging_ = false;
    int tabTearIndex_ = -1;
    QPoint tabTearPressPos_;
    QAction* swapAction_;
    QAction* saveSessionAction_;
    workflowux::AppMenus appMenus_;
    QAction* saveSessionAsAction_;
    QAction* loadSessionAction_;
    QAction* lockSessionAction_;
    QAction* saveWorkspaceAction_;
    QAction* loadWorkspaceAction_;
    QAction* binaryCompareAction_;
    QAction* folderCompareAction_;
    QAction* textCompareAction_;
    QAction* clipboardCompareAction_;
    QAction* textMergeAction_;
    QAction* folderMergeAction_;
    QAction* imageCompareAction_;
    QAction* archiveCompareAction_;
    QAction* tableCompareAction_;
    QAction* executableCompareAction_;
    QAction* mediaCompareAction_;
    QAction* registryCompareAction_;
    QAction* jumpAction_;
    QAction* viewReportAction_;
    QAction* exportAction_;
    QAction* findAction_;
    QAction* findNextAction_;
    QAction* findPreviousAction_;
    QAction* replaceAction_;
    QAction* replaceAllAction_;
    QAction* toggleBookmarkAction_;
    QAction* previousBookmarkAction_;
    QAction* nextBookmarkAction_;
    QAction* clearBookmarksAction_;
    QAction* differencesOnlyAction_;
    QAction* saveLeftEditsAction_;
    QAction* saveRightEditsAction_;
    QAction* insertByteAction_;
    QAction* deleteByteAction_;
    QAction* undoEditAction_;
    QAction* redoEditAction_;
    QAction* workbenchAction_;
    QAction* viewRecompareAction_;
    QAction* nextFileAction_ = nullptr;
    QAction* prevFileAction_ = nullptr;
    QAction* parentDirAction_ = nullptr;
    QAction* copyRightNextAction_ = nullptr;
    QAction* copyLeftNextAction_ = nullptr;
    TitleBar* titleBar_ = nullptr;
    QMenuBar* classicMenuBar_ = nullptr;
    QMenu* mainMenuPopup_ = nullptr;
    QMenu* newSessionMenu_ = nullptr;
    QAction* menuPopupSep_ = nullptr;
    QAction* classicMenuAction_ = nullptr;
    QVector<QMenu*> defaultMenus_;
    QTabBar* sessionTabs_;
    QStackedWidget* workflowStack_;
    QWidget* workbenchPage_;
    QWidget* binaryPage_;
    QString activeBinId_;
    QTimer* binaryRecompareTimer_;
    QTemporaryDir* binaryRecompareTempDir_;
    CompareThread* compareThread_;
    FileSearchThread* searchThread_;
    FileReplaceThread* replaceThread_;
    QElapsedTimer timer_;
    QVector<bincompare::DifferenceRange> differences_;
    bincompare::CompareOptions lastOptions_;
    QString lastLeftPath_;
    QString lastRightPath_;
    QDateTime lastModifiedA_;
    QDateTime lastModifiedB_;
    binaryreport::Status lastReportStatus_;
    quint64 lastSizeA_;
    quint64 lastSizeB_;
    quint64 lastTotalBytes_;
    quint64 lastBytesCompared_;
    quint64 lastElapsedMs_;
    qint64 lastProgressMs_;
    bool lastSizeDifferent_;
    bool lastMaxDifferencesReached_;
    QString lastReportError_;
    QByteArray searchPattern_;
    QByteArray searchMask_;
    QString searchPath_;
    QString searchDescription_;
    quint64 searchBaseOffset_;
    quint64 searchEndOffset_;
    quint64 lastSearchOffset_;
    bool searchTargetLeft_;
    bool hasSearchResult_;
    QVector<quint64> bookmarks_;
    quint64 currentLogicalOffset_;
    bool hasCurrentLogicalOffset_;
    bool synchronizingScroll_;
    bool restoreBookmarks_;
    bool recompareAfterReplace_;
    bool binaryResultStale_;
    bool binaryUsesEdits_;
    QVector<OpenSession> sessions_;
    QString activeSessionId_;
    bool synchronizingSessionTabs_;
    bool restoringSessionState_;
    bool closePending_;
    bool classicMenuEnabled_ = false;
    bool altMenuVisible_ = false;
    bool altMenuArmed_ = false;
    bool nativeStyleApplied_ = false;
    QTimer* statusRestoreTimer_ = nullptr;
    QPointer<QLabel> savedStatusLabel_;
    QString savedStatusText_;
    QString transientStatusText_;
};

#endif // COMPAREWINDOW_H
