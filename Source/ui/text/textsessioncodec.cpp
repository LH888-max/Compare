#include "textsessioncodec.h"

#include "printbus.h"
#include "settingsstore.h"
#include "textalignmap.h"
#include "textcodec.h"
#include "textlexer.h"
#include "textpatchdialog.h"
#include "textreport.h"
#include "textrulepresetsdialog.h"
#include "workflowux.h"

#include <QAction>
#include <QActionGroup>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QToolButton>

#include <algorithm>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace textsessioncodec {

namespace {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QByteArray metadataSample(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QByteArray();
    return file.read(64 * 1024);
}

int sourceLineIndex(const QVector<quint64>& lines, quint64 sourceLine)
{
    return sourceLine == 0 ? -1 : lines.indexOf(sourceLine);
}

void addAlignGaps(AlignedTextPreview* preview, bool leftSide, int index, int count)
{
    if (!preview || count <= 0 || index < 0) return;
    QStringList& display = leftSide ? preview->displayA : preview->displayB;
    QVector<quint64>& lines = leftSide ? preview->linesA : preview->linesB;
    QVector<int>& blocks = leftSide ? preview->differenceBlocksA : preview->differenceBlocksB;
    index = (std::min)(index, static_cast<int>(display.size()));
    for (int gap = 0; gap < count; ++gap) {
        display.insert(index, QString());
        lines.insert(index, 0);
    }
    for (int& block : blocks) {
        if (block >= index) block += count;
    }
}

#ifdef Q_OS_WIN
void setDwmColor(QWidget* widget, DWORD attribute, COLORREF color)
{
    if (!widget) return;
    typedef HRESULT (WINAPI *DwmSetWindowAttributeFunction)(HWND, DWORD, LPCVOID, DWORD);
    HMODULE library = LoadLibraryW(L"dwmapi.dll");
    if (!library) return;
    DwmSetWindowAttributeFunction function =
        reinterpret_cast<DwmSetWindowAttributeFunction>(
            GetProcAddress(library, "DwmSetWindowAttribute"));
    if (function) {
        function(reinterpret_cast<HWND>(widget->winId()), attribute, &color, sizeof(color));
    }
    FreeLibrary(library);
}
#endif

} // namespace

QString lineText(quint64 line)
{
    return line == 0 ? text("-") : QString::number(line);
}

QString offsetText(quint64 line, quint64 offset)
{
    return line == 0 ? text("-") : text("0x") + QString::number(offset, 16).toUpper();
}

int differenceSectionCount(const QVector<textcompare::TextDifference>& differences,
                           const QVector<int>& blocksA,
                           const QVector<int>& blocksB)
{
    if (differences.isEmpty()) return 0;
    int sections = 1;
    for (int index = 1; index < differences.size(); ++index) {
        if (blocksA.value(index, -1) != blocksA.value(index - 1, -1) + 1
            || blocksB.value(index, -1) != blocksB.value(index - 1, -1) + 1) {
            ++sections;
        }
    }
    return sections;
}

QString textFileKind(const QFileInfo& info)
{
    const QString suffix = info.suffix().toLower();
    if (suffix == QStringLiteral("pas") || suffix == QStringLiteral("dpr") || suffix == QStringLiteral("dpk"))
        return QStringLiteral("Pascal Source");
    if (suffix == QStringLiteral("cpp") || suffix == QStringLiteral("cxx") || suffix == QStringLiteral("cc")
        || suffix == QStringLiteral("c") || suffix == QStringLiteral("h") || suffix == QStringLiteral("hpp")
        || suffix == QStringLiteral("hxx"))
        return QStringLiteral("C++ Source");
    if (suffix == QStringLiteral("json") || suffix == QStringLiteral("jsonc"))
        return suffix == QStringLiteral("jsonc") ? QStringLiteral("JSONC") : QStringLiteral("JSON");
    if (suffix == QStringLiteral("js") || suffix == QStringLiteral("mjs") || suffix == QStringLiteral("cjs")
        || suffix == QStringLiteral("ts") || suffix == QStringLiteral("tsx"))
        return QStringLiteral("JavaScript");
    if (suffix == QStringLiteral("docx")) return text("Word 文档");
    if (suffix == QStringLiteral("pdf")) return text("PDF 文档");
    if (suffix == QStringLiteral("xml")) return QStringLiteral("XML");
    if (suffix == QStringLiteral("csv") || suffix == QStringLiteral("tsv")) return QStringLiteral("Delimited Text");
    return QStringLiteral("Text");
}

QString encodingTextForPath(const QString& path, const QString& encodingOverride)
{
    if (!encodingOverride.trimmed().isEmpty()) {
        textcodec::Encoding forced = textcodec::Encoding::Utf8;
        if (textcodec::parseEncodingName(encodingOverride, &forced)) {
            return textcodec::encodingName(forced);
        }
    }
    if (textcompare::isDocumentTextPath(path)) return QStringLiteral("UTF-8");
    textcodec::Encoding enc = textcodec::Encoding::Utf8;
    bool isWin1252 = false;
    if (textcodec::detectFileEncoding(path, &enc, nullptr, &isWin1252) || isWin1252) {
        return textcodec::encodingName(enc);
    }
    return text("未知编码");
}

