#ifndef BFC_TEXTCOMPAREWIDGETS_H
#define BFC_TEXTCOMPAREWIDGETS_H

#include "textcomparepage_ui.h"
#include "textcompareviews.h"

#include <QList>
#include <QString>
#include <QVector>

#include <functional>

class DiffOverviewWidget;
class EmptyStateOverlay;
class QAbstractButton;
class QAction;
class QCheckBox;
class QComboBox;
class QFont;
class QFrame;
class QLabel;
class QLineEdit;
class QMenu;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTableView;
class QToolButton;
class QWidget;
class ResponsiveCommandBar;
class SessionRulesDialog;
class TextPreviewEdit;
struct TextVisualWidgets;

namespace textcomparewidgets {

struct ToolbarButtons {
    QToolButton* home = nullptr;
    QToolButton* sessions = nullptr;
    QToolButton* allFilter = nullptr;
    QToolButton* diffFilter = nullptr;
    QToolButton* sameFilter = nullptr;
    QToolButton* contextFilter = nullptr;
    QToolButton* minorFilter = nullptr;
    QToolButton* advanced = nullptr;
    QToolButton* structuredTree = nullptr;
    QToolButton* minimap = nullptr;
    QToolButton* bookmarks = nullptr;
    QToolButton* copy = nullptr;
    QToolButton* prevDiff = nullptr;
    QToolButton* nextDiff = nullptr;
    QToolButton* swap = nullptr;
    QToolButton* start = nullptr;
    QPushButton* cancel = nullptr;
    QPushButton* exportBtn = nullptr;
    QPushButton* edit = nullptr;
    QPushButton* diffList = nullptr;
};

void installStandalonePalette(QWidget* widget);
void configurePathCombos(QComboBox* leftEdit, QComboBox* rightEdit,
                         QPushButton* leftBtn, QPushButton* rightBtn,
                         const QString& leftPath, const QString& rightPath);
void configureOptionControls(const OptionControls& opts);
void applyOptionsToControls(const OptionControls& opts,
                            QToolButton* minorBtn,
                            const textcompare::TextCompareOptions& options);
void configureToolbarButtons(const ToolbarButtons& btns, bool embeddedMode);
void configureOverviewWidget(DiffOverviewWidget* overview, bool embeddedMode);
void configureResultTable(QTableView* table);
void configureTextEditors(TextPreviewEdit* left, TextPreviewEdit* right, const QFont& fixedFont);
QWidget* buildPathBar(QWidget* owner, QComboBox* leftEdit, QComboBox* rightEdit,
                      QPushButton* leftBtn, QPushButton* rightBtn,
                      QToolButton* leftSave, QToolButton* rightSave,
                      QLabel** leftBadgeOut, QLabel** rightBadgeOut, bool embeddedMode,
                      QToolButton* leftLock = nullptr, QToolButton* rightLock = nullptr);
QWidget* buildAdvancedPanel(QWidget* owner, QWidget* advancedWidget, const OptionControls& opts,
                            QPushButton** exportNormalizedOut, QPushButton** rulePresetsOut,
                            SessionRulesDialog** rulesDialogOut = nullptr);
QWidget* buildRulerWidget(QWidget* owner, const QString& name, const QString& posName,
                          const QString& fmtName, const QFont& fixedFont,
                          QLabel** posOut, QLabel** fmtOut);
QFrame* buildPaneFrame(QWidget* owner, const QString& frameName, TextPreviewEdit* prev,
                       QWidget* ruler, QLabel* posLabel, QLabel* fmtLabel, bool rightSide,
                       QWidget* minimap = nullptr);
QFrame* buildDetailArea(QWidget* owner, QLabel* diffPos, QLabel* diffDetail,
                        TextVisualWidgets* vw);
QAction* addButtonAction(QMenu* menu, const QString& title, QAbstractButton* btn);
void installShellActionTags(const ToolbarButtons& btns, QAction* recompareAct, QAction* swapAct,
                            QAction* prevAct, QAction* nextAct, QAction* const filterActs[4]);
void configureStatusLabels(QProgressBar* progressBar, QLabel* statusIcon, QLabel* status,
                           QLabel* compState, QLabel* editMode, QLabel* encoding,
                           QLabel* loadTime, QLabel* diffPos, QLabel* diffDetail,
                           QLabel* leftMeta, QLabel* rightMeta,
                           const QString& leftPath, const QString& rightPath);
void configureCoreActions(QWidget* owner, QAction* copyToR, QAction* copyToL,
                          QAction* prevDiff, QAction* nextDiff,
                          QAction* hexDetails, QAction* alignDetails,
                          QAction* clearBookmarks, QAction* alignWith,
                          QAction* isolateLines, QAction* undoAlign,
                          QAction* redoAlign, QAction* clearAligns);
ResponsiveCommandBar* buildCommandBar(QWidget* owner, const ToolbarButtons& btns,
                                      QToolButton** fileInfoBtnOut, bool embeddedMode);
void applyRunningWidgetStates(bool running, const OptionControls& opts, const ToolbarButtons& btns,
                              QComboBox* leftEdit, QComboBox* rightEdit,
                              QPushButton* leftBtn, QPushButton* rightBtn,
                              bool canPrintNow, bool comparisonAvailable,
                              bool hasDiffs, bool allowNav, bool previewLoaded,
                              QAction* swapAct, QAction* recompareAct, QAction* cancelAct,
                              QAction* const filterActs[4],
                              QAction* prevSec, QAction* nextSec,
                              QAction* prevDiff, QAction* nextDiff,
                              QAction* printAct, QAction* pdfAct,
                              QAction* pasteL, QAction* pasteR, QAction* clipAct,
                              QAction* expPatch, QAction* appPatch, QAction* rulePresetsAct,
                              QPushButton* rulePresetsBtn, QToolButton* encodingBtn,
                              DiffOverviewWidget* overview, QProgressBar* progress);
QWidget* buildMetadataPanel(QWidget* parent, QLabel* leftMeta, QLabel* rightMeta,
                            const QString& leftPath, const QString& rightPath,
                            MetaBarChips* chipsOut = nullptr,
                            const std::function<void(bool, int)>& onSelectLanguage = {},
                            const std::function<void(int, const QString&)>& onSelectEncoding = {},
                            const std::function<void(bool)>& onToggleEolCompare = {});
void refreshMetaBarChips(const MetaBarChips& chips,
                         const QString& leftPath, const QString& rightPath,
                         const QString& leftLangLabel, const QString& rightLangLabel,
                         const QString& leftEncOverride, const QString& rightEncOverride);
void populateEditorContextMenu(QWidget* owner, QMenu* menu, bool isRight, int blk,
                               bool canCopySection, const QVector<int>& diffBlocks,
                               const QVector<textcompare::TextDifference>& differences,
                               QAction* alignWithAct, QAction* isolateLinesAct,
                               const std::function<void(int)>& onCopySection,
                               const std::function<void(quint64, bool)>& onJumpMovedPair,
                               const std::function<void(bool)>& onShowFind,
                               const std::function<void()>& onGoToLine,
                               const QString& selectedText = QString(),
                               const std::function<void()>& onMarkUnimportant = {},
                               const std::function<void()>& onCompareSelection = {},
                               QAction* toggleBookmarkAct = nullptr,
                               QAction* nextBookmarkAct = nullptr,
                               QAction* prevBookmarkAct = nullptr);

} // namespace textcomparewidgets

#endif // BFC_TEXTCOMPAREWIDGETS_H
