#ifndef TEXTEDITCONTROLLER_H
#define TEXTEDITCONTROLLER_H

#include "textcomparer.h"
#include "texteditfile.h"
#include "textsessioncodec.h"

#include <QMap>
#include <QPair>
#include <QString>
#include <QVector>

class QLabel;
class QPushButton;
class QToolButton;
class QWidget;
class TextAlignController;
class TextFindBar;
class TextPreviewEdit;

class TextEditController {
public:
    TextEditController(TextPreviewEdit* leftPreview,
                       TextPreviewEdit* rightPreview,
                       TextAlignController* alignController);

    void setFindBar(TextFindBar* findBar) { findBar_ = findBar; }

    // Inline editing state
    bool inlineEditing() const { return inlineEditing_; }
    void setInlineEditing(bool editing) { inlineEditing_ = editing; }
    bool applyingInlineDocument() const { return applyingInlineDocument_; }
    void setApplyingInlineDocument(bool applying) { applyingInlineDocument_ = applying; }
    bool inlineRecomparePending() const { return inlineRecomparePending_; }
    void setInlineRecomparePending(bool pending) { inlineRecomparePending_ = pending; }
    bool previewReadOnlyFallback() const { return previewReadOnlyFallback_; }
    void setPreviewReadOnlyFallback(bool fallback) { previewReadOnlyFallback_ = fallback; }
    bool lastFocusedRight() const { return lastFocusedRight_; }
    void setLastFocusedRight(bool right) { lastFocusedRight_ = right; }
    bool hasInlineChanges() const;

    textedit::TextDocumentSnapshot& leftSnapshot() { return inlineLeftSnapshot_; }
    const textedit::TextDocumentSnapshot& leftSnapshot() const { return inlineLeftSnapshot_; }
    textedit::TextDocumentSnapshot& rightSnapshot() { return inlineRightSnapshot_; }
    const textedit::TextDocumentSnapshot& rightSnapshot() const { return inlineRightSnapshot_; }

    const QString& encodingOverride(bool rightSide) const
    {
        return rightSide ? rightEncodingOverride_ : leftEncodingOverride_;
    }
    void setEncodingOverride(bool rightSide, const QString& key)
    {
        (rightSide ? rightEncodingOverride_ : leftEncodingOverride_) = key;
    }
    void swapSides();

    TextPreviewEdit* focusedPreview() const;
    QPair<quint64, quint64> selectedRange(TextPreviewEdit* preview, bool previewLoaded) const;

    // Document loading & saving helpers
    bool loadPreviewSide(const QString& path,
                         const QString& overrideEnc,
                         textedit::TextDocumentSnapshot* snap);
    bool loadInlineDocuments(QWidget* owner,
                             const QString& leftPath,
                             const QString& rightPath,
                             QString* statusOut);
    void enterInlineBuffers(QWidget* propertyHost,
                            QPushButton* editButton,
                            QToolButton* startButton);
    void leaveInlineBuffers(QWidget* propertyHost,
                            QPushButton* editButton,
                            QToolButton* startButton);
    bool saveInlineTo(bool rightSide,
                      const QString& path,
                      QString* statusOut);
    bool saveInlineSide(QWidget* owner,
                        bool rightSide,
                        QString* targetPathOut,
                        QString* statusOut);
    bool saveInlineWithFormatDialog(QWidget* owner,
                                    bool rightSide,
                                    QString* targetPathOut,
                                    QString* statusOut);

    // Inline segment & line actions
    bool copyCurrentInlineSegment(const textcompare::TextDifference& diff,
                                  int blockA,
                                  int blockB,
                                  int currentInlineIndex,
                                  const textcompare::TextCompareOptions& options,
                                  bool leftToRight,
                                  QString* statusOut);
    bool editDetailLineDialog(QWidget* owner,
                              const textcompare::TextDifference& diff,
                              int blockA,
                              int blockB,
                              bool rightSide,
                              QString* statusOut);
    void goToLinePrompt(QWidget* owner, bool previewLoaded, QString* statusOut);