QString lineEndingText(const QByteArray& sample)
{
    const QString decoded = textcodec::decodePreview(sample, true);
    bool hasCrLf = false, hasLf = false, hasCr = false;
    for (int i = 0; i < decoded.size(); ++i) {
        const QChar ch = decoded.at(i);
        if (ch == QLatin1Char('\r')) {
            if (i + 1 < decoded.size() && decoded.at(i + 1) == QLatin1Char('\n')) {
                hasCrLf = true;
                ++i;
            } else {
                hasCr = true;
            }
        } else if (ch == QLatin1Char('\n')) {
            hasLf = true;
        }
    }
    const int kinds = (hasCrLf ? 1 : 0) + (hasLf ? 1 : 0) + (hasCr ? 1 : 0);
    if (kinds > 1) return QStringLiteral("Mixed");
    if (hasCrLf) return QStringLiteral("PC");
    if (hasLf) return QStringLiteral("Unix");
    if (hasCr) return QStringLiteral("Mac");
    return QStringLiteral("No EOL");
}

QString bufferMetaText(const QString& content, bool fromClipboard)
{
    const int lines = content.isEmpty() ? 0 : content.count(QLatin1Char('\n')) + 1;
    const QString label = fromClipboard ? text("剪贴板") : text("内存文本");
    return text("%1 · %2 行 · %3 字符").arg(label).arg(lines).arg(content.size());
}

