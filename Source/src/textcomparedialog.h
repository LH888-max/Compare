#ifndef TEXTCOMPAREDIALOG_H
#define TEXTCOMPAREDIALOG_H

#include "textcomparer.h"
#include "texteditfile.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QMap>
#include <QPair>

class QAction;
class QEvent;
class TextCompareThread;
class TextResultModel;
class DiffOverviewWidget;
class TextDiffGutter;
class TextPreviewEdit;
class TextCompareTitleBar;
class TextSyntaxHighlighter;
class TextEditDialog;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QShowEvent;
class QSpinBox;
class QTableView;
class QTimer;
class QToolButton;

struct TextManualAlignment {
    enum Kind {
        AlignLines,
        IsolateLeftLines,
        IsolateRightLines
    };

    Kind kind = AlignLines;
    quint64 firstLineA = 0;
    quint64 lastLineA = 0;
    quint64 firstLineB = 0;
    quint64 lastLineB = 0;

    bool operator==(const TextManualAlignment& other) const
    {
        return kind == other.kind
            && firstLineA == other.firstLineA
            && lastLineA == other.lastLineA
            && firstLineB == other.firstLineB
            && lastLineB == other.lastLineB;
    }
};

class TextCompareDialog : public QDialog {
    Q_OBJECT

public:
    TextCompareDialog(const QString& leftPath,
                      const QString& rightPath,
                      QWidget* parent = 0);
    ~TextCompareDialog();
    bool canRecompare() const;
    void recompare();
    QString inputPath(bool rightSide) const;
    void setInputPath(bool rightSide, const QString& path);
    bool hasUnsavedChanges() const;
    QVector<QPair<int, quint64> > textBookmarks() const;
    void setTextBookmarks(const QVector<QPair<int, quint64> >& bookmarks);
    int manualAlignmentCount() const;

signals:
    void openOffsetsRequested(const QString& leftPath,
                              const QString& rightPath,
                              quint64 offsetA,
                              quint64 offsetB);
    void inlineDirtyChanged(bool dirty);
    void textBookmarksChanged();

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;

private slots:
    void browseLeft();
    void browseRight();
    void openEditor();
    void saveInlineLeft();
    void saveInlineRight();
    void recompareInlineText();
    void startCompare();
    void cancelCompare();
    void updateProgress(quint64 sizeA,
                        quint64 sizeB,
                        quint64 bytesReadA,
                        quint64 bytesReadB,
                        quint64 differencesFound);
    void comparisonCompleted(bool equal,
                             bool maxDifferencesReached,
                             quint64 differencesFound,
                             const QVector<textcompare::TextDifference>& differences);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);
    void exportReport();
    void openSelectedOffset(int row, int column);

