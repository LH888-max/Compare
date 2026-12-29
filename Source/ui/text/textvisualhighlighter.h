#ifndef TEXTVISUALHIGHLIGHTER_H
#define TEXTVISUALHIGHLIGHTER_H

#include "textcomparer.h"
#include "texteditfile.h"

#include <QHash>
#include <QPair>
#include <QVector>
#include <functional>
#include <optional>
#include "textlexer.h"

class DiffOverviewWidget;
class QAction;
class QFrame;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QToolButton;
class TextAlignController;
class TextDetailBar;
class TextDiffGutter;
class TextPreviewEdit;
class TextSyntaxHighlighter;
struct AlignedTextPreview;

struct TextVisualWidgets {
    TextPreviewEdit* leftPreview = nullptr;
    TextPreviewEdit* rightPreview = nullptr;
    DiffOverviewWidget* overview = nullptr;
    TextDiffGutter* gutter = nullptr;
    QLabel* differenceDetailLabel = nullptr;
    QLabel* leftLineDetailLabel = nullptr;
    QLabel* rightLineDetailLabel = nullptr;
    QLabel* leftRulerLabel = nullptr;
    QLabel* rightRulerLabel = nullptr;
    QWidget* leftRulerWidget = nullptr;
    QWidget* rightRulerWidget = nullptr;
    QLabel* leftRulerFormatLabel = nullptr;
    QLabel* rightRulerFormatLabel = nullptr;
    QPlainTextEdit* detailAlignView = nullptr;
    TextDetailBar* detailBar = nullptr;
    QFrame* detailArea = nullptr;
    QToolButton* prevInlineDiffButton = nullptr;
    QToolButton* nextInlineDiffButton = nullptr;
    QToolButton* copyInlineLeftToRightButton = nullptr;
    QToolButton* copyInlineRightToLeftButton = nullptr;
    QToolButton* editDetailLeftButton = nullptr;
    QToolButton* editDetailRightButton = nullptr;
    QLabel* inlineDiffPosLabel = nullptr;
    QAction* prevInlineDiffAction = nullptr;
    QAction* nextInlineDiffAction = nullptr;
    QAction* hexDetailsAction = nullptr;
    QAction* alignmentDetailsAction = nullptr;
    QAction* wordWrapAction = nullptr;
};

class TextVisualHighlighter {
public:
    explicit TextVisualHighlighter(const TextVisualWidgets& widgets);

    const TextVisualWidgets& widgets() const { return w_; }
    void setRulerFormats(const QString& leftFmt, const QString& rightFmt);
    void setRulerCursor(bool rightSide, quint64 line, int col);
    void setRulersVisible(bool visible);
    void initSyntaxHighlighters();
    void setSyntaxPaths(const QString& leftPath, const QString& rightPath);
    void sniffSyntaxFromBuffers(const QString& leftContent, const QString& rightContent);
    void setSyntaxLanguageOverride(bool rightSide, std::optional<textlexer::Language> lang);
    textlexer::Language syntaxLanguage(bool rightSide) const;
    void setHighlightingEnabled(bool enabled);
    void rehighlightAll();
    void scheduleThemeRehighlight();

    void invalidateInlineDiffCache();
    void invalidateInlineDiffRange(int startRow, int oldEnd, int newEnd);
    void setOverviewUsesPreviewLines(bool usesPreviewLines) { overviewUsesPreviewLines_ = usesPreviewLines; }
    bool overviewUsesPreviewLines() const { return overviewUsesPreviewLines_; }

    int inlineSegmentCount() const;
    int currentInlineIndex() const { return currentInlineIndex_; }
    void setCurrentInlineIndex(int idx) { currentInlineIndex_ = idx; }

    void syncLineEndings(const textedit::TextDocumentSnapshot& leftSnap,
                         const textedit::TextDocumentSnapshot& rightSnap);
    void syncSoftWrapHeights();
    void syncWrappedVerticalScroll(TextPreviewEdit* src, TextPreviewEdit* dst);

    void updateOverviewFromDifferences(const QVector<textcompare::TextDifference>& differences,
                                       const QVector<int>& blockA,
                                       const QVector<int>& blockB,
                                       bool previewLoaded,
                                       const QString& leftPath,
                                       const QString& rightPath);
    void updateOverviewViewport(bool previewLoaded);

    void applyPreviewFilter(int filter,
                            const QVector<textcompare::TextDifference>& differences,
                            const QVector<int>& blockA,
                            const QVector<int>& blockB,
                            bool previewLoaded,
                            int currentDifference,
                            int largeTargetA,
                            int largeTargetB,
                            bool* applyingFlag);

