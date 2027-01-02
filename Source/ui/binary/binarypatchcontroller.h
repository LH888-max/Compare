#ifndef BFC_BINARYPATCHCONTROLLER_H
#define BFC_BINARYPATCHCONTROLLER_H

#include "binarycomparerunner.h"
#include "binaryreport.h"

#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

class QAction;
class QPoint;
class QPointF;

class DiffOverviewWidget;
class HexInspectorBar;
class HexSearchBar;
class HexViewWidget;
class QWidget;

class BinaryPatchAndExportController {
public:
    static bool prepareSearchLaunch(HexSearchBar* searchBar,
                                    HexViewWidget* leftHex,
                                    HexViewWidget* rightHex,
                                    BinaryCompareRunner* runner,
                                    bool repeat,
                                    bool backwards,
                                    BinaryCompareRunner::SearchLaunchParams* paramsOut,
                                    QString* statusOut,
                                    bool* reachedBoundaryOut,
                                    std::optional<bool> forcedTargetLeft = std::nullopt);

    static bool replaceCurrentMatch(HexSearchBar* searchBar,
                                    HexViewWidget* leftHex,
                                    HexViewWidget* rightHex,
                                    BinaryCompareRunner* runner);

    static bool parseReplaceAllBytes(HexSearchBar* searchBar, QByteArray* replacementOut);

    static bool copyRangeBetweenSides(QWidget* parent,
                                      HexViewWidget* leftHex,
                                      HexViewWidget* rightHex,
                                      const BinaryCompareRunner* runner,
                                      int selectedDiff,
                                      bool diffsOnlyChecked,
                                      const std::function<void()>& clearDiffsOnly,
                                      bool leftToRight,
                                      QString* statusOut);

    static bool promptJumpToOffset(QWidget* parent,
                                   const BinaryCompareRunner* runner,
                                   HexViewWidget* leftHex,
                                   HexViewWidget* rightHex,
                                   int selectedDiff,
                                   quint64* offsetOut);

    static std::optional<bool> resolveTargetDropSide(QWidget* page,
                                                     QWidget* target,
                                                     const QPointF& position,
                                                     std::optional<bool> forcedSide,
                                                     const std::function<std::optional<bool>(const QPoint&)>& sideFromGlobal);

    static bool handleDropFiles(QWidget* parent,
                                const QStringList& paths,
                                std::optional<bool> side,
                                const QString& leftPath,
                                const QString& rightPath,
                                HexViewWidget* leftHex,
                                HexViewWidget* rightHex,
                                QString* newLeftOut,
                                QString* newRightOut,
                                QString* statusOut);

    static bool validateManualCompare(QWidget* parent,
                                      bool hasUnsavedEdits,
                                      const QString& pathA,
                                      const QString& pathB);

    static bool prepareDynamicRecompare(const QString& pathA,
                                        const QString& pathB,
                                        const BinaryCompareRunner* runner,
                                        HexViewWidget* leftHex,
                                        HexViewWidget* rightHex,
                                        quint64 maxBytes,
                                        const bincompare::CompareOptions& options,
                                        BinaryCompareRunner::CompareLaunchParams* paramsOut,
                                        QString* statusOut);

    static QString formatCompareFinishedMessage(bool equal,
                                                bool sizeDifferent,
                                                bool maxDiffReached,
                                                int diffCount,
                                                bool stopAfterMax,
                                                bool isDynamic,
                                                bool usesEdits);

    static int promptUnsavedDecision(QWidget* parent);

    static bool confirmDiscardEditsForReplace(QWidget* parent, const QString& sideName);

    static void wireSearchAndOverview(QWidget* page,
                                      HexSearchBar* searchBar,
                                      DiffOverviewWidget* diffOverview,
                                      HexViewWidget* leftHex,
                                      HexViewWidget* rightHex,
                                      BinaryCompareRunner* runner,
                                      bool* synchronizingScroll,
                                      const std::function<void(int)>& onShowDiff,
                                      const std::function<void(bool)>& onBeginSearch,
                                      const std::function<void()>& onReplaceCurrent,
                                      const std::function<void()>& onReplaceAll,
                                      const std::function<HexViewWidget*()>& getActiveHex);

    static void formatSearchOutcome(HexSearchBar* searchBar,
                                    bool ok, bool canceled, bool found,
                                    quint64 offset, quint64 scanned,
                                    const QString& error, bool repeat, bool backwards,
                                    const BinaryCompareRunner* runner,
                                    QString* statusOut);

