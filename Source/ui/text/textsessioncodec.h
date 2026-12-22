#ifndef TEXTSESSIONCODEC_H
#define TEXTSESSIONCODEC_H

#include "textcomparer.h"
#include "texttask.h"

#include <QJsonObject>
#include <QString>
#include <QVector>

class QComboBox;
class QFileInfo;
class QMenu;
class QToolButton;
class QWidget;
namespace workflowux {
class ShellStatus;
}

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

struct AlignedTextPreview {
    QStringList displayA;
    QStringList displayB;
    QString textA;
    QString textB;
    QVector<quint64> linesA;
    QVector<quint64> linesB;
    QVector<int> differenceBlocksA;
    QVector<int> differenceBlocksB;
    bool valid = false;
};

namespace textsessioncodec {

constexpr quint64 kMaximumPreviewBytes = 64ull * 1024ull * 1024ull;
constexpr int kAutoRecompareMax = 4 * 1024 * 1024;

QString lineText(quint64 line);
QString offsetText(quint64 line, quint64 offset);
int differenceSectionCount(const QVector<textcompare::TextDifference>& differences,
                           const QVector<int>& blocksA,
                           const QVector<int>& blocksB);
QString textFileKind(const QFileInfo& info);
QString encodingTextForPath(const QString& path,
                            const QString& encodingOverride = QString());
QString lineEndingText(const QByteArray& sample);
QString bufferMetaText(const QString& content, bool fromClipboard);
QString fileMetadataText(const QString& path,
                         const QString& encodingOverride = QString());
QString rulerFormatText(const QString& path,
                        const QString& encodingOverride = QString());
QString encodingCapsuleText(const QString& leftPath,
                            const QString& rightPath,
                            const QString& leftOverride = QString(),
                            const QString& rightOverride = QString());
QString truncateLongLinesForPreview(const QString& input,
                                    bool* truncatedOut,
                                    int maxLineChars = 16384);
QString clipTooltipText(const QString& value, int maxChars = 512);
QString clipDetailLine(const QString& value, int maxChars = 4096);
QString boundedLineDetail(const QString& value);
QString hexDetail(const QString& value);

AlignedTextPreview alignTextPreview(
    const QString& textA,
    const QString& textB,
    const QVector<textcompare::TextDifference>& differences);
bool applyManualAlignments(AlignedTextPreview* preview,
                           const QVector<TextManualAlignment>& alignments);
bool manualAlignmentConflicts(const QVector<TextManualAlignment>& existing,
                              const TextManualAlignment& candidate);

void applyDwmCaption(QWidget* widget);

QJsonObject serializeWorkflowState(const texttask::TextSessionState& s,
                                   const QVector<TextManualAlignment>& manualAlignments,
                                   bool hasShowFileInfo,
                                   bool showFileInfo);
bool parseWorkflowState(const QJsonObject& state,
                        texttask::TextSessionState* outState,
                        QVector<TextManualAlignment>* outAlignments,
                        bool* outHasShowFileInfo,
                        bool* outShowFileInfo,
                        QString* error);

QToolButton* buildEncodingMenuButton(
    QWidget* owner,
    QMenu* fileMenu,
    workflowux::ShellStatus* statusBar,
    const std::function<QString(int)>& currentOverrideForMask,
    const std::function<void(int, const QString&)>& onSelectOverride);

bool exportComparisonReport(QWidget* parent,
                            const QString& leftPath,
                            const QString& rightPath,
                            const textcompare::TextCompareOptions& options,
                            quint64 differencesFound,
                            bool maxDifferencesReached,
                            const QVector<textcompare::TextDifference>& differences,
                            QString* savedPathOut);
bool exportPdfReport(const QString& path,
                     const QString& leftPath,
                     const QString& rightPath,
                     const textcompare::TextCompareOptions& options,
                     quint64 differencesFound,
                     bool maxDifferencesReached,
                     const QVector<textcompare::TextDifference>& differences,
                     QString* error);
void printPreviewReport(QWidget* parent,
                        const QString& leftPath,
                        const QString& rightPath,
                        const textcompare::TextCompareOptions& options,
                        quint64 differencesFound,
                        bool maxDifferencesReached,
                        const QVector<textcompare::TextDifference>& differences);
bool promptExportPdfReport(QWidget* parent,
                           const QString& leftPath,
                           const QString& rightPath,
                           const textcompare::TextCompareOptions& options,
                           quint64 differencesFound,
                           bool maxDifferencesReached,
                           const QVector<textcompare::TextDifference>& differences,
                           QString* savedPathOut);

void loadPathHistory(QComboBox* combo, const QString& settingsKey);
void rememberPath(QComboBox* combo, const QString& path, const QString& settingsKey);
void setPathText(QComboBox* combo, const QString& path);
bool openRulePresetsDialog(QWidget* parent,
                           const QString& leftPath,
                           const QString& rightPath,
                           QString* regexInOut,
                           bool* ignoreComments,
                           bool* ignoreStrings,
                           bool* ignoreNumbers,
                           bool* ignoreIdentifiers,
                           bool* ignorePreprocessor);
void openExportPatchDialog(QWidget* parent,
                           const QString& leftPath,
                           const QString& rightPath,
                           const QString& leftText,
                           const QString& rightText);
bool openApplyPatchDialog(QWidget* parent,
                          const QString& leftPath,
                          const QString& rightPath,
                          QString* appliedPathOut);
QPair<int, int> sectionSpan(int currentRow,
                            const QVector<int>& blockA,
                            const QVector<int>& blockB);
bool validateDropPaths(const QStringList& paths,
                       bool inlineEditing,
                       bool inlineDirty,
                       QString* statusOut);

} // namespace textsessioncodec

#endif // TEXTSESSIONCODEC_H
