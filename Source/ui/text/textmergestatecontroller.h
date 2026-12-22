#ifndef TEXTMERGESTATECONTROLLER_H
#define TEXTMERGESTATECONTROLLER_H

#include "atomicdocumentwriter.h"
#include "textcodec.h"
#include "textmerger.h"

#include <QByteArray>
#include <QJsonObject>
#include <QPair>
#include <QString>
#include <QTextCursor>
#include <QVector>

class MergeCodeEdit;
class QTextDocument;

enum class MergeConflictChoice {
    UseBase,
    UseLeft,
    UseRight,
    UseBoth,
    UseBothRightFirst
};

struct MergeTrackedConflict {
    textmerge::TextMergeConflict data;
    int startPos = 0;
    int endPos = 0;
    bool active = true;
};

struct MergeTrackedSection {
    textmerge::TextMergeSection data;
    int startPos = 0;
    int endPos = 0;
    MergeConflictChoice lastChoice = MergeConflictChoice::UseLeft;
    bool hasManualChoice = false;
};

struct MergeApplyResult {
    bool applied = false;
    bool allResolved = false;
    bool wasActiveConflict = false;
    bool needsReselect = false;
    QString statusMessage;
    QTextCursor updatedCursor;
};

class TextMergeStateController {
public:
    static bool hasConflictMarker(const QByteArray& data);
    static QString normalizeNewlinesToLf(const QByteArray& utf8);
    static bool rangeContainsConflictMarkers(QTextDocument* doc, int startPos, int endPos);
    static QVector<QPair<int, int>> scanConflictMarkerRanges(QTextDocument* doc);
    static bool parseConflictMarkerBlock(const QString& blockText,
                                         QString* leftBody,
                                         QString* baseBody,
                                         QString* rightBody,
                                         bool* hasBaseMarker);
    static int effectiveDocumentLineCount(const QTextDocument* doc);
    static bool textMatchesNormalized(const QString& curText, const QString& expectedNorm);
    static QString choiceDisplayName(MergeConflictChoice choice);
    QJsonObject buildSessionState(const QString& basePath,
                                  const QString& leftPath,
                                  const QString& rightPath,
                                  bool ignoreWs,
                                  bool ignoreCase,
                                  bool ignoreComments,
                                  int lookahead) const;
    static textmerge::TextMergeResult runMergeWorker(
        const QString& basePath,
        const QString& leftPath,
        const QString& rightPath,
        const textmerge::TextMergeOptions& options,
        const std::atomic_bool& canceled,
        const std::function<void(int, int, const QString&)>& report);
    static QString confirmUnsavedMerge(QWidget* parent,
                                       const QString& title,
                                       const QString& message,
                                       int* choiceOut);
    static QString decodeSourcePreviewFile(const QString& filePath, bool* ok);
    MergeConflictChoice resolveGutterClickChoice(int sectionIndex, int column, bool hasBase) const;

    QByteArray buildChoiceReplacement(const QByteArray& baseTxt,
                                      const QByteArray& leftTxt,
                                      const QByteArray& rightTxt,
                                      MergeConflictChoice choice) const;

    void clearAll();
    void setMergeMetadata(textcodec::Encoding encoding,
                          bool bom,
                          const QByteArray& lineEnding,
                          const QVector<textmerge::TextMergeSection>& sections,
                          const textmerge::TextMergeSummary& summary);
    void applyMergeCompleted(const QByteArray& mergedText,
                             const QVector<textmerge::TextMergeConflict>& conflicts,
                             QTextDocument* doc);

    void onOutputContentsChange(QTextDocument* doc, int position, int charsRemoved, int charsAdded);
    void syncConflictsAfterEdit(QTextDocument* doc);
    void syncSectionsAfterEdit(QTextDocument* doc);