    static void formatReplaceOutcome(bool ok, bool canceled,
                                     quint64 replacements, quint64 processed,
                                     const QString& error, const QString& sideName,
                                     bool* shouldRecompareOut,
                                     QString* statusOut);

    static void applyBinaryRefresh(HexViewWidget* leftHex,
                                   HexViewWidget* rightHex,
                                   HexInspectorBar* inspectorBar,
                                   DiffOverviewWidget* diffOverview,
                                   const QString& pathA,
                                   const QString& pathB,
                                   quint64 startA,
                                   quint64 startB,
                                   quint64 compareLength,
                                   int lineBytes,
                                   bool autoCompare,
                                   QString* statusOut,
                                   bool* shouldStartCompareOut);

    static void wireHexViewSync(QWidget* page,
                                HexViewWidget* leftHex,
                                HexViewWidget* rightHex,
                                HexInspectorBar* inspectorBar,
                                DiffOverviewWidget* diffOverview,
                                BinaryCompareRunner* runner,
                                bool* synchronizingScroll,
                                const std::function<void(int)>& onFontZoom,
                                const std::function<void()>& onEdited,
                                const std::function<void()>& onCopyLtoR,
                                const std::function<void()>& onCopyRtoL,
                                const std::function<void()>& onEditStateChanged,
                                const std::function<void()>& onBookmarkEnabledSync);

    static void updateDiffOverviewAndHexRanges(DiffOverviewWidget* diffOverview,
                                               HexViewWidget* leftHex,
                                               HexViewWidget* rightHex,
                                               QAction* diffsOnlyAction,
                                               const BinaryCompareRunner* runner);

    static QString applyShowBytes(DiffOverviewWidget* diffOverview,
                                  HexViewWidget* leftHex,
                                  HexViewWidget* rightHex,
                                  BinaryCompareRunner* runner,
                                  bool* synchronizingScroll,
                                  int lineBytes,
                                  const bincompare::DifferenceRange& range);

    static void applyShowOffset(DiffOverviewWidget* diffOverview,
                                HexViewWidget* leftHex,
                                HexViewWidget* rightHex,
                                BinaryCompareRunner* runner,
                                bool* synchronizingScroll,
                                int lineBytes,
                                quint64 logicalOffset,
                                bool highlightLeft,
                                bool highlightRight,
                                quint64 highlightOffset,
                                quint64 highlightLength,
                                quint64 currentLength);

    static void syncBookmarksToViews(DiffOverviewWidget* diffOverview,
                                     HexViewWidget* leftHex,
                                     HexViewWidget* rightHex,
                                     const BinaryCompareRunner* runner);

    static bool toggleBookmarkAtActiveSelection(HexViewWidget* activeHex,
                                                HexViewWidget* leftHex,
                                                HexViewWidget* rightHex,
                                                BinaryCompareRunner* runner,
                                                QString* statusOut);

    static bool jumpToBookmark(bool next,
                               DiffOverviewWidget* diffOverview,
                               HexViewWidget* leftHex,
                               HexViewWidget* rightHex,
                               BinaryCompareRunner* runner,
                               const std::function<void(quint64)>& showOffsetFn,
                               QString* statusOut);

    static bool exportBinaryPatchTo(const QString& leftPath,
                                    const QString& rightPath,
                                    const QString& patchPath,
                                    QString* error = nullptr);

    static bool applyBinaryPatchFile(const QString& targetPath,
                                     const QString& patchPath,
                                     bool reverse,
                                     int* appliedChunksOut = nullptr,
                                     QString* error = nullptr);

    static bool confirmApplyBinaryPatch(QWidget* parent,
                                        const QString& leftPath,
                                        const QString& rightPath,
                                        QString* patchPathOut,
                                        bool* targetRightOut);

    static void showReportDialog(QWidget* parent,
                                 const binaryreport::Data& data,
                                 const std::function<void(int)>& onDiffActivated);

    static bool promptExportReport(QWidget* parent,
                                   const binaryreport::Data& data,
                                   QString* savedPathOut = nullptr);

    static void printPreview(QWidget* parent, const binaryreport::Data& data);
    static bool promptExportPdf(QWidget* parent,
                                const binaryreport::Data& data,
                                QString* savedPathOut = nullptr);
    static bool exportPdfReport(const binaryreport::Data& data,
                                const QString& path,
                                QString* error = nullptr);
};

#endif // BFC_BINARYPATCHCONTROLLER_H
