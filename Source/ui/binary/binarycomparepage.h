#ifndef BINARYCOMPAREPAGE_H
#define BINARYCOMPAREPAGE_H

#include "binarycomparerunner.h"
#include "binarywidgets.h"
#include "iworkflowpage.h"
#include "shellstatus.h"

#include <QJsonObject>
#include <QWidget>
#include <optional>

class QResizeEvent;
class QTimer;

class BinaryComparePage : public QWidget, public IWorkflowPage, public IBinaryOffsetPage {
    Q_OBJECT

public:
    explicit BinaryComparePage(QWidget* parent = nullptr,
                               const workflowux::AppMenus& menus = {});
    ~BinaryComparePage() override;

    // IWorkflowPage contract
    QString workflowId() const override { return workflowid::id(workflowid::kBinary); }
    bool isBusy() const override { return busy(); }
    void requestCancel() override { cancelTask(); }
    bool hasUnsavedChanges() const override { return hasUnsavedEdits(); }
    bool saveUnsavedChanges() override { return saveAllEdits(); }
    void discardUnsavedChanges() override { discardEdits(); }
    bool resolveUnsavedChanges() override;
    QJsonObject workflowSessionState() const override { return sessionState(); }
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override
    {
        return restoreState(state, error);
    }
    void applyPreferences() override;
    bool focusPrimaryInput() override { focusLeftPath(); return true; }
    bool canRecompare() const override;
    bool triggerRecompare() override { recompare(); return true; }
    bool supportsMenuRecompare() const override { return false; }
    bool rejectBusyDrop() override;
    void setDropStatus(const QString& message) override;
    bool handleDropPaths(const QStringList& paths,
                         QWidget* target,
                         const QPointF& position,
                         std::optional<bool> forcedSide = std::nullopt) override;
    bool supportsPrint() const override { return true; }
    void printWorkflowPreview() override { printPreview(); }
    void promptWorkflowExportPdf() override { promptExportPdf(); }
    void bindHostSignals(QObject* receiver,
                         const std::function<void()>& onInputsChanged,
                         const std::function<void()>& onBusyChanged,
                         const std::function<void()>& onDirtyChanged) override;
    void bindDocumentSavedSignal(QObject* receiver,
                                 const std::function<void()>& onSaved) override
    {
        if (receiver && onSaved) {
            connect(this, &BinaryComparePage::documentSaved, receiver, [onSaved]() { onSaved(); });
        }
    }
    bool openWorkflowPair(const QString& leftPath,
                          const QString& rightPath,
                          bool autoStart = true) override
    {
        openPair(leftPath, rightPath, autoStart);
        return true;
    }
    bool previewWorkflowSingleSide(bool rightSide, const QString& path) override
    {
        previewSingleSide(rightSide, path);
        return true;
    }
    bool openWorkflowAtOffsets(const QString& leftPath,
                               const QString& rightPath,
                               quint64 offsetA,
                               quint64 offsetB) override
    {
        openAtOffsets(leftPath, rightPath, offsetA, offsetB);
        return true;
    }

