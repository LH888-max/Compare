#ifndef BFC_TEXTPAGEMENUCONTROLLER_H
#define BFC_TEXTPAGEMENUCONTROLLER_H

#include "textcomparer.h"
#include "textcomparemenubar.h"
#include "textcomparepage_ui.h"

#include <QString>
#include <QVector>
#include <functional>

class QAction;
class QComboBox;
class QFrame;
class QLabel;
class QMenu;
class QPushButton;
class QToolButton;
class QWidget;
class DiffOverviewWidget;
class SessionRulesDialog;
class TextAlignController;
class TextEditController;
class TextFindBar;
class TextPreviewEdit;
class TextVirtualCoordinator;
class TextVisualHighlighter;

class TextPageMenuController {
public:
    struct ManualAlignBannerUi {
        QFrame* banner = nullptr;
        QLabel* label = nullptr;
        QPushButton* clearBtn = nullptr;
        QPushButton* cancelBtn = nullptr;
    };

    struct MenuWiringContext {
        QWidget* owner = nullptr;
        TextEditController* edit = nullptr;
        TextAlignController* alignController = nullptr;
        TextVirtualCoordinator* virtualView = nullptr;
        TextPreviewEdit* rightPreview = nullptr;
        QLabel* statusLabel = nullptr;
        const bool* previewDocumentsLoaded = nullptr;
        std::function<bool()> isRunning;
        std::function<bool()> canRecompare;
        std::function<bool()> hasUnsavedChanges;
        std::function<QString(bool)> inputPath;
        std::function<bool(bool)> isSideReadOnly;
        std::function<void(bool)> saveFormat;
        std::function<void()> exportNormalized;
        std::function<void(const QString&, const QString&)> openTextMerge;
        std::function<void()> printPreview;
        std::function<void()> exportPdf;
        std::function<void()> recompare;
        std::function<void(bool)> copySelection;
        std::function<void(bool)> pasteClipboard;
        std::function<void()> compareClipboard;
        std::function<void()> compareSelection;
        std::function<bool()> canCompareSelection;
        std::function<void()> openRulePresets;
        std::function<void(int)> stepInlineDiff;
        std::function<void(int)> toggleBookmark;
        std::function<void()> toggleQuickBookmark;
        std::function<void(int)> goToBookmark;
        std::function<void()> clearBookmarks;
        std::function<void(int)> stepBookmark;
        std::function<void(int)> applyFilter;
        std::function<void(bool)> toggleTree;
    };

    static ManualAlignBannerUi buildManualAlignBanner(
        QWidget* parent, QAction* clearAct, const std::function<void()>& onCancel);

    static void syncManualAlignUi(
        QWidget* owner, bool available, TextEditController* edit,
        TextPreviewEdit* leftPreview, TextPreviewEdit* rightPreview,
        const TextCompareMenuActions& acts, const ManualAlignBannerUi& ui);

    static bool openRulePresetsDialog(
        QWidget* owner, const QString& leftPath, const QString& rightPath,
        const textcomparewidgets::OptionControls& opts);

    static bool addUnimportantLiteralRule(
        QWidget* owner, bool isRunning, const textcomparewidgets::OptionControls& opts,
        QLabel* statusLabel, const QString& literal);

    static void populateEditorContextMenu(
        QWidget* owner, TextPreviewEdit* editor,
        TextPreviewEdit* leftPreview, TextPreviewEdit* rightPreview,
        QMenu* menu, int blk, bool canCopy,
        const QVector<int>& diffBlocks,
        const QVector<textcompare::TextDifference>& diffs,
        const TextCompareMenuActions& acts,
        QLabel* statusLabel, int previewFilter,
        const std::function<void(int)>& onApplyFilter,
        const std::function<void(int, bool)>& onCopySection,
        const std::function<void(bool)>& onShowFindBar,
        const std::function<void()>& onGoToLine,
        const std::function<void(const QString&)>& onAddUnimportant,
        const std::function<void()>& onCompareSelection);

    static TextCompareMenuBar::MenuActionCallbacks buildMenuActionCallbacks(
        const MenuWiringContext& ctx);

    struct OptionsWiringContext {
        QWidget* owner = nullptr;
        QComboBox* leftEdit = nullptr;
        QComboBox* rightEdit = nullptr;
        QToolButton* advancedButton = nullptr;
        QToolButton* minorDifferencesButton = nullptr;
        SessionRulesDialog* rulesDialog = nullptr;
        textcomparewidgets::OptionControls opts;
        std::function<bool()> isRunning;
        std::function<bool()> isTreeActive;
        std::function<void()> reloadStructuredTree;
        std::function<void()> recompareIfReady;
        std::function<void()> emitSessionStateChanged;
        std::function<void()> onPathCommitted;
        std::function<void()> onPathEdited;
    };

    static void wireOptionsAndRules(const OptionsWiringContext& ctx);

    static void wireFindBar(
        QWidget* owner,
        TextFindBar* findBar,
        TextEditController* edit,
        TextVirtualCoordinator* virtualView,
        const std::function<void()>& openEditor,
        const std::function<void()>& onInlineChanged);

    struct VirtualViewWiringContext {
        QWidget* owner = nullptr;
        TextVirtualCoordinator* virtualView = nullptr;
        QLabel* statusLabel = nullptr;
        DiffOverviewWidget* overview = nullptr;
        TextEditController* edit = nullptr;
        TextVisualHighlighter* visual = nullptr;
        std::function<void(int)> onSelectDifference;
        std::function<void(quint64, quint64)> onOpenOffsets;
        std::function<void()> onDirtyChanged;
        std::function<void()> onIndexReadyChanged;
        std::function<void(bool)> onAdoptDiff;
        std::function<void(bool)> onSaveSide;
        std::function<void()> onSideSaved;
        std::function<void(const QString&)> onSaveFailed;
    };

    static void wireVirtualView(const VirtualViewWiringContext& ctx);
};

#endif // BFC_TEXTPAGEMENUCONTROLLER_H