private:
    void setRunning(bool running);
    void populateTable(const QVector<textcompare::TextDifference>& differences);
    void showDifferencePreview(int row);
    bool loadPreviewDocuments();
    void applyDifferenceHighlights(int row);
    void applyPreviewFilter(int filter);
    void updateOverviewViewport();
    void updateCurrentLineDetails(int row);
    QPair<int, int> currentDifferenceSection() const;
    TextEditDialog* createEditor();
    void openEditorForCurrentSection(bool leftToRight);
    void updateCopyActions();
    QString pathText(const QComboBox* combo) const;
    void setPathText(QComboBox* combo, const QString& path);
    void updateWindowTitle();
    void rememberPath(QComboBox* combo, const QString& path);
    void rememberCurrentPaths();
    bool loadInlineDocuments();
    bool saveInlineSide(textedit::TextDocumentSnapshot* snapshot,
                        TextPreviewEdit* editor,
                        const QString& sideName);
    bool hasInlineUnsavedChanges() const;
    void scheduleInlineRecompare();
    void invalidateInlineDifferences();
    void updateInlineModifiedState();
    void applyDirectDifferenceMapping();
    void updateInlineOverview();
    quint64 currentBookmarkLine() const;
    void toggleTextBookmark(int number);
    void goToTextBookmark(int number);
    void clearTextBookmarks(bool showStatus);
    void updateTextBookmarkActions();
    void updateTextBookmarkMarkers();
    QPair<quint64, quint64> selectedSourceLineRange(TextPreviewEdit* preview) const;
    TextPreviewEdit* focusedPreview() const;
    void beginManualAlignment();
    bool completeManualAlignment(bool targetIsLeft, quint64 targetLine);
    void isolateSelectedLines();
    void undoManualAlignment();
    void redoManualAlignment();
    void clearAllManualAlignments();
    void clearManualAlignmentsForNewComparison();
    bool manualAlignmentConflicts(const TextManualAlignment& alignment) const;
    void rebuildManualAlignmentPreview();
    void updateManualAlignmentActions();
    void updateManualAlignmentMarkers();

    QComboBox* leftEdit_;
    QComboBox* rightEdit_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QCheckBox* ignoreWhitespaceCheck_;
    QCheckBox* ignoreCaseCheck_;
    QSpinBox* maxDifferencesSpin_;
    QCheckBox* stopAtMaxCheck_;
    TextCompareTitleBar* titleBar_;
    QToolButton* advancedButton_;
    QWidget* advancedWidget_;
    QToolButton* homeButton_;
    QToolButton* sessionsButton_;
    QToolButton* startButton_;
    QAction* recompareAction_ = nullptr;
    QAction* cancelAction_ = nullptr;
    QAction* previousSectionAction_ = nullptr;
    QAction* nextSectionAction_ = nullptr;
    QAction* swapAction_ = nullptr;
    QAction* filterActions_[4] = {};
    QPushButton* cancelButton_;
    QPushButton* exportButton_;
    QPushButton* editButton_;
    QToolButton* leftSaveButton_;
    QToolButton* rightSaveButton_;
    QToolButton* previousDifferenceButton_;
    QToolButton* nextDifferenceButton_;
    QPushButton* differenceListButton_;
    QProgressBar* progressBar_;
    QLabel* statusIconLabel_;
    QLabel* statusLabel_;
    QLabel* comparisonStateLabel_;
    QLabel* editModeLabel_;
    QLabel* loadTimeLabel_;
    QLabel* differencePositionLabel_;
    QLabel* differenceDetailLabel_;
    QLabel* leftMetadataLabel_;
    QLabel* rightMetadataLabel_;
    QLabel* leftLineDetailLabel_;
    QLabel* rightLineDetailLabel_;
    QWidget* leftRulerWidget_;
    QWidget* rightRulerWidget_;
    QLabel* leftRulerLabel_;
    QLabel* rightRulerLabel_;
    QLabel* leftRulerFormatLabel_;
    QLabel* rightRulerFormatLabel_;
    QToolButton* allFilterButton_;
    QToolButton* differencesFilterButton_;
    QToolButton* sameFilterButton_;
    QToolButton* contextFilterButton_;
    QToolButton* minorDifferencesButton_;
    QToolButton* formatButton_;
    QToolButton* copyButton_;
    QAction* copyToRightAction_;
    QAction* copyToLeftAction_;
    QAction* previousDifferenceAction_;
    QAction* nextDifferenceAction_;
    QAction* hexDetailsAction_;
    QAction* alignmentDetailsAction_;
    QVector<QAction*> toggleBookmarkActions_;
    QVector<QAction*> goToBookmarkActions_;
    QAction* clearBookmarksAction_;
    QAction* alignWithAction_;
    QAction* isolateLinesAction_;
    QAction* undoManualAlignmentAction_;
    QAction* redoManualAlignmentAction_;
    QAction* clearManualAlignmentsAction_;
    QToolButton* swapButton_;
    TextPreviewEdit* leftPreview_;
    TextPreviewEdit* rightPreview_;
    TextSyntaxHighlighter* leftSyntaxHighlighter_;
    TextSyntaxHighlighter* rightSyntaxHighlighter_;
    DiffOverviewWidget* overview_;
    TextDiffGutter* gutter_;
    QTableView* table_;
    TextResultModel* model_;
    TextCompareThread* thread_;
    QTimer* inlineRecompareTimer_;
    textedit::TextDocumentSnapshot inlineLeftSnapshot_;
    textedit::TextDocumentSnapshot inlineRightSnapshot_;
    QElapsedTimer compareTimer_;
    QString comparedLeftPath_;
    QString comparedRightPath_;
    textcompare::TextCompareOptions comparedOptions_;
    quint64 differencesFound_;
    bool maxDifferencesReached_;
    QVector<textcompare::TextDifference> differences_;
    QVector<int> differenceBlockA_;
    QVector<int> differenceBlockB_;
    QMap<int, quint64> textBookmarks_;
    QVector<TextManualAlignment> manualAlignments_;
    QVector<QVector<TextManualAlignment> > manualAlignmentUndo_;
    QVector<QVector<TextManualAlignment> > manualAlignmentRedo_;
    QPair<quint64, quint64> pendingManualAlignmentRange_;
    bool pendingManualAlignmentFromLeft_;
    bool manualAlignmentPending_;
    bool comparisonAvailable_;
    bool previewDocumentsLoaded_;
    bool overviewUsesPreviewLines_;
    bool synchronizingPreviewScroll_;
    bool inlineEditing_;
    bool applyingInlineDocument_;
    int currentDifference_;
    int previewFilter_;
};

#endif // TEXTCOMPAREDIALOG_H
