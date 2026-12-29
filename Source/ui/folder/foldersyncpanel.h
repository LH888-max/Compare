#ifndef BFC_FOLDERSYNCPANEL_H
#define BFC_FOLDERSYNCPANEL_H

#include "foldercomparer.h"
#include "folderoperation.h"
#include "foldersync.h"

#include <QHash>
#include <QString>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeView;
class FolderSyncDecisionModel;
namespace comparetask { class AsyncTaskHost; }

class FolderSyncPanel : public QWidget {
    Q_OBJECT

public:
    explicit FolderSyncPanel(bool standaloneStyle, QWidget* parent = nullptr);
    ~FolderSyncPanel() override;

    void openPreview(const QVector<foldercompare::FolderEntry>& entries,
                     const QString& leftRoot,
                     const QString& rightRoot,
                     qint64 toleranceMs,
                     bool ignoreDstHour);
    void refreshPreview(const QVector<foldercompare::FolderEntry>& entries,
                        const QString& leftRoot,
                        const QString& rightRoot,
                        qint64 toleranceMs,
                        bool ignoreDstHour);
    void clearAndHide();
    void setControlsEnabled(bool enabled);

    bool backupBeforeOverwrite() const;
    void setBackupBeforeOverwrite(bool enabled);
    int syncOperationIndex() const;
    void setSyncOperationIndex(int index);
    const QHash<QString, foldersync::SyncAction>& overrides() const;

signals:
    void overridesChanged(const QHash<QString, foldersync::SyncAction>& overrides);
    void settingsChanged();
    void previewAccepted(int operationCount);
    void previewCanceled();
    void executeRequested(const folderoperation::Plan& plan, bool persistSyncState);

private slots:
    void rebuildPreview();
    void acceptPreview();
    void cancelPreview();
    void executePreview();

private:
    void applyConflictOverride(foldersync::SyncAction action);
    void setVisibleRowsChecked(bool checked);
    void applyFilterControls();
    void applyBuiltPreview(const foldersync::OperationPlan& plan,
                           const folderoperation::Plan& preparedPlan,
                           bool preparedOk,
                           const QString& prepareError);

    QComboBox* operationCombo_ = nullptr;
    QLabel* summaryLabel_ = nullptr;
    QPushButton* acceptButton_ = nullptr;
    QPushButton* cancelPreviewButton_ = nullptr;
    QPushButton* syncNowButton_ = nullptr;
    QWidget* filterBar_ = nullptr;
    QComboBox* filterCombo_ = nullptr;
    QLineEdit* searchEdit_ = nullptr;
    QPushButton* checkAllBtn_ = nullptr;
    QPushButton* uncheckAllBtn_ = nullptr;
    QTreeView* decisionTree_ = nullptr;
    FolderSyncDecisionModel* decisionModel_ = nullptr;
    QWidget* conflictBar_ = nullptr;
    QCheckBox* backupCheck_ = nullptr;

    QVector<foldercompare::FolderEntry> entries_;
    QString leftRoot_;
    QString rightRoot_;
    qint64 toleranceMs_ = 0;
    bool ignoreDstHour_ = true;
    bool controlsEnabled_ = true;

    QHash<QString, foldersync::SyncAction> overrides_;
    folderoperation::Plan previewPlan_;
    bool previewAccepted_ = false;
    comparetask::AsyncTaskHost* previewTaskHost_ = nullptr;
    quint64 previewGen_ = 0;
    bool previewPending_ = false;
};

#endif // BFC_FOLDERSYNCPANEL_H
