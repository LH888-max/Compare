#ifndef BFC_STRUCTUREDMERGEPANEL_H
#define BFC_STRUCTUREDMERGEPANEL_H

#include "structured_merge.h"

#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QTreeView;
class StructuredMergeModel;

class StructuredMergePanel : public QWidget {
    Q_OBJECT

public:
    explicit StructuredMergePanel(QWidget* parent = nullptr);
    ~StructuredMergePanel() override;

    bool loadFiles(const QString& basePath,
                   const QString& leftPath,
                   const QString& rightPath,
                   textcompare::StructuredFormat format = textcompare::StructuredFormat::Auto);
    bool loadTexts(const QString& baseText,
                   const QString& leftText,
                   const QString& rightText,
                   textcompare::StructuredFormat format);

    void clear();
    void applyThemePalette();

    bool isLoaded() const { return result_.ok; }
    bool isClean() const { return result_.ok && result_.clean; }
    int conflictCount() const { return result_.conflictCount; }
    textcompare::StructuredFormat activeFormat() const { return result_.format; }
    const semantic::StructuredMergeResult& mergeResult() const { return result_; }
    QString mergedText() const { return result_.mergedText; }
    QString selectedPath() const;
    bool selectNodeByPath(const QString& path);

    bool applyChoiceToSelected(semantic::MergeChoice choice);
    bool applyChoiceToAllConflicts(semantic::MergeChoice choice);
    void stepConflict(int delta);
    void expandChanged();
    void collapseAll();
    void undo();
    void redo();
    bool canUndo() const { return !undoStack_.isEmpty(); }
    bool canRedo() const { return !redoStack_.isEmpty(); }

signals:
    void mergedTextChanged(const QString& mergedText, int remainingConflicts);
    void statusMessage(const QString& message);
    void switchToTextRequested();

protected:
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    enum FilterMode {
        FilterAll = 0,
        FilterConflict = 1,
        FilterChanged = 2,
        FilterAuto = 3,
        FilterResolved = 4
    };

    struct HistorySnapshot {
        semantic::MergeNode rootCopy;
        QString label;
    };

    void applyLoadedResult(const semantic::StructuredMergeResult& res);
    void refreshModel(bool expandChanges, const QString& restorePath = QString());
    void setFilterMode(FilterMode mode);
    void updateSummaryAndButtons();
    void updateSelectionDetails();
    void showContextMenu(const QPoint& pos);
    void pushUndoSnapshot(const QString& label);

    semantic::StructuredMergeResult result_;
    QVector<QString> conflictPaths_;
    int currentConflictIdx_ = -1;
    FilterMode filterMode_ = FilterAll;

    QVector<HistorySnapshot> undoStack_;
    QVector<HistorySnapshot> redoStack_;

    QLabel* formatBadge_ = nullptr;
    QLabel* summaryLabel_ = nullptr;
    QLabel* errorBanner_ = nullptr;
    QToolButton* filterButtons_[5] = {};
    QLineEdit* searchEdit_ = nullptr;
    QToolButton* prevConflictBtn_ = nullptr;
    QToolButton* nextConflictBtn_ = nullptr;
    QToolButton* useBaseBtn_ = nullptr;
    QToolButton* useLeftBtn_ = nullptr;
    QToolButton* useRightBtn_ = nullptr;
    QToolButton* useBothBtn_ = nullptr;
    QToolButton* useBothRightBtn_ = nullptr;
    QToolButton* resolveAllBtn_ = nullptr;
    QToolButton* undoBtn_ = nullptr;
    QToolButton* redoBtn_ = nullptr;
    QToolButton* backToTextBtn_ = nullptr;
    QTreeView* treeView_ = nullptr;
    StructuredMergeModel* model_ = nullptr;
    QLineEdit* pathEdit_ = nullptr;
    QLabel* reasonLabel_ = nullptr;
    QPushButton* copyPathBtn_ = nullptr;
};

#endif // BFC_STRUCTUREDMERGEPANEL_H
