#ifndef TEXTCOMPAREDIALOG_INTERNAL_H
#define TEXTCOMPAREDIALOG_INTERNAL_H

#include "textcomparedialog.h"
#include "textaligncontroller.h"
#include "atomicdocumentwriter.h"
#include "textcodec.h"
#include "textfindbar.h"
#include "textsyntax.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "diffoverviewwidget.h"
#include "responsivecommandbar.h"
#include "settingsstore.h"
#include "workflowux.h"
#include "texteditfile.h"
#include "textreport.h"
#include "textwindowreader.h"
#include "textwraplayout.h"
#include "printbus.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QBrush>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QColor>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFocusEvent>
#include <QFormLayout>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeySequence>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QShortcut>
#include <QUuid>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSet>
#include <QShowEvent>
#include <QSizePolicy>
#include <QSpinBox>
#include <QSplitter>
#include <QTabBar>
#include <QStyle>
#include <QTableView>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextFormat>
#include <QTextOption>
#include <QSyntaxHighlighter>
#include <QTimer>
#include <QToolButton>
#include <QVariant>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif


namespace textcomparedialog_detail {

inline int differenceSectionCount(const QVector<textcompare::TextDifference>& differences,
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

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

#ifdef Q_OS_WIN
inline void setDwmColor(QWidget* widget, DWORD attribute, COLORREF color)
{
    if (!widget) return;
    typedef HRESULT (WINAPI *DwmSetWindowAttributeFunction)(
        HWND, DWORD, LPCVOID, DWORD);
    HMODULE library = LoadLibraryW(L"dwmapi.dll");
    if (!library) return;
    DwmSetWindowAttributeFunction function =
        reinterpret_cast<DwmSetWindowAttributeFunction>(
            GetProcAddress(library, "DwmSetWindowAttribute"));
    if (function) {
        function(reinterpret_cast<HWND>(widget->winId()), attribute,
                 &color, sizeof(color));
    }
    FreeLibrary(library);
}

inline void applyCaption(QWidget* widget)
{
    setDwmColor(widget, 35, RGB(240, 240, 240));
    setDwmColor(widget, 36, RGB(0, 0, 0));
    setDwmColor(widget, 34, RGB(192, 192, 192));
}
#endif

inline QString lineText(quint64 line)
{
    return line == 0 ? text("-") : QString::number(line);
}

inline QString offsetText(quint64 line, quint64 offset)
{
    return line == 0
        ? text("-")
        : text("0x") + QString::number(offset, 16).toUpper();
}

inline QString textFileKind(const QFileInfo& info)
{
    const QString suffix = info.suffix().toLower();
    if (suffix == QStringLiteral("pas")
        || suffix == QStringLiteral("dpr")
        || suffix == QStringLiteral("dpk")) {
        return QStringLiteral("Pascal Source");
    }
    if (suffix == QStringLiteral("cpp")
        || suffix == QStringLiteral("cxx")
        || suffix == QStringLiteral("cc")
        || suffix == QStringLiteral("c")
        || suffix == QStringLiteral("h")
        || suffix == QStringLiteral("hpp")
        || suffix == QStringLiteral("hxx")) {
        return QStringLiteral("C++ Source");
    }
    if (suffix == QStringLiteral("json")) {
        return QStringLiteral("JSON");
    }
    if (suffix == QStringLiteral("xml")) {
        return QStringLiteral("XML");
    }
    if (suffix == QStringLiteral("csv")
        || suffix == QStringLiteral("tsv")) {
        return QStringLiteral("Delimited Text");
    }
    return QStringLiteral("Text");
}

inline QByteArray metadataSample(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QByteArray();
    }
    return file.read(64 * 1024);
}

inline QString encodingText(const QByteArray& sample)
{
    textcodec::Encoding enc = textcodec::Encoding::Utf8;
    if (textcodec::detectEncoding(sample, &enc, nullptr, true)) {
        return textcodec::encodingName(enc);
    }
    return QStringLiteral("UTF-8");
}

inline QString lineEndingText(const QByteArray& sample)
{
    const QString decoded = textcodec::decodePreview(sample, true);
    bool hasCrLf = false;
    bool hasLf = false;
    bool hasCr = false;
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

inline QString bufferMetaText(const QString& content, bool fromClipboard)
{
    const int lines = content.isEmpty() ? 0 : content.count(QLatin1Char('\n')) + 1;
    const QString label = fromClipboard ? text("剪贴板") : text("内存文本");
    return text("%1 · %2 行 · %3 字符").arg(label).arg(lines).arg(content.size());
}

inline QString fileMetadataText(const QString& path)
{
    const QFileInfo info(path);
    if (path.trimmed().isEmpty()) {
        return text("未选择文件");
    }
    if (!info.exists()) {
        return text("文件不存在");
    }
    const QByteArray sample = metadataSample(path);
    return text("%1 · %2 字节 · %3 · %4 · %5")
        .arg(info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")))
        .arg(QLocale().toString(info.size()))
        .arg(textFileKind(info))
        .arg(encodingText(sample))
        .arg(lineEndingText(sample));
}

inline QString encodingCapsuleText(const QString& leftPath, const QString& rightPath)
{
    const QString leftEnc = (!leftPath.trimmed().isEmpty() && QFileInfo::exists(leftPath))
        ? encodingText(metadataSample(leftPath)) : QString();
    const QString rightEnc = (!rightPath.trimmed().isEmpty() && QFileInfo::exists(rightPath))
        ? encodingText(metadataSample(rightPath)) : QString();
    if (!leftEnc.isEmpty() && !rightEnc.isEmpty()) {
        return leftEnc == rightEnc ? leftEnc : (leftEnc + QStringLiteral(" / ") + rightEnc);
    }
    if (!leftEnc.isEmpty()) return leftEnc;
    if (!rightEnc.isEmpty()) return rightEnc;
    return QStringLiteral("UTF-8");
}

inline QStringList normalizedLines(const QString& value)
{
    QString normalized = value;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return normalized.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
}

inline QString boundedLineDetail(const QString& value)
{
    QString singleLine = value;
    singleLine.replace(QLatin1Char('\t'), QStringLiteral("    "));
    singleLine.replace(QLatin1Char('\r'), QLatin1Char(' '));
    singleLine.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return singleLine.size() <= 240
        ? singleLine
        : singleLine.left(239) + QChar(0x2026);
}

inline QString hexDetail(const QString& value)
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

inline AlignedTextPreview alignTextPreview(
    const QString& textA,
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

inline int sourceLineIndex(const QVector<quint64>& lines, quint64 sourceLine)
{
    return sourceLine == 0 ? -1 : lines.indexOf(sourceLine);
}

inline void addAlignGaps(AlignedTextPreview* preview,
                               bool leftSide,
                               int index,
                               int count)
{
    if (!preview || count <= 0 || index < 0) return;
    QStringList& display = leftSide ? preview->displayA : preview->displayB;
    QVector<quint64>& lines = leftSide ? preview->linesA : preview->linesB;
    QVector<int>& blocks = leftSide
        ? preview->differenceBlocksA : preview->differenceBlocksB;
    index = (std::min)(index, static_cast<int>(display.size()));
    for (int gap = 0; gap < count; ++gap) {
        display.insert(index, QString());
        lines.insert(index, 0);
    }
    for (int& block : blocks) {
        if (block >= index) block += count;
    }
}

inline bool applyManualAlignments(
    AlignedTextPreview* preview,
    const QVector<TextManualAlignment>& alignments)
{
    if (!preview || !preview->valid) return false;
    for (const TextManualAlignment& alignment : alignments) {
        if (alignment.kind == TextManualAlignment::AlignLines) {
            int startA = sourceLineIndex(preview->linesA, alignment.firstLineA);
            int startB = sourceLineIndex(preview->linesB, alignment.firstLineB);
            if (startA < 0 || startB < 0) return false;
            if (startA < startB) {
                addAlignGaps(preview, true, startA, startB - startA);
            } else if (startB < startA) {
                addAlignGaps(preview, false, startB, startA - startB);
            }

            const int endA = sourceLineIndex(preview->linesA, alignment.lastLineA);
            const int endB = sourceLineIndex(preview->linesB, alignment.lastLineB);
            if (endA < 0 || endB < 0) return false;
            const int resumeA = endA + 1;
            const int resumeB = endB + 1;
            if (resumeA < resumeB) {
                addAlignGaps(preview, true, resumeA, resumeB - resumeA);
            } else if (resumeB < resumeA) {
                addAlignGaps(preview, false, resumeB, resumeA - resumeB);
            }
            continue;
        }

        const bool isolateLeft = alignment.kind == TextManualAlignment::IsolateLeftLines;
        const QVector<quint64>& selectedLines = isolateLeft
            ? preview->linesA : preview->linesB;
        const quint64 firstLine = isolateLeft
            ? alignment.firstLineA : alignment.firstLineB;
        const quint64 lastLine = isolateLeft
            ? alignment.lastLineA : alignment.lastLineB;
        const int first = sourceLineIndex(selectedLines, firstLine);
        const int last = sourceLineIndex(selectedLines, lastLine);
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

const quint64 kMaximumPreviewBytes = 64ull * 1024ull * 1024ull;
const int kAutoRecompareMax = 4 * 1024 * 1024;


} // namespace textcomparedialog_detail

struct TextCompareUiCtx {
    QString leftPath;
    QString rightPath;
    bool embeddedMode = false;
    workflowux::ShellStatus* sessionStatusBar = nullptr;
    QLabel* leftPathLabel = nullptr;
    QLabel* rightPathLabel = nullptr;
    QWidget* pathContent = nullptr;
    ResponsiveCommandBar* controls = nullptr;
    QWidget* sessionAdvancedRow = nullptr;
    QHBoxLayout* advancedRow3 = nullptr;
    QWidget* sessionContent = nullptr;
    workflowux::CompareShellHeader* topArea = nullptr;
    QWidget* metadataPanel = nullptr;
    QVBoxLayout* topLayout = nullptr;
    std::function<void()> setTopHeight;
};

#include "textcomparedialog_preview.h"
#include "textcomparedialog_widgets.h"

#endif // TEXTCOMPAREDIALOG_INTERNAL_H
