#ifndef IWORKFLOWPAGE_H
#define IWORKFLOWPAGE_H

#include <QJsonObject>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

class QObject;
class QWidget;

struct WorkflowChildItem {
    QString relPath;
    QString leftPath;
    QString rightPath;
    bool valid() const { return !relPath.isEmpty() && (!leftPath.isEmpty() || !rightPath.isEmpty()); }
};

class IWorkflowPage {
public:
    virtual ~IWorkflowPage() = default;

    // Identity & task lifecycle
    virtual QString workflowId() const = 0;
    virtual bool isBusy() const = 0;
    virtual void requestCancel() = 0;

    // Unsaved edits lifecycle
    virtual bool hasUnsavedChanges() const { return false; }
    virtual bool saveUnsavedChanges() { return true; }
    virtual void discardUnsavedChanges() {}
    virtual bool resolveUnsavedChanges() { return true; }

    // Single source of truth for session serialization
    virtual QJsonObject workflowSessionState() const { return {}; }
    virtual bool restoreWorkflowSessionState(const QJsonObject& state,
                                             QString* error = nullptr)
    {
        Q_UNUSED(state);
        Q_UNUSED(error);
        return true;
    }

    // Session metadata & preferences
    virtual void setWorkflowSessionId(const QString& sessionId) { Q_UNUSED(sessionId); }
    virtual void onRestoredFromPersistence(bool isWorkspace) { Q_UNUSED(isWorkspace); }
    virtual void applyPreferences() {}
    virtual bool focusPrimaryInput() { return false; }

    // Recompare capability
    virtual bool canRecompare() const { return false; }
    virtual bool triggerRecompare() { return false; }
    virtual bool supportsMenuRecompare() const { return true; }

    // Drop target capability
    virtual int maxDropCount() const { return 2; }
    virtual bool rejectBusyDrop() { return false; }
    virtual void setDropStatus(const QString& message) { Q_UNUSED(message); }
    virtual bool handleDropPaths(const QStringList& paths,
                                 QWidget* target,
                                 const QPointF& position,
                                 std::optional<bool> forcedSide = std::nullopt)
    {
        Q_UNUSED(paths);
        Q_UNUSED(target);
        Q_UNUSED(position);
        Q_UNUSED(forcedSide);
        return false;
    }

    // Print / PDF capability
    virtual bool supportsPrint() const { return false; }
    virtual void printWorkflowPreview() {}
    virtual void promptWorkflowExportPdf() {}

    // Host signal binding (inputs/options changed, busy/recompare state changed, edits dirty changed)
    virtual void bindHostSignals(QObject* receiver,
                                 const std::function<void()>& onInputsChanged,
                                 const std::function<void()>& onBusyChanged,
                                 const std::function<void()>& onDirtyChanged)
    {
        Q_UNUSED(receiver);
        Q_UNUSED(onInputsChanged);
        Q_UNUSED(onBusyChanged);
        Q_UNUSED(onDirtyChanged);
    }

    // Cross-workflow launch capabilities (shared by paired comparison pages)
    virtual bool openWorkflowPair(const QString& leftPath,
                                  const QString& rightPath,
                                  bool autoStart = true)
    {
        Q_UNUSED(leftPath);
        Q_UNUSED(rightPath);
        Q_UNUSED(autoStart);
        return false;
    }
    virtual bool previewWorkflowSingleSide(bool rightSide, const QString& path)
    {
        Q_UNUSED(rightSide);
        Q_UNUSED(path);
        return false;
    }
};

// Optional ISP capability: folder compare pages acting as parent hosts for child files.
class IFolderChildHost {
public:
    virtual ~IFolderChildHost() = default;
    virtual WorkflowChildItem findChildByRel(const QString& relPath) const = 0;
    virtual WorkflowChildItem findChildByPaths(const QString& leftPath,
                                               const QString& rightPath) const = 0;
    virtual WorkflowChildItem stepDiffChild(const QString& currentRel, int dir) const = 0;
    virtual bool selectChildByRel(const QString& relPath) = 0;
    virtual void childDiffPosition(const QString& currentRel, int* pos, int* total) const = 0;
    virtual bool copyChildByRel(const QString& relPath, bool toRight, QString* error = nullptr) = 0;
};

// Optional ISP capability: text/folder merge pages.
class IMergeWorkflowPage {
public:
    virtual ~IMergeWorkflowPage() = default;
    virtual bool startWorkflowTwoWayMerge(const QString& leftPath, const QString& rightPath)
    {
        Q_UNUSED(leftPath);
        Q_UNUSED(rightPath);
        return false;
    }
    virtual bool startWorkflowThreeWayMerge(
        const QString& basePath,
        const QString& leftPath,
        const QString& rightPath,
        const QString& outputPath,
        QObject* receiver,
        const std::function<void(const QString&)>& onMergedSaved)
    {
        Q_UNUSED(basePath);
        Q_UNUSED(leftPath);
        Q_UNUSED(rightPath);
        Q_UNUSED(outputPath);
        Q_UNUSED(receiver);
        Q_UNUSED(onMergedSaved);
        return false;
    }
    virtual bool markWorkflowRelativePathMerged(const QString& relPath, const QString& savedPath)
    {
        Q_UNUSED(relPath);
        Q_UNUSED(savedPath);
        return false;
    }
};

// Optional ISP capability: binary comparison pages supporting offset jumps.
class IBinaryOffsetPage {
public:
    virtual ~IBinaryOffsetPage() = default;
    virtual bool openWorkflowAtOffsets(const QString& leftPath,
                                       const QString& rightPath,
                                       quint64 offsetA,
                                       quint64 offsetB) = 0;
};

// Optional ISP capability: pages supporting direct clipboard comparison entry.
class IClipboardWorkflowPage {
public:
    virtual ~IClipboardWorkflowPage() = default;
    virtual bool enterWorkflowClipboardMode() = 0;
};

#endif // IWORKFLOWPAGE_H
