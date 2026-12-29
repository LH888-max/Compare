#ifndef BFC_TEXTCOMPAREWIDGETS_H
#define BFC_TEXTCOMPAREWIDGETS_H

#include "textcomparer.h"

#include <QAbstractTableModel>
#include <QIcon>
#include <QList>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QWidget>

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
class ResponsiveCommandBar;
class SessionRulesDialog;
class TextPreviewEdit;
struct TextVisualWidgets;

class TextTitle : public QWidget {
public:
    explicit TextTitle(QWidget* parent);

    void setTitle(const QString& title);
    void setIcon(const QIcon& icon);
    void updateMaximizeButton();

protected:
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QLabel* iconLabel_;
    QLabel* titleLabel_;
    QToolButton* minimizeButton_;
    QToolButton* maximizeButton_;
    QToolButton* closeButton_;
    QPoint dragOffset_;
    bool dragging_;
};

class TextDiffGutter : public QWidget {
public:
    struct Section {
        int firstA;
        int lastA;
        int firstB;
        int lastB;
        int firstRow;
        int lastRow;
        bool minor;
        bool moved;
    };

    TextDiffGutter(TextPreviewEdit* left, TextPreviewEdit* right, QWidget* parent);

    void setSelectHandler(const std::function<void(int)>& handler);
    void setResetSplitHandler(const std::function<void()>& handler);
    void setHoveredSection(int index);
    void setRows(const QVector<textcompare::TextDifference>& differences,
                 const QVector<int>& blocksA,
                 const QVector<int>& blocksB);
    void setCurrentRow(int row);
    void refreshLayout();
    int visibleSectionCount() const;
    int sectionIndexAtPoint(const QPointF& pos) const;

protected:
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    struct ViewportCtx {
        int visFirstA = 0;
        int visLastA = -1;
        int visFirstB = 0;
        int visLastB = -1;
        int vpHA = 1;
        int vpHB = 1;
        int offA = 0;
        int offB = 0;
    };

    bool buildViewportCtx(ViewportCtx* ctx) const;
    bool sectionSpan(int index, const ViewportCtx& ctx,
                     int* topA, int* bottomA, int* topB, int* bottomB) const;
    int sectionAtPoint(const QPointF& pos) const;

    TextPreviewEdit* left_;
    TextPreviewEdit* right_;
    QVector<int> blocksA_;
    QVector<int> blocksB_;
    QVector<Section> sections_;
    std::function<void(int)> selectHandler_;
    std::function<void()> resetSplitHandler_;
    int currentRow_;
    int hoveredSection_;
};

class TextResultModel : public QAbstractTableModel {
public:
    TextResultModel(QVector<textcompare::TextDifference>* differences, QObject* parent);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    void setRows(const QVector<textcompare::TextDifference>& rows);

private:
    QVector<textcompare::TextDifference>* differences_;
};

namespace textcomparewidgets {

struct OptionControls {
    QCheckBox* ignoreWhitespace = nullptr;
    QCheckBox* ignoreLeadWs = nullptr;
    QCheckBox* ignoreInnerWs = nullptr;
    QCheckBox* ignoreTrailWs = nullptr;
    QCheckBox* ignoreCase = nullptr;
    QCheckBox* compareEol = nullptr;
    QCheckBox* ignoreComments = nullptr;
    QCheckBox* ignoreStrings = nullptr;
    QCheckBox* ignoreNumbers = nullptr;
    QCheckBox* ignoreIdentifiers = nullptr;
    QCheckBox* ignorePreprocessor = nullptr;
    QCheckBox* orphansImportant = nullptr;
    QCheckBox* detectMoved = nullptr;
    QCheckBox* closeness = nullptr;
    QCheckBox* neverAlign = nullptr;
    QLineEdit* ignoreRegex = nullptr;
    QLineEdit* replacementRules = nullptr;
    QComboBox* structuredFormat = nullptr;
    QComboBox* alignMode = nullptr;
};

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
void configureToolbarButtons(const ToolbarButtons& btns, bool embeddedMode);
void configureOverviewWidget(DiffOverviewWidget* overview, bool embeddedMode);
void configureResultTable(QTableView* table);
void configureTextEditors(TextPreviewEdit* left, TextPreviewEdit* right, const QFont& fixedFont);
QWidget* buildPathBar(QWidget* owner, QComboBox* leftEdit, QComboBox* rightEdit,
                      QPushButton* leftBtn, QPushButton* rightBtn,
                      QToolButton* leftSave, QToolButton* rightSave,
                      QLabel** leftBadgeOut, QLabel** rightBadgeOut, bool embeddedMode);
struct MetaBarChips {
    QToolButton* leftLang = nullptr;
    QToolButton* leftEnc = nullptr;
    QToolButton* leftEol = nullptr;
    QToolButton* rightLang = nullptr;
    QToolButton* rightEnc = nullptr;
    QToolButton* rightEol = nullptr;
};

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
                        QLabel* leftDetail, QLabel* rightDetail, TextVisualWidgets* vw);
QAction* addButtonAction(QMenu* menu, const QString& title, QAbstractButton* btn);
void installShellActionTags(const ToolbarButtons& btns, QAction* recompareAct, QAction* swapAct,
                            QAction* prevAct, QAction* nextAct, QAction* const filterActs[4]);
void configureStatusLabels(QProgressBar* progressBar, QLabel* statusIcon, QLabel* status,
                           QLabel* compState, QLabel* editMode, QLabel* encoding,
                           QLabel* loadTime, QLabel* diffPos, QLabel* diffDetail,
                           QLabel* leftMeta, QLabel* rightMeta,
                           QLabel* leftLineDetail, QLabel* rightLineDetail,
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
                               const std::function<void()>& onCompareSelection = {});

} // namespace textcomparewidgets

#endif // BFC_TEXTCOMPAREWIDGETS_H
