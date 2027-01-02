#ifndef BFC_TEXTBOOKMARKLOCKCONTROLLER_H
#define BFC_TEXTBOOKMARKLOCKCONTROLLER_H

#include <QPair>
#include <QString>
#include <QVector>
#include <functional>

class QLabel;
class QToolButton;
class QWidget;
struct TextCompareMenuActions;
class TextEditController;
class TextPreviewEdit;

class TextBookmarkLockController {
public:
    struct Context {
        QWidget* owner = nullptr;
        TextEditController* edit = nullptr;
        TextPreviewEdit* leftPreview = nullptr;
        TextPreviewEdit* rightPreview = nullptr;
        QLabel* statusLabel = nullptr;
        QToolButton* bookmarksButton = nullptr;
        QToolButton* leftReadOnlyButton = nullptr;
        QToolButton* rightReadOnlyButton = nullptr;
        const TextCompareMenuActions* acts = nullptr;
        const bool* previewDocumentsLoaded = nullptr;
        const int* previewFilter = nullptr;
        std::function<bool()> isRunning;
        std::function<void(int)> applyPreviewFilter;
        std::function<void()> onBookmarksChanged;
        std::function<void()> onUpdateCopyActions;
        std::function<void()> onSetInlineDirty;
    };

    static void setTextBookmarks(const Context& ctx, const QVector<QPair<int, quint64>>& bms);
    static bool toggleQuickBookmarkAtLine(const Context& ctx, quint64 line1Based);
    static void stepBookmark(const Context& ctx, int delta);
    static void goToBookmark(const Context& ctx, int number);
    static void clearTextBookmarks(const Context& ctx, bool showStatus);
    static void syncBookmarks(const Context& ctx);
    static void showBookmarkListPopover(const Context& ctx);

    static void setSideReadOnly(const Context& ctx, bool rightSide, bool readOnly);
    static bool isSideReadOnly(const Context& ctx, bool rightSide);
    static bool rejectIfSideReadOnly(const Context& ctx, bool rightSide, const QString& action);
    static void applyReadOnlyLockStates(const Context& ctx);
};

#endif // BFC_TEXTBOOKMARKLOCKCONTROLLER_H
