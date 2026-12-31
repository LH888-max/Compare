#ifndef TEXTCOMPAREMENUBAR_H
#define TEXTCOMPAREMENUBAR_H

#include "shellstatus.h"

#include <QMenuBar>
#include <QVector>
#include <functional>

class QAbstractButton;
class QAction;
class QMenu;
class QToolButton;
class TextPreviewEdit;

struct TextCompareMenuActions {
    QAction* recompare = nullptr;
    QAction* cancel = nullptr;
    QAction* swap = nullptr;
    QAction* prevSection = nullptr;
    QAction* nextSection = nullptr;
    QAction* filter[4] = {};
    QAction* copyToRight = nullptr;
    QAction* copyToLeft = nullptr;
    QAction* prevDiff = nullptr;
    QAction* nextDiff = nullptr;
    QAction* hexDetails = nullptr;
    QAction* alignDetails = nullptr;
    QAction* clearBookmarks = nullptr;
    QAction* alignWith = nullptr;
    QAction* isolateLines = nullptr;
    QAction* undoManualAlign = nullptr;
    QAction* redoManualAlign = nullptr;
    QAction* clearManualAligns = nullptr;
    QAction* pasteLeft = nullptr;
    QAction* pasteRight = nullptr;
    QAction* compareClip = nullptr;
    QAction* compareSelection = nullptr;
    QAction* prevInlineDiff = nullptr;
    QAction* nextInlineDiff = nullptr;
    QAction* structuredTreeToggle = nullptr;
    QAction* exportNormalized = nullptr;
    QAction* undoEdit = nullptr;
    QAction* redoEdit = nullptr;
    QAction* copySelectionToRight = nullptr;
    QAction* copySelectionToLeft = nullptr;
    QAction* printPreview = nullptr;
    QAction* exportPdf = nullptr;
    QAction* exportPatch = nullptr;
    QAction* applyPatch = nullptr;
    QAction* rulePresets = nullptr;
    QAction* toggleLineBookmark = nullptr;
    QAction* nextBookmark = nullptr;
    QAction* prevBookmark = nullptr;
    QAction* showLineEndings = nullptr;
    QAction* wordWrap = nullptr;
    QAction* fileInfo = nullptr;
    QAction* visibleWhitespace = nullptr;
    QAction* lineNumbers = nullptr;
    QAction* syntaxHighlighting = nullptr;
    QAction* ruler = nullptr;
    QAction* thumbnail = nullptr;
    QAction* minimap = nullptr;
    QAction* details = nullptr;
    QAction* toolbar = nullptr;
    QAction* saveLeftFormat = nullptr;
    QAction* saveRightFormat = nullptr;
    QAction* mergeOutput = nullptr;
    QAction* findReplace = nullptr;
    QAction* externalConverter = nullptr;
    QVector<QAction*> toggleBookmarks;
    QVector<QAction*> goToBookmarks;
};

struct TextCompareMenuButtons {
    QToolButton* sessions = nullptr;
    QAbstractButton* leftBrowse = nullptr;
    QAbstractButton* rightBrowse = nullptr;
    QAbstractButton* leftSave = nullptr;
    QAbstractButton* rightSave = nullptr;
    QAbstractButton* exportBtn = nullptr;
    QAbstractButton* editBtn = nullptr;
    QAbstractButton* diffListBtn = nullptr;
    QAbstractButton* advancedBtn = nullptr;
    QAbstractButton* prevDiffBtn = nullptr;
    QAbstractButton* nextDiffBtn = nullptr;
    QToolButton* filterBtns[4] = {};
};

class TextCompareMenuBar : public QMenuBar {
    Q_OBJECT

public:
    TextCompareMenuBar(QWidget* parent,
                       bool embeddedMode,
                       const workflowux::AppMenus& appMenus,
                       const TextCompareMenuButtons& buttons);

    const TextCompareMenuActions& actions() const { return a_; }
    QMenu* fileMenu() const { return fileMenu_; }
    QMenu* editMenu() const { return editMenu_; }
    void bindViewToggles(QWidget* owner,
                         TextPreviewEdit* leftPreview,
                         TextPreviewEdit* rightPreview,
                         QWidget* overview,
                         QWidget* detailArea,
                         const std::function<void(bool)>& onSyntaxToggle,
                         const std::function<void(bool)>& onWrapToggle,
                         const std::function<void(bool)>& onRulerToggle);
    static void installFindShortcuts(QWidget* owner,
                                     const std::function<void(bool)>& onShowFind,
                                     const std::function<void(bool)>& onStepFind,
                                     const std::function<void()>& onGoToLine);
    struct MenuActionCallbacks {
        std::function<void(bool)> saveFormat;
        std::function<void()> exportNormalized;
        std::function<void()> mergeOutput;
        std::function<void()> printPreview;
        std::function<void()> exportPdf;
        std::function<void()> exportPatch;
        std::function<void()> applyPatch;
        std::function<void()> undoEdit;
        std::function<void()> redoEdit;
        std::function<void(bool*, bool*, bool*)> queryEditMenu;
        std::function<void(bool)> copySelection;
        std::function<void()> findReplace;
        std::function<void(bool)> pasteClipboard;
        std::function<void()> compareClipboard;
        std::function<void()> compareSelection;
        std::function<bool()> canCompareSelection;
        std::function<void()> rulePresets;
        std::function<void(int)> stepInlineDiff;
        std::function<void(int)> toggleBookmark;
        std::function<void()> toggleQuickBookmark;
        std::function<void(int)> goToBookmark;
        std::function<void()> clearBookmarks;
        std::function<void(int)> stepBookmark;
        std::function<void(int)> applyFilter;
        std::function<void(bool)> toggleTree;
        std::function<void()> externalConverter;
    };
    void bindMenuActions(QWidget* owner, const MenuActionCallbacks& cb);
    void bindButtonSync(QAbstractButton* swapBtn,
                        QAbstractButton* startBtn,
                        QAbstractButton* cancelBtn,
                        QAbstractButton* prevBtn,
                        QAbstractButton* nextBtn);

private:
    TextCompareMenuActions a_;
    QMenu* fileMenu_ = nullptr;
    QMenu* editMenu_ = nullptr;
};

#endif // TEXTCOMPAREMENUBAR_H
