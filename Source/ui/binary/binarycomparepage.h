#ifndef BINARYCOMPAREPAGE_H
#define BINARYCOMPAREPAGE_H

#include "binaryreport.h"
#include "filecomparer.h"
#include "iworkflowpage.h"
#include "workflowux.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QVector>
#include <QWidget>
#include <memory>
#include <optional>

namespace comparetask {
class AsyncTaskHost;
}
class DiffOverviewWidget;
class HexInspectorBar;
class HexSearchBar;
class HexViewWidget;
class QAction;
class QCheckBox;
class QFrame;
class QLabel;
class QLineEdit;
class QMenu;
class QMenuBar;
class QProgressBar;
class QPushButton;
class QTemporaryDir;
class QTimer;
class QToolButton;

class BinaryComparePage : public QWidget, public IWorkflowPage {
    Q_OBJECT

public:
    explicit BinaryComparePage(QWidget* parent = nullptr,
                               const workflowux::AppMenus& menus = {});
    ~BinaryComparePage() override;

    // IWorkflowPage contract
    QString workflowId() const override { return QStringLiteral("binary"); }
    bool isBusy() const override { return busy(); }
    void requestCancel() override { cancelTask(); }
    bool hasUnsavedChanges() const override { return hasUnsavedEdits(); }
    bool saveUnsavedChanges() override { return saveAllEdits(); }
    void discardUnsavedChanges() override { discardEdits(); }
    bool resolveUnsavedChanges() override;
    QJsonObject workflowSessionState() const override { return sessionState(); }
    bool restoreWorkflowSessionState(const QJsonObject& state,
                                     QString* error = nullptr) override
    {
        return restoreState(state, error);
    }
    void applyPreferences() override;
    bool focusPrimaryInput() override { focusLeftPath(); return true; }
    bool canRecompare() const override;
    bool triggerRecompare() override { recompare(); return true; }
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
    void openPair(const QString& leftPath,
                  const QString& rightPath,
                  bool autoCompare = true);
    void previewSingleSide(bool rightSide, const QString& path);
    void openAtOffsets(const QString& leftPath,
                       const QString& rightPath,
                       quint64 offsetA,
                       quint64 offsetB);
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
    HexViewWidget* leftHexView() const { return leftHexEdit_; }
    HexViewWidget* rightHexView() const { return rightHexEdit_; }
    bool navigateHistoryBack();
    bool navigateHistoryForward();
    int navHistorySize() const { return navHistory_.size(); }
    int navHistoryIndex() const { return navHistoryIndex_; }
    quint64 currentLogicalOffset() const { return currentLogicalOffset_; }
    bool exportBinaryPatchTo(const QString& patchPath, QString* error = nullptr) const;
    bool applyBinaryPatchFile(const QString& patchPath,
                              bool targetRightSide,
                              bool reverse = false,
                              QString* error = nullptr);
    void promptExportBinaryPatch();
    void promptApplyBinaryPatch();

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

protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

signals:
    void inputsChanged();
    void busyChanged();
    void dirtyChanged(bool modified);
    void autoSessionRequested();

private slots:
    void browseLeftFile();
    void browseRightFile();
    void binaryContentEdited();
    void startRecompare();
    void showDifference(int index);

private:
    void buildMenus(const workflowux::AppMenus& menus);
    void wireHexViews();
    void loadHexPreferences();
    void saveHexFontSizePreference(int pointSize);
    void saveBytesPerLinePreference(int bytesPerLine);
    void saveShowAsciiPreference(bool visible);
    void applyHexFont();
    void applyAutoLineBytes();
    int effectiveLineBytes() const;
    int recommendedLineBytes() const;
    void setRunning(bool running);
    bool buildCompareOptions(bincompare::CompareOptions* options, QString* error) const;
    bool parseU64(const QLineEdit* edit,
                  const QString& name,
                  quint64* value,
                  QString* error) const;
    void updateLabels(quint64 totalBytes,
                      quint64 bytesCompared,
                      quint64 differencesFound);
    void updateBinaryInfo();
    void refreshBinary(bool autoCompare);
    void updateDifferenceOverview(quint64 totalBytes);
    void updateHexDiffs();
    void syncBookmarksToViews();
    quint64 mapAtoB(quint64 logicalOffset) const;
    quint64 mapBtoA(quint64 logicalOffset) const;
    void saveHexEdits(HexViewWidget* view, const QString& sideName);
    void invalidateEdit();
    void launchCompareTask(const QString& pathA, const QString& pathB);
    HexViewWidget* activeHexView() const;
    void copyRangeBetweenSides(bool leftToRight);
    void showBytes(const bincompare::DifferenceRange& range);
    void showOffset(quint64 logicalOffset,
                    bool highlightLeft = false,
                    bool highlightRight = false,
                    quint64 highlightOffset = 0,
                    quint64 highlightLength = 0,
                    quint64 currentLength = 1);
    void beginSearch(bool repeat, bool backwards);
    QString formatHexOffset(quint64 value) const;
    static QString formatBytes(quint64 bytes);
    binaryreport::Data currentReportData() const;
    void setupV63BinaryActions(QMenu* fileMenu, QMenu* searchMenu);
    void syncV63BinaryActions(bool running);
    void recordLogicalOffsetForV63(quint64 logicalOffset);
    void updateNavHistoryActions(bool running);

