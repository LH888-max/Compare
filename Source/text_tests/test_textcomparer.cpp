#include "textcomparer.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    const QString leftPath = directory.filePath(QStringLiteral("left.txt"));
    const QString rightPath = directory.filePath(QStringLiteral("right.txt"));
    int failures = 0;

    failures += !require(writeFile(leftPath, QByteArray("alpha\nbeta\n"))
                         && writeFile(rightPath, QByteArray("alpha\nbeta\n")),
                         "equal fixtures should be written");
    QVector<textcompare::TextProgress> progress;
    textcompare::TextCompareResult result = textcompare::compareTextFiles(
        leftPath,
        rightPath,
        textcompare::TextCompareOptions(),
        textcompare::CancelCallback(),
        [&progress](const textcompare::TextProgress& value) { progress.append(value); });
    failures += !require(result.ok && result.equal && result.differences.isEmpty(),
                         "equal UTF-8 files should compare equal");
    failures += !require(!progress.isEmpty()
                         && progress.last().bytesReadA == progress.last().sizeA
                         && progress.last().bytesReadB == progress.last().sizeB,
                         "complete comparison progress should reach both file sizes");

    failures += !require(writeFile(leftPath, QByteArray("alpha\ninserted\nbeta\n"))
                         && writeFile(rightPath, QByteArray("alpha\nbeta\n")),
                         "left insertion fixtures should be written");
    result = textcompare::compareTextFiles(leftPath, rightPath);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().kind == textcompare::LeftOnly
                         && result.differences.first().lineA == 2
                         && result.differences.first().insertionLineB == 2
                         && result.differences.first().offsetA == 6,
                         "left-only line should resynchronize with exact byte offset");

    failures += !require(writeFile(leftPath, QByteArray("alpha\nbeta\n"))
                         && writeFile(rightPath, QByteArray("alpha\ninserted\nbeta\n")),
                         "right insertion fixtures should be written");
    result = textcompare::compareTextFiles(leftPath, rightPath);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().kind == textcompare::RightOnly
                         && result.differences.first().lineB == 2
                         && result.differences.first().insertionLineA == 2
                         && result.differences.first().offsetB == 6,
                         "right-only line should resynchronize with exact byte offset");

    failures += !require(writeFile(leftPath, QByteArray("alpha\nold\nomega\n"))
                         && writeFile(rightPath, QByteArray("alpha\nnew\nomega\n")),
                         "modified fixtures should be written");
    result = textcompare::compareTextFiles(leftPath, rightPath);
    failures += !require(result.ok && result.differences.size() == 1
                         && result.differences.first().kind == textcompare::Modified
                         && result.differences.first().lineA == 2
                         && result.differences.first().lineB == 2,
                         "corresponding changed lines should be classified as modified");

    textcompare::InlineDifference inlineResult = textcompare::compareInlineText(
        QStringLiteral("name=old; mode=slow"),
        QStringLiteral("name=new; mode=quick"));
    failures += !require(inlineResult.rangesA.size() == 2
                         && inlineResult.rangesB.size() == 2
                         && QStringLiteral("name=old; mode=slow").mid(
                                inlineResult.rangesA.at(0).start,
                                inlineResult.rangesA.at(0).length) == QStringLiteral("old")
                         && QStringLiteral("name=new; mode=quick").mid(
                                inlineResult.rangesB.at(0).start,
                                inlineResult.rangesB.at(0).length) == QStringLiteral("new"),
                         "inline comparison should retain separate character-level change ranges");

    inlineResult = textcompare::compareInlineText(
        QString::fromUtf8("<项目 名称=\"旧值\" id=\"10\"/>"),
        QString::fromUtf8("<项目 名称=\"新值\" id=\"11\"/>"));
    failures += !require(inlineResult.rangesA.size() == 2
                         && inlineResult.rangesB.size() == 2,
                         "inline comparison should segment Chinese and XML changes");

    textcompare::InlineAlignment alignment = textcompare::alignInlineText(
        QStringLiteral("abc"), QStringLiteral("abXc"),
        textcompare::TextCompareOptions(), 16);
    failures += !require(alignment.textA == QString::fromUtf8("ab·c")
                         && alignment.textB == QStringLiteral("abXc")
                         && !alignment.truncated,
                         "inline alignment should expose an internal missing character");

    alignment = textcompare::alignInlineText(
        QString(200, QLatin1Char('a')) + QStringLiteral("X-tail"),
        QString(200, QLatin1Char('a')) + QStringLiteral("Y-tail"),
        textcompare::TextCompareOptions(), 16);
    failures += !require(alignment.truncated
                         && alignment.textA.size() <= 16
                         && alignment.textB.size() <= 16
                         && alignment.textA.contains(QLatin1Char('X'))
                         && alignment.textB.contains(QLatin1Char('Y')),
                         "inline alignment should stay bounded while retaining a distant change");

    textcompare::TextCompareOptions inlineWhitespaceOptions;
    inlineWhitespaceOptions.ignoreWhitespace = true;
    inlineResult = textcompare::compareInlineText(
        QStringLiteral("key = value"), QStringLiteral("key   =\tvalue"),
        inlineWhitespaceOptions);
    failures += !require(inlineResult.rangesA.isEmpty()
                         && inlineResult.rangesB.isEmpty(),
                         "ignored whitespace should not create inline highlights");

    const QString longLeft = QString(20000, QLatin1Char('a'))
        + QStringLiteral("X") + QString(20000, QLatin1Char('b'));
    const QString longRight = QString(20000, QLatin1Char('a'))
        + QStringLiteral("Y") + QString(20000, QLatin1Char('b'));
    inlineResult = textcompare::compareInlineText(longLeft, longRight);
    failures += !require(!inlineResult.boundedFallback
                         && inlineResult.rangesA.size() == 1
                         && inlineResult.rangesA.first().start == 20000
                         && inlineResult.rangesA.first().length == 1
                         && inlineResult.rangesB.size() == 1,
                         "long lines with a local change should stay precise after prefix/suffix trimming");

    inlineResult = textcompare::compareInlineText(
        QString(2000, QLatin1Char('a')), QString(2000, QLatin1Char('b')));
    failures += !require(inlineResult.boundedFallback
                         && inlineResult.rangesA.size() == 1
                         && inlineResult.rangesB.size() == 1,
                         "fully different long lines should use the bounded middle-range fallback");

    failures += !require(writeFile(leftPath, QByteArray("  Alpha   BETA \n"))
                         && writeFile(rightPath, QByteArray("alpha beta\n")),
                         "normalization fixtures should be written");
    textcompare::TextCompareOptions normalizedOptions;
    normalizedOptions.ignoreWhitespace = true;
    normalizedOptions.ignoreCase = true;
    result = textcompare::compareTextFiles(leftPath, rightPath, normalizedOptions);
    failures += !require(result.ok && result.equal,
                         "ignore whitespace and case should normalize text");

    QVector<textcompare::TextProgress> contentProgress;
    result = textcompare::compareTextContents(
        QString::fromUtf8("Alpha\n插入\nomega\n"),
        QString::fromUtf8("alpha\nomega\n"),
        normalizedOptions,
        textcompare::CancelCallback(),
        [&contentProgress](const textcompare::TextProgress& value) {
            contentProgress.append(value);
        });
    failures += !require(result.ok && !result.equal && result.differences.size() == 1
                         && result.differences.first().kind == textcompare::LeftOnly
                         && result.differences.first().lineA == 2
                         && result.differences.first().insertionLineB == 2,
                         "in-memory text should reuse file comparison resynchronization and options");
    failures += !require(!contentProgress.isEmpty()
                         && contentProgress.last().bytesReadA
                             == contentProgress.last().sizeA
                         && contentProgress.last().bytesReadB
                             == contentProgress.last().sizeB,
                         "in-memory comparison progress should reach both UTF-8 buffer sizes");

    failures += !require(writeFile(leftPath, QByteArray("abcdefghij\nnext\n"))
                         && writeFile(rightPath, QByteArray("abcdefXhij\nnext\n")),
                         "fragmented line fixtures should be written");
    textcompare::TextCompareOptions fragmentOptions;
    fragmentOptions.maxSegmentBytes = 4;
    result = textcompare::compareTextFiles(leftPath, rightPath, fragmentOptions);
    failures += !require(result.ok && !result.equal && result.differences.size() == 1
                         && result.differences.first().lineA == 1
                         && result.differences.first().lineB == 1,
                         "bounded fragments should detect a difference inside a long physical line");

    result = textcompare::compareTextFiles(
        leftPath, rightPath, fragmentOptions, []() { return true; });
    failures += !require(result.canceled && !result.ok
                         && result.progress.bytesReadA == 0
                         && result.progress.bytesReadB == 0,
                         "immediate cancellation should stop before reading data");

    failures += !require(writeFile(leftPath, QByteArray("a\nb\nc\n"))
                         && writeFile(rightPath, QByteArray("x\ny\nz\n")),
                         "difference limit fixtures should be written");
    textcompare::TextCompareOptions limitOptions;
    limitOptions.lookaheadLines = 1;
    limitOptions.maxDifferences = 2;
    result = textcompare::compareTextFiles(leftPath, rightPath, limitOptions);
    failures += !require(result.ok && result.maxDifferencesReached
                         && result.progress.differencesFound == 2
                         && result.differences.size() == 2,
                         "comparison should stop at the configured difference limit");

    limitOptions.stopAfterMaxDifferences = false;
    result = textcompare::compareTextFiles(leftPath, rightPath, limitOptions);
    failures += !require(result.ok && result.maxDifferencesReached
                         && result.progress.differencesFound == 3
                         && result.differences.size() == 2
                         && result.progress.bytesReadA == 6
                         && result.progress.bytesReadB == 6,
                         "automatic mode should scan all text while retaining bounded differences");

    result = textcompare::compareTextFiles(
        directory.filePath(QStringLiteral("missing.txt")), rightPath);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "missing input should be rejected");
    textcompare::TextCompareOptions invalidOptions;
    invalidOptions.lookaheadLines = 0;
    result = textcompare::compareTextFiles(leftPath, rightPath, invalidOptions);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "invalid options should be rejected");
    result = textcompare::compareTextContents(
        QStringLiteral("left"), QStringLiteral("right"), invalidOptions);
    failures += !require(!result.ok && !result.error.isEmpty(),
                         "in-memory comparison should reject invalid options identically");

    if (failures == 0) {
        std::cout << "All text comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
