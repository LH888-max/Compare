#ifndef TEXTMERGEVISUALCONTROLLER_H
#define TEXTMERGEVISUALCONTROLLER_H

#include "textmerger.h"

#include <QString>
#include <QVector>
#include <functional>

enum class MergeConflictChoice;

class DiffOverviewWidget;
class MergeCodeEdit;
class MergeDiffGutter;
class QCheckBox;
class QLabel;
class QLineEdit;
class QTableView;
class QWidget;
class MergeConflictTableModel;
class TextFindBar;
class TextMergeStateController;
class TextMinimapWidget;
class TextSyntaxHighlighter;

struct TextMergeVisualPanes {
    QLineEdit* baseEdit = nullptr;
    QLineEdit* leftEdit = nullptr;
    QLineEdit* rightEdit = nullptr;
    MergeCodeEdit* basePreview = nullptr;
    MergeCodeEdit* leftPreview = nullptr;
    MergeCodeEdit* rightPreview = nullptr;
    MergeCodeEdit* outputEdit = nullptr;
    QCheckBox* ignoreWhitespaceCheck = nullptr;
    QCheckBox* ignoreCaseCheck = nullptr;
    QCheckBox* syncScrollCheck = nullptr;
    DiffOverviewWidget* mergeOverview = nullptr;
    TextMinimapWidget* outputMinimap = nullptr;
    QLabel* mergeSummaryLabel = nullptr;
    TextFindBar* findBar = nullptr;
    MergeDiffGutter* leftBaseGutter = nullptr;
    MergeDiffGutter* baseRightGutter = nullptr;
    QLabel* leftProvenanceBadge = nullptr;
    QLabel* baseProvenanceBadge = nullptr;
    QLabel* rightProvenanceBadge = nullptr;
};

class TextMergeVisualController {
public:
    explicit TextMergeVisualController(const TextMergeVisualPanes& panes);

    void initSyntaxHighlighters();
    void setSourceSyntaxPath(int slot, const QString& path, qint64 fileSize);
    void setOutputSyntaxPath(const QString& langPath, int mergedSize);

    void rebuildSourceDiffTags(const TextMergeStateController& state);
    void rebuildOutputSectionMetas(const TextMergeStateController& state);
    void updateMergeOverview(const TextMergeStateController& state);
    void updateMergeSummaryLabel(const TextMergeStateController& state);
    void configureConflictTable(QTableView* table, MergeConflictTableModel* model) const;
    void rebuildConflictTable(QTableView* table,
                              MergeConflictTableModel* model,
                              const TextMergeStateController& state) const;
    void showOutputGutterMenu(QWidget* parent,
                              int sectionIndex,
                              const QPoint& globalPos,
                              const std::function<void(int, MergeConflictChoice)>& onChoice,
                              const QString& resolutionNote = QString()) const;
    void showOutputContextMenu(QWidget* parent,
                               const QPoint& localPos,
                               bool canChooseConflict,
                               bool hasBase,
                               const std::function<void(MergeConflictChoice)>& onChoice,
                               const std::function<void()>& onPrevDiff,
                               const std::function<void()>& onNextDiff,
                               const std::function<void()>& onPrevConflict,
                               const std::function<void()>& onNextConflict);
    void scrollSourcesToSection(const textmerge::TextMergeSection& sec);
    void updateAnchorMarks(const TextMergeStateController& state, QWidget* propertyHost);

    void highlightSourceConflict(TextMergeStateController& state,
                                 const textmerge::TextMergeConflict& conflict,
                                 QWidget* propertyHost);
    void clearSourceConflictHighlights(TextMergeStateController& state,
                                       QWidget* propertyHost);
    void highlightProvenanceForOutputBlock(const TextMergeStateController& state,
                                           int outputBlock,
                                           QWidget* propertyHost,
                                           QLabel* statusLabel = nullptr);
    void clearProvenanceHighlights(QWidget* propertyHost);
    void refreshDiffGutters(int activeSectionIndex = -1);

    void syncSourceScrollFrom(const TextMergeStateController& state, MergeCodeEdit* source);
    void syncSourceHScrollFrom(MergeCodeEdit* source);
    void scrollToOverviewDifference(int idx);
    void scrollToOverviewLine(quint64 line0);

    void clearSearchHighlights();
    void resetFindAnchor();
    void openFindBar(bool withReplace);
    void updateFindSummary();
    void runFind(bool backwards);
    void runReplace(bool replaceAll, bool isBusy);

    void refreshOnPaletteChange();

    bool canPrint() const;
    bool exportPdfReport(const TextMergeStateController& state,
                         const QString& path,
                         QString* error) const;
    void printPreview(QWidget* parent) const;
    void promptExportPdf(QWidget* parent) const;

private:
    bool hasBasePath() const;

    TextMergeVisualPanes panes_;
    TextSyntaxHighlighter* baseSyntax_ = nullptr;
    TextSyntaxHighlighter* leftSyntax_ = nullptr;
    TextSyntaxHighlighter* rightSyntax_ = nullptr;
    TextSyntaxHighlighter* outputSyntax_ = nullptr;
    QVector<int> overviewSectionBlocks_;
    bool syncingSourceScroll_ = false;
    MergeCodeEdit* lastFindPane_ = nullptr;
    int lastFindStart_ = -1;
    int lastFindEnd_ = -1;
};

#endif // TEXTMERGEVISUALCONTROLLER_H