    QMenuBar* menuBar_ = nullptr;
    QFrame* leftPathPane_ = nullptr;
    QFrame* rightPathPane_ = nullptr;
    QLineEdit* leftFileEdit_ = nullptr;
    QLineEdit* rightFileEdit_ = nullptr;
    QLineEdit* leftStartEdit_ = nullptr;
    QLineEdit* rightStartEdit_ = nullptr;
    QLineEdit* compareLengthEdit_ = nullptr;
    QLineEdit* lineBytesEdit_ = nullptr;
    QLineEdit* blockSizeEdit_ = nullptr;
    QLineEdit* maxDiffEdit_ = nullptr;
    QCheckBox* showAllDiffCheck_ = nullptr;
    QCheckBox* stopAtMaxCheck_ = nullptr;
    QCheckBox* showAsciiCheck_ = nullptr;
    QPushButton* leftFileButton_ = nullptr;
    QPushButton* rightFileButton_ = nullptr;
    QPushButton* startButton_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    QToolButton* parameterToggle_ = nullptr;
    QLabel* parameterSummary_ = nullptr;
    QLabel* legendEqualLabel_ = nullptr;
    QLabel* legendDiffLabel_ = nullptr;
    QLabel* legendCurrentLabel_ = nullptr;
    QLabel* legendBookmarkLabel_ = nullptr;
    QLabel* viewModeLabel_ = nullptr;
    QProgressBar* progressBar_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QLabel* comparedLabel_ = nullptr;
    QLabel* speedLabel_ = nullptr;
    QLabel* diffCountLabel_ = nullptr;
    QLabel* elapsedLabel_ = nullptr;
    QLabel* leftPaneInfoLabel_ = nullptr;
    QLabel* rightPaneInfoLabel_ = nullptr;
    DiffOverviewWidget* diffOverview_ = nullptr;
    HexViewWidget* leftHexEdit_ = nullptr;
    HexViewWidget* rightHexEdit_ = nullptr;
    HexSearchBar* searchBar_ = nullptr;
    HexInspectorBar* inspectorBar_ = nullptr;

