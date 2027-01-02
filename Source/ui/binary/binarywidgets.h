#ifndef BFC_BINARYWIDGETS_H
#define BFC_BINARYWIDGETS_H

#include "binaryreport.h"
#include "filecomparer.h"
#include "shellstatus.h"

#include <QJsonObject>
#include <QString>
#include <functional>

class BinaryCompareRunner;
class DiffOverviewWidget;
class EmptyStateOverlay;
class HexInspectorBar;
class HexSearchBar;
class HexViewWidget;
class QAction;
class QCheckBox;
class QFrame;
class QLabel;
class QLineEdit;
class QMenuBar;
class QProgressBar;
class QPushButton;
class QToolButton;
class QWidget;
class SessionRulesDialog;

namespace binarywidgets {

struct Controls {
    QMenuBar* menuBar = nullptr;
    QFrame* leftPathPane = nullptr;
    QFrame* rightPathPane = nullptr;
    QLineEdit* leftFileEdit = nullptr;
    QLineEdit* rightFileEdit = nullptr;
    QLineEdit* leftStartEdit = nullptr;
    QLineEdit* rightStartEdit = nullptr;
    QLineEdit* compareLengthEdit = nullptr;
    QLineEdit* lineBytesEdit = nullptr;
    QCheckBox* showAsciiCheck = nullptr;
    QPushButton* leftFileButton = nullptr;
    QPushButton* rightFileButton = nullptr;
    QToolButton* leftReadOnlyButton = nullptr;
    QToolButton* rightReadOnlyButton = nullptr;
    QPushButton* startButton = nullptr;
    QToolButton* reloadButton = nullptr;
    QPushButton* cancelButton = nullptr;
    QToolButton* parameterToggle = nullptr;
    QLabel* parameterSummary = nullptr;
    QLabel* legendEqualLabel = nullptr;
    QLabel* legendDiffLabel = nullptr;
    QLabel* legendCurrentLabel = nullptr;
    QLabel* legendBookmarkLabel = nullptr;
    QLabel* viewModeLabel = nullptr;
    QProgressBar* progressBar = nullptr;
    QLabel* statusLabel = nullptr;
    QLabel* comparedLabel = nullptr;
    QLabel* speedLabel = nullptr;
    QLabel* diffCountLabel = nullptr;
    QLabel* elapsedLabel = nullptr;
    QLabel* leftPaneInfoLabel = nullptr;
    QLabel* rightPaneInfoLabel = nullptr;
    DiffOverviewWidget* diffOverview = nullptr;
    HexViewWidget* leftHexEdit = nullptr;
    HexViewWidget* rightHexEdit = nullptr;
    HexSearchBar* searchBar = nullptr;
    HexInspectorBar* inspectorBar = nullptr;
    SessionRulesDialog* rulesDialog = nullptr;
    EmptyStateOverlay* emptyOverlay = nullptr;

    QAction* openLeftAction = nullptr;
    QAction* openRightAction = nullptr;
    QAction* startAction = nullptr;
    QAction* cancelAction = nullptr;
    QAction* reloadAction = nullptr;
    QAction* nextAction = nullptr;
    QAction* previousAction = nullptr;
    QAction* allAction = nullptr;
    QAction* differencesOnlyAction = nullptr;
    QAction* rulesAction = nullptr;
    QAction* formatAction = nullptr;
    QAction* swapAction = nullptr;
    QAction* copyLeftToRightAction = nullptr;
    QAction* copyRightToLeftAction = nullptr;
    QAction* showAsciiAction = nullptr;
    QAction* inspectorPanelAction = nullptr;
    QAction* jumpAction = nullptr;
    QAction* viewReportAction = nullptr;
    QAction* exportAction = nullptr;
    QAction* findAction = nullptr;
    QAction* findNextAction = nullptr;
    QAction* findPreviousAction = nullptr;
    QAction* replaceAction = nullptr;
    QAction* replaceAllAction = nullptr;
    QAction* toggleBookmarkAction = nullptr;
    QAction* previousBookmarkAction = nullptr;
    QAction* nextBookmarkAction = nullptr;
    QAction* clearBookmarksAction = nullptr;
    QAction* saveLeftEditsAction = nullptr;
    QAction* saveRightEditsAction = nullptr;
    QAction* insertByteAction = nullptr;
    QAction* deleteByteAction = nullptr;
    QAction* undoEditAction = nullptr;
    QAction* redoEditAction = nullptr;
    QAction* exportPatchAction = nullptr;
    QAction* applyPatchAction = nullptr;
    QAction* navBackAction = nullptr;
    QAction* navForwardAction = nullptr;
};

struct ActionCallbacks {
    std::function<void()> browseLeft;
    std::function<void()> browseRight;
    std::function<void()> startCompare;
    std::function<void()> cancelTask;
    std::function<void()> swapSides;
    std::function<void()> copyLeftToRight;
    std::function<void()> copyRightToLeft;
    std::function<void()> jumpToOffset;
    std::function<void()> showReport;
    std::function<void()> exportReport;
    std::function<void(bool)> openFindBar;
    std::function<void()> findNext;
    std::function<void()> findPrevious;
    std::function<void()> replaceCurrent;
    std::function<void()> replaceAll;
    std::function<void()> toggleBookmark;
    std::function<void()> prevBookmark;
    std::function<void()> nextBookmark;
    std::function<void()> clearBookmarks;
    std::function<void()> saveLeftEdits;
    std::function<void()> saveRightEdits;
    std::function<void()> insertByte;
    std::function<void()> deleteByte;
    std::function<void()> undoEdit;
    std::function<void()> redoEdit;
    std::function<void()> exportPatch;
    std::function<void()> applyPatch;
    std::function<void()> navBack;
    std::function<void()> navForward;
    std::function<void(int)> showDifference;
};

void buildControls(QWidget* page, Controls* c);
void buildMenus(QWidget* page,
                const workflowux::AppMenus& menus,
                Controls* c,
                const ActionCallbacks& cb);
void buildLayout(QWidget* page, Controls* c);
void updateParameterSummary(const Controls& c, bool autoLineBytes, int effectiveLineBytes);
void updateBinaryInfo(const Controls& c, int effectiveLineBytes);
void applyThemeAndFont(Controls* c, int hexFontSizeOverride);
int recommendedLineBytes(HexViewWidget* leftHex, bool showAscii);
bool parseU64(const QLineEdit* edit, const QString& name, quint64* value, QString* error);
quint64 parseOffsetOrZero(const QString& raw);
bool buildCompareOptions(const Controls& c, bincompare::CompareOptions* options, QString* error);
void updateProgressLabels(const Controls& c,
                          binaryreport::Status status,
                          const bincompare::CompareOptions& lastOptions,
                          quint64 lastSizeA,
                          quint64 lastSizeB,
                          bool lastMaxDiffReached,
                          qint64 elapsedMs,
                          quint64 totalBytes,
                          quint64 bytesCompared,
                          quint64 differencesFound);
void applyRunningState(Controls* c,
                       const BinaryCompareRunner* runner,
                       bool running,
                       bool hasUnsavedEdits);
QJsonObject buildSessionState(const Controls& c, const BinaryCompareRunner* runner);
void restoreSessionState(Controls* c,
                         BinaryCompareRunner* runner,
                         const QJsonObject& state,
                         bool* autoLineBytes);

} // namespace binarywidgets

#endif // BFC_BINARYWIDGETS_H