QString fileMetadataText(const QString& path, const QString& encodingOverride)
{
    const QFileInfo info(path);
    if (path.trimmed().isEmpty()) return text("未选择文件");
    if (!info.exists()) return text("文件不存在");
    const QString encLabel = encodingTextForPath(path, encodingOverride);
    if (textcompare::isDocumentTextPath(path)) {
        return text("%1 · %2 字节 · %3 · %4")
            .arg(info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")))
            .arg(QLocale().toString(info.size()))
            .arg(textFileKind(info), encLabel);
    }
    return text("%1 · %2 字节 · %3 · %4 · %5")
        .arg(info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")))
        .arg(QLocale().toString(info.size()))
        .arg(textFileKind(info), encLabel, lineEndingText(metadataSample(path)));
}

QString rulerFormatText(const QString& path, const QString& encodingOverride)
{
    if (path.trimmed().isEmpty()) return text("默认文本");
    const textlexer::Language lang = textlexer::detectLanguage(path);
    const QString langLabel = (lang == textlexer::Language::Plain)
        ? textFileKind(QFileInfo(path))
        : textlexer::languageName(lang);
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) return langLabel;
    const QString sizeStr = QLocale().formattedDataSize(info.size(), 1, QLocale::DataSizeTraditionalFormat);
    const QString mtimeStr = info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    if (textcompare::isDocumentTextPath(path)) {
        return text("%1 · %2 · %3").arg(langLabel, sizeStr, mtimeStr);
    }
    return text("%1 · %2 · %3 · %4 · %5")
        .arg(langLabel, sizeStr, lineEndingText(metadataSample(path)),
             encodingTextForPath(path, encodingOverride), mtimeStr);
}

QString encodingCapsuleText(const QString& leftPath,
                            const QString& rightPath,
                            const QString& leftOverride,
                            const QString& rightOverride)
{
    const QString leftEnc = (!leftPath.trimmed().isEmpty() && QFileInfo::exists(leftPath))
        ? encodingTextForPath(leftPath, leftOverride) : QString();
    const QString rightEnc = (!rightPath.trimmed().isEmpty() && QFileInfo::exists(rightPath))
        ? encodingTextForPath(rightPath, rightOverride) : QString();
    if (!leftEnc.isEmpty() && !rightEnc.isEmpty()) {
        return leftEnc == rightEnc ? leftEnc : (leftEnc + QStringLiteral(" / ") + rightEnc);
    }
    if (!leftEnc.isEmpty()) return leftEnc;
    if (!rightEnc.isEmpty()) return rightEnc;
    return QStringLiteral("UTF-8");
}

QString truncateLongLinesForPreview(const QString& input, bool* truncatedOut, int maxLineChars)
{
    if (truncatedOut) *truncatedOut = false;
    if (input.size() <= maxLineChars) return input;
    bool hasLong = false;
    int run = 0;
    for (int i = 0; i < input.size(); ++i) {
        if (input.at(i) == QLatin1Char('\n')) run = 0;
        else if (++run > maxLineChars) { hasLong = true; break; }
    }
    if (!hasLong) return input;
    if (truncatedOut) *truncatedOut = true;
    QString out;
    out.reserve((std::min)(input.size(), static_cast<qsizetype>(256 * 1024)));
    qsizetype pos = 0;
    const qsizetype total = input.size();
    while (pos <= total) {
        const qsizetype nl = input.indexOf(QLatin1Char('\n'), pos);
        const bool hasNl = (nl >= 0);
        const qsizetype end = hasNl ? nl : total;
        const qsizetype len = end - pos;
        if (len > maxLineChars) {
            out.append(input.mid(pos, maxLineChars));
            out.append(text(" …（超长行，共 %1 字符，预览已截断）").arg(len));
        } else {
            out.append(input.mid(pos, len));
        }
        if (!hasNl) break;
        out.append(QLatin1Char('\n'));
        pos = nl + 1;
    }
    return out;
}

QString clipTooltipText(const QString& value, int maxChars)
{
    return value.size() <= maxChars ? value : (value.left(maxChars) + QChar(0x2026));
}

QString clipDetailLine(const QString& value, int maxChars)
{
    return value.size() <= maxChars ? value : (value.left(maxChars) + QChar(0x2026));
}

QString boundedLineDetail(const QString& value)
{
    QString s = value;
    s.replace(QLatin1Char('\t'), QStringLiteral("    "));
    s.replace(QLatin1Char('\r'), QLatin1Char(' '));
    s.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return s.size() <= 240 ? s : s.left(239) + QChar(0x2026);
}

QString hexDetail(const QString& value)
{
    const QByteArray bytes = value.toUtf8();
    const int visibleBytes = (std::min)(static_cast<int>(bytes.size()), 48);
    QStringList hexBytes;
    hexBytes.reserve(visibleBytes);
    for (int i = 0; i < visibleBytes; ++i) {
        hexBytes.append(QStringLiteral("%1").arg(
            static_cast<unsigned char>(bytes.at(i)), 2, 16, QLatin1Char('0')).toUpper());
    }
    QString result = hexBytes.join(QLatin1Char(' '));
    if (bytes.size() > visibleBytes) {
        result += text(" …（另有 %1 字节）").arg(bytes.size() - visibleBytes);
    }
    return result;
}

AlignedTextPreview alignTextPreview(const QString& textA,
                                    const QString& textB,
                                    const QVector<textcompare::TextDifference>& differences)
{
    AlignedTextPreview result;
    textcompare::TextAlignMap map;
    if (!map.buildDisplayTexts(textA, textB, differences, &result.textA, &result.textB)) {
        return result;
    }
    result.displayA = result.textA.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    result.displayB = result.textB.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    result.linesA = map.sourceLines(false);
    result.linesB = map.sourceLines(true);
    result.differenceBlocksA = map.differenceVisualRows(false);
    result.differenceBlocksB = map.differenceVisualRows(true);
    result.valid = map.isValid() && result.linesA.size() == result.linesB.size()
        && result.differenceBlocksA.size() == differences.size();
    return result;
}

bool applyManualAlignments(AlignedTextPreview* preview,
                           const QVector<TextManualAlignment>& alignments)
{
    if (!preview || !preview->valid) return false;
    for (const TextManualAlignment& alignment : alignments) {
        if (alignment.kind == TextManualAlignment::AlignLines) {
            const int startA = sourceLineIndex(preview->linesA, alignment.firstLineA);
            const int startB = sourceLineIndex(preview->linesB, alignment.firstLineB);
            if (startA < 0 || startB < 0) return false;
            if (startA < startB) addAlignGaps(preview, true, startA, startB - startA);
            else if (startB < startA) addAlignGaps(preview, false, startB, startA - startB);
            const int endA = sourceLineIndex(preview->linesA, alignment.lastLineA);
            const int endB = sourceLineIndex(preview->linesB, alignment.lastLineB);
            if (endA < 0 || endB < 0) return false;
            const int resumeA = endA + 1;
            const int resumeB = endB + 1;
            if (resumeA < resumeB) addAlignGaps(preview, true, resumeA, resumeB - resumeA);
            else if (resumeB < resumeA) addAlignGaps(preview, false, resumeB, resumeA - resumeB);
            continue;
        }
        const bool isolateLeft = alignment.kind == TextManualAlignment::IsolateLeftLines;
        const QVector<quint64>& selectedLines = isolateLeft ? preview->linesA : preview->linesB;
        const int first = sourceLineIndex(selectedLines, isolateLeft ? alignment.firstLineA : alignment.firstLineB);
        const int last = sourceLineIndex(selectedLines, isolateLeft ? alignment.lastLineA : alignment.lastLineB);
        if (first < 0 || last < first) return false;
        const int span = last - first + 1;
        addAlignGaps(preview, !isolateLeft, first, span);
        addAlignGaps(preview, isolateLeft, last + 1, span);
    }
    while (preview->displayA.size() < preview->displayB.size()) {
        addAlignGaps(preview, true, preview->displayA.size(), 1);
    }
    while (preview->displayB.size() < preview->displayA.size()) {
        addAlignGaps(preview, false, preview->displayB.size(), 1);
    }
    preview->textA = preview->displayA.join(QLatin1Char('\n'));
    preview->textB = preview->displayB.join(QLatin1Char('\n'));
    return preview->linesA.size() == preview->linesB.size();
}

bool manualAlignmentConflicts(const QVector<TextManualAlignment>& existingList,
                              const TextManualAlignment& alignment)
{
    const auto overlaps = [](quint64 fA, quint64 lA, quint64 fB, quint64 lB) {
        return fA != 0 && fB != 0 && fA <= lB && fB <= lA;
    };
    for (const TextManualAlignment& existing : existingList) {
        if (overlaps(alignment.firstLineA, alignment.lastLineA, existing.firstLineA, existing.lastLineA)
            || overlaps(alignment.firstLineB, alignment.lastLineB, existing.firstLineB, existing.lastLineB)) {
            return true;
        }
        if (alignment.kind == TextManualAlignment::AlignLines
            && existing.kind == TextManualAlignment::AlignLines) {
            const bool beforeA = alignment.lastLineA < existing.firstLineA;
            const bool beforeB = alignment.lastLineB < existing.firstLineB;
            const bool afterA = alignment.firstLineA > existing.lastLineA;
            const bool afterB = alignment.firstLineB > existing.lastLineB;
            if ((beforeA && !beforeB) || (afterA && !afterB)) return true;
        }
    }
    return false;
}

void applyDwmCaption(QWidget* widget)
{
#ifdef Q_OS_WIN
    setDwmColor(widget, 35, RGB(240, 240, 240));
    setDwmColor(widget, 36, RGB(0, 0, 0));
    setDwmColor(widget, 34, RGB(192, 192, 192));
#else
    Q_UNUSED(widget);
#endif
}

QJsonObject serializeWorkflowState(const texttask::TextSessionState& s,
                                   const QVector<TextManualAlignment>& manualAlignments,
                                   bool hasShowFileInfo,
                                   bool showFileInfo)
{
    const auto originName = [](texttask::TextInputOrigin origin) {
        switch (origin) {
        case texttask::TextInputOrigin::DirectPage: return QStringLiteral("direct-page");
        case texttask::TextInputOrigin::FileDrop: return QStringLiteral("file-drop");
        case texttask::TextInputOrigin::Unknown: break;
        }
        return QStringLiteral("unknown");
    };
    QJsonObject state;
    state.insert(QStringLiteral("textLeftPath"), s.leftPath);
    state.insert(QStringLiteral("textRightPath"), s.rightPath);
    state.insert(QStringLiteral("textIgnoreWhitespace"), s.options.ignoreWhitespace);
    state.insert(QStringLiteral("textIgnoreLeadWs"), s.options.ignoreLeadWs);
    state.insert(QStringLiteral("textIgnoreInnerWs"), s.options.ignoreInnerWs);
    state.insert(QStringLiteral("textIgnoreTrailWs"), s.options.ignoreTrailWs);
    state.insert(QStringLiteral("textIgnoreCase"), s.options.ignoreCase);
    state.insert(QStringLiteral("textCompareEol"), s.options.compareEol);
    state.insert(QStringLiteral("textIgnoreComments"), s.options.ignoreComments);
    state.insert(QStringLiteral("textIgnoreStrings"), s.options.ignoreStrings);
    state.insert(QStringLiteral("textIgnoreNumbers"), s.options.ignoreNumbers);
    state.insert(QStringLiteral("textIgnoreIdentifiers"), s.options.ignoreIdentifiers);
    state.insert(QStringLiteral("textIgnorePreprocessor"), s.options.ignorePreprocessor);
    state.insert(QStringLiteral("textOrphansImportant"), s.options.orphansImportant);
    state.insert(QStringLiteral("textHideMinor"), s.options.hideMinor);
    state.insert(QStringLiteral("textIgnoreRegex"), s.options.ignorePatterns.join(QStringLiteral("; ")));
    state.insert(QStringLiteral("textReplacementRules"), s.options.replacementRules.join(QStringLiteral("; ")));
    state.insert(QStringLiteral("textDetectMovedBlocks"), s.options.detectMovedBlocks);
    state.insert(QStringLiteral("textAlignMode"), textcompare::alignModeKey(s.options.alignMode));
    state.insert(QStringLiteral("textStructuredFormat"), textcompare::structuredFormatKey(s.options.structuredFormat));
    state.insert(QStringLiteral("textSkewTolerance"), s.options.skewTolerance);
    state.insert(QStringLiteral("textUseCloseness"), s.options.useCloseness);
    state.insert(QStringLiteral("textNeverAlignDiffs"), s.options.neverAlignDiffs);
    state.insert(QStringLiteral("textMaxDifferences"), static_cast<int>(s.options.maxDifferences));
    state.insert(QStringLiteral("textStopAtMaxDifferences"), s.options.stopAfterMaxDifferences);
    QJsonArray bookmarks;
    for (const QPair<int, quint64>& bm : s.bookmarks) {
        bookmarks.append(QJsonObject{{QStringLiteral("number"), bm.first},
                                     {QStringLiteral("line"), QString::number(bm.second)}});
    }
    state.insert(QStringLiteral("textBookmarks"), bookmarks);
    if (!manualAlignments.isEmpty()) {
        QJsonArray arr;
        for (const TextManualAlignment& a : manualAlignments) {
            const QString kindStr = a.kind == TextManualAlignment::IsolateLeftLines
                ? QStringLiteral("isolate-left")
                : (a.kind == TextManualAlignment::IsolateRightLines
                       ? QStringLiteral("isolate-right") : QStringLiteral("align"));
            arr.append(QJsonObject{{QStringLiteral("kind"), kindStr},
                                   {QStringLiteral("firstLineA"), QString::number(a.firstLineA)},
                                   {QStringLiteral("lastLineA"), QString::number(a.lastLineA)},
                                   {QStringLiteral("firstLineB"), QString::number(a.firstLineB)},
                                   {QStringLiteral("lastLineB"), QString::number(a.lastLineB)}});
        }
        state.insert(QStringLiteral("textManualAlignments"), arr);
    }
    state.insert(QStringLiteral("textLeftInputOrigin"), originName(s.leftInputOrigin));
    state.insert(QStringLiteral("textRightInputOrigin"), originName(s.rightInputOrigin));
    if (!s.options.leftEncodingOverride.isEmpty()) {
        state.insert(QStringLiteral("textLeftEncoding"), s.options.leftEncodingOverride);
    }
    if (!s.options.rightEncodingOverride.isEmpty()) {
        state.insert(QStringLiteral("textRightEncoding"), s.options.rightEncodingOverride);
    }
    if (hasShowFileInfo) {
        state.insert(QStringLiteral("textShowFileInfo"), showFileInfo);
    }
    return state;
}

bool parseWorkflowState(const QJsonObject& state,
                        texttask::TextSessionState* outState,
                        QVector<TextManualAlignment>* outAlignments,
                        bool* outHasShowFileInfo,
                        bool* outShowFileInfo,
                        QString* error)
{
    if (!outState) return false;
    const auto parseOrigin = [](const QJsonValue& value, texttask::TextInputOrigin* out) {
        if (!out || !value.isString()) return false;
        const QString raw = value.toString();
        if (raw == QLatin1String("unknown")) { *out = texttask::TextInputOrigin::Unknown; return true; }
        if (raw == QLatin1String("direct-page")) { *out = texttask::TextInputOrigin::DirectPage; return true; }
        if (raw == QLatin1String("file-drop")) { *out = texttask::TextInputOrigin::FileDrop; return true; }
        return false;
    };
    texttask::TextSessionState s;
    s.leftPath = state.value(QStringLiteral("textLeftPath")).toString();
    s.rightPath = state.value(QStringLiteral("textRightPath")).toString();
    s.options.ignoreWhitespace = state.value(QStringLiteral("textIgnoreWhitespace")).toBool();
    s.options.ignoreLeadWs = state.value(QStringLiteral("textIgnoreLeadWs")).toBool(false);
    s.options.ignoreInnerWs = state.value(QStringLiteral("textIgnoreInnerWs")).toBool(false);
    s.options.ignoreTrailWs = state.value(QStringLiteral("textIgnoreTrailWs")).toBool(false);
    s.options.ignoreCase = state.value(QStringLiteral("textIgnoreCase")).toBool();
    s.options.compareEol = state.value(QStringLiteral("textCompareEol")).toBool(false);
    s.options.ignoreComments = state.value(QStringLiteral("textIgnoreComments")).toBool(false);
    s.options.ignoreStrings = state.value(QStringLiteral("textIgnoreStrings")).toBool(false);
    s.options.ignoreNumbers = state.value(QStringLiteral("textIgnoreNumbers")).toBool(false);
    s.options.ignoreIdentifiers = state.value(QStringLiteral("textIgnoreIdentifiers")).toBool(false);
    s.options.ignorePreprocessor = state.value(QStringLiteral("textIgnorePreprocessor")).toBool(false);
    s.options.orphansImportant = state.value(QStringLiteral("textOrphansImportant")).toBool(true);
    s.options.hideMinor = state.value(QStringLiteral("textHideMinor")).toBool(false);
    for (const QString& part : state.value(QStringLiteral("textIgnoreRegex")).toString().split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) s.options.ignorePatterns.append(trimmed);
    }
    for (const QString& part : state.value(QStringLiteral("textReplacementRules")).toString().split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) s.options.replacementRules.append(trimmed);
    }
    s.options.detectMovedBlocks = state.value(QStringLiteral("textDetectMovedBlocks")).toBool(textcompare::TextCompareOptions().detectMovedBlocks);
    if (state.value(QStringLiteral("textAlignMode")).isString()) {
        s.options.alignMode = textcompare::parseAlignMode(state.value(QStringLiteral("textAlignMode")).toString());
    }
    if (state.value(QStringLiteral("textStructuredFormat")).isString()) {
        s.options.structuredFormat = textcompare::parseStructuredFormat(state.value(QStringLiteral("textStructuredFormat")).toString());
    }
    if (!state.value(QStringLiteral("textSkewTolerance")).isUndefined()) {
        s.options.skewTolerance = qBound(1, state.value(QStringLiteral("textSkewTolerance")).toInt(2000), 100000);
    }
    if (!state.value(QStringLiteral("textUseCloseness")).isUndefined()) {
        s.options.useCloseness = state.value(QStringLiteral("textUseCloseness")).toBool(true);
    }
    if (!state.value(QStringLiteral("textNeverAlignDiffs")).isUndefined()) {
        s.options.neverAlignDiffs = state.value(QStringLiteral("textNeverAlignDiffs")).toBool(false);
    }
    if (!state.value(QStringLiteral("textMaxDifferences")).isUndefined()) {
        s.options.maxDifferences = static_cast<quint64>(state.value(QStringLiteral("textMaxDifferences")).toInt(10000));
    }
    s.options.stopAfterMaxDifferences = state.value(QStringLiteral("textStopAtMaxDifferences")).toBool();
    const QJsonValue leftOriginVal = state.value(QStringLiteral("textLeftInputOrigin"));
    if (!leftOriginVal.isUndefined() && !parseOrigin(leftOriginVal, &s.leftInputOrigin)) {
        if (error) *error = text("工作区文本左侧输入来源无效。");
        return false;
    }
    const QJsonValue rightOriginVal = state.value(QStringLiteral("textRightInputOrigin"));
    if (!rightOriginVal.isUndefined() && !parseOrigin(rightOriginVal, &s.rightInputOrigin)) {
        if (error) *error = text("工作区文本右侧输入来源无效。");
        return false;
    }
    for (const QJsonValue& item : state.value(QStringLiteral("textBookmarks")).toArray()) {
        const QJsonObject obj = item.toObject();
        bool ok = false;
        const quint64 line = obj.value(QStringLiteral("line")).toString().toULongLong(&ok);
        const int number = obj.value(QStringLiteral("number")).toInt(-1);
        if (ok && number >= 0 && number <= 9 && line > 0) {
            s.bookmarks.append(qMakePair(number, line));
        }
    }
    if (!state.value(QStringLiteral("textLeftEncoding")).isUndefined()) {
        s.options.leftEncodingOverride = state.value(QStringLiteral("textLeftEncoding")).toString().trimmed();
    }
    if (!state.value(QStringLiteral("textRightEncoding")).isUndefined()) {
        s.options.rightEncodingOverride = state.value(QStringLiteral("textRightEncoding")).toString().trimmed();
    }
    if (outAlignments) {
        outAlignments->clear();
        for (const QJsonValue& item : state.value(QStringLiteral("textManualAlignments")).toArray()) {
            if (!item.isObject()) continue;
            const QJsonObject obj = item.toObject();
            const QString kindStr = obj.value(QStringLiteral("kind")).toString();
            TextManualAlignment a;
            if (kindStr == QLatin1String("align")) a.kind = TextManualAlignment::AlignLines;
            else if (kindStr == QLatin1String("isolate-left")) a.kind = TextManualAlignment::IsolateLeftLines;
            else if (kindStr == QLatin1String("isolate-right")) a.kind = TextManualAlignment::IsolateRightLines;
            else continue;
            bool ok1 = false, ok2 = false, ok3 = false, ok4 = false;
            a.firstLineA = obj.value(QStringLiteral("firstLineA")).toString().toULongLong(&ok1);
            a.lastLineA = obj.value(QStringLiteral("lastLineA")).toString().toULongLong(&ok2);
            a.firstLineB = obj.value(QStringLiteral("firstLineB")).toString().toULongLong(&ok3);
            a.lastLineB = obj.value(QStringLiteral("lastLineB")).toString().toULongLong(&ok4);
            if (ok1 && ok2 && ok3 && ok4) outAlignments->append(a);
        }
    }
    if (outHasShowFileInfo) *outHasShowFileInfo = state.value(QStringLiteral("textShowFileInfo")).isBool();
    if (outShowFileInfo && state.value(QStringLiteral("textShowFileInfo")).isBool()) {
        *outShowFileInfo = state.value(QStringLiteral("textShowFileInfo")).toBool();
    }
    *outState = s;
    return true;
}

