#ifndef IWORKFLOWPAGE_H
#define IWORKFLOWPAGE_H

#include "workflowid.h"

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
    bool valid() const;
};

class IWorkflowPage {
public:
    virtual ~IWorkflowPage() = default;

    // Identity & task lifecycle
    virtual QString workflowId() const = 0;
    virtual bool isBusy() const = 0;
    virtual void requestCancel() = 0;

    // Unsaved edits lifecycle
    virtual bool hasUnsavedChanges() const;
    virtual bool saveUnsavedChanges();
    virtual void discardUnsavedChanges();
    virtual bool resolveUnsavedChanges();

    // Single source of truth for session serialization
    virtual QJsonObject workflowSessionState() const;
    virtual bool restoreWorkflowSessionState(const QJsonObject& state,
                                             QString* error = nullptr);

    // Session metadata & preferences
    virtual void setWorkflowSessionId(const QString& sessionId);
    virtual void onRestoredFromPersistence(bool isWorkspace);
    virtual void applyPreferences();
    virtual bool focusPrimaryInput();

    // Recompare capability
    virtual bool canRecompare() const;
    virtual bool triggerRecompare();
    virtual bool supportsMenuRecompare() const;

    // Drop target capability
    virtual int maxDropCount() const;
    virtual bool rejectBusyDrop();
    virtual void setDropStatus(const QString& message);
    virtual bool handleDropPaths(const QStringList& paths,
                                 QWidget* target,
                                 const QPointF& position,
                                 std::optional<bool> forcedSide = std::nullopt);

    // Print / PDF capability
    virtual bool supportsPrint() const;
    virtual void printWorkflowPreview();
    virtual void promptWorkflowExportPdf();

    // Host signal binding (inputs/options changed, busy/recompare state changed, edits dirty changed)
    virtual void bindHostSignals(QObject* receiver,
                                 const std::function<void()>& onInputsChanged,
                                 const std::function<void()>& onBusyChanged,
                                 const std::function<void()>& onDirtyChanged);
    virtual void bindDocumentSavedSignal(QObject* receiver,
                                         const std::function<void()>& onSaved);

    // Cross-workflow launch capabilities (shared by paired comparison pages)
    virtual bool openWorkflowPair(const QString& leftPath,
                                  const QString& rightPath,
                                  bool autoStart = true);
    virtual bool openWorkflowPairAtLine(const QString& leftPath,
                                        const QString& rightPath,
                                        bool rightSide,
                                        quint64 line1Based);
    virtual bool previewWorkflowSingleSide(bool rightSide, const QString& path);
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
    virtual bool startWorkflowTwoWayMerge(const QString& leftPath, const QString& rightPath);
    virtual bool startWorkflowThreeWayMerge(
        const QString& basePath,
        const QString& leftPath,
        const QString& rightPath,
        const QString& outputPath,
        QObject* receiver,
        const std::function<void(const QString&)>& onMergedSaved);
    virtual bool markWorkflowRelativePathMerged(const QString& relPath, const QString& savedPath);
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

// Optional ISP capability: pages supporting direct clipboard and selection draft comparison.
class IClipboardWorkflowPage {
public:
    virtual ~IClipboardWorkflowPage() = default;
    virtual bool enterWorkflowClipboardMode() = 0;
    virtual bool canCompareSelection() const;
    virtual bool triggerCompareSelection();
    virtual bool openWorkflowDraftText(const QString& leftText,
                                       const QString& rightText,
                                       const QString& titleHint = QString());
};

#endif // IWORKFLOWPAGE_H
