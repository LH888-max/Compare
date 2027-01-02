#ifndef BFC_TEXTDRAFTCLIPBOARDCONTROLLER_H
#define BFC_TEXTDRAFTCLIPBOARDCONTROLLER_H

#include <QString>
#include <functional>

class QComboBox;
class QLabel;
class QPushButton;
class QTimer;
class QToolButton;
class QWidget;
class TextAlignController;
class TextEditController;
class TextPreviewEdit;
class TextVisualHighlighter;

// Cohesive controller for in-memory draft comparison, selection comparison,
// and clipboard buffer workflows on TextComparePage.
class TextDraftClipboardController {
public:
    struct Context {
        QWidget* page = nullptr;
        TextPreviewEdit* leftPreview = nullptr;
        TextPreviewEdit* rightPreview = nullptr;
        QComboBox* leftEdit = nullptr;
        QComboBox* rightEdit = nullptr;
        QLabel* leftMetadataLabel = nullptr;
        QLabel* rightMetadataLabel = nullptr;
        QLabel* statusLabel = nullptr;
        QPushButton* editButton = nullptr;
        QToolButton* startButton = nullptr;
        QTimer* inlineRecompareTimer = nullptr;
        TextEditController* edit = nullptr;
        TextAlignController* align = nullptr;
        TextVisualHighlighter* visual = nullptr;
        QString* comparedLeftPath = nullptr;
        QString* comparedRightPath = nullptr;
        int* previewFilter = nullptr;

        std::function<bool()> isComparisonRunning;
        std::function<void()> exitVirtualView;
        std::function<void()> syncAlign;
        std::function<void()> refreshEncodingLabels;
        std::function<void()> setInlineDirty;
        std::function<void(bool)> setRunning;
        std::function<void(int)> applyPreviewFilter;
        std::function<void(bool, bool, bool)> runInlineRecompare;
    };

    static bool canCompareSelection(const Context& ctx);
    static bool extractSelectionTexts(const Context& ctx, QString* leftOut, QString* rightOut);
    static bool openDraftText(const Context& ctx,
                              const QString& leftText,
                              const QString& rightText,
                              const QString& titleHint);
    static void enterClipboardMode(const Context& ctx);
    static bool pasteClipboard(const Context& ctx, bool rightSide);
    static void compareClipboard(const Context& ctx);
    static bool setBufferText(const Context& ctx,
                              bool rightSide,
                              const QString& content,
                              bool fromClipboard);
};

#endif // BFC_TEXTDRAFTCLIPBOARDCONTROLLER_H