QToolButton* buildEncodingMenuButton(
    QWidget* owner,
    QMenu* fileMenu,
    workflowux::ShellStatus* statusBar,
    const std::function<QString(int)>& currentOverrideForMask,
    const std::function<void(int, const QString&)>& onSelectOverride)
{
    auto* encodingButton = new QToolButton(owner);
    encodingButton->setObjectName(QStringLiteral("textEncodingButton"));
    encodingButton->setText(text("切换编码"));
    encodingButton->setAutoRaise(true);
    encodingButton->setPopupMode(QToolButton::InstantPopup);
    encodingButton->setProperty("statusBarControl", true);
    encodingButton->setToolTip(text("手动指定左侧或右侧文件的解码编码（如 GB18030 / Windows-1252 / UTF-8）"));
    encodingButton->setAccessibleName(text("切换文本编码"));

    auto* menu = new QMenu(encodingButton);
    menu->setObjectName(QStringLiteral("textEncodingMenu"));
    struct EncChoice { const char* label; const char* key; const char* tag; };
    static const EncChoice kChoices[] = {
        {"自动检测", "", "Auto"},
        {"UTF-8", "utf-8", "Utf8"},
        {"UTF-8 (BOM)", "utf-8-bom", "Utf8Bom"},
        {"GB18030 / GBK", "gb18030", "Gb18030"},
        {"Windows-1252 (Latin-1)", "windows-1252", "Win1252"},
        {"UTF-16 LE", "utf-16le", "Utf16Le"},
        {"UTF-16 BE", "utf-16be", "Utf16Be"},
    };
    const auto addSideMenu = [&](const char* title, int mask, const char* prefix) {
        QMenu* sub = menu->addMenu(text(title));
        auto* grp = new QActionGroup(sub);
        grp->setExclusive(true);
        for (const EncChoice& c : kChoices) {
            QAction* act = sub->addAction(text(c.label));
            act->setObjectName(QStringLiteral("textEncoding%1%2")
                                   .arg(QString::fromLatin1(prefix), QString::fromLatin1(c.tag)));
            act->setCheckable(true);
            act->setData(QString::fromLatin1(c.key));
            grp->addAction(act);
            QObject::connect(act, &QAction::triggered, owner, [onSelectOverride, mask, key = QString::fromLatin1(c.key)]() {
                if (onSelectOverride) onSelectOverride(mask, key);
            });
        }
        QObject::connect(sub, &QMenu::aboutToShow, owner, [sub, mask, currentOverrideForMask]() {
            const QString cur = currentOverrideForMask ? currentOverrideForMask(mask) : QString();
            for (QAction* act : sub->actions()) {
                act->setChecked(act->data().toString() == cur);
            }
        });
    };
    addSideMenu("左侧编码", 1, "Left");
    addSideMenu("右侧编码", 2, "Right");
    menu->addSeparator();
    for (const EncChoice& c : {kChoices[0], kChoices[1], kChoices[3], kChoices[4]}) {
        QAction* act = menu->addAction(text("双侧：%1").arg(text(c.label)));
        act->setObjectName(QStringLiteral("textEncodingBoth%1").arg(QString::fromLatin1(c.tag)));
        QObject::connect(act, &QAction::triggered, owner, [onSelectOverride, key = QString::fromLatin1(c.key)]() {
            if (onSelectOverride) onSelectOverride(3, key);
        });
    }
    encodingButton->setMenu(menu);
    if (statusBar) statusBar->addIndicator(encodingButton);
    if (fileMenu) {
        QAction* encMenuAct = fileMenu->addMenu(menu);
        encMenuAct->setText(text("重新解码（切换编码）"));
    }
    return encodingButton;
}