    MergeApplyResult applyConflictChoice(QTextDocument* doc,
                                         bool hasBase,
                                         MergeConflictChoice choice);
    MergeApplyResult applySectionChoice(QTextDocument* doc,
                                        bool hasBase,
                                        int sectionIndex,
                                        MergeConflictChoice choice);
    MergeApplyResult adoptSnippet(QTextDocument* doc,
                                  const QTextCursor& outputCursor,
                                  const QString& snippet,
                                  bool rightSide);

    bool addAnchor(bool twoWay,
                   bool rightSide,
                   quint64 firstMaxLines,
                   quint64 secondMaxLines,
                   quint64 baseLine,
                   quint64 sideLine,
                   QString* statusOut,
                   QString* errorOut);
    bool undoAnchor(QString* statusOut);
    void clearAnchors();

    bool setOutputPath(const QString& path);
    bool commitSavedText(const QString& path,
                         const QString& textToSave,
                         const QByteArray& utf8Check,
                         QString* errorOut);

    bool hasUnsavedChanges(const QTextDocument* doc) const;
    bool consumeDirtyChange(const QTextDocument* doc, bool* outDirty);
    QString buildSummaryText() const;

    const QByteArray& originalMergedText() const { return originalMergedText_; }
    textcodec::Encoding detectedEncoding() const { return detectedEncoding_; }
    bool detectedBom() const { return detectedBom_; }
    const QByteArray& detectedLineEnding() const { return detectedLineEnding_; }
    const QVector<textmerge::TextMergeConflict>& conflicts() const { return conflicts_; }
    const QVector<textmerge::TextMergeSection>& sections() const { return sections_; }
    const textmerge::TextMergeSummary& mergeSummary() const { return mergeSummary_; }
    const QVector<MergeTrackedConflict>& trackedConflicts() const { return trackedConflicts_; }
    const QVector<MergeTrackedSection>& trackedSections() const { return trackedSections_; }
    const QVector<int>& activeConflictIndices() const { return activeConflictIndices_; }
    const QVector<textmerge::MergeAnchor>& anchors() const { return anchors_; }
    bool canUndoAnchor() const { return !anchorUndo_.isEmpty(); }
    int anchorCount() const { return anchors_.size(); }

    int currentConflict() const { return currentConflict_; }
    void setCurrentConflict(int index) { currentConflict_ = index; }
    bool conflictNavigationValid() const { return conflictNavigationValid_; }
    bool choicesModified() const { return choicesModified_; }
    bool updatingOutput() const { return updatingOutput_; }
    void setUpdatingOutput(bool updating) { updatingOutput_ = updating; }

    const QString& outputPath() const { return outputPath_; }
    bool hasSourceConflictHighlight() const { return hasSourceConflictHighlight_; }
    const textmerge::TextMergeConflict& highlightedConflict() const { return highlightedConflict_; }
    void setSourceConflictHighlight(const textmerge::TextMergeConflict& conflict);
    void clearSourceConflictHighlight();

private:
    QByteArray originalMergedText_;
    textcodec::Encoding detectedEncoding_ = textcodec::Encoding::Utf8;
    bool detectedBom_ = false;
    QByteArray detectedLineEnding_ = QByteArray("\n");
    QVector<textmerge::TextMergeConflict> conflicts_;
    QVector<textmerge::TextMergeSection> sections_;
    textmerge::TextMergeSummary mergeSummary_;
    QVector<MergeTrackedConflict> trackedConflicts_;
    QVector<MergeTrackedSection> trackedSections_;
    QVector<int> activeConflictIndices_;
    QVector<textmerge::MergeAnchor> anchors_;
    QVector<QVector<textmerge::MergeAnchor>> anchorUndo_;
    int currentConflict_ = -1;
    bool conflictNavigationValid_ = false;
    bool choicesModified_ = false;
    bool lastDirty_ = false;
    bool updatingOutput_ = false;
    bool hasSourceConflictHighlight_ = false;
    textmerge::TextMergeConflict highlightedConflict_;
    QString outputPath_;
    atomicwriter::FileSnapshot outputSnapshot_;
};

#endif // TEXTMERGESTATECONTROLLER_H
