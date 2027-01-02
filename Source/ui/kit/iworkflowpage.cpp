#include "iworkflowpage.h"

bool WorkflowChildItem::valid() const
{
    return !relPath.isEmpty() && (!leftPath.isEmpty() || !rightPath.isEmpty());
}

bool IWorkflowPage::hasUnsavedChanges() const { return false; }
bool IWorkflowPage::saveUnsavedChanges() { return true; }
void IWorkflowPage::discardUnsavedChanges() {}
bool IWorkflowPage::resolveUnsavedChanges() { return true; }

QJsonObject IWorkflowPage::workflowSessionState() const { return {}; }

bool IWorkflowPage::restoreWorkflowSessionState(const QJsonObject& state, QString* error)
{
    Q_UNUSED(state);
    Q_UNUSED(error);
    return true;
}

void IWorkflowPage::setWorkflowSessionId(const QString& sessionId) { Q_UNUSED(sessionId); }
void IWorkflowPage::onRestoredFromPersistence(bool isWorkspace) { Q_UNUSED(isWorkspace); }
void IWorkflowPage::applyPreferences() {}
bool IWorkflowPage::focusPrimaryInput() { return false; }

bool IWorkflowPage::canRecompare() const { return false; }
bool IWorkflowPage::triggerRecompare() { return false; }
bool IWorkflowPage::supportsMenuRecompare() const { return true; }

int IWorkflowPage::maxDropCount() const { return 2; }
bool IWorkflowPage::rejectBusyDrop() { return false; }
void IWorkflowPage::setDropStatus(const QString& message) { Q_UNUSED(message); }

bool IWorkflowPage::handleDropPaths(const QStringList& paths,
                                    QWidget* target,
                                    const QPointF& position,
                                    std::optional<bool> forcedSide)
{
    Q_UNUSED(paths);
    Q_UNUSED(target);
    Q_UNUSED(position);
    Q_UNUSED(forcedSide);
    return false;
}

bool IWorkflowPage::supportsPrint() const { return false; }
void IWorkflowPage::printWorkflowPreview() {}
void IWorkflowPage::promptWorkflowExportPdf() {}

void IWorkflowPage::bindHostSignals(QObject* receiver,
                                    const std::function<void()>& onInputsChanged,
                                    const std::function<void()>& onBusyChanged,
                                    const std::function<void()>& onDirtyChanged)
{
    Q_UNUSED(receiver);
    Q_UNUSED(onInputsChanged);
    Q_UNUSED(onBusyChanged);
    Q_UNUSED(onDirtyChanged);
}

void IWorkflowPage::bindDocumentSavedSignal(QObject* receiver,
                                            const std::function<void()>& onSaved)
{
    Q_UNUSED(receiver);
    Q_UNUSED(onSaved);
}

bool IWorkflowPage::openWorkflowPair(const QString& leftPath,
                                     const QString& rightPath,
                                     bool autoStart)
{
    Q_UNUSED(leftPath);
    Q_UNUSED(rightPath);
    Q_UNUSED(autoStart);
    return false;
}

bool IWorkflowPage::openWorkflowPairAtLine(const QString& leftPath,
                                           const QString& rightPath,
                                           bool rightSide,
                                           quint64 line1Based)
{
    Q_UNUSED(line1Based);
    if (leftPath.isEmpty() != rightPath.isEmpty()) {
        return previewWorkflowSingleSide(leftPath.isEmpty(), leftPath.isEmpty() ? rightPath : leftPath);
    }
    Q_UNUSED(rightSide);
    return openWorkflowPair(leftPath, rightPath, true);
}

bool IWorkflowPage::previewWorkflowSingleSide(bool rightSide, const QString& path)
{
    Q_UNUSED(rightSide);
    Q_UNUSED(path);
    return false;
}

bool IMergeWorkflowPage::startWorkflowTwoWayMerge(const QString& leftPath,
                                                  const QString& rightPath)
{
    Q_UNUSED(leftPath);
    Q_UNUSED(rightPath);
    return false;
}

bool IMergeWorkflowPage::startWorkflowThreeWayMerge(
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

bool IMergeWorkflowPage::markWorkflowRelativePathMerged(const QString& relPath,
                                                        const QString& savedPath)
{
    Q_UNUSED(relPath);
    Q_UNUSED(savedPath);
    return false;
}

bool IClipboardWorkflowPage::canCompareSelection() const { return false; }
bool IClipboardWorkflowPage::triggerCompareSelection() { return false; }

bool IClipboardWorkflowPage::openWorkflowDraftText(const QString& leftText,
                                                   const QString& rightText,
                                                   const QString& titleHint)
{
    Q_UNUSED(leftText);
    Q_UNUSED(rightText);
    Q_UNUSED(titleHint);
    return false;
}
