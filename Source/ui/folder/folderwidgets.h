#ifndef FOLDERWIDGETS_H
#define FOLDERWIDGETS_H

#include <QStringList>
#include <QWidget>

#include <functional>

class FolderFilterBar;
class PairedResultView;
class ResponsiveCommandBar;
class SessionRulesDialog;
class QCheckBox;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QToolButton;

class FolderStatusSpine : public QWidget {
    Q_OBJECT

public:
    enum SpineKind {
        Equal = 0,
        Different = 1,
        LeftToRight = 2,
        RightToLeft = 3,
        ErrorOrDelete = 4
    };

    using ContextMenuCallback = std::function<void(int row, const QPoint& globalPos)>;

    explicit FolderStatusSpine(PairedResultView* paired, QWidget* parent = nullptr);

    void bindModel();
    void setContextMenuCallback(ContextMenuCallback cb);
    Q_INVOKABLE QString symbolAtRow(int row) const;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    bool event(QEvent* event) override;

private:
    int headerHeight() const;
    int rowAtY(int y) const;

    PairedResultView* paired_ = nullptr;
    ContextMenuCallback contextMenuCallback_;
    int hoveredRow_ = -1;
};

class FolderBreadcrumbBar : public QWidget {
    Q_OBJECT

public:
    explicit FolderBreadcrumbBar(QWidget* parent = nullptr);

    void setPathTrail(const QString& rootLabel,
                      const QStringList& relativeSegments,
                      bool canGoUp);
    Q_INVOKABLE QStringList segments() const { return segments_; }
    QToolButton* upButton() const { return upButton_; }

signals:
    void upRequested();
    void levelSelected(int levelIndex);

private:
    QToolButton* upButton_ = nullptr;
    QHBoxLayout* trailLayout_ = nullptr;
    QWidget* trailHost_ = nullptr;
    QStringList segments_;
};

namespace foldercomparewidgets {

struct LayoutControls {
    QWidget* owner = nullptr;
    QLineEdit* leftEdit = nullptr;
    QLineEdit* rightEdit = nullptr;
    QPushButton* leftButton = nullptr;
    QPushButton* rightButton = nullptr;
    FolderFilterBar* filterBar = nullptr;
    QWidget* advancedWidget = nullptr;
    QLineEdit* includeEdit = nullptr;
    QLineEdit* excludeEdit = nullptr;
    QCheckBox* exactCheck = nullptr;
    QCheckBox* hiddenCheck = nullptr;
    QCheckBox* emptyDirsCheck = nullptr;
    QCheckBox* modifiedTimeCheck = nullptr;
    QSpinBox* modifiedTimeToleranceSpin = nullptr;
    QCheckBox* ignoreDstCheck = nullptr;
    QCheckBox* rulesCompareCheck = nullptr;
    QCheckBox* rulesIgnoreWsCheck = nullptr;
    QCheckBox* rulesIgnoreCaseCheck = nullptr;
    QCheckBox* rulesIgnoreEolCheck = nullptr;
    QCheckBox* rulesIgnoreCommentsCheck = nullptr;
    QCheckBox* rulesStructuredCheck = nullptr;
    QLineEdit* rulesIgnoreRegexEdit = nullptr;
    QCheckBox* expandArchivesCheck = nullptr;
    QCheckBox* compareAttributesCheck = nullptr;
    QCheckBox* compareSymlinksCheck = nullptr;
    QCheckBox* compareFileVersionsCheck = nullptr;
    QPushButton* alignOverridesButton = nullptr;
    QPushButton* advancedFiltersButton = nullptr;
    QPushButton* startButton = nullptr;
    QPushButton* cancelButton = nullptr;
    QPushButton* allButton = nullptr;
    QPushButton* differencesButton = nullptr;
    QPushButton* sameButton = nullptr;
    QPushButton* structureButton = nullptr;
    QPushButton* contentCompareButton = nullptr;
    QPushButton* previewToggleButton = nullptr;
    QPushButton* findInFilesButton = nullptr;
    QToolButton* advancedButton = nullptr;
    QPushButton* filtersButton = nullptr;
    QPushButton* expandButton = nullptr;
    QPushButton* collapseButton = nullptr;
    QPushButton* refreshButton = nullptr;
    QPushButton* exportButton = nullptr;
    QToolButton* snapshotButton = nullptr;
    QPushButton* copyToLeftButton = nullptr;
    QPushButton* copyToRightButton = nullptr;
    QPushButton* syncButton = nullptr;
    PairedResultView* pairedResults = nullptr;
    QComboBox* filterCombo = nullptr;
    QPlainTextEdit* logView = nullptr;
    QLabel* statusLabel = nullptr;
    QPushButton* moveToLeftButton = nullptr;
    QPushButton* moveToRightButton = nullptr;
    QPushButton* deleteLeftButton = nullptr;
    QPushButton* deleteRightButton = nullptr;
    QPushButton* renameLeftButton = nullptr;
    QPushButton* renameRightButton = nullptr;
    QPushButton* touchButton = nullptr;
    QPushButton* pauseOperationsButton = nullptr;
    QPushButton* retryOperationsButton = nullptr;
    QPushButton* resumeOperationsButton = nullptr;
    QPushButton* discardRecoveryButton = nullptr;
    SessionRulesDialog* rulesDialog = nullptr;
    QCheckBox* ignoreFolderStructureCheck = nullptr;
};

void configureControlDefaults(const LayoutControls& c);
QWidget* buildPathBar(const LayoutControls& c);
QWidget* buildAdvancedPanel(LayoutControls& c);
ResponsiveCommandBar* buildCommandBar(const LayoutControls& c);
void applyToolbarIcons(const LayoutControls& c);
void configurePairedTableViews(PairedResultView* pairedResults);
void applyRunningControls(const LayoutControls& c, bool running, bool hasEntries, bool opRunning);

} // namespace foldercomparewidgets

#endif // FOLDERWIDGETS_H