bool exportComparisonReport(QWidget* parent,
                            const QString& leftPath,
                            const QString& rightPath,
                            const textcompare::TextCompareOptions& options,
                            quint64 differencesFound,
                            bool maxDifferencesReached,
                            const QVector<textcompare::TextDifference>& differences,
                            QString* savedPathOut)
{
    QString selectedFilter;
    const QString path = QFileDialog::getSaveFileName(
        parent, text("导出文本比较报告"), text("text-comparison.html"),
        text("HTML 差异报告 (*.html *.htm);;CSV 文件 (*.csv)"), &selectedFilter);
    if (path.isEmpty()) return false;
    const bool isCsv = path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive);
    const bool isHtml = !isCsv && (path.endsWith(QStringLiteral(".html"), Qt::CaseInsensitive)
        || path.endsWith(QStringLiteral(".htm"), Qt::CaseInsensitive)
        || selectedFilter.contains(QStringLiteral("HTML")));
    QString error;
    const bool saved = isHtml
        ? textcompare::saveTextReportHtml(path, leftPath, rightPath, options,
                                          differencesFound, maxDifferencesReached, differences, &error)
        : textcompare::saveTextReportCsv(path, leftPath, rightPath, options,
                                         differencesFound, maxDifferencesReached, differences, &error);
    if (!saved) {
        QMessageBox::critical(parent, text("导出失败"), error);
        return false;
    }
    if (savedPathOut) *savedPathOut = path;
    return true;
}

