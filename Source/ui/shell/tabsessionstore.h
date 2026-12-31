#ifndef TABSESSIONSTORE_H
#define TABSESSIONSTORE_H

#include "compareworkspace.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

class IWorkflowPage;
class QStackedWidget;
class QWidget;

namespace comparetask {
class AsyncTaskHost;
}

namespace bincompare {
struct WorkflowSession;
}

class TabSessionStore : public QObject {
    Q_OBJECT

public:
    static constexpr int kHomeSessionLimit = 12;
    static constexpr int kMaximumOpenSessions = 64;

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

    explicit TabSessionStore(QObject* parent = nullptr);

    // Collection access
    const QVector<OpenSession>& sessions() const { return sessions_; }
    QVector<OpenSession>& sessions() { return sessions_; }
    int count() const { return sessions_.size(); }
    bool isEmpty() const { return sessions_.isEmpty(); }
    const OpenSession& at(int index) const { return sessions_.at(index); }
    OpenSession& operator[](int index) { return sessions_[index]; }

    QString activeSessionId() const { return activeSessionId_; }
    void setActiveSessionId(const QString& id) { activeSessionId_ = id; }
    int sessionIndex(const QString& sessionId) const;
    int activeSessionIndex() const;
    int childIndex(const QString& parentId, const QString& relPath) const;
    QString findSessionIdByPage(const QWidget* page) const;

    void append(const OpenSession& session) { sessions_.append(session); }
    void removeAt(int index) { sessions_.removeAt(index); }
    void move(int from, int to);
    void clear();

    // Titles & state helpers
    static QString workflowTitle(const QString& workflowId);
    QString nextSessionTitle(const QString& workflowId) const;
    static QJsonObject workflowState(const QString& workflowId, QWidget* page);
    static bool applyWorkflowState(const QString& workflowId,
                                   QWidget* page,
                                   const QJsonObject& state,
                                   QString* error);
    static bool taskRunning(const OpenSession& session);
    static bool pageHasUnsavedEdits(const OpenSession& session);
    static bool isReadOnlyWorkflow(const QString& workflowId);
    static bool hasBlockingParamDirty(const OpenSession& session);
    bool hasRunningTask() const;
    void cancelAllTasks() const;
    void captureState(int index);
    bool markDirty(const QString& sessionId, bool restoring, int* outIndex = nullptr);
    void dirtySummary(int* dirtyCount, bool* hasUnsavedEdits, bool* hasBinaryEdits) const;

    // Remembered sessions & home bridge
    QStringList rememberedSessionPaths() const;
    void rememberSession(const QString& path);
    void forgetSession(const QString& path);
    bool currentBinaryState(QStackedWidget* stack, QJsonObject* state) const;
    bool currentAutoSession(QStackedWidget* stack,
                            QString* workflowId,
                            QString* title,
                            QJsonObject* state) const;
    bool autoSavedSessionState(QJsonObject* state) const;
    void saveAutoSession(QStackedWidget* stack);
    QVariantMap workflowSessionEntry(const bincompare::WorkflowSession& session,
                                     const QString& path,
                                     bool available,
                                     int sourceIndex) const;
    QVariantList savedSessionEntries(bool allowDiskRead = true) const;
    QVariantList savedEntries() const;
    void prefetchSavedSessionMetaAsync();

    // Saved session metadata mutations
    bool renameSavedSession(int index, const QString& title, QString* error);
    bool removeSavedSession(int index, QString* error);
    bool lockSaved(int index, bool locked, QString* error);
    bool setSavedSessionInheritRules(int index, bool inherit, QString* error);
    void setHomeSessionFolder(int index, const QString& folder);
    void togglePinHomeSession(int index);
    QStringList allSessionFolders() const;
    bool createSessionFolder(const QString& folderPath, QString* error);
    bool renameOrMoveSessionFolder(const QString& oldPath, const QString& newPath, QString* error);
    bool deleteSessionFolder(const QString& folderPath, bool moveSessionsToParent, QString* error);
    void notifySessionFolderRulesChanged();

    // .bfcsession / .bfcworkspace / @script.txt I/O & validation
    bincompare::CompareWorkspace buildWorkspace(const QRect& windowGeometry, bool maximized);
    bool validateWorkspace(const bincompare::CompareWorkspace& workspace, QString* error) const;
    bool validateWorkspaceEntry(const bincompare::WorkspaceEntry& entry, QString* error) const;
    bool saveCurrentSessionFile(const QString& path, bool saveAsCopy, QString* error);
    bool loadSessionEntry(const QString& path,
                          bincompare::WorkspaceEntry* outEntry,
                          QString* error) const;
    bool exportCurrentSessionScript(const QString& path, QString* error);
    bool saveWorkspaceFile(const QString& path,
                           const QRect& windowGeometry,
                           bool maximized,
                           QString* error);
    bool loadWorkspaceData(const QString& path,
                           bincompare::CompareWorkspace* outWorkspace,
                           QString* error) const;

signals:
    void homeListsChanged();
    void sessionTabChanged(int index);

private:
    struct CachedSessionMeta {
        qint64 mtimeMs = 0;
        qint64 fileSize = -1;
        bool valid = false;
        QString title;
        QString subtitle;
        QString leftPath;
        QString rightPath;
        QString type;
        QString workflowId;
        bool locked = false;
        bool inheritFolderRules = true;
    };

    QVector<OpenSession> sessions_;
    QString activeSessionId_;
    mutable QHash<QString, CachedSessionMeta> sessionMetaCache_;
    QByteArray lastAutoSessionDigest_;
    comparetask::AsyncTaskHost* metaPrefetchHost_ = nullptr;
};

#endif // TABSESSIONSTORE_H