    QAction* openLeftAction_ = nullptr;
    QAction* openRightAction_ = nullptr;
    QAction* startAction_ = nullptr;
    QAction* cancelAction_ = nullptr;
    QAction* reloadAction_ = nullptr;
    QAction* nextAction_ = nullptr;
    QAction* previousAction_ = nullptr;
    QAction* allAction_ = nullptr;
    QAction* differencesOnlyAction_ = nullptr;
    QAction* rulesAction_ = nullptr;
    QAction* formatAction_ = nullptr;
    QAction* swapAction_ = nullptr;
    QAction* copyLeftToRightAction_ = nullptr;
    QAction* copyRightToLeftAction_ = nullptr;
    QAction* showAsciiAction_ = nullptr;
    QAction* jumpAction_ = nullptr;
    QAction* viewReportAction_ = nullptr;
    QAction* exportAction_ = nullptr;
    QAction* findAction_ = nullptr;
    QAction* findNextAction_ = nullptr;
    QAction* findPreviousAction_ = nullptr;
    QAction* replaceAction_ = nullptr;
    QAction* replaceAllAction_ = nullptr;
    QAction* toggleBookmarkAction_ = nullptr;
    QAction* previousBookmarkAction_ = nullptr;
    QAction* nextBookmarkAction_ = nullptr;
    QAction* clearBookmarksAction_ = nullptr;
    QAction* saveLeftEditsAction_ = nullptr;
    QAction* saveRightEditsAction_ = nullptr;
    QAction* insertByteAction_ = nullptr;
    QAction* deleteByteAction_ = nullptr;
    QAction* undoEditAction_ = nullptr;
    QAction* redoEditAction_ = nullptr;
    QAction* exportPatchAction_ = nullptr;
    QAction* applyPatchAction_ = nullptr;
    QAction* navBackAction_ = nullptr;
    QAction* navForwardAction_ = nullptr;

    QTimer* recompareTimer_ = nullptr;
    QTemporaryDir* recompareTempDir_ = nullptr;
    comparetask::AsyncTaskHost* compareTaskHost_ = nullptr;
    comparetask::AsyncTaskHost* searchTaskHost_ = nullptr;
    comparetask::AsyncTaskHost* replaceTaskHost_ = nullptr;
    QElapsedTimer timer_;

    QVector<bincompare::DifferenceRange> differences_;
    QVector<quint8> lastOverviewBins_;
    bincompare::CompareOptions lastOptions_;
    QString lastLeftPath_;
    QString lastRightPath_;
    QDateTime lastModifiedA_;
    QDateTime lastModifiedB_;
    binaryreport::Status lastReportStatus_ = binaryreport::Running;
    quint64 lastSizeA_ = 0;
    quint64 lastSizeB_ = 0;
    quint64 lastTotalBytes_ = 0;
    quint64 lastBytesCompared_ = 0;
    quint64 lastElapsedMs_ = 0;
    qint64 lastProgressMs_ = -1;
    bool lastSizeDifferent_ = false;
    bool lastMaxDifferencesReached_ = false;
    QString lastReportError_;

    QByteArray searchPattern_;
    QByteArray searchMask_;
    QString searchPath_;
    QString searchDescription_;
    quint64 searchBaseOffset_ = 0;
    quint64 searchEndOffset_ = 0;
    quint64 lastSearchOffset_ = 0;
    bool searchTargetLeft_ = true;
    bool hasSearchResult_ = false;
    std::shared_ptr<QTemporaryDir> searchSnapDir_;
    QString searchSnapPath_;
    bool searchSnapLeft_ = true;

    QVector<quint64> bookmarks_;
    QVector<quint64> navHistory_;
    int navHistoryIndex_ = -1;
    bool navHistoryReplaying_ = false;
    quint64 currentLogicalOffset_ = 0;
    bool hasCurrentLogicalOffset_ = false;
    bool synchronizingScroll_ = false;
    bool restoreBookmarks_ = false;
    bool recompareAfterReplace_ = false;
    bool binaryResultStale_ = false;
    bool binaryUsesEdits_ = false;
    bool restoringState_ = false;
    bool autoLineBytes_ = true;
    int hexFontSizeOverride_ = 0;
};

#endif // BINARYCOMPAREPAGE_H