bool exportPdfReport(const QString& path,
                     const QString& leftPath,
                     const QString& rightPath,
                     const textcompare::TextCompareOptions& options,
                     quint64 differencesFound,
                     bool maxDifferencesReached,
                     const QVector<textcompare::TextDifference>& differences,
                     QString* error)
{
    printbus::PrintJob job;
    job.title = text("文本比较报告");
    job.html = textcompare::buildTextReportHtml(
        leftPath, rightPath, options, differencesFound, maxDifferencesReached, differences);
    job.suggestedPdfName = QStringLiteral("Compare_Text_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void printPreviewReport(QWidget* parent,
                        const QString& leftPath,
                        const QString& rightPath,
                        const textcompare::TextCompareOptions& options,
                        quint64 differencesFound,
                        bool maxDifferencesReached,
                        const QVector<textcompare::TextDifference>& differences)
{
    printbus::PrintJob job;
    job.title = text("文本比较报告");
    job.html = textcompare::buildTextReportHtml(
        leftPath, rightPath, options, differencesFound, maxDifferencesReached, differences);
    job.suggestedPdfName = QStringLiteral("Compare_Text_Report.pdf");
    printbus::preview(parent, job);
}

bool promptExportPdfReport(QWidget* parent,
                           const QString& leftPath,
                           const QString& rightPath,
                           const textcompare::TextCompareOptions& options,
                           quint64 differencesFound,
                           bool maxDifferencesReached,
                           const QVector<textcompare::TextDifference>& differences,
                           QString* savedPathOut)
{
    printbus::PrintJob job;
    job.title = text("文本比较报告");
    job.html = textcompare::buildTextReportHtml(
        leftPath, rightPath, options, differencesFound, maxDifferencesReached, differences);
    job.suggestedPdfName = QStringLiteral("Compare_Text_Report.pdf");
    return printbus::promptExportPdf(parent, job, savedPathOut);
}

void setPathText(QComboBox* combo, const QString& path)
{
    if (!combo) return;
    combo->setEditText(path);
    if (combo->lineEdit()) combo->lineEdit()->setCursorPosition(0);
}

void loadPathHistory(QComboBox* combo, const QString& settingsKey)
{
    if (!combo) return;
    for (const QString& e : settingsstore::readFilterHistory(settingsKey)) {
        if (!e.trimmed().isEmpty() && combo->findText(e, Qt::MatchFixedString) < 0) {
            combo->addItem(e);
        }
    }
    combo->setCurrentIndex(-1);
}

void rememberPath(QComboBox* combo, const QString& path, const QString& settingsKey)
{
    if (!combo) return;
    const QString norm = path.trimmed();
    if (norm.isEmpty()) {
        setPathText(combo, norm);
        return;
    }
    {
        QSignalBlocker b(combo);
        const int ex = combo->findText(norm, Qt::MatchFixedString);
        if (ex >= 0) combo->removeItem(ex);
        while (combo->count() >= 12) combo->removeItem(combo->count() - 1);
        combo->insertItem(0, norm);
    }
    setPathText(combo, norm);
    QStringList items;
    for (int i = 0; i < combo->count(); ++i) {
        if (!combo->itemText(i).trimmed().isEmpty()) items.append(combo->itemText(i).trimmed());
    }
    settingsstore::writeFilterHistory(settingsKey, items);
}

bool openRulePresetsDialog(QWidget* parent,
                           const QString& leftPath,
                           const QString& rightPath,
                           QString* regexInOut,
                           bool* ignoreComments,
                           bool* ignoreStrings,
                           bool* ignoreNumbers,
                           bool* ignoreIdentifiers,
                           bool* ignorePreprocessor)
{
    TextRulePresetsDialog::GrammarImportanceConfig cfg{
        *ignoreComments, *ignoreStrings, *ignoreNumbers, *ignoreIdentifiers, *ignorePreprocessor
    };
    textlexer::Language lang = textlexer::detectLanguage(leftPath.trimmed());
    if (lang == textlexer::Language::Plain) lang = textlexer::detectLanguage(rightPath.trimmed());
    TextRulePresetsDialog dlg(*regexInOut, parent, cfg, lang);
    if (dlg.exec() != QDialog::Accepted) return false;
    const auto nextCfg = dlg.grammarConfig();
    *regexInOut = dlg.resultPatternString();
    *ignoreComments = nextCfg.ignoreComments;
    *ignoreStrings = nextCfg.ignoreStrings;
    *ignoreNumbers = nextCfg.ignoreNumbers;
    *ignoreIdentifiers = nextCfg.ignoreIdentifiers;
    *ignorePreprocessor = nextCfg.ignorePreprocessor;
    return true;
}

void openExportPatchDialog(QWidget* parent,
                           const QString& leftPath,
                           const QString& rightPath,
                           const QString& leftText,
                           const QString& rightText)
{
    TextPatchDialog dlg(TextPatchDialog::Mode::ExportPatch, leftPath, rightPath, leftText, rightText, parent);
    dlg.exec();
}

bool openApplyPatchDialog(QWidget* parent,
                          const QString& leftPath,
                          const QString& rightPath,
                          QString* appliedPathOut)
{
    TextPatchDialog dlg(TextPatchDialog::Mode::ApplyPatch, leftPath, rightPath, QString(), QString(), parent);
    if (dlg.exec() != QDialog::Accepted || !dlg.patchApplied()) return false;
    if (appliedPathOut) *appliedPathOut = dlg.appliedTargetPath();
    return true;
}

QPair<int, int> sectionSpan(int currentRow,
                            const QVector<int>& blockA,
                            const QVector<int>& blockB)
{
    const int n = blockA.size();
    if (currentRow < 0 || currentRow >= n) return qMakePair(-1, 0);
    int first = currentRow, last = currentRow;
    while (first > 0
           && blockA.value(first, -1) == blockA.value(first - 1, -1) + 1
           && blockB.value(first, -1) == blockB.value(first - 1, -1) + 1) --first;
    while (last + 1 < n
           && blockA.value(last + 1, -1) == blockA.value(last, -1) + 1
           && blockB.value(last + 1, -1) == blockB.value(last, -1) + 1) ++last;
    return qMakePair(first, last - first + 1);
}

bool validateDropPaths(const QStringList& paths,
                       bool inlineEditing,
                       bool inlineDirty,
                       QString* statusOut)
{
    if (paths.isEmpty() || paths.size() > 2) return false;
    const bool pair = paths.size() == 2;
    if (QFileInfo(paths.first()).isDir() || QFileInfo(paths.last()).isDir()) {
        if (statusOut) {
            *statusOut = (pair && QFileInfo(paths.first()).isDir() != QFileInfo(paths.last()).isDir())
                ? text("拖放的两个项目必须同为文件或同为文件夹。")
                : text("文本比较只接收文件，不能用文件夹替换文本输入。");
        }
        return false;
    }
    if (inlineEditing && inlineDirty) {
        if (statusOut) *statusOut = text("当前处于编辑模式且有未保存修改，不能直接替换输入。");
        return false;
    }
    return true;
}

} // namespace textsessioncodec