    void setLineDetails(int row,
                        const QVector<textcompare::TextDifference>& differences,
                        const QVector<int>& blockA,
                        const QVector<int>& blockB,
                        const textcompare::TextCompareOptions& options,
                        bool previewLoaded,
                        bool inlineEditing,
                        bool running);

    void updateInlineNavControls(int currentRow,
                                 const QVector<textcompare::TextDifference>& differences,
                                 bool previewLoaded,
                                 bool inlineEditing,
                                 bool running);

    void applyDifferenceHighlights(int row,
                                   bool moveCursor,
                                   const QVector<textcompare::TextDifference>& differences,
                                   const QVector<int>& blockA,
                                   const QVector<int>& blockB,
                                   const textcompare::TextCompareOptions& options,
                                   bool previewLoaded,
                                   bool inlineEditing,
                                   bool running,
                                   int largeTargetA,
                                   int largeTargetB,
                                   TextAlignController* alignController,
                                   bool* navigatingFlag);

    void focusCurrentInlineSegment(int currentRow,
                                   const QVector<textcompare::TextDifference>& differences,
                                   const QVector<int>& blockA,
                                   const QVector<int>& blockB,
                                   bool previewLoaded,
                                   bool inlineEditing,
                                   bool running,
                                   int largeTargetA,
                                   int largeTargetB);

    void updateCopyMarkers(const QVector<textcompare::TextDifference>& differences,
                           const QVector<int>& blockA,
                           const QVector<int>& blockB,
                           bool comparisonAvailable,
                           bool previewLoaded,
                           bool maxDiffReached,
                           bool running,
                           bool inlinePending,
                           bool inlineEditing);

    void mapDiffLinear(const QVector<textcompare::TextDifference>& differences,
                       QVector<int>* blockA,
                       QVector<int>* blockB);
    void populateAlignedPreview(const QString& displayLeft,
                                const QString& displayRight,
                                const QVector<textcompare::TextDifference>& differences,
                                bool maxDifferencesReached,
                                QVector<int>* blockA,
                                QVector<int>* blockB);
    void applyPrecomputedAlignedPreview(const QString& displayLeft,
                                        const QString& displayRight,
                                        const AlignedTextPreview& aligned,
                                        const QVector<int>& preBlockA,
                                        const QVector<int>& preBlockB,
                                        const QVector<textcompare::TextDifference>& differences,
                                        QVector<int>* blockA,
                                        QVector<int>* blockB);
    void updateComparisonStatus(QLabel* iconLabel,
                                QLabel* statusLabel,
                                QLabel* stateLabel,
                                QLabel* timeLabel,
                                QLabel* editModeLabel,
                                bool equal,
                                bool maxDiffReached,
                                bool stopAtMax,
                                int sectionCount,
                                quint64 differencesFound,
                                const QVector<textcompare::TextDifference>& differences,
                                double elapsedSec,
                                bool autoLive,
                                const QString& notice);
    void updateInlineStatus(QLabel* iconLabel,
                            QLabel* statusLabel,
                            QLabel* stateLabel,
                            QLabel* timeLabel,
                            bool equal,
                            quint64 diffFound,
                            const QVector<textcompare::TextDifference>& differences);
    void updateCopyActionTooltips(QToolButton* copyBtn,
                                  QAction* toRight,
                                  QAction* toLeft,
                                  int sectionLen,
                                  bool maxDiffReached,
                                  bool previewLoaded,
                                  bool inlineEditing);
    void updateTaskProgress(QProgressBar* bar,
                            QLabel* statusLabel,
                            QLabel* timeLabel,
                            quint64 done,
                            quint64 total,
                            quint64 diffsFound,
                            double elapsedSec);
    void updateTaskStopped(QLabel* iconLabel,
                           QLabel* statusLabel,
                           QLabel* stateLabel,
                           QLabel* timeLabel,
                           bool canceled,
                           const QString& error,
                           double elapsedSec);
    void bindPreviewScrollAndFold(QWidget* owner,
                                  const bool* previewLoaded,
                                  bool* syncFlag,
                                  const std::function<void()>& onWrapSync,
                                  const std::function<void()>& onRefreshHighlights);
    bool scrollToPreviewLine(quint64 lineOffset, bool previewLoaded);

private:
    TextVisualWidgets w_;
    TextSyntaxHighlighter* leftSyntax_ = nullptr;
    TextSyntaxHighlighter* rightSyntax_ = nullptr;
    QHash<int, textcompare::InlineDifference> inlineDiffCache_;
    QVector<quint8> sourceLineEndingsLeft_;
    QVector<quint8> sourceLineEndingsRight_;
    textcompare::InlineDifference currentInlineDiff_;
    int currentInlineIndex_ = -1;
    int lastWrapScrollVal_ = 0;
    bool overviewUsesPreviewLines_ = false;
};

#endif // TEXTVISUALHIGHLIGHTER_H