    // Bookmarks
    QVector<QPair<int, quint64>> textBookmarks() const;
    const QMap<int, quint64>& bookmarkMap() const { return textBookmarks_; }
    bool setTextBookmarks(const QVector<QPair<int, quint64>>& bookmarks);
    quint64 currentBookmarkLine(bool previewLoaded) const;
    bool toggleBookmark(int number, bool previewLoaded, QString* statusOut);
    bool toggleQuickBookmark(bool previewLoaded, QString* statusOut, quint64 explicitLine = 0);
    int stepBookmarkNumber(int delta, bool previewLoaded) const;
    bool clearBookmarks();
    void markBookmarks() const;

    // Manual alignments
    int manualAlignmentCount() const { return manualAlignments_.size(); }
    const QVector<TextManualAlignment>& manualAlignments() const { return manualAlignments_; }
    bool canUndoManualAlignment() const { return !manualAlignmentUndo_.isEmpty(); }
    bool canRedoManualAlignment() const { return !manualAlignmentRedo_.isEmpty(); }
    bool manualAlignmentPending() const { return manualAlignmentPending_; }
    QPair<quint64, quint64> pendingManualAlignmentRange() const { return pendingManualAlignmentRange_; }
    bool pendingManualAlignmentIsLeft() const { return pendingAlignLeft_; }
    void cancelPendingManualAlignment() { manualAlignmentPending_ = false; }
    void setManualAlignments(const QVector<TextManualAlignment>& alignments);
    bool beginManualAlignment(bool previewLoaded, QString* statusOut);
    bool completeManualAlignment(bool targetIsLeft, quint64 targetLine, bool* outApplied, QString* statusOut);
    bool isolateSelectedLines(bool previewLoaded, QString* statusOut);
    bool undoManualAlignment(QString* statusOut);
    bool redoManualAlignment(QString* statusOut);
    bool clearManualAlignments(QString* statusOut);
    void clearManualAlignmentState();
    void maybeClearAlignForCompare();
    bool shiftManualAlignmentsForEdit(bool rightSide, quint64 startLine, int lineDelta);
    void markAlign() const;

    // Find & replace
    void setDiffBlockSources(const QVector<int>* leftBlocks, const QVector<int>* rightBlocks)
    {
        diffBlocksLeft_ = leftBlocks;
        diffBlocksRight_ = rightBlocks;
    }
    void showFindBar(bool withReplace);
    void updateFindMatchSummary();
    void runFind(bool backwards);
    int runReplace(bool replaceAll, bool* outNeedsOpenEditor);

    // Patch helpers
    bool currentTextPairForPatch(const QString& leftPath,
                                 const QString& rightPath,
                                 QString* leftTextOut,
                                 QString* rightTextOut,
                                 QString* error) const;
    bool exportUnifiedPatchTo(const QString& patchPath,
                              const QString& leftPath,
                              const QString& rightPath,
                              int contextLines,
                              QString* error) const;
    bool applyUnifiedPatchFromText(const QString& patchText,
                                   const QString& targetPath,
                                   bool targetRightSide,
                                   bool reverse,
                                   QString* statusOut,
                                   QString* error);

private:
    TextPreviewEdit* leftPreview_ = nullptr;
    TextPreviewEdit* rightPreview_ = nullptr;
    TextAlignController* alignController_ = nullptr;
    TextFindBar* findBar_ = nullptr;
    const QVector<int>* diffBlocksLeft_ = nullptr;
    const QVector<int>* diffBlocksRight_ = nullptr;

    textedit::TextDocumentSnapshot inlineLeftSnapshot_;
    textedit::TextDocumentSnapshot inlineRightSnapshot_;
    QString leftEncodingOverride_;
    QString rightEncodingOverride_;
    bool inlineEditing_ = false;
    bool applyingInlineDocument_ = false;
    bool inlineRecomparePending_ = false;
    bool previewReadOnlyFallback_ = false;
    bool lastFocusedRight_ = false;

    QMap<int, quint64> textBookmarks_;
    QVector<TextManualAlignment> manualAlignments_;
    QVector<QVector<TextManualAlignment>> manualAlignmentUndo_;
    QVector<QVector<TextManualAlignment>> manualAlignmentRedo_;
    QPair<quint64, quint64> pendingManualAlignmentRange_;
    bool pendingAlignLeft_ = true;
    bool manualAlignmentPending_ = false;
    bool preserveManualAlignmentsOnNextCompare_ = false;
};

#endif // TEXTEDITCONTROLLER_H
