#ifndef BFC_STRUCTUREDTREEPANEL_H
#define BFC_STRUCTUREDTREEPANEL_H

#include "structuredsemantic.h"

#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QTreeView;
class SemanticDiffModel;

class StructuredTreePanel : public QWidget {
    Q_OBJECT

public:
    explicit StructuredTreePanel(QWidget* parent = nullptr);

    bool loadTexts(const QString& leftText,
                   const QString& rightText,
                   textcompare::StructuredFormat format,
                   const QString& leftPath = QString(),
                   const QString& rightPath = QString());

    void clear();
    void applyThemePalette();

    textcompare::StructuredFormat activeFormat() const { return format_; }
    bool isLoaded() const { return diffResult_.ok; }
    int totalLeafDiffs() const { return diffResult_.totalLeafDiffs; }
    int yamlDocCount() const { return qMax(leftYamlSlices_.size(), rightYamlSlices_.size()); }
    int activeYamlDocIndex() const { return activeYamlDocIdx_; }
    bool selectYamlDoc(int index);

    bool hasDirtySide(bool rightSide) const { return rightSide ? rightDirty_ : leftDirty_; }
    void markSideSaved(bool rightSide);

    bool serializedText(bool rightSide, QString* out, QString* error = nullptr) const;
    bool patchedText(bool rightSide,
                     QString* out,
                     bool* usedFallback = nullptr,
                     QString* error = nullptr) const;
    QString selectedPath() const;
    bool selectNodeByPath(const QString& path);
    bool mergeSelected(bool leftToRight);
    void stepDiff(int delta);
    void expandDiffs();
    void collapseAll();
    void undo();
    void redo();
    bool canUndo() const { return !undoStack_.isEmpty(); }
    bool canRedo() const { return !redoStack_.isEmpty(); }

signals:
    void dirtyChanged(bool leftDirty, bool rightDirty);
    void saveRequested(bool rightSide);
    void statusMessage(const QString& message);
    void switchToTextRequested();

protected:
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    enum FilterMode {
        FilterAll = 0,
        FilterDiff = 1,
        FilterLeftOnly = 2,
        FilterRightOnly = 3,
        FilterEqual = 4
    };

    struct PatchOp {
        enum Kind { Replace, Insert, Delete };
        Kind kind = Replace;
        bool onRightSide = true;
        QVector<semantic::PathStep> steps;
        semantic::CapturedNode beforeSnap;
        semantic::CapturedNode afterSnap;
    };

    struct HistoryBatch {
        QVector<PatchOp> ops;
        bool prevLeftDirty = false;
        bool prevRightDirty = false;
        bool nextLeftDirty = false;
        bool nextRightDirty = false;
    };

    bool loadActiveYamlSlot();
    void commitActiveYamlSlot(bool rightSide);
    void updateYamlDocCombo();
    bool buildSideOutput(bool rightSide,
                         bool preferPatch,
                         QString* out,
                         bool* usedFallback,
                         QString* error) const;

    void rebuildDiff(bool expandDiffNodes);
    void applyFilterAndSearch();
    void updateSummaryAndButtons();
    void updateSelectionDetails();
    void showContextMenu(const QPoint& pos);
    void copyTextToClipboard(const QString& value, const QString& label);
    void setFilterMode(FilterMode mode);

    textcompare::StructuredFormat format_ = textcompare::StructuredFormat::None;
    QString origLeftText_;
    QString origRightText_;
    semantic::Document origLeftDoc_;
    semantic::Document origRightDoc_;
    semantic::Document leftDoc_;
    semantic::Document rightDoc_;
    semantic::DiffResult diffResult_;
    QVector<QVector<semantic::PathStep>> diffPaths_;
    int currentDiffIdx_ = -1;
    bool leftDirty_ = false;
    bool rightDirty_ = false;
    FilterMode filterMode_ = FilterAll;

    // Multi-document YAML state (empty when single-doc or non-YAML)
    QVector<semantic::YamlDocSlice> leftYamlSlices_;
    QVector<semantic::YamlDocSlice> rightYamlSlices_;
    bool leftYamlMulti_ = false;
    bool rightYamlMulti_ = false;
    int activeYamlDocIdx_ = 0;

    // Compact delta-patch undo/redo stack (avoids cloning full ASTs)
    QVector<HistoryBatch> undoStack_;
    QVector<HistoryBatch> redoStack_;

    QLabel* formatBadge_ = nullptr;
    QComboBox* yamlDocCombo_ = nullptr;
    QToolButton* yamlAllDocsBtn_ = nullptr;
    QLabel* summaryLabel_ = nullptr;
    QLabel* errorBanner_ = nullptr;
    QToolButton* filterButtons_[5] = {};
    QLineEdit* searchEdit_ = nullptr;
    QToolButton* prevDiffBtn_ = nullptr;
    QToolButton* nextDiffBtn_ = nullptr;
    QToolButton* expandDiffBtn_ = nullptr;
    QToolButton* collapseAllBtn_ = nullptr;
    QToolButton* mergeL2RBtn_ = nullptr;
    QToolButton* mergeR2LBtn_ = nullptr;
    QToolButton* undoBtn_ = nullptr;
    QToolButton* redoBtn_ = nullptr;
    QToolButton* saveLeftBtn_ = nullptr;
    QToolButton* saveRightBtn_ = nullptr;
    QToolButton* backToTextBtn_ = nullptr;
    QTreeView* treeView_ = nullptr;
    SemanticDiffModel* model_ = nullptr;
    QLineEdit* pathEdit_ = nullptr;
    QPushButton* copyPathBtn_ = nullptr;
};

#endif // BFC_STRUCTUREDTREEPANEL_H
