#ifndef IWORKFLOWPAGE_H
#define IWORKFLOWPAGE_H

#include <QJsonObject>
#include <QString>

class IWorkflowPage {
public:
    virtual ~IWorkflowPage() = default;

    virtual QString workflowId() const = 0;
    virtual bool isBusy() const = 0;
    virtual void requestCancel() = 0;

    virtual bool hasUnsavedChanges() const { return false; }
    virtual bool resolveUnsavedChanges() { return true; }

    virtual QJsonObject workflowSessionState() const { return {}; }
    virtual bool restoreWorkflowSessionState(const QJsonObject& state,
                                             QString* error = nullptr)
    {
        Q_UNUSED(state);
        Q_UNUSED(error);
        return true;
    }

    virtual void applyPreferences() {}
};

#endif // IWORKFLOWPAGE_H
