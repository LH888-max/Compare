#ifndef BFC_TEXTCOMPAREPAGE_UI_H
#define BFC_TEXTCOMPAREPAGE_UI_H

// Forward declarations for widgets and controllers owned by TextComparePage.
class DiffOverviewWidget;
class EmptyStateOverlay;
class QAction;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QEvent;
class QLabel;
class QLineEdit;
class QMenu;
class QProgressBar;
class QPushButton;
class QShowEvent;
class QSpinBox;
class QStackedWidget;
class QTableView;
class QTimer;
class QToolButton;
class SessionRulesDialog;
class TextAlignController;
class TextCompareTaskRunner;
class TextDiffGutter;
class TextEditController;
class TextFindBar;
class TextMinimapWidget;
class TextPreviewEdit;
class TextResultModel;
class TextStructuredBridge;
class TextTitle;
class TextVirtualCoordinator;
class TextVisualHighlighter;

namespace textwindow {
struct TextWindowSlice;
}

namespace textcomparewidgets {

struct MetaBarChips {
    QToolButton* leftLang = nullptr;
    QToolButton* leftEnc = nullptr;
    QToolButton* leftEol = nullptr;
    QToolButton* rightLang = nullptr;
    QToolButton* rightEnc = nullptr;
    QToolButton* rightEol = nullptr;
};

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

} // namespace textcomparewidgets

#endif // BFC_TEXTCOMPAREPAGE_UI_H