    // Public session & host API
    bool busy() const;
    bool hasUnsavedEdits() const;
    bool saveAllEdits();
    void discardEdits();
    void recompare();
    void openPair(const QString& leftPath, const QString& rightPath, bool autoCompare = true);
    void previewSingleSide(bool rightSide, const QString& path);
    void openAtOffsets(const QString& leftPath, const QString& rightPath,
                       quint64 offsetA, quint64 offsetB);
    QJsonObject sessionState() const;
    bool restoreState(const QJsonObject& state, QString* error = nullptr);
    std::optional<bool> dropSide(const QPoint& globalPos) const;
    void dropFiles(const QStringList& paths, std::optional<bool> side);
    bool canPrint() const;
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;
    void setStatusMessage(const QString& message);
    void focusLeftPath();
    QString leftPath() const;
    QString rightPath() const;
    HexViewWidget* leftHexView() const { return ui_.leftHexEdit; }
    HexViewWidget* rightHexView() const { return ui_.rightHexEdit; }
    bool navigateHistoryBack();
    bool navigateHistoryForward();
    int navHistorySize() const { return runner_->navHistorySize(); }
    int navHistoryIndex() const { return runner_->navHistoryIndex(); }
    quint64 currentLogicalOffset() const { return runner_->currentLogicalOffset(); }
    bool exportBinaryPatchTo(const QString& patchPath, QString* error = nullptr) const;
    bool applyBinaryPatchFile(const QString& patchPath, bool targetRightSide,
                              bool reverse = false, QString* error = nullptr);
    void promptExportBinaryPatch();
    void promptApplyBinaryPatch();
    Q_INVOKABLE void setSideReadOnly(bool rightSide, bool readOnly);
    Q_INVOKABLE bool isSideReadOnly(bool rightSide) const;

public slots:
    void startCompare();
    void cancelTask();
    void swapSides();
    void toggleBookmark();
    void previousBookmark();
    void nextBookmark();
    void clearBookmarks();
    void copyLeftToRight();
    void copyRightToLeft();
    void openFindBar(bool showReplace = false);
    void findNext();
    void findPrevious();
    void replaceSearchResult();
    void replaceAllSearch();
    void saveLeftEdits();
    void saveRightEdits();
    void insertSelectedByte();
    void deleteSelectedByte();
    void undoActiveEdit();
    void redoActiveEdit();
    void jumpToOffset();
    void showReport();
    void exportReport();
    void updateCompareProgress(quint64 totalBytes, quint64 bytesCompared, quint64 differencesFound);
    void compareCompleted(quint64 totalBytes, quint64 bytesCompared, bool equal,
                          bool sizeDifferent, bool maxDifferencesReached,
                          const QVector<bincompare::DifferenceRange>& differences);
    void compareCanceled(quint64 totalBytes, quint64 bytesCompared,
                         const QVector<bincompare::DifferenceRange>& differences);
    void compareFailed(const QString& error, quint64 totalBytes, quint64 bytesCompared,
                       const QVector<bincompare::DifferenceRange>& differences);

protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

signals:
    void inputsChanged();
    void busyChanged();
    void dirtyChanged(bool modified);
    void documentSaved();
    void autoSessionRequested();

private slots:
    void browseLeftFile();
    void browseRightFile();
    void binaryContentEdited();
    void startRecompare();
    void showDifference(int index);

private:
    void wireControls();
    void wireHexViews();
    void wireRunner();
    void loadHexPreferences();
    void applyAutoLineBytes();
    int effectiveLineBytes() const;
    void setRunning(bool running);
    void updateBinaryInfo();
    void refreshBinary(bool autoCompare);
    void updateDifferenceOverview(quint64 totalBytes);
    void updateHexDiffs();
    void syncBookmarksToViews();
    void saveHexEdits(HexViewWidget* view, const QString& sideName, bool allowAsync = true);
    void invalidateEdit();
    HexViewWidget* activeHexView() const;
    void copyRangeBetweenSides(bool leftToRight);
    void showBytes(const bincompare::DifferenceRange& range);
    void showOffset(quint64 logicalOffset, bool highlightLeft = false, bool highlightRight = false,
                    quint64 highlightOffset = 0, quint64 highlightLength = 0, quint64 currentLength = 1);
    void beginSearch(bool repeat, bool backwards, std::optional<bool> forcedTargetLeft = std::nullopt);
    void syncPatchAndNavActions(bool running);
    void updateNavHistoryActions(bool running);
    void handleCompareFinished(int status, quint64 totalBytes, quint64 bytesCompared,
                               bool equal, bool sizeDifferent, bool maxDifferencesReached,
                               const QString& error, bool isDynamic, bool usesEdits);

    binarywidgets::Controls ui_;
    BinaryCompareRunner* runner_ = nullptr;
    QTimer* recompareTimer_ = nullptr;
    bool synchronizingScroll_ = false;
    bool recompareAfterReplace_ = false;
    bool bothSideSearchFallbackActive_ = false;
    bool restoringState_ = false;
    bool autoLineBytes_ = true;
    int hexFontSizeOverride_ = 0;
};

#endif // BINARYCOMPAREPAGE_H
