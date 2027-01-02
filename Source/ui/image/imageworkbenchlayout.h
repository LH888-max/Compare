#ifndef BFC_IMAGECOMPAREPAGE_LAYOUT_H
#define BFC_IMAGECOMPAREPAGE_LAYOUT_H

#include <QString>
#include <functional>

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QScrollArea;
class QSlider;
class QSplitter;
class QToolButton;
class QWidget;
class ResponsiveCommandBar;
class ToggleSwitch;

namespace imagecomparepage_detail {

QString text(const char* value);

QWidget* imagePane(const QString& title,
                   QLabel* label,
                   QScrollArea* scroll,
                   QWidget* parent,
                   QLabel* headerBadge = nullptr,
                   QLabel** titleLabelOut = nullptr);

struct DiffWorkbenchWidgets {
    QSplitter* workbench = nullptr;
    QSplitter* splitter = nullptr;
    QWidget* diffPane = nullptr;
    QLabel* diffTitleLabel = nullptr;
    QWidget* leftControlsPanel = nullptr;
    QWidget* rightInspectorPanel = nullptr;
    QPushButton* leftSidebarToggle = nullptr;
    QPushButton* rightSidebarToggle = nullptr;
    QToolButton* collapseLeftButton = nullptr;
    QToolButton* collapseRightButton = nullptr;
    QSlider* toleranceSlider = nullptr;
    QLabel* toleranceValueLabel = nullptr;
    ToggleSwitch* perceptualQuickToggle = nullptr;
    QSlider* zoomSlider = nullptr;
    QLabel* zoomValueLabel = nullptr;
    QPushButton* fitButton = nullptr;
    QLabel* sizeMismatchBanner = nullptr;
    QLabel* legendLabel = nullptr;
    QLabel* summaryLabel = nullptr;
    QListWidget* regionList = nullptr;
};

void updateLegendText(QLabel* legend);

QComboBox* makeRotationCombo(const QString& objectName, QWidget* parent);

DiffWorkbenchWidgets buildDifferenceSplitter(QWidget* owner,
                                             QLabel* leftImageLabel,
                                             QScrollArea* leftScroll,
                                             QLabel* rightImageLabel,
                                             QScrollArea* rightScroll,
                                             QLabel* diffImageLabel,
                                             QScrollArea* diffScroll,
                                             ResponsiveCommandBar* previewControls,
                                             std::function<void()> onLayoutChanged = {},
                                             QWidget* extraLeftSection = nullptr,
                                             QLabel* leftMetaBadge = nullptr,
                                             QLabel* rightMetaBadge = nullptr);

} // namespace imagecomparepage_detail

#endif // BFC_IMAGECOMPAREPAGE_LAYOUT_H
