#include "textcomparer.h"
#include "structuredsemantic.h"
#include "externalconverter.h"
#include "textwindowreader.h"
#include "pagedtextindex.h"
#include "textcodec.h"
#include "textlexer.h"

#include <QCoreApplication>
#include <QFile>
#include <QSettings>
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
    normalizedOptions.hideMinor = true;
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

    // F1a-2: Four alignment modes (Standard, Myers, Patience, Unaligned) + closeness + neverAlignDiffs
    {
        bool parseOk = false;
        failures += !require(textcompare::parseAlignMode(QStringLiteral("standard"), &parseOk)
                                 == textcompare::AlignMode::Standard && parseOk
                             && textcompare::parseAlignMode(QStringLiteral("myers"), &parseOk)
                                 == textcompare::AlignMode::Myers && parseOk
                             && textcompare::parseAlignMode(QStringLiteral("patience"), &parseOk)
                                 == textcompare::AlignMode::Patience && parseOk
                             && textcompare::parseAlignMode(QStringLiteral("unaligned"), &parseOk)
                                 == textcompare::AlignMode::Unaligned && parseOk
                             && textcompare::parseAlignMode(QStringLiteral("unsorted"), &parseOk)
                                 == textcompare::AlignMode::Unsorted && parseOk
                             && textcompare::alignModeKey(textcompare::AlignMode::Unsorted)
                                 == QStringLiteral("unsorted")
                             && (textcompare::parseAlignMode(QStringLiteral("bogus"), &parseOk), !parseOk)
                             && (textcompare::parseAlignMode(QStringLiteral("smart"), &parseOk), !parseOk)
                             && (textcompare::parseAlignMode(QStringLiteral("quick"), &parseOk), !parseOk)
                             && (textcompare::parseAlignMode(QStringLiteral("none"), &parseOk), !parseOk)
                             && !textcompare::alignModeLabel(textcompare::AlignMode::Myers).contains(QStringLiteral("Myers"))
                             && !textcompare::alignModeLabel(textcompare::AlignMode::Patience).contains(QStringLiteral("Patience"))
                             && !textcompare::alignModeLabel(textcompare::AlignMode::Unsorted).contains(QStringLiteral("Unsorted")),
                             "alignMode parser should recognize canonical modes, reject legacy aliases, and expose natural Chinese labels");

        textcompare::TextCompareOptions badSkew;
        badSkew.skewTolerance = 0;
        const auto badSkewResult = textcompare::compareTextContents(
            QStringLiteral("a\n"), QStringLiteral("b\n"), badSkew);
        failures += !require(!badSkewResult.ok && !badSkewResult.error.isEmpty(),
                             "zero skewTolerance should be rejected with Chinese error");

        // 1. Large 60-line insertion (exceeds old 32-line lookahead): Standard, Myers, Patience all resync
        QString bigBase = QStringLiteral("head-1\nhead-2\n");
        QString bigRight = bigBase;
        for (int i = 0; i < 60; ++i) {
            bigRight += QStringLiteral("inserted-line-%1\n").arg(i);
        }
        bigBase += QStringLiteral("tail-1\ntail-2\n");
        bigRight += QStringLiteral("tail-1\ntail-2\n");
        for (const auto mode : {textcompare::AlignMode::Standard,
                                textcompare::AlignMode::Myers,
                                textcompare::AlignMode::Patience}) {
            textcompare::TextCompareOptions opts;
            opts.alignMode = mode;
            const auto res = textcompare::compareTextContents(bigBase, bigRight, opts);
            bool allRightOnly = res.ok && res.differences.size() == 60;
            for (const auto& d : res.differences) {
                if (d.kind != textcompare::RightOnly || d.insertionLineA != 3) {
                    allRightOnly = false;
                }
            }
            failures += !require(allRightOnly,
                                 "Standard/Myers/Patience should cleanly resync across a 60-line insertion");
        }

        // 2. Unaligned mode should compare strictly 1-to-1 without resyncing
        textcompare::TextCompareOptions unalignedOpts;
        unalignedOpts.alignMode = textcompare::AlignMode::Unaligned;
        const auto unalignedRes = textcompare::compareTextContents(
            QStringLiteral("a\nb\nc\n"), QStringLiteral("a\nx\nb\nc\n"), unalignedOpts);
        failures += !require(unalignedRes.ok && unalignedRes.differences.size() == 3
                             && unalignedRes.differences.at(0).kind == textcompare::Modified
                             && unalignedRes.differences.at(1).kind == textcompare::Modified
                             && unalignedRes.differences.at(2).kind == textcompare::RightOnly,
                             "Unaligned mode should not resynchronize shifted lines");

        // 3. Patience Diff keeps inserted function block intact without mismatching repeated braces
        const QString codeA = QStringLiteral(
            "void foo() {\n"
            "    alpha();\n"
            "}\n"
            "\n"
            "void bar() {\n"
            "    beta();\n"
            "}\n");
        const QString codeB = QStringLiteral(
            "void helper() {\n"
            "    gamma();\n"
            "}\n"
            "\n"
            "void foo() {\n"
            "    alpha();\n"
            "}\n"
            "\n"
            "void bar() {\n"
            "    beta();\n"
            "}\n");
        textcompare::TextCompareOptions patienceOpts;
        patienceOpts.alignMode = textcompare::AlignMode::Patience;
        const auto patienceRes = textcompare::compareTextContents(codeA, codeB, patienceOpts);
        bool cleanInsert = patienceRes.ok && patienceRes.differences.size() == 4;
        for (int i = 0; i < patienceRes.differences.size(); ++i) {
            const auto& d = patienceRes.differences.at(i);
            if (d.kind != textcompare::RightOnly || d.lineB != static_cast<quint64>(i + 1)) {
                cleanInsert = false;
            }
        }
        failures += !require(cleanInsert,
                             "Patience Diff should keep a newly inserted function grouped at lines 1..4");

        // 4. Standard closeness matching pairs similar modified line past inserted lines
        const QString closeA = QStringLiteral(
            "header\n"
            "int totalCount = 10;\n"
            "footer\n");
        const QString closeB = QStringLiteral(
            "header\n"
            "// newly added comment\n"
            "bool enabled = true;\n"
            "int totalCount = 11;\n"
            "footer\n");
        textcompare::TextCompareOptions closeOpts;
        closeOpts.alignMode = textcompare::AlignMode::Standard;
        closeOpts.useCloseness = true;
        const auto closeRes = textcompare::compareTextContents(closeA, closeB, closeOpts);
        failures += !require(closeRes.ok && closeRes.differences.size() == 3
                             && closeRes.differences.at(0).kind == textcompare::RightOnly
                             && closeRes.differences.at(1).kind == textcompare::RightOnly
                             && closeRes.differences.at(2).kind == textcompare::Modified
                             && closeRes.differences.at(2).lineA == 2
                             && closeRes.differences.at(2).lineB == 4,
                             "Standard closeness matching should pair similar modified lines instead of comments");

        // 5. neverAlignDiffs splits modified lines into LeftOnly + RightOnly
        textcompare::TextCompareOptions neverOpts;
        neverOpts.neverAlignDiffs = true;
        const auto neverRes = textcompare::compareTextContents(
            QStringLiteral("alpha\nold\nomega\n"), QStringLiteral("alpha\nnew\nomega\n"), neverOpts);
        failures += !require(neverRes.ok && neverRes.differences.size() == 2
                             && neverRes.differences.at(0).kind == textcompare::LeftOnly
                             && neverRes.differences.at(1).kind == textcompare::RightOnly,
                             "neverAlignDiffs should emit LeftOnly and RightOnly instead of Modified");
    }

    // F1a-3: Granular whitespace, EOL, comments, custom regex, and minor difference classification
    {
        // Granular whitespace: lead / inner / trail independently
        textcompare::TextCompareOptions leadOpts;
        leadOpts.ignoreLeadWs = true;
        leadOpts.hideMinor = true;
        failures += !require(
            textcompare::compareTextContents(
                QStringLiteral("    int a = 1;\n"), QStringLiteral("int a = 1;\n"), leadOpts).equal
            && !textcompare::compareTextContents(
                QStringLiteral("int a  =  1;\n"), QStringLiteral("int a = 1;\n"), leadOpts).equal,
            "ignoreLeadWs should ignore leading indent without hiding inner whitespace changes");

        textcompare::TextCompareOptions innerOpts;
        innerOpts.ignoreInnerWs = true;
        innerOpts.hideMinor = true;
        failures += !require(
            textcompare::compareTextContents(
                QStringLiteral("int a   =   1;\n"), QStringLiteral("int a = 1;\n"), innerOpts).equal
            && !textcompare::compareTextContents(
                QStringLiteral("  int a = 1;\n"), QStringLiteral("int a = 1;\n"), innerOpts).equal,
            "ignoreInnerWs should collapse internal whitespace while keeping leading indent");

        textcompare::TextCompareOptions trailOpts;
        trailOpts.ignoreTrailWs = true;
        trailOpts.hideMinor = true;
        failures += !require(
            textcompare::compareTextContents(
                QStringLiteral("value   \n"), QStringLiteral("value\n"), trailOpts).equal
            && !textcompare::compareTextContents(
                QStringLiteral("  value\n"), QStringLiteral("value\n"), trailOpts).equal,
            "ignoreTrailWs should ignore trailing whitespace while keeping leading indent");

        // Line ending comparison (CRLF vs LF)
        textcompare::TextCompareOptions eolOpts;
        eolOpts.compareEol = true;
        failures += !require(
            !textcompare::compareTextContents(
                QStringLiteral("alpha\r\n"), QStringLiteral("alpha\n"), eolOpts).equal
            && textcompare::compareTextContents(
                QStringLiteral("alpha\r\n"), QStringLiteral("alpha\n")).equal,
            "compareEol should distinguish CRLF vs LF only when enabled");

        // Comments ignoring + string literal preservation + C #include preservation + minor classification
        const QString commentA = QStringLiteral(
            "#include <stdio.h>\n"
            "const char* url = \"https://example.com//keep\"; // old note\n"
            "/* block old */ int v = 1;\n"
            "# python old comment\n"
            "SELECT 1; -- sql old\n");
        const QString commentB = QStringLiteral(
            "#include <stdio.h>\n"
            "const char* url = \"https://example.com//keep\"; // new note\n"
            "/* block new */ int v = 1;\n"
            "# python new comment\n"
            "SELECT 1; -- sql new\n");
        textcompare::TextCompareOptions commentHideOpts;
        commentHideOpts.ignoreComments = true;
        commentHideOpts.hideMinor = true;
        const auto commentHidden = textcompare::compareTextContents(
            commentA, commentB, commentHideOpts);
        failures += !require(commentHidden.ok && commentHidden.equal
                             && commentHidden.differences.isEmpty(),
                             "ignoreComments with hideMinor=true should treat comment-only edits as equal");

        textcompare::TextCompareOptions commentShowOpts = commentHideOpts;
        commentShowOpts.hideMinor = false;
        const auto commentShown = textcompare::compareTextContents(
            commentA, commentB, commentShowOpts);
        bool allMinor = commentShown.ok && commentShown.differences.size() == 4
            && commentShown.progress.minorFound == 4;
        for (const auto& d : commentShown.differences) {
            if (!d.minor) allMinor = false;
        }
        failures += !require(allMinor,
                             "ignoreComments with hideMinor=false should classify all 4 comment edits as minor");

        // String literal inside quotes containing // must NOT be stripped as comment
        const auto urlChanged = textcompare::compareTextContents(
            QStringLiteral("const char* u = \"https://a.com\";\n"),
            QStringLiteral("const char* u = \"https://b.com\";\n"),
            commentHideOpts);
        failures += !require(urlChanged.ok && !urlChanged.equal && urlChanged.differences.size() == 1
                             && !urlChanged.differences.first().minor,
                             "ignoreComments must not strip // inside quoted string literals");

        // Orphan comment-only line with orphansImportant = false
        textcompare::TextCompareOptions orphanOpts;
        orphanOpts.ignoreComments = true;
        orphanOpts.orphansImportant = false;
        orphanOpts.hideMinor = true;
        failures += !require(
            textcompare::compareTextContents(
                QStringLiteral("int x = 1;\n// extra comment line\nint y = 2;\n"),
                QStringLiteral("int x = 1;\nint y = 2;\n"),
                orphanOpts).equal,
            "comment-only orphan line should be ignored when orphansImportant=false and hideMinor=true");

        orphanOpts.hideMinor = false;
        const auto orphanMinor = textcompare::compareTextContents(
            QStringLiteral("int x = 1;\n// extra comment line\nint y = 2;\n"),
            QStringLiteral("int x = 1;\nint y = 2;\n"),
            orphanOpts);
        failures += !require(orphanMinor.ok && orphanMinor.differences.size() == 1
                             && orphanMinor.differences.first().kind == textcompare::LeftOnly
                             && orphanMinor.differences.first().minor,
                             "comment-only orphan line should be classified minor when hideMinor=false");

        // Custom regex unimportant text + invalid regex Chinese diagnostic
        textcompare::TextCompareOptions regexOpts;
        regexOpts.ignorePatterns = QStringList{QStringLiteral("\\d{4}-\\d{2}-\\d{2} \\d{2}:\\d{2}:\\d{2}")};
        regexOpts.hideMinor = true;
        failures += !require(
            textcompare::compareTextContents(
                QStringLiteral("2026-12-01 10:00:00 INFO ready\n"),
                QStringLiteral("2026-12-01 21:55:12 INFO ready\n"),
                regexOpts).equal,
            "custom regex should ignore matching timestamps when hideMinor=true");

        regexOpts.hideMinor = false;
        const auto regexMinor = textcompare::compareTextContents(
            QStringLiteral("2026-12-01 10:00:00 INFO ready\n"),
            QStringLiteral("2026-12-01 21:55:12 INFO ready\n"),
            regexOpts);
        failures += !require(regexMinor.ok && regexMinor.differences.size() == 1
                             && regexMinor.differences.first().minor,
                             "custom regex with hideMinor=false should emit a minor difference");

        textcompare::TextCompareOptions badRegex;
        badRegex.ignorePatterns = QStringList{QStringLiteral("[unclosed")};
        const auto badRegexRes = textcompare::compareTextContents(
            QStringLiteral("a\n"), QStringLiteral("b\n"), badRegex);
        failures += !require(!badRegexRes.ok
                             && badRegexRes.error.contains(QString::fromUtf8("正则")),
                             "invalid ignore regex should fail with Chinese diagnostic");
        // V5.4-2: GB18030 and UTF-16 LE cross-encoding text comparison
        const QString cnLeft = QString::fromUtf8("第一行：中文配置\r\n第二行：旧值\r\n");
        const QString cnSame = QString::fromUtf8("第一行：中文配置\r\n第二行：旧值\r\n");
        const QString cnDiff = QString::fromUtf8("第一行：中文配置\r\n第二行：新值\r\n");
        const QByteArray gbLeft = textcodec::encodeText(
            cnLeft, textcodec::Encoding::Gb18030, false, QByteArray("\r\n"));
        const QByteArray u16Same = textcodec::encodeText(
            cnSame, textcodec::Encoding::Utf16Le, true, QByteArray("\r\n"));
        failures += !require(writeFile(leftPath, gbLeft)
                             && writeFile(rightPath, cnSame.toUtf8()),
                             "GB18030 vs UTF-8 fixtures should be written");
        const auto gbEq = textcompare::compareTextFiles(leftPath, rightPath);
        failures += !require(gbEq.ok && gbEq.equal && gbEq.differences.isEmpty(),
                             "identical GB18030 and UTF-8 Chinese files should compare equal");

        failures += !require(writeFile(leftPath, u16Same)
                             && writeFile(rightPath, cnDiff.toUtf8()),
                             "UTF-16 LE vs UTF-8 diff fixtures should be written");
        const auto u16Diff = textcompare::compareTextFiles(leftPath, rightPath);
        failures += !require(u16Diff.ok && !u16Diff.equal && u16Diff.differences.size() == 1
                             && u16Diff.differences.first().textA == QString::fromUtf8("第二行：旧值")
                             && u16Diff.differences.first().textB == QString::fromUtf8("第二行：新值"),
                             "UTF-16 LE diff preview should decode Chinese without mojibake");

        // Fix-2 regressions: C++ decrement '--' not stripped as SQL comment, CR-only line splitting, neverAlignDiffs monotonic insertionLineB
        textcompare::TextCompareOptions cppCommentOpts;
        cppCommentOpts.ignoreComments = true;
        cppCommentOpts.hideMinor = true;
        const auto cppDec = textcompare::compareTextContents(
            QStringLiteral("if (n-- > 0) return 1;\n"),
            QStringLiteral("if (n-- > 5) return 2;\n"),
            cppCommentOpts);
        failures += !require(cppDec.ok && !cppDec.equal && cppDec.differences.size() == 1,
                             "ignoreComments must not strip C++/JS decrement operator '--'");

        const auto crOnly = textcompare::compareTextContents(
            QStringLiteral("line1\rline2\rline3\r"),
            QStringLiteral("line1\rLINE2\rline3\r"));
        failures += !require(crOnly.ok && !crOnly.equal && crOnly.differences.size() == 1
                             && crOnly.differences.first().lineA == 2
                             && crOnly.differences.first().lineB == 2,
                             "classic Mac CR-only files should split into individual lines");

        textcompare::TextCompareOptions neverOpts2;
        neverOpts2.neverAlignDiffs = true;
        const auto neverRes2 = textcompare::compareTextContents(
            QStringLiteral("a\nold\nc\n"), QStringLiteral("a\nnew\nc\n"), neverOpts2);
        failures += !require(neverRes2.ok && neverRes2.differences.size() == 2
                             && neverRes2.differences.at(0).kind == textcompare::LeftOnly
                             && neverRes2.differences.at(0).insertionLineB == 2
                             && neverRes2.differences.at(1).kind == textcompare::RightOnly
                             && neverRes2.differences.at(1).lineB == 2,
                             "neverAlignDiffs LeftOnly insertionLineB must point to start of B gap for valid preview alignment");
    }

    // V5.9-2: Moved block detection, equivalence replacement rules, and .docx/.pdf text extraction
    {
        // 1. Moved block detection
        const QString moveA = QStringLiteral(
            "header\n"
            "int movedFuncA() {\n"
            "    return 42;\n"
            "}\n"
            "anchor_line_1();\n"
            "anchor_line_2();\n"
            "anchor_line_3();\n"
            "anchor_line_4();\n"
            "footer\n");
        const QString moveB = QStringLiteral(
            "header\n"
            "anchor_line_1();\n"
            "anchor_line_2();\n"
            "anchor_line_3();\n"
            "anchor_line_4();\n"
            "int movedFuncA() {\n"
            "    return 42;\n"
            "}\n"
            "footer\n");
        textcompare::TextCompareOptions moveOpts;
        moveOpts.detectMovedBlocks = true;
        const auto moveRes = textcompare::compareTextContents(moveA, moveB, moveOpts);
        int movedCount = 0;
        for (const auto& d : moveRes.differences) {
            if (d.moved && d.movedPairLine > 0) ++movedCount;
        }
        failures += !require(moveRes.ok && movedCount >= 4,
                             "detectMovedBlocks should flag moved code blocks with paired line numbers");

        // v7.7.0-1: Move Detection 2.0 — sub-block extraction from mixed runs, moved-with-edit,
        // per-line 1:1 movedPairLine mapping, boilerplate guard, and HTML report badge
        {
            // (a) Mixed run sub-block extraction: unrelated lines adjacent to moved block must not break detection
            const QString mixedA = QStringLiteral(
                "top_anchor_1()\n"
                "// deleted before moved block\n"
                "int computeRevenue(int units, int price) {\n"
                "    const int subtotal = units * price;\n"
                "    return subtotal + 10;\n"
                "}\n"
                "// deleted after moved block\n"
                "mid_anchor_1()\n"
                "mid_anchor_2()\n"
                "mid_anchor_3()\n"
                "bottom_anchor()\n");
            const QString mixedB = QStringLiteral(
                "top_anchor_1()\n"
                "mid_anchor_1()\n"
                "mid_anchor_2()\n"
                "mid_anchor_3()\n"
                "// newly added header comment\n"
                "    int computeRevenue(int units, int price) {\n"
                "        const int subtotal = units * price;\n"
                "        return subtotal + 10;\n"
                "    }\n"
                "// newly added trailer\n"
                "bottom_anchor()\n");
            textcompare::TextCompareOptions opts;
            opts.detectMovedBlocks = true;
            const auto res = textcompare::compareTextContents(mixedA, mixedB, opts);
            int exactMovedLines = 0;
            int blockId = 0;
            bool perLineDistinct = false;
            quint64 firstPair = 0;
            for (const auto& d : res.differences) {
                if (d.moved && !d.movedModified && d.kind == textcompare::LeftOnly) {
                    ++exactMovedLines;
                    if (blockId == 0) blockId = d.movedBlockId;
                    if (firstPair == 0) firstPair = d.movedPairLine;
                    else if (d.movedPairLine != firstPair) perLineDistinct = true;
                }
            }
            failures += !require(res.ok && exactMovedLines == 4 && blockId > 0 && perLineDistinct,
                                 "Move Detection 2.0 must extract exact sub-block from mixed runs with 1:1 per-line pair mapping");

            // (b) Moved-with-edit (Phase 1.5 bridging): relocated function with one modified line inside
            const QString editMoveA = QStringLiteral(
                "anchor_alpha()\n"
                "int validateUserOrder(const Order& order) {\n"
                "    if (order.items.empty()) return -1;\n"
                "    int totalAmount = order.basePrice;\n"
                "    if (totalAmount < 0) return -2;\n"
                "    return totalAmount;\n"
                "}\n"
                "anchor_beta_1()\nanchor_beta_2()\nanchor_beta_3()\nanchor_beta_4()\n"
                "anchor_beta_5()\nanchor_beta_6()\nanchor_beta_7()\nanchor_beta_8()\n"
                "anchor_gamma()\n");
            const QString editMoveB = QStringLiteral(
                "anchor_alpha()\n"
                "anchor_beta_1()\nanchor_beta_2()\nanchor_beta_3()\nanchor_beta_4()\n"
                "anchor_beta_5()\nanchor_beta_6()\nanchor_beta_7()\nanchor_beta_8()\n"
                "int validateUserOrder(const Order& order) {\n"
                "    if (order.items.empty()) return -1;\n"
                "    int totalAmount = order.basePrice + order.tax;\n"
                "    if (totalAmount < 0) return -2;\n"
                "    return totalAmount;\n"
                "}\n"
                "anchor_gamma()\n");
            const auto editMoveRes = textcompare::compareTextContents(editMoveA, editMoveB, opts);
            int approxMovedLeft = 0;
            int approxModifiedLeft = 0;
            int firstBlockId = 0;
            bool singleUnifiedBlock = true;
            for (const auto& d : editMoveRes.differences) {
                if (d.kind == textcompare::LeftOnly && d.moved) {
                    ++approxMovedLeft;
                    if (d.movedModified) ++approxModifiedLeft;
                    if (firstBlockId == 0) firstBlockId = d.movedBlockId;
                    else if (d.movedBlockId != firstBlockId) singleUnifiedBlock = false;
                }
            }
            failures += !require(editMoveRes.ok && approxMovedLeft == 6
                                     && approxModifiedLeft == 1 && firstBlockId > 0 && singleUnifiedBlock,
                                 "Move Detection 2.0 must bridge moved-with-edit function into one unified block");

            // (c) Heavy moved-with-edit (Phase 2 approximate block matching): renamed variable across lines
            const QString heavyMoveA = QStringLiteral(
                "top_anchor()\n"
                "double computeDiscount(double rawPrice, int tier) {\n"
                "    double rate = tier > 2 ? 0.15 : 0.05;\n"
                "    double discount = rawPrice * rate;\n"
                "    return rawPrice - discount;\n"
                "}\n"
                "ctx_1()\nctx_2()\nctx_3()\nctx_4()\nctx_5()\nctx_6()\nctx_7()\nctx_8()\n"
                "end_anchor()\n");
            const QString heavyMoveB = QStringLiteral(
                "top_anchor()\n"
                "ctx_1()\nctx_2()\nctx_3()\nctx_4()\nctx_5()\nctx_6()\nctx_7()\nctx_8()\n"
                "double computeDiscount(double basePrice, int tier) {\n"
                "    double rate = tier > 2 ? 0.15 : 0.05;\n"
                "    double discount = basePrice * rate;\n"
                "    return basePrice - discount;\n"
                "}\n"
                "end_anchor()\n");
            const auto heavyRes = textcompare::compareTextContents(heavyMoveA, heavyMoveB, opts);
            int heavyMovedLeft = 0;
            int heavyModLeft = 0;
            for (const auto& d : heavyRes.differences) {
                if (d.kind == textcompare::LeftOnly && d.moved) {
                    ++heavyMovedLeft;
                    if (d.movedModified) ++heavyModLeft;
                }
            }
            failures += !require(heavyRes.ok && heavyMovedLeft == 5 && heavyModLeft >= 2,
                                 "Move Detection 2.0 Phase 2 must detect renamed-variable moved blocks");

            // (d) Boilerplate guard: isolated closing braces or return statements must NOT be flagged as moved
            const QString bpA = QStringLiteral("head\n}\nreturn;\nmid1\nmid2\nmid3\ntail\n");
            const QString bpB = QStringLiteral("head\nmid1\nmid2\nmid3\n}\nreturn;\ntail\n");
            const auto bpRes = textcompare::compareTextContents(bpA, bpB, opts);
            bool anyBpMoved = false;
            for (const auto& d : bpRes.differences) {
                if (d.moved) anyBpMoved = true;
            }
            failures += !require(bpRes.ok && !anyBpMoved,
                                 "Move Detection 2.0 must not flag trivial boilerplate runs as moved");
        }

        // v7.7.0-2: True Core Manual Align 2.0 — AlignLines forces real diff recomputation,
        // IsolateLeft/IsolateRight emit pure single-sided differences, and invalid rules yield notice
        {
            const QString maL = QStringLiteral("header\nalpha_old\nbeta_common\ngamma_old\nfooter\n");
            const QString maR = QStringLiteral("header\ninserted_1\ninserted_2\nalpha_new\nbeta_common\ngamma_old\nfooter\n");
            textcompare::TextCompareOptions maOpts;
            textcompare::ManualAlignment pin;
            pin.kind = textcompare::ManualAlignment::AlignLines;
            pin.firstLineA = 2; pin.lastLineA = 2;
            pin.firstLineB = 4; pin.lastLineB = 4;
            maOpts.manualAlignments.append(pin);
            const auto pinRes = textcompare::compareTextContents(maL, maR, maOpts);
            bool foundPinnedModified = false;
            int rightOnlyBeforePin = 0;
            for (const auto& d : pinRes.differences) {
                if (d.kind == textcompare::Modified && d.lineA == 2 && d.lineB == 4) foundPinnedModified = true;
                if (d.kind == textcompare::RightOnly && (d.lineB == 2 || d.lineB == 3)) ++rightOnlyBeforePin;
            }
            failures += !require(pinRes.ok && foundPinnedModified && rightOnlyBeforePin == 2
                                     && pinRes.differences.size() == 3,
                                 "Core AlignLines must force real Modified diff at pinned lines and re-diff surrounding slices");

            // IsolateRightLines on an equal line must force pure RightOnly + LeftOnly (never Modified)
            textcompare::TextCompareOptions isoOpts;
            textcompare::ManualAlignment iso;
            iso.kind = textcompare::ManualAlignment::IsolateRightLines;
            iso.firstLineB = 2; iso.lastLineB = 2;
            isoOpts.manualAlignments.append(iso);
            const auto isoRes = textcompare::compareTextContents(
                QStringLiteral("line1\nsame_line\nline3\n"),
                QStringLiteral("line1\nsame_line\nline3\n"),
                isoOpts);
            bool hasRightOnly2 = false, hasLeftOnly2 = false, hasModified2 = false;
            for (const auto& d : isoRes.differences) {
                if (d.kind == textcompare::RightOnly && d.lineB == 2) hasRightOnly2 = true;
                if (d.kind == textcompare::LeftOnly && d.lineA == 2) hasLeftOnly2 = true;
                if (d.kind == textcompare::Modified) hasModified2 = true;
            }
            failures += !require(isoRes.ok && hasRightOnly2 && hasLeftOnly2 && !hasModified2,
                                 "Core IsolateRightLines must produce pure RightOnly + LeftOnly without pairing as Modified");

            // Out-of-bounds rule is gracefully skipped with Chinese notice; Unaligned mode emits notice
            textcompare::TextCompareOptions badOpts;
            textcompare::ManualAlignment oob;
            oob.kind = textcompare::ManualAlignment::AlignLines;
            oob.firstLineA = 99; oob.lastLineA = 99; oob.firstLineB = 1; oob.lastLineB = 1;
            badOpts.manualAlignments.append(oob);
            const auto oobRes = textcompare::compareTextContents(QStringLiteral("a\nb\n"), QStringLiteral("a\nb\n"), badOpts);
            failures += !require(oobRes.ok && oobRes.equal && !oobRes.notice.isEmpty(),
                                 "Out-of-bounds manual alignment must be safely skipped with a Chinese notice");
            textcompare::TextCompareOptions unalOpts;
            unalOpts.alignMode = textcompare::AlignMode::Unaligned;
            unalOpts.manualAlignments.append(pin);
            const auto unalRes = textcompare::compareTextContents(maL, maR, unalOpts);
            failures += !require(unalRes.ok && !unalRes.notice.isEmpty(),
                                 "Unaligned mode with manual alignments must report a Chinese notice");
        }

        // 2. Equivalence replacement rules
        textcompare::TextCompareOptions repOpts;
        repOpts.replacementRules << QStringLiteral("^v1_ => v2_") << QStringLiteral("old_host => new_host");
        repOpts.hideMinor = true;
        const auto repRes = textcompare::compareTextContents(
            QStringLiteral("v1_api = old_host\n"),
            QStringLiteral("v2_api = new_host\n"),
            repOpts);
        failures += !require(repRes.ok && repRes.equal,
                             "replacementRules should treat equivalent lines as equal when hideMinor is enabled");

        // 3. .docx read-only plain text extraction and compare
        auto writeStoredZip = [](const QString& zipPath, const QByteArray& name, const QByteArray& data) -> bool {
            auto append16 = [](QByteArray& out, quint16 v) {
                out.append(static_cast<char>(v & 0xff));
                out.append(static_cast<char>((v >> 8) & 0xff));
            };
            auto append32 = [](QByteArray& out, quint32 v) {
                out.append(static_cast<char>(v & 0xff));
                out.append(static_cast<char>((v >> 8) & 0xff));
                out.append(static_cast<char>((v >> 16) & 0xff));
                out.append(static_cast<char>((v >> 24) & 0xff));
            };
            quint32 c = 0xffffffffu;
            for (unsigned char b : data) {
                c ^= b;
                for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
            }
            const quint32 crc = ~c;
            QByteArray body;
            append32(body, 0x04034b50u); append16(body, 20); append16(body, 0); append16(body, 0);
            append16(body, 0); append16(body, 0); append32(body, crc);
            append32(body, static_cast<quint32>(data.size())); append32(body, static_cast<quint32>(data.size()));
            append16(body, static_cast<quint16>(name.size())); append16(body, 0);
            body.append(name); body.append(data);
            const quint32 cdOff = static_cast<quint32>(body.size());
            QByteArray central;
            append32(central, 0x02014b50u); append16(central, 20); append16(central, 20);
            append16(central, 0); append16(central, 0); append16(central, 0); append16(central, 0);
            append32(central, crc); append32(central, static_cast<quint32>(data.size()));
            append32(central, static_cast<quint32>(data.size())); append16(central, static_cast<quint16>(name.size()));
            append16(central, 0); append16(central, 0); append16(central, 0); append16(central, 0);
            append32(central, 0); append32(central, 0); central.append(name);
            body.append(central);
            append32(body, 0x06054b50u); append16(body, 0); append16(body, 0);
            append16(body, 1); append16(body, 1);
            append32(body, static_cast<quint32>(central.size())); append32(body, cdOff); append16(body, 0);
            return writeFile(zipPath, body);
        };
        const QString docxA = directory.filePath(QStringLiteral("docA.docx"));
        const QString docxB = directory.filePath(QStringLiteral("docB.docx"));
        const QByteArray xmlA =
            "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
            "<w:body><w:p><w:r><w:t>Hello World</w:t></w:r></w:p><w:p><w:r><w:t>Line Two A</w:t></w:r></w:p></w:body></w:document>";
        const QByteArray xmlB =
            "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
            "<w:body><w:p><w:r><w:t>Hello World</w:t></w:r></w:p><w:p><w:r><w:t>Line Two B</w:t></w:r></w:p></w:body></w:document>";
        failures += !require(writeStoredZip(docxA, "word/document.xml", xmlA)
                             && writeStoredZip(docxB, "word/document.xml", xmlB),
                             "docx fixtures should be written");
        const auto docxCmp = textcompare::compareTextFiles(docxA, docxB);
        failures += !require(docxCmp.ok && !docxCmp.equal && docxCmp.differences.size() == 1
                             && docxCmp.differences.first().lineA == 2,
                             "compareTextFiles should extract and compare .docx paragraphs");

        // 4. .pdf read-only plain text extraction and malformed guard
        const QString pdfA = directory.filePath(QStringLiteral("docA.pdf"));
        const QString pdfB = directory.filePath(QStringLiteral("docB.pdf"));
        const QString badPdf = directory.filePath(QStringLiteral("bad.pdf"));
        writeFile(pdfA, "%PDF-1.4\n1 0 obj\n<< /Length 36 >>\nstream\nBT (First line) Tj T* (Alpha) Tj ET\nendstream\nendobj\n%%EOF\n");
        writeFile(pdfB, "%PDF-1.4\n1 0 obj\n<< /Length 35 >>\nstream\nBT (First line) Tj T* (Beta) Tj ET\nendstream\nendobj\n%%EOF\n");
        writeFile(badPdf, "NOT A PDF FILE");
        const auto pdfCmp = textcompare::compareTextFiles(pdfA, pdfB);
        failures += !require(pdfCmp.ok && !pdfCmp.equal && pdfCmp.differences.size() == 1,
                             "compareTextFiles should extract and compare .pdf text streams");
        QString badOut, badErr;
        failures += !require(!textcompare::extractDocumentText(badPdf, &badOut, &badErr),
                             "extractDocumentText should reject invalid PDF header");

        // 5. Structured config preprocessing (JSON / XML / INI + Auto + malformed fallback)
        {
            textcompare::TextCompareOptions jsonOpts;
            jsonOpts.structuredFormat = textcompare::StructuredFormat::Json;
            const auto jsonEq = textcompare::compareTextContents(
                QStringLiteral("{\"b\":2,\"a\":{\"y\":true,\"x\":[1,2]}}"),
                QStringLiteral("{\n  \"a\": {\n    \"x\": [1, 2],\n    \"y\": true\n  },\n  \"b\": 2\n}\n"),
                jsonOpts);
            failures += !require(jsonEq.ok && jsonEq.equal && jsonEq.differences.isEmpty(),
                                 "JSON structured compare should ignore key order and formatting");

            const auto jsonDiff = textcompare::compareTextContents(
                QStringLiteral("{\"b\":2,\"a\":1}"),
                QStringLiteral("{\"a\":1,\"b\":3}"),
                jsonOpts);
            failures += !require(jsonDiff.ok && !jsonDiff.equal && jsonDiff.differences.size() == 1,
                                 "JSON structured compare should detect real value differences");

            const auto badJson = textcompare::compareTextContents(
                QStringLiteral("{broken json"),
                QStringLiteral("{\"a\":1}"),
                jsonOpts);
            failures += !require(badJson.ok && !badJson.equal && !badJson.notice.isEmpty(),
                                 "malformed JSON should fall back cleanly with a Chinese notice");

            textcompare::TextCompareOptions xmlOpts;
            xmlOpts.structuredFormat = textcompare::StructuredFormat::Xml;
            const auto xmlEq = textcompare::compareTextContents(
                QStringLiteral("<root b=\"2\" a=\"1\"><item>Hello</item></root>"),
                QStringLiteral("<root a=\"1\" b=\"2\">\n  <item>Hello</item>\n</root>"),
                xmlOpts);
            failures += !require(xmlEq.ok && xmlEq.equal && xmlEq.differences.isEmpty(),
                                 "XML structured compare should ignore attribute order and formatting");

            const auto badXml = textcompare::compareTextContents(
                QStringLiteral("<root><unclosed></root>"),
                QStringLiteral("<root/>"),
                xmlOpts);
            failures += !require(badXml.ok && !badXml.notice.isEmpty(),
                                 "malformed XML should fall back cleanly with a Chinese notice");

            textcompare::TextCompareOptions iniOpts;
            iniOpts.structuredFormat = textcompare::StructuredFormat::Ini;
            const auto iniEq = textcompare::compareTextContents(
                QStringLiteral("; comment\n[SecB]\nk2=2\nk1=1\n\n[SecA]\nfoo = bar\n"),
                QStringLiteral("[SecA]\nfoo=bar\n[SecB]\nk1 = 1\nk2 = 2\n"),
                iniOpts);
            failures += !require(iniEq.ok && iniEq.equal && iniEq.differences.isEmpty(),
                                 "INI structured compare should normalize sections, keys, and spacing");

            const QString jA = directory.filePath(QStringLiteral("cfgA.json"));
            const QString jB = directory.filePath(QStringLiteral("cfgB.json"));
            writeFile(jA, "{\"z\":1,\"a\":2}");
            writeFile(jB, "{\n  \"a\": 2,\n  \"z\": 1\n}\n");
            textcompare::TextCompareOptions autoOpts;
            autoOpts.structuredFormat = textcompare::StructuredFormat::Auto;
            const auto autoCmp = textcompare::compareTextFiles(jA, jB, autoOpts);
            failures += !require(autoCmp.ok && autoCmp.equal,
                                 "Auto structured format should detect .json files");
        }

        // v6.1.0-4: Unified multiline state-machine lexer & language-aware multiline comment stripping
        {
            failures += !require(
                textlexer::detectLanguage(QStringLiteral("CMakeLists.txt")) == textlexer::Language::CMake
                && textlexer::detectLanguage(QStringLiteral("ci.yaml")) == textlexer::Language::Yaml
                && textlexer::detectLanguage(QStringLiteral("deploy.sh")) == textlexer::Language::Shell
                && textlexer::detectLanguage(QStringLiteral("build.ps1")) == textlexer::Language::PowerShell
                && textlexer::detectLanguage(QStringLiteral("notes.txt")) == textlexer::Language::Plain,
                "textlexer should detect CMake, YAML, Shell, PowerShell, and Plain");

            textlexer::LexState plainOut = textlexer::LexState::InCBlockComment;
            const auto plainTokens = textlexer::lexLine(
                textlexer::Language::Plain,
                QStringLiteral("begin end { not a pascal comment } string"),
                textlexer::LexState::Normal,
                &plainOut);
            failures += !require(plainTokens.isEmpty() && plainOut == textlexer::LexState::Normal,
                                 "Plain language must emit zero tokens and never fall into Pascal");

            // Multiline C++ block comment across 3 lines + #include must not be stripped
            const QString cppA = directory.filePath(QStringLiteral("ml_a.cpp"));
            const QString cppB = directory.filePath(QStringLiteral("ml_b.cpp"));
            writeFile(cppA,
                "#include <vector>\n"
                "/* line one\n"
                "   old middle\n"
                "   line three */\n"
                "int value = 42;\n");
            writeFile(cppB,
                "#include <vector>\n"
                "/* line one\n"
                "   completely changed comment\n"
                "   line three */\n"
                "int value = 42;\n");
            textcompare::TextCompareOptions mlOpts;
            mlOpts.ignoreComments = true;
            mlOpts.hideMinor = true;
            const auto mlCpp = textcompare::compareTextFiles(cppA, cppB, mlOpts);
            failures += !require(mlCpp.ok && mlCpp.equal && mlCpp.differences.isEmpty(),
                                 "multiline C++ /* ... */ comments should be ignored across lines");

            const QString cppIncB = directory.filePath(QStringLiteral("ml_inc_b.cpp"));
            writeFile(cppIncB,
                "#include <string>\n"
                "int value = 42;\n");
            const auto incCmp = textcompare::compareTextFiles(cppA, cppIncB, mlOpts);
            failures += !require(incCmp.ok && !incCmp.equal,
                                 "C++ #include directives must not be stripped as comments");

            // Multiline PowerShell <# ... #> block comment & YAML # comments
            const QString psA = directory.filePath(QStringLiteral("a.ps1"));
            const QString psB = directory.filePath(QStringLiteral("b.ps1"));
            writeFile(psA, "<#\nold help\n#>\n$x = 1 # note A\n");
            writeFile(psB, "<#\nnew help\n#>\n$x = 1 # note B\n");
            const auto psCmp = textcompare::compareTextFiles(psA, psB, mlOpts);
            failures += !require(psCmp.ok && psCmp.equal,
                                 "PowerShell multiline <# ... #> and # comments should be ignored");

            const QString ymlA = directory.filePath(QStringLiteral("a.yaml"));
            const QString ymlB = directory.filePath(QStringLiteral("b.yaml"));
            writeFile(ymlA, "name: app # old\nport: 8080\n");
            writeFile(ymlB, "name: app # new\nport: 8080\n");
            const auto ymlCmp = textcompare::compareTextFiles(ymlA, ymlB, mlOpts);
            failures += !require(ymlCmp.ok && ymlCmp.equal,
                                 "YAML # comments should be ignored when ignoreComments=true");

            // v6.5.0-1 [P1]: compareTextContents must honor languageHintPath for ignoreComments
            textcompare::TextCompareOptions memOpts;
            memOpts.ignoreComments = true;
            memOpts.hideMinor = true;
            memOpts.languageHintPath = QStringLiteral("live_edit.cpp");
            const auto memCmp = textcompare::compareTextContents(
                QStringLiteral("int x = 1; // left comment\n/* block A */\nreturn x;\n"),
                QStringLiteral("int x = 1; // right comment\n/* block B */\nreturn x;\n"),
                memOpts);
            failures += !require(memCmp.ok && memCmp.equal && memCmp.differences.isEmpty(),
                                 "compareTextContents must honor languageHintPath so ignoreComments works in live editing");

            // v6.5.0-2: textwindow per-line EOL extraction & bounded streaming context window reader
            const QVector<quint8> mixedEols = textwindow::extractPerLineEndings(
                QStringLiteral("alpha\r\nbeta\ngamma\rdelta"));
            failures += !require(mixedEols.size() == 4
                                     && mixedEols[0] == textwindow::LineEndingCrLf
                                     && mixedEols[1] == textwindow::LineEndingLf
                                     && mixedEols[2] == textwindow::LineEndingCr
                                     && mixedEols[3] == textwindow::LineEndingNone,
                                 "extractPerLineEndings must preserve exact per-line CRLF/LF/CR/None tags");

            const QString bigUtf8 = directory.filePath(QStringLiteral("window_utf8.txt"));
            QByteArray utf8Data;
            quint64 offsetOfLine500 = 0;
            for (int i = 1; i <= 1000; ++i) {
                if (i == 500) offsetOfLine500 = static_cast<quint64>(utf8Data.size());
                utf8Data.append(QStringLiteral("LINE_%1_PAYLOAD_DATA").arg(i, 4, 10, QLatin1Char('0')).toUtf8());
                utf8Data.append(i % 2 == 0 ? "\r\n" : "\n");
            }
            writeFile(bigUtf8, utf8Data);
            const auto winMid = textwindow::readWindowAroundOffset(bigUtf8, offsetOfLine500, 500, 10, 10, 8192);
            failures += !require(winMid.ok && winMid.lines.size() == 21
                                     && winMid.targetLineIndex == 10
                                     && winMid.lines.at(10) == QStringLiteral("LINE_0500_PAYLOAD_DATA")
                                     && winMid.lineNumbers.at(10) == 500
                                     && winMid.lineNumbers.first() == 490
                                     && winMid.lineEndings.at(10) == textwindow::LineEndingCrLf
                                     && winMid.lineEndings.at(9) == textwindow::LineEndingLf,
                                 "readWindowAroundOffset must return exact +/-10 bounded UTF-8 context window with line numbers and per-line EOL");

            const QString bigUtf16 = directory.filePath(QStringLiteral("window_utf16le.txt"));
            QString u16Body;
            for (int i = 1; i <= 200; ++i) {
                u16Body += QStringLiteral("中文行_%1\r\n").arg(i);
            }
            const QByteArray u16Raw = textcodec::encodeText(
                u16Body, textcodec::Encoding::Utf16Le, true, QByteArray("\r\n"));
            writeFile(bigUtf16, u16Raw);
            // Seek to an intentionally odd byte offset in the middle to verify 2-byte UTF-16 stride alignment.
            const auto winU16 = textwindow::readWindowAroundOffset(
                bigUtf16, static_cast<quint64>(u16Raw.size() / 2) | 1ull, 0, 5, 5, 4096);
            failures += !require(winU16.ok && winU16.encoding == textcodec::Encoding::Utf16Le
                                     && winU16.targetLineIndex >= 0
                                     && winU16.lines.at(winU16.targetLineIndex).startsWith(QString::fromUtf8("中文行_"))
                                     && winU16.lineEndings.at(winU16.targetLineIndex) == textwindow::LineEndingCrLf,
                                 "readWindowAroundOffset must align odd mid-file seek offsets cleanly for UTF-16LE BOM files");

            // H5 boundary: oversized >16 KiB single UTF-8 Chinese line with target inside must NOT be dropped or produce U+FFFD
            const QString longLinePath = directory.filePath(QStringLiteral("window_long_utf8.txt"));
            const QByteArray longChunk = QString::fromUtf8("中文超长行片段_").repeated(1200).toUtf8();
            writeFile(longLinePath, longChunk + "\nshort_tail_line\n");
            const auto winLong = textwindow::readWindowAroundOffset(
                longLinePath, static_cast<quint64>(longChunk.size() / 2) + 1, 1, 2, 2, 4096);
            failures += !require(winLong.ok && winLong.targetLineIndex == 0
                                     && !winLong.lines.isEmpty()
                                     && !winLong.lines.first().contains(QChar::ReplacementCharacter),
                                 "readWindowAroundOffset must keep oversized target line and trim partial UTF-8 edge bytes cleanly");

            // v6.6.0-1: JSONC comments + lossless 64-bit integers (> 2^53)
            {
                textcompare::TextCompareOptions jsoncOpts;
                jsoncOpts.structuredFormat = textcompare::StructuredFormat::Json;
                const auto jsoncDiff = textcompare::compareTextContents(
                    QStringLiteral("// comment A\n{\"id\": 9007199254740993, /* block */ \"k\": 1,}\n"),
                    QStringLiteral("// comment B\n{\"k\": 1, \"id\": 9007199254740994}\n"),
                    jsoncOpts);
                failures += !require(jsoncDiff.ok && !jsoncDiff.equal && jsoncDiff.notice.isEmpty()
                                         && jsoncDiff.differences.size() == 1
                                         && jsoncDiff.differences.first().textA.contains(QStringLiteral("9007199254740993"))
                                         && jsoncDiff.differences.first().textB.contains(QStringLiteral("9007199254740994")),
                                     "JSONC structured compare must strip comments and preserve 64-bit integer precision");
            }

            // v6.6.0-1: Empty/scanned PDF must NOT report equal, and ToUnicode CMap must decode Chinese
            {
                const QString emptyPdfA = directory.filePath(QStringLiteral("empty_scan_a.pdf"));
                const QString emptyPdfB = directory.filePath(QStringLiteral("empty_scan_b.pdf"));
                writeFile(emptyPdfA, "%PDF-1.4\n1 0 obj\n<< /Subtype /Image /Length 4 >>\nstream\n1234\nendstream\nendobj\n%%EOF\n");
                writeFile(emptyPdfB, "%PDF-1.4\n1 0 obj\n<< /Subtype /Image /Length 4 >>\nstream\n5678\nendstream\nendobj\n%%EOF\n");
                const auto emptyPdfRes = textcompare::compareTextFiles(emptyPdfA, emptyPdfB);
                failures += !require(!emptyPdfRes.ok && !emptyPdfRes.equal && !emptyPdfRes.error.isEmpty(),
                                     "image-only/empty PDF extraction must fail instead of reporting equal");

                const QString cmapPdf = directory.filePath(QStringLiteral("cmap_zh.pdf"));
                writeFile(cmapPdf,
                    "%PDF-1.4\n"
                    "1 0 obj\n<< /Type /Font /ToUnicode 2 0 R >>\nendobj\n"
                    "2 0 obj\n<< /Length 96 >>\nstream\n"
                    "begincmap\n1 beginbfrange\n<2425> <2425> <5357>\nendbfrange\nendcmap\n"
                    "endstream\nendobj\n"
                    "3 0 obj\n<< /Font << /F1 1 0 R >> /Length 30 >>\nstream\n"
                    "BT /F1 12 Tf ($%) Tj ET\n"
                    "endstream\nendobj\n%%EOF\n");
                QString extractedZh, extractErr;
                failures += !require(textcompare::extractDocumentText(cmapPdf, &extractedZh, &extractErr)
                                         && extractedZh.contains(QString::fromUtf8("南")),
                                     "PDF ToUnicode CMap extraction must decode 2-byte Chinese glyphs");
            }

            // v6.6.0-1: >64 KiB tail GB18030 detection without mojibake
            {
                const QString tailA = directory.filePath(QStringLiteral("tail_gbk_a.h"));
                const QString tailB = directory.filePath(QStringLiteral("tail_gbk_b.h"));
                QByteArray prefix(80 * 1024, 'a');
                prefix.replace(40, 1, "\n");
                const QByteArray zhA = textcodec::encodeText(
                    QString::fromUtf8("\n// 尾部中文旧配置\n"), textcodec::Encoding::Gb18030, false, "\n");
                const QByteArray zhB = textcodec::encodeText(
                    QString::fromUtf8("\n// 尾部中文新配置\n"), textcodec::Encoding::Gb18030, false, "\n");
                writeFile(tailA, prefix + zhA);
                writeFile(tailB, prefix + zhB);
                const auto tailRes = textcompare::compareTextFiles(tailA, tailB);
                failures += !require(tailRes.ok && !tailRes.equal && tailRes.differences.size() == 1
                                         && tailRes.differences.first().textA.contains(QString::fromUtf8("尾部中文旧配置"))
                                         && tailRes.differences.first().textB.contains(QString::fromUtf8("尾部中文新配置")),
                                     "files with GB18030 appearing past 64 KiB must decode cleanly without mojibake");
            }

            // v6.6.0-1: Myers >8,000-line gap with edits outside gap must NOT truncate/lose alignment
            {
                QString bigA, bigB;
                bigA.append(QStringLiteral("top_old\n"));
                bigB.append(QStringLiteral("top_new\n"));
                for (int i = 0; i < 200; ++i) {
                    const QString line = QStringLiteral("head_unique_%1\n").arg(i);
                    bigA.append(line);
                    bigB.append(line);
                }
                for (int i = 0; i < 9001; ++i) {
                    bigB.append(QStringLiteral("gap_insert_%1\n").arg(i));
                }
                for (int i = 0; i < 200; ++i) {
                    const QString line = QStringLiteral("tail_unique_%1\n").arg(i);
                    bigA.append(line);
                    bigB.append(line);
                }
                bigA.append(QStringLiteral("bot_old\n"));
                bigB.append(QStringLiteral("bot_new\n"));
                textcompare::TextCompareOptions gapOpts;
                gapOpts.alignMode = textcompare::AlignMode::Myers;
                gapOpts.maxDifferences = 20000;
                const auto gapRes = textcompare::compareTextContents(bigA, bigB, gapOpts);
                failures += !require(gapRes.ok && !gapRes.equal
                                         && gapRes.progress.differencesFound == 9003,
                                     "Myers diff across a 9001-line gap with outer edits must preserve exact alignment");
            }

            // v6.7.0-3 (3A): PDF /ObjStm compressed object stream + indirect /Font dict + TJ kerning spacing
            {
                const QString objStmPdf = directory.filePath(QStringLiteral("objstm_zh.pdf"));
                const QByteArray objStmBody =
                    "10 0 11 46 "
                    "<< /Type /Font /ToUnicode 2 0 R >>            "
                    "<< /F1 10 0 R >>";
                const QByteArray pdfBytes =
                    "%PDF-1.5\n"
                    "1 0 obj\n<< /Type /ObjStm /N 2 /First 12 /Length "
                    + QByteArray::number(objStmBody.size()) + " >>\nstream\n"
                    + objStmBody + "\nendstream\nendobj\n"
                    "2 0 obj\n<< /Length 130 >>\nstream\n"
                    "begincmap\n1 begincodespacerange\n<0000> <FFFF>\nendcodespacerange\n"
                    "2 beginbfchar\n<0001> <4E2D>\n<0002> <6587>\nendbfchar\nendcmap\n"
                    "endstream\nendobj\n"
                    "3 0 obj\n<< /Resources << /Font 11 0 R >> /Length 48 >>\nstream\n"
                    "BT /F1 12 Tf [<0001> -250 <0002>] TJ ET\n"
                    "endstream\nendobj\n%%EOF\n";
                writeFile(objStmPdf, pdfBytes);
                QString extractedObjStm, objStmErr;
                failures += !require(textcompare::extractDocumentText(objStmPdf, &extractedObjStm, &objStmErr)
                                         && extractedObjStm.contains(QString::fromUtf8("中 文")),
                                     "PDF /ObjStm + indirect /Font dict + TJ kerning must decode Chinese with spacing");
            }

            // v6.7.0-3 (3B): Word-level inline diff + syntax-element importance rules
            {
                textcompare::TextCompareOptions wordOpts;
                wordOpts.inlineDiffMode = textcompare::InlineDiffMode::Word;
                const auto wordDiff = textcompare::compareInlineText(
                    QStringLiteral("alpha_value = 100"), QStringLiteral("beta_value = 200"), wordOpts);
                failures += !require(wordDiff.rangesA.size() == 2 && wordDiff.rangesB.size() == 2
                                         && wordDiff.rangesA.at(0).start == 0 && wordDiff.rangesA.at(0).length == 11
                                         && wordDiff.rangesB.at(0).start == 0 && wordDiff.rangesB.at(0).length == 10,
                                     "Word-level inline diff must highlight whole identifier tokens without char fragmentation");

                textcompare::TextCompareOptions charOpts;
                charOpts.inlineDiffMode = textcompare::InlineDiffMode::Character;
                const auto charDiff = textcompare::compareInlineText(
                    QStringLiteral("abc_1"), QStringLiteral("axc_2"), charOpts);
                failures += !require(charDiff.rangesA.size() == 2 && charDiff.rangesB.size() == 2,
                                     "Character-level inline diff mode must remain selectable");

                textcompare::TextCompareOptions gramOpts;
                gramOpts.languageHintPath = QStringLiteral("sample.cpp");
                gramOpts.hideMinor = true;
                gramOpts.ignoreStrings = true;
                gramOpts.ignoreNumbers = true;
                gramOpts.ignoreIdentifiers = true;
                gramOpts.ignorePreprocessor = true;
                const auto gramRes = textcompare::compareTextContents(
                    QStringLiteral("#include <vector>\nint oldCount = 42;\nconst char* msg = \"hello\";\n"),
                    QStringLiteral("#include <string>\nint newCount = 99;\nconst char* msg = \"world\";\n"),
                    gramOpts);
                failures += !require(gramRes.ok && gramRes.equal && gramRes.differences.isEmpty(),
                                     "Grammar-element ignore rules (strings/numbers/identifiers/preprocessor) must match equivalent structure");

                const auto gramKeyDiff = textcompare::compareTextContents(
                    QStringLiteral("int oldCount = 42;\n"),
                    QStringLiteral("double newCount = 99;\n"),
                    gramOpts);
                failures += !require(gramKeyDiff.ok && !gramKeyDiff.equal,
                                     "Grammar-element ignore rules must still report important keyword/type differences");
            }

            // v6.9.0-1: Expanded 26-language lexer detection, highlighting, and comment stripping
            {
                failures += !require(
                    textlexer::detectLanguage(QStringLiteral("main.rs")) == textlexer::Language::Rust
                        && textlexer::detectLanguage(QStringLiteral("server.go")) == textlexer::Language::Go
                        && textlexer::detectLanguage(QStringLiteral("App.java")) == textlexer::Language::Java
                        && textlexer::detectLanguage(QStringLiteral("Program.cs")) == textlexer::Language::CSharp
                        && textlexer::detectLanguage(QStringLiteral("Main.kt")) == textlexer::Language::Kotlin
                        && textlexer::detectLanguage(QStringLiteral("View.swift")) == textlexer::Language::Swift
                        && textlexer::detectLanguage(QStringLiteral("Cargo.toml")) == textlexer::Language::Toml
                        && textlexer::detectLanguage(QStringLiteral("init.lua")) == textlexer::Language::Lua
                        && textlexer::detectLanguage(QStringLiteral("Rakefile.rb")) == textlexer::Language::Ruby
                        && textlexer::detectLanguage(QStringLiteral("build.bat")) == textlexer::Language::Batch
                        && textlexer::detectLanguage(QStringLiteral("theme.css")) == textlexer::Language::Css
                        && textlexer::detectLanguage(QStringLiteral("Dockerfile")) == textlexer::Language::Dockerfile,
                    "expanded lexer must detect all 12 newly added first-class languages");

                const auto rsToks = textlexer::lexLine(
                    textlexer::Language::Rust, QStringLiteral("pub fn main() -> usize { 42 } // note"));
                const auto luaToks = textlexer::lexLine(
                    textlexer::Language::Lua, QStringLiteral("local x = 1 -- lua comment"));
                const auto dockToks = textlexer::lexLine(
                    textlexer::Language::Dockerfile, QStringLiteral("FROM alpine:3.20 # base"));
                failures += !require(!rsToks.isEmpty() && !luaToks.isEmpty() && !dockToks.isEmpty(),
                                     "newly added languages must emit syntax tokens");

                textcompare::TextCompareOptions luaOpts;
                luaOpts.ignoreComments = true;
                luaOpts.hideMinor = true;
                luaOpts.languageHintPath = QStringLiteral("script.lua");
                const auto luaCmp = textcompare::compareTextContents(
                    QStringLiteral("local a = 1 -- old comment\n"),
                    QStringLiteral("local a = 1 -- new comment\n"),
                    luaOpts);
                failures += !require(luaCmp.ok && luaCmp.equal,
                                     "Lua -- comments must be ignored when ignoreComments=true");

                textcompare::TextCompareOptions rbOpts = luaOpts;
                rbOpts.languageHintPath = QStringLiteral("app.rb");
                const auto rbCmp = textcompare::compareTextContents(
                    QStringLiteral("def run # old\nend\n"),
                    QStringLiteral("def run # new\nend\n"),
                    rbOpts);
                failures += !require(rbCmp.ok && rbCmp.equal,
                                     "Ruby # comments must be ignored when ignoreComments=true");
            }

            // v6.9.0-1: External file converter (stdout & %t modes + compareTextFiles integration)
            {
                QSettings::setDefaultFormat(QSettings::IniFormat);
                QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                                   directory.filePath(QStringLiteral("ext_conv_cfg")));

                const QString cA = directory.filePath(QStringLiteral("alpha.extconv"));
                const QString cB = directory.filePath(QStringLiteral("beta.extconv"));
                writeFile(cA, "line-one\nline-two\n");
                writeFile(cB, "line-one\nline-two\n");

                externalconverter::Rule stdoutRule;
                stdoutRule.id = QStringLiteral("test-stdout");
                stdoutRule.name = QStringLiteral("PsSafeRead");
                stdoutRule.masks = {QStringLiteral("*.extconv")};
                stdoutRule.command = QStringLiteral(
                    "powershell -NoProfile -Command \"Get-Content -LiteralPath $env:COMPARE_INPUT_FILE\"");
                stdoutRule.timeoutMs = 10000;
                stdoutRule.enabled = true;
                externalconverter::setRules({stdoutRule});

                failures += !require(externalconverter::hasConverterForPath(cA)
                                         && textcompare::isDocumentTextPath(cA),
                                     "external converter mask must register into isDocumentTextPath");
                const auto convCmp = textcompare::compareTextFiles(cA, cB);
                failures += !require(convCmp.ok && convCmp.equal,
                                     "compareTextFiles must transparently execute external converter rules");

                externalconverter::Rule targetFileRule = stdoutRule;
                targetFileRule.command = QStringLiteral(
                    "powershell -NoProfile -Command \"Copy-Item -LiteralPath $env:COMPARE_INPUT_FILE -Destination $env:COMPARE_OUTPUT_FILE -Force\"");
                QString targetOut, targetErr;
                failures += !require(
                    externalconverter::runRule(targetFileRule, cA, &targetOut, &targetErr)
                        && targetOut.contains(QStringLiteral("line-two")),
                    "external converter COMPARE_OUTPUT_FILE temp output file mode must succeed");

                externalconverter::Rule failRule = stdoutRule;
                failRule.command = QStringLiteral("cmd /c exit /b 7");
                QString failOut, failErr;
                failures += !require(
                    !externalconverter::runRule(failRule, cA, &failOut, &failErr)
                        && failErr.contains(QStringLiteral("7")),
                    "external converter non-zero exit must fail with Chinese error containing exit code");

                // v8.0.1 security: shell %s/%t interpolation and cmd %VAR% expansion MUST be blocked
                for (const QString& unsafeCmd : {
                         QStringLiteral("cmd /c type \"%s\""),
                         QStringLiteral("powershell -NoProfile -Command \"Get-Content -LiteralPath '%s'\""),
                         QStringLiteral("cmd /c copy /y \"%s\" \"%t\""),
                         QStringLiteral("cmd /c type \"%COMPARE_INPUT_FILE%\"")}) {
                    externalconverter::Rule badRule = stdoutRule;
                    badRule.command = unsafeCmd;
                    QString badOut, badErr;
                    failures += !require(
                        !externalconverter::runRule(badRule, cA, &badOut, &badErr)
                            && badErr.contains(QStringLiteral("命令注入")),
                        "unsafe shell placeholder/cmd env expansion must be rejected before launch");
                }

                // v8.0.1 security: hostile filename metacharacters with safe PowerShell preset
                const QString markerPath = directory.filePath(QStringLiteral("pwned_marker.txt"));
                const QString hostilePath = directory.filePath(
                    QStringLiteral("evil'&$(New-Item pwned);!.sorted.txt"));
                writeFile(hostilePath, "zeta\nalpha\n");
                const auto presets = externalconverter::samplePresets();
                externalconverter::Rule psSortRule;
                for (const auto& p : presets) {
                    if (p.id == QLatin1String("preset-powershell-sort")) {
                        psSortRule = p;
                        break;
                    }
                }
                QString hostileOut, hostileErr;
                failures += !require(
                    !psSortRule.command.isEmpty()
                        && !psSortRule.command.contains(QStringLiteral("%s"))
                        && externalconverter::runRule(psSortRule, hostilePath, &hostileOut, &hostileErr)
                        && hostileOut.indexOf(QStringLiteral("alpha")) >= 0
                        && hostileOut.indexOf(QStringLiteral("zeta")) > hostileOut.indexOf(QStringLiteral("alpha"))
                        && !QFileInfo::exists(markerPath),
                    "PowerShell preset via $env:COMPARE_INPUT_FILE must handle hostile filenames with zero injection");

                externalconverter::reset();
            }

            // v7.0.0-2: Native structured semantic compare (JSON / YAML / TOML / XML / INI)
            {
                // 1. YAML: key order, same-indent sequence, flow mapping, block scalar, merge + round-trip
                const QString yamlA = QStringLiteral(
                    "name: ci\n"
                    "on:\n"
                    "  push:\n"
                    "    branches:\n"
                    "    - main\n"
                    "jobs:\n"
                    "  test:\n"
                    "    steps:\n"
                    "      - {name: Build, run: make}\n"
                    "    note: |\n"
                    "      line one\n"
                    "      line two\n");
                const QString yamlB = QStringLiteral(
                    "jobs:\n"
                    "  test:\n"
                    "    note: |\n"
                    "      line one\n"
                    "      line two\n"
                    "    steps:\n"
                    "      - {run: make, name: Build}\n"
                    "on:\n"
                    "  push:\n"
                    "    branches:\n"
                    "      - main\n"
                    "name: ci\n");
                textcompare::TextCompareOptions yamlOpts;
                yamlOpts.structuredFormat = textcompare::StructuredFormat::Yaml;
                const auto yamlEq = textcompare::compareTextContents(yamlA, yamlB, yamlOpts);
                failures += !require(yamlEq.ok && yamlEq.equal && yamlEq.differences.isEmpty(),
                                     "YAML semantic compare must ignore key order, sequence indent, and flow formatting");

                semantic::Document yDocA, yDocB;
                const bool yParsedA = semantic::parseDocument(yamlA, textcompare::StructuredFormat::Yaml, &yDocA);
                const bool yParsedB = semantic::parseDocument(
                    QStringLiteral("name: ci-prod\njobs:\n  test:\n    retries: 3\n"),
                    textcompare::StructuredFormat::Yaml, &yDocB);
                failures += !require(yParsedA && yParsedB, "YAML documents must parse cleanly");
                if (yParsedA && yParsedB) {
                    const auto yDiff = semantic::diffDocuments(yDocA, yDocB);
                    failures += !require(yDiff.ok && yDiff.totalLeafDiffs >= 3,
                                         "YAML semantic diff must report modified and single-side nodes");
                    QVector<QVector<semantic::PathStep>> dPaths;
                    semantic::collectDiffPaths(yDiff.root, &dPaths);
                    QVector<semantic::PathStep> nameStep;
                    nameStep.append({semantic::PathStep::Root, {}, {}, {}, {}, {}, -1});
                    nameStep.append({semantic::PathStep::Key, QStringLiteral("name"), {}, {}, {}, {}, -1});
                    QString mErr;
                    const bool merged = semantic::applySubtreeMerge(&yDocB, yDocA, nameStep, &mErr);
                    QString serializedYaml;
                    const bool serOk = merged && semantic::serializeDocument(yDocB, &serializedYaml, &mErr);
                    semantic::Document yVerify;
                    const bool reparsed = serOk && semantic::parseDocument(
                        serializedYaml, textcompare::StructuredFormat::Yaml, &yVerify);
                    failures += !require(merged && serOk && reparsed
                                             && serializedYaml.contains(QStringLiteral("name: ci")),
                                         "YAML subtree merge must produce valid round-trippable YAML");
                }

                // 2. TOML: dotted keys, [table], [[array_of_tables]], multiline string, inline table, merge
                const QString tomlA = QStringLiteral(
                    "[package]\n"
                    "name = \"demo\"\n"
                    "version = \"1.0.0\" # comment\n"
                    "meta.author = \"alice\"\n"
                    "desc = \"\"\"\nhello\nworld\"\"\"\n"
                    "[[bin]]\n"
                    "name = \"app\"\n"
                    "dep = { ver = \"0.1\", opt = true }\n");
                const QString tomlB = QStringLiteral(
                    "[[bin]]\n"
                    "dep = { opt = true, ver = \"0.1\" }\n"
                    "name = \"app\"\n"
                    "[package]\n"
                    "desc = \"hello\\nworld\"\n"
                    "version = \"1.0.0\"\n"
                    "name = \"demo\"\n"
                    "[package.meta]\n"
                    "author = \"alice\"\n");
                textcompare::TextCompareOptions tomlOpts;
                tomlOpts.structuredFormat = textcompare::StructuredFormat::Toml;
                const auto tomlEq = textcompare::compareTextContents(tomlA, tomlB, tomlOpts);
                failures += !require(tomlEq.ok && tomlEq.equal && tomlEq.differences.isEmpty(),
                                     "TOML semantic compare must normalize dotted keys, table order, comments, and inline tables");

                semantic::Document tDocA, tDocB;
                failures += !require(
                    semantic::parseDocument(tomlA, textcompare::StructuredFormat::Toml, &tDocA)
                    && semantic::parseDocument(
                        QStringLiteral("[package]\nname = \"demo\"\nversion = \"2.0.0\"\n"),
                        textcompare::StructuredFormat::Toml, &tDocB),
                    "TOML documents must parse cleanly");
                QVector<semantic::PathStep> verStep;
                verStep.append({semantic::PathStep::Root, {}, {}, {}, {}, {}, -1});
                verStep.append({semantic::PathStep::Key, QStringLiteral("package"), {}, {}, {}, {}, -1});
                verStep.append({semantic::PathStep::Key, QStringLiteral("version"), {}, {}, {}, {}, -1});
                QString tErr, tOut;
                semantic::Document tVerify;
                failures += !require(
                    semantic::applySubtreeMerge(&tDocB, tDocA, verStep, &tErr)
                    && semantic::serializeDocument(tDocB, &tOut, &tErr)
                    && semantic::parseDocument(tOut, textcompare::StructuredFormat::Toml, &tVerify)
                    && tOut.contains(QStringLiteral("version = \"1.0.0\"")),
                    "TOML subtree merge must round-trip cleanly");

                // 3. XML: keyed child XPath & attribute merge
                semantic::Document xDocA, xDocB;
                failures += !require(
                    semantic::parseDocument(
                        QStringLiteral("<cfg><item id=\"b\" val=\"2\"/><item id=\"a\" val=\"1\"/></cfg>"),
                        textcompare::StructuredFormat::Xml, &xDocA)
                    && semantic::parseDocument(
                        QStringLiteral("<cfg><item id=\"a\" val=\"1\"/><item id=\"b\" val=\"9\"/></cfg>"),
                        textcompare::StructuredFormat::Xml, &xDocB),
                    "XML documents must parse cleanly");
                const auto xDiff = semantic::diffDocuments(xDocA, xDocB);
                failures += !require(xDiff.ok && xDiff.totalLeafDiffs == 1 && xDiff.modifiedCount == 1,
                                     "XML keyed child matching should report only 1 attribute diff despite reordered elements");
                QVector<QVector<semantic::PathStep>> xPaths;
                semantic::collectDiffPaths(xDiff.root, &xPaths);
                failures += !require(!xPaths.isEmpty()
                                         && semantic::applySubtreeMerge(&xDocB, xDocA, xPaths.first(), &tErr)
                                         && semantic::diffDocuments(xDocA, xDocB).totalLeafDiffs == 0,
                                     "XML attribute merge via collected path steps should eliminate the diff");

                // 4. JSON: big-int precision, special key JSONPath escaping, delete via merge
                semantic::Document jDocA, jDocB;
                failures += !require(
                    semantic::parseDocument(
                        QStringLiteral("{\"a.b\":9007199254740993,\"keep\":1}"),
                        textcompare::StructuredFormat::Json, &jDocA)
                    && semantic::parseDocument(
                        QStringLiteral("{\"a.b\":9007199254740995,\"keep\":1,\"extra\":2}"),
                        textcompare::StructuredFormat::Json, &jDocB),
                    "JSON documents with bigints and dotted keys must parse cleanly");
                const auto jDiff = semantic::diffDocuments(jDocA, jDocB);
                failures += !require(jDiff.ok && jDiff.totalLeafDiffs == 2 && jDiff.rightOnlyCount == 1,
                                     "JSON semantic diff must preserve bigint precision and detect extra node");
                QString jOut;
                failures += !require(
                    semantic::serializeDocument(jDocA, &jOut, &tErr)
                    && jOut.contains(QStringLiteral("9007199254740993"))
                    && jOut.contains(QStringLiteral("\"a.b\""))
                    && semantic::formatJsonPathChild(QStringLiteral("$"), QStringLiteral("a.b"))
                        == QStringLiteral("$['a.b']"),
                    "JSON serializer must preserve lossless bigint lexeme and quote dotted keys in JSONPath");

                // v7.0.0-4 / v8.0.0 Batch 2: multi-doc YAML parses into distinct document nodes (never silently merged)
                semantic::Document yMulti;
                QString yMultiSer;
                failures += !require(
                    semantic::parseDocument(QStringLiteral("a: 1\n---\nb: 2\n"),
                                            textcompare::StructuredFormat::Yaml, &yMulti)
                        && yMulti.ok && yMulti.isMultiDocYaml
                        && yMulti.root.kind == semantic::Node::Array && yMulti.root.children.size() == 2
                        && semantic::serializeDocument(yMulti, &yMultiSer)
                        && yMultiSer.contains(QStringLiteral("---\n")),
                    "Multi-document YAML must parse into distinct document nodes rather than silently merging");
                semantic::Document yBomb;
                const QString yamlBomb = QStringLiteral(
                    "a: &a [1, 2]\n"
                    "b: &b [*a, *a, *a, *a]\n"
                    "c: &c [*b, *b, *b, *b]\n"
                    "d: &d [*c, *c, *c, *c]\n"
                    "e: &e [*d, *d, *d, *d]\n"
                    "f: &f [*e, *e, *e, *e]\n"
                    "g: &g [*f, *f, *f, *f]\n"
                    "h: &h [*g, *g, *g, *g]\n"
                    "i: &i [*h, *h, *h, *h]\n"
                    "j: &j [*i, *i, *i, *i]\n");
                failures += !require(
                    !semantic::parseDocument(yamlBomb, textcompare::StructuredFormat::Yaml, &yBomb),
                    "YAML billion-laughs alias bomb must fail cleanly within memory cap");
                semantic::Document yBadTail;
                failures += !require(
                    !semantic::parseDocument(QStringLiteral("a: 1\n\tbad_tab: 2\n"),
                                             textcompare::StructuredFormat::Yaml, &yBadTail),
                    "YAML with unparsed trailing tab-indented lines must fail rather than truncate");

                semantic::Document tNested, tNestedRound;
                QString tNestedOut;
                failures += !require(
                    semantic::parseDocument(
                        QStringLiteral("[[bin]]\nname = \"app\"\n[bin.meta]\nowner = \"ops\"\n"),
                        textcompare::StructuredFormat::Toml, &tNested)
                    && semantic::serializeDocument(tNested, &tNestedOut, &tErr)
                    && tNestedOut.contains(QStringLiteral("[bin.meta]"))
                    && semantic::parseDocument(tNestedOut, textcompare::StructuredFormat::Toml, &tNestedRound)
                    && semantic::diffDocuments(tNested, tNestedRound).totalLeafDiffs == 0,
                    "TOML nested table inside [[array_of_tables]] must preserve [bin.meta] hierarchy");

                semantic::Document xcA, xcB;
                failures += !require(
                    semantic::parseDocument(QStringLiteral("<r><!-- old --><a/></r>"),
                                            textcompare::StructuredFormat::Xml, &xcA)
                    && semantic::parseDocument(QStringLiteral("<r><!-- new --><a/></r>"),
                                               textcompare::StructuredFormat::Xml, &xcB),
                    "XML comment docs must parse cleanly");
                semantic::DiffOptions xcOpts;
                xcOpts.ignoreXmlComments = false;
                failures += !require(
                    semantic::diffDocuments(xcA, xcB, xcOpts).totalLeafDiffs == 1,
                    "XML comment difference must be reported when ignoreXmlComments is false");

                // XML DTD round-trip must preserve equality across auto-formatted re-serialization
                semantic::Document xdA, xdB;
                QString xdOut;
                failures += !require(
                    semantic::parseDocument(
                        QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\n<!DOCTYPE ldml SYSTEM \"ldml.dtd\">\n<ldml><a/></ldml>\n"),
                        textcompare::StructuredFormat::Xml, &xdA)
                    && semantic::serializeDocument(xdA, &xdOut, &tErr)
                    && semantic::parseDocument(xdOut, textcompare::StructuredFormat::Xml, &xdB)
                    && semantic::diffDocuments(xdA, xdB).totalLeafDiffs == 0,
                    "XML DTD node must round-trip cleanly with zero phantom diffs");

                // v7.1.0-1: Structured Semantic Compare 2.0 tests
                // (a) JSONC unterminated block comment must fail
                semantic::Document jBadComment;
                failures += !require(
                    !semantic::parseDocument(QStringLiteral("{\"a\": 1} /* unclosed"),
                                             textcompare::StructuredFormat::Json, &jBadComment),
                    "JSONC with unterminated /* block comment must fail cleanly");

                // (b) JSONC comment-preserving span patch save (modify + add + delete)
                const QString jsoncOrig = QStringLiteral(
                    "{\n"
                    "  // keep this header comment\n"
                    "  \"zKey\": 1,\n"
                    "  \"dropMe\": \"bye\",\n"
                    "  \"big\": 9007199254740993 /* inline note */\n"
                    "}\n");
                semantic::Document jcOrigDoc, jcTargetDoc;
                failures += !require(
                    semantic::parseDocument(jsoncOrig, textcompare::StructuredFormat::Json, &jcOrigDoc),
                    "JSONC orig must parse cleanly");
                jcTargetDoc = jcOrigDoc;
                semantic::Document jcDonor;
                failures += !require(
                    semantic::parseDocument(
                        QStringLiteral("{\"zKey\": 2, \"big\": 9007199254740993, \"added\": \"ok\"}"),
                        textcompare::StructuredFormat::Json, &jcDonor),
                    "JSONC donor must parse cleanly");
                QString pErr;
                const auto makeKeyStep = [](const QString& k) {
                    QVector<semantic::PathStep> s;
                    s.append({semantic::PathStep::Root, {}, {}, {}, {}, {}, -1});
                    s.append({semantic::PathStep::Key, k, {}, {}, {}, {}, -1});
                    return s;
                };
                failures += !require(
                    semantic::applySubtreeMerge(&jcTargetDoc, jcDonor, makeKeyStep(QStringLiteral("zKey")), &pErr)
                    && semantic::applySubtreeMerge(&jcTargetDoc, jcDonor, makeKeyStep(QStringLiteral("dropMe")), &pErr)
                    && semantic::applySubtreeMerge(&jcTargetDoc, jcDonor, makeKeyStep(QStringLiteral("added")), &pErr),
                    "JSONC merge ops must succeed");
                QString jcPatched;
                bool jcFallback = true;
                failures += !require(
                    semantic::patchDocumentText(jsoncOrig, jcOrigDoc, jcTargetDoc, &jcPatched, &jcFallback, &pErr)
                    && !jcFallback
                    && jcPatched.contains(QStringLiteral("// keep this header comment"))
                    && jcPatched.contains(QStringLiteral("/* inline note */"))
                    && jcPatched.contains(QStringLiteral("9007199254740993"))
                    && jcPatched.contains(QStringLiteral("\"zKey\": 2"))
                    && jcPatched.contains(QStringLiteral("\"added\": \"ok\""))
                    && !jcPatched.contains(QStringLiteral("dropMe"))
                    && jcPatched.indexOf(QStringLiteral("\"zKey\"")) < jcPatched.indexOf(QStringLiteral("\"big\"")),
                    "JSONC patch save must preserve comments, key order, and bigints without fallback");

                // (c) YAML comment-preserving patch save
                const QString yamlOrig = QStringLiteral(
                    "# app config\n"
                    "name: demo # service name\n"
                    "port: 8080\n"
                    "old: true\n");
                semantic::Document yOrigDoc, yTargetDoc, yDonor;
                failures += !require(
                    semantic::parseDocument(yamlOrig, textcompare::StructuredFormat::Yaml, &yOrigDoc)
                    && semantic::parseDocument(
                        QStringLiteral("name: prod\nport: 8080\nextra: yes\n"),
                        textcompare::StructuredFormat::Yaml, &yDonor),
                    "YAML patch docs must parse cleanly");
                yTargetDoc = yOrigDoc;
                semantic::applySubtreeMerge(&yTargetDoc, yDonor, makeKeyStep(QStringLiteral("name")), &pErr);
                semantic::applySubtreeMerge(&yTargetDoc, yDonor, makeKeyStep(QStringLiteral("old")), &pErr);
                semantic::applySubtreeMerge(&yTargetDoc, yDonor, makeKeyStep(QStringLiteral("extra")), &pErr);
                QString yPatched;
                bool yFallback = true;
                failures += !require(
                    semantic::patchDocumentText(yamlOrig, yOrigDoc, yTargetDoc, &yPatched, &yFallback, &pErr)
                    && !yFallback
                    && yPatched.contains(QStringLiteral("# app config"))
                    && yPatched.contains(QStringLiteral("# service name"))
                    && yPatched.contains(QStringLiteral("name: prod"))
                    && yPatched.contains(QStringLiteral("extra: \"yes\""))
                    && !yPatched.contains(QStringLiteral("old:")),
                    "YAML patch save must preserve comments and key order without fallback");

                // (c2) v7.1.0-4 audit regressions: YAML next-key comment, quoted key colon, %YAML directive, JSON single-line comma, INI trailing text
                {
                    const QString ycOrig = QStringLiteral(
                        "a: 1\n"
                        "# comment for b\n"
                        "b: 2\n"
                        "\"http://example\": old\n");
                    const QString ycDonorText = QStringLiteral(
                        "b: 2\n"
                        "\"http://example\": new\n");
                    semantic::Document ycO, ycT, ycD;
                    failures += !require(
                        semantic::parseDocument(ycOrig, textcompare::StructuredFormat::Yaml, &ycO)
                        && semantic::parseDocument(ycDonorText, textcompare::StructuredFormat::Yaml, &ycD),
                        "YAML comment-boundary regression docs must parse");
                    ycT = ycO;
                    QVector<semantic::PathStep> sDelA{
                        {semantic::PathStep::Root, {}, {}, {}, {}, {}, -1},
                        {semantic::PathStep::Key, QStringLiteral("a"), {}, {}, {}, {}, -1}};
                    QVector<semantic::PathStep> sUrl{
                        {semantic::PathStep::Root, {}, {}, {}, {}, {}, -1},
                        {semantic::PathStep::Key, QStringLiteral("http://example"), {}, {}, {}, {}, -1}};
                    semantic::applySubtreeMerge(&ycT, ycD, sDelA, &pErr);
                    semantic::applySubtreeMerge(&ycT, ycD, sUrl, &pErr);
                    QString ycOut;
                    bool ycFb = true;
                    failures += !require(
                        semantic::patchDocumentText(ycOrig, ycO, ycT, &ycOut, &ycFb, &pErr)
                        && !ycFb
                        && ycOut.contains(QStringLiteral("# comment for b"))
                        && ycOut.contains(QStringLiteral("new")),
                        "YAML patch must preserve next key's comment on delete and handle quoted key colons");

                    QVector<semantic::YamlDocSlice> dirSlices;
                    failures += !require(
                        semantic::splitYamlDocuments(
                            QStringLiteral("%YAML 1.2\n---\nkind: ConfigMap\nname: one\n---\nkind: Secret\nname: two\n"),
                            &dirSlices)
                        && dirSlices.size() == 2
                        && dirSlices.at(0).rawText.contains(QStringLiteral("ConfigMap")),
                        "splitYamlDocuments must not flush %YAML directive as a separate document");

                    const QString sjOrig = QStringLiteral("{\"a\": 1, \"b\": 2}");
                    const QString sjDonorText = QStringLiteral("{\"a\": 1, \"c\": 3}");
                    semantic::Document sjO, sjT, sjD;
                    failures += !require(
                        semantic::parseDocument(sjOrig, textcompare::StructuredFormat::Json, &sjO)
                        && semantic::parseDocument(sjDonorText, textcompare::StructuredFormat::Json, &sjD),
                        "single-line JSON regression docs must parse");
                    sjT = sjO;
                    QVector<semantic::PathStep> sDelB{
                        {semantic::PathStep::Root, {}, {}, {}, {}, {}, -1},
                        {semantic::PathStep::Key, QStringLiteral("b"), {}, {}, {}, {}, -1}};
                    QVector<semantic::PathStep> sAddC{
                        {semantic::PathStep::Root, {}, {}, {}, {}, {}, -1},
                        {semantic::PathStep::Key, QStringLiteral("c"), {}, {}, {}, {}, -1}};
                    semantic::applySubtreeMerge(&sjT, sjD, sDelB, &pErr);
                    semantic::applySubtreeMerge(&sjT, sjD, sAddC, &pErr);
                    QString sjOut;
                    bool sjFb = true;
                    failures += !require(
                        semantic::patchDocumentText(sjOrig, sjO, sjT, &sjOut, &sjFb, &pErr)
                        && !sjFb
                        && !sjOut.contains(QStringLiteral(",,")),
                        "single-line JSON delete-last + add must not produce double commas");
                }

                // (d) Multi-document YAML split (ignoring --- inside block scalar) and lossless slice replace
                const QString multiYaml = QStringLiteral(
                    "kind: Service\n"
                    "metadata:\n"
                    "  name: mysql\n"
                    "notes: |\n"
                    "  line1\n"
                    "  ---\n"
                    "  line2\n"
                    "---\n"
                    "# second doc comment\n"
                    "kind: Deployment\n"
                    "metadata:\n"
                    "  name: api\n"
                    "replicas: 2\n");
                QVector<semantic::YamlDocSlice> ySlices;
                failures += !require(
                    semantic::splitYamlDocuments(multiYaml, &ySlices)
                    && ySlices.size() == 2
                    && ySlices.at(0).label.contains(QStringLiteral("Service/mysql"))
                    && ySlices.at(1).label.contains(QStringLiteral("Deployment/api")),
                    "Multi-doc YAML split must find 2 docs, ignore indented ---, and generate labels");
                const QString replacedYaml = semantic::replaceYamlDocumentSlice(
                    ySlices, 1, ySlices.at(1).rawText.trimmed().replace(QStringLiteral("replicas: 2"), QStringLiteral("replicas: 5")));
                failures += !require(
                    replacedYaml.contains(QStringLiteral("replicas: 5"))
                    && replacedYaml.contains(QStringLiteral("# second doc comment"))
                    && replacedYaml.contains(QStringLiteral("  ---\n  line2")),
                    "Replacing one YAML slice must preserve untouched doc and block scalar verbatim");

                // (e) TOML comment-preserving patch save
                const QString tomlOrig = QStringLiteral(
                    "# cargo cfg\n"
                    "[package]\n"
                    "name = \"app\" # pkg\n"
                    "version = \"1.0.0\"\n");
                semantic::Document tmOrig, tmTarget, tmDonor;
                failures += !require(
                    semantic::parseDocument(tomlOrig, textcompare::StructuredFormat::Toml, &tmOrig)
                    && semantic::parseDocument(
                        QStringLiteral("[package]\nname = \"app2\"\nversion = \"1.0.0\"\n"),
                        textcompare::StructuredFormat::Toml, &tmDonor),
                    "TOML patch docs must parse");
                tmTarget = tmOrig;
                QVector<semantic::PathStep> tmStep;
                tmStep.append({semantic::PathStep::Root, {}, {}, {}, {}, {}, -1});
                tmStep.append({semantic::PathStep::Key, QStringLiteral("package"), {}, {}, {}, {}, -1});
                tmStep.append({semantic::PathStep::Key, QStringLiteral("name"), {}, {}, {}, {}, -1});
                semantic::applySubtreeMerge(&tmTarget, tmDonor, tmStep, &pErr);
                QString tmPatched;
                bool tmFallback = true;
                failures += !require(
                    semantic::patchDocumentText(tomlOrig, tmOrig, tmTarget, &tmPatched, &tmFallback, &pErr)
                    && !tmFallback
                    && tmPatched.contains(QStringLiteral("# cargo cfg"))
                    && tmPatched.contains(QStringLiteral("# pkg"))
                    && tmPatched.contains(QStringLiteral("name = \"app2\"")),
                    "TOML patch save must preserve comments without fallback");

                // (f) INI inline comment handling, unclosed section rejection, comment-preserving save
                semantic::Document iniBad, iniOrig, iniTarget, iniDonor;
                failures += !require(
                    !semantic::parseDocument(QStringLiteral("[unclosed\na=1\n"),
                                             textcompare::StructuredFormat::Ini, &iniBad),
                    "INI with unclosed section bracket must fail cleanly");
                const QString iniText = QStringLiteral(
                    "; header\n"
                    "[sec]\n"
                    "url = http://a.b#frag ; real comment\n"
                    "port = 80 # http port\n");
                failures += !require(
                    semantic::parseDocument(iniText, textcompare::StructuredFormat::Ini, &iniOrig)
                    && semantic::parseDocument(
                        QStringLiteral("[sec]\nurl = http://a.b#frag\nport = 443\n"),
                        textcompare::StructuredFormat::Ini, &iniDonor),
                    "INI inline comment docs must parse cleanly");
                failures += !require(
                    semantic::diffDocuments(iniOrig, iniDonor).totalLeafDiffs == 1,
                    "INI parser must preserve #frag inside URL while ignoring space-preceded inline comment");
                iniTarget = iniOrig;
                QVector<semantic::PathStep> iniStep;
                iniStep.append({semantic::PathStep::Root, {}, {}, {}, {}, {}, -1});
                iniStep.append({semantic::PathStep::Key, QStringLiteral("sec"), {}, {}, {}, {}, -1});
                iniStep.append({semantic::PathStep::Key, QStringLiteral("port"), {}, {}, {}, {}, -1});
                semantic::applySubtreeMerge(&iniTarget, iniDonor, iniStep, &pErr);
                QString iniPatched;
                bool iniFallback = true;
                failures += !require(
                    semantic::patchDocumentText(iniText, iniOrig, iniTarget, &iniPatched, &iniFallback, &pErr)
                    && !iniFallback
                    && iniPatched.contains(QStringLiteral("; header"))
                    && iniPatched.contains(QStringLiteral("# http port"))
                    && iniPatched.contains(QStringLiteral("port = 443")),
                    "INI patch save must preserve comments without fallback");

                // (g) XML mixed-content whitespace preservation
                semantic::Document xmA, xmB;
                failures += !require(
                    semantic::parseDocument(QStringLiteral("<p>Hello <b>world</b>!</p>"),
                                            textcompare::StructuredFormat::Xml, &xmA)
                    && semantic::parseDocument(QStringLiteral("<p>Hello<b>world</b>!</p>"),
                                               textcompare::StructuredFormat::Xml, &xmB)
                    && semantic::diffDocuments(xmA, xmB).totalLeafDiffs > 0,
                    "XML mixed-content whitespace difference must not be silently trimmed away");

                // (h) Delta-patch capture/restore & index-shift-safe multi-merge sorting
                semantic::Document arrA, arrB;
                failures += !require(
                    semantic::parseDocument(QStringLiteral("[10]"), textcompare::StructuredFormat::Json, &arrA)
                    && semantic::parseDocument(QStringLiteral("[10, 20, 30, 40]"),
                                               textcompare::StructuredFormat::Json, &arrB),
                    "Array multi-merge docs must parse");
                QVector<QVector<semantic::PathStep>> rawMulti;
                auto makeIdxStep = [](int i) {
                    QVector<semantic::PathStep> s;
                    s.append({semantic::PathStep::Root, {}, {}, {}, {}, {}, -1});
                    s.append({semantic::PathStep::Index, {}, {}, {}, {}, {}, i});
                    return s;
                };
                rawMulti.append(makeIdxStep(1));
                rawMulti.append(makeIdxStep(3));
                QVector<QVector<semantic::PathStep>> safeMulti;
                semantic::sortMergeStepsSafe(rawMulti, arrB, arrA, &safeMulti);
                failures += !require(
                    safeMulti.size() == 2 && safeMulti.at(0).last().index == 3
                    && safeMulti.at(1).last().index == 1,
                    "Array multi-delete must sort descending to prevent index shift");
                semantic::CapturedNode snap3, snap1;
                semantic::captureNodeAtSteps(arrB, safeMulti.at(0), &snap3);
                semantic::applySubtreeMerge(&arrB, arrA, safeMulti.at(0), &pErr);
                semantic::captureNodeAtSteps(arrB, safeMulti.at(1), &snap1);
                semantic::applySubtreeMerge(&arrB, arrA, safeMulti.at(1), &pErr);
                failures += !require(
                    arrB.root.children.size() == 2
                    && arrB.root.children.at(0).textVal == QStringLiteral("10")
                    && arrB.root.children.at(1).textVal == QStringLiteral("30"),
                    "Deleting array [3] and [1] must leave [10, 30]");
                // Roll back in reverse order using delta snapshots (replaceInPlace=false for deleted items)
                semantic::applyCapturedNode(&arrB, safeMulti.at(1), snap1, false, &pErr);
                semantic::applyCapturedNode(&arrB, safeMulti.at(0), snap3, false, &pErr);
                failures += !require(
                    arrB.root.children.size() == 4
                    && arrB.root.children.at(1).textVal == QStringLiteral("20")
                    && arrB.root.children.at(3).textVal == QStringLiteral("40"),
                    "Delta-patch rollback must restore deleted array items at their exact original indices");
            }
        }
    }

    // v7.7.1 P1-1A: Standard mode uses xdiff Histogram + indent heuristic cleanly
    {
        const QString histLeft = QStringLiteral(
            "void alpha() {\n"
            "    workA();\n"
            "}\n"
            "\n"
            "void gamma() {\n"
            "    workC();\n"
            "}\n");
        const QString histRight = QStringLiteral(
            "void alpha() {\n"
            "    workA();\n"
            "}\n"
            "\n"
            "void beta() {\n"
            "    workB();\n"
            "}\n"
            "\n"
            "void gamma() {\n"
            "    workC();\n"
            "}\n");
        textcompare::TextCompareOptions histOpts;
        histOpts.alignMode = textcompare::AlignMode::Standard;
        const auto histRes = textcompare::compareTextContents(histLeft, histRight, histOpts);
        failures += !require(histRes.ok && !histRes.equal && histRes.differences.size() == 4
                                 && histRes.differences.at(0).kind == textcompare::RightOnly
                                 && histRes.differences.at(0).textB == QStringLiteral("void beta() {")
                                 && histRes.differences.at(1).kind == textcompare::RightOnly
                                 && histRes.differences.at(2).kind == textcompare::RightOnly
                                 && histRes.differences.at(3).kind == textcompare::RightOnly,
                             "Standard mode (xdiff Histogram + indent heuristic) must group newly inserted function cleanly without splitting surrounding blocks");
    }

    // v7.8.0 Track B: AlignMode::Unsorted (multiset line pairing, duplicate multiplicity, rules, RTF compareTextFiles)
    {
        // 1. Pure permutation compares equal
        textcompare::TextCompareOptions uOpts;
        uOpts.alignMode = textcompare::AlignMode::Unsorted;
        const auto permRes = textcompare::compareTextContents(
            QStringLiteral("gamma\nalpha\nbeta\n"),
            QStringLiteral("alpha\nbeta\ngamma\n"),
            uOpts);
        failures += !require(permRes.ok && permRes.equal && permRes.differences.isEmpty(),
                             "Unsorted mode must compare permuted identical line sets as equal");

        // 2. Duplicate lines preserve exact multiplicity (3x 'x' vs 1x 'x' -> 2 LeftOnly diffs)
        const auto dupRes = textcompare::compareTextContents(
            QStringLiteral("x\ny\nx\nx\n"),
            QStringLiteral("y\nx\n"),
            uOpts);
        failures += !require(dupRes.ok && !dupRes.equal && dupRes.differences.size() == 2
                                 && dupRes.differences.at(0).kind == textcompare::LeftOnly
                                 && dupRes.differences.at(0).lineA == 3
                                 && dupRes.differences.at(1).kind == textcompare::LeftOnly
                                 && dupRes.differences.at(1).lineA == 4,
                             "Unsorted mode must preserve exact multiplicity of duplicate lines");

        // 3. Symmetric duplicates + unique leftovers on both sides
        const auto symRes = textcompare::compareTextContents(
            QStringLiteral("a\nb\nb\nonlyL\n"),
            QStringLiteral("b\na\na\nonlyR\n"),
            uOpts);
        failures += !require(symRes.ok && !symRes.equal && symRes.differences.size() == 4
                                 && symRes.differences.at(0).kind == textcompare::LeftOnly
                                 && symRes.differences.at(0).textA == QStringLiteral("b")
                                 && symRes.differences.at(1).kind == textcompare::LeftOnly
                                 && symRes.differences.at(1).textA == QStringLiteral("onlyL")
                                 && symRes.differences.at(2).kind == textcompare::RightOnly
                                 && symRes.differences.at(2).textB == QStringLiteral("a")
                                 && symRes.differences.at(3).kind == textcompare::RightOnly
                                 && symRes.differences.at(3).textB == QStringLiteral("onlyR"),
                             "Unsorted mode must report extra duplicates and unique unmatched lines on both sides");

        // 4. Cooperation with ignoreWhitespace, ignoreCase, ignorePatterns & two-pass exact-first minor pairing
        textcompare::TextCompareOptions ruleOpts;
        ruleOpts.alignMode = textcompare::AlignMode::Unsorted;
        ruleOpts.ignoreWhitespace = true;
        ruleOpts.ignoreCase = true;
        ruleOpts.ignorePatterns = {QStringLiteral("\\[\\d{2}:\\d{2}\\]")};
        ruleOpts.hideMinor = true;
        const auto ruleEq = textcompare::compareTextContents(
            QStringLiteral("[10:01]   Beta   Value \n[10:02] ALPHA\n"),
            QStringLiteral("[23:59] alpha\n[00:00] beta value\n"),
            ruleOpts);
        failures += !require(ruleEq.ok && ruleEq.equal && ruleEq.differences.isEmpty(),
                             "Unsorted mode with ignoreWhitespace/ignoreCase/ignorePatterns/hideMinor must pair normalized fingerprints");

        // When hideMinor=false, exact raw matches must pair first so swapped exact duplicates produce 0 minor diffs
        ruleOpts.hideMinor = false;
        const auto exactFirst = textcompare::compareTextContents(
            QStringLiteral("Apple\napple\n"),
            QStringLiteral("apple\nApple\n"),
            ruleOpts);
        failures += !require(exactFirst.ok && exactFirst.equal && exactFirst.differences.isEmpty(),
                             "Unsorted two-pass exact-first pairing must not emit false minor diffs when exact raw partners exist");

        // Genuine minor diff when only case-differing partner exists
        const auto genuineMinor = textcompare::compareTextContents(
            QStringLiteral("Beta\nALPHA\n"),
            QStringLiteral("alpha\nBeta\n"),
            ruleOpts);
        failures += !require(genuineMinor.ok && !genuineMinor.equal && genuineMinor.differences.size() == 1
                                 && genuineMinor.differences.first().kind == textcompare::Modified
                                 && genuineMinor.differences.first().minor
                                 && genuineMinor.differences.first().lineA == 2
                                 && genuineMinor.differences.first().lineB == 1,
                             "Unsorted mode with hideMinor=false must classify normalized-only match as minor Modified");

        // Manual alignments notice in Unsorted mode
        textcompare::TextCompareOptions maUnsorted = uOpts;
        textcompare::ManualAlignment maPin;
        maPin.kind = textcompare::ManualAlignment::AlignLines;
        maPin.firstLineA = 1; maPin.lastLineA = 1;
        maPin.firstLineB = 1; maPin.lastLineB = 1;
        maUnsorted.manualAlignments.append(maPin);
        const auto maNoticeRes = textcompare::compareTextContents(
            QStringLiteral("b\na\n"), QStringLiteral("a\nb\n"), maUnsorted);
        failures += !require(maNoticeRes.ok && maNoticeRes.equal && !maNoticeRes.notice.isEmpty(),
                             "Unsorted mode with manual alignments must report a Chinese notice");

        // compareTextFiles end-to-end with .rtf documents
        const QString rtfA = directory.filePath(QStringLiteral("docA.rtf"));
        const QString rtfB = directory.filePath(QStringLiteral("docB.rtf"));
        failures += !require(
            writeFile(rtfA, QByteArray("{\\rtf1\\ansi Line One\\par Line Two A\\par}"))
                && writeFile(rtfB, QByteArray("{\\rtf1\\ansi Line One\\par Line Two B\\par}")),
            "RTF fixtures for compareTextFiles should be written");
        const auto rtfCmp = textcompare::compareTextFiles(rtfA, rtfB);
        failures += !require(rtfCmp.ok && !rtfCmp.equal && rtfCmp.differences.size() == 1
                                 && rtfCmp.differences.first().lineA == 2,
                             "compareTextFiles should extract and compare .rtf documents");

        // v7.11.0 Batch 3: PagedTextIndex 64-bit sparse checkpoints, bounded LRU, streaming find & handle release
        {
            const QString pagedPath = directory.filePath(QStringLiteral("paged_multiline.log"));
            QByteArray raw;
            raw.reserve(120000);
            quint64 line500Off = 0;
            for (int i = 1; i <= 1100; ++i) {
                if (i == 500) line500Off = static_cast<quint64>(raw.size());
                raw.append(QStringLiteral("ROW_%1_ALPHA_%2_中文记录").arg(i, 4, 10, QLatin1Char('0')).arg(i == 777 ? QStringLiteral("NEEDLE_TOKEN") : QStringLiteral("COMMON")).toUtf8());
                raw.append((i % 2 == 0) ? "\r\n" : "\n");
            }
            failures += !require(writeFile(pagedPath, raw), "paged_multiline.log should be written");

            textwindow::PagedTextIndex idx;
            QString err;
            failures += !require(idx.buildIndex(pagedPath, QString(), nullptr, &err)
                                     && idx.isOpen() && idx.totalLines() == 1100
                                     && idx.checkpoints().size() == 5,
                                 "PagedTextIndex must build sparse 256-line checkpoints with exact line count");
            idx.resetOpenCount();

            textwindow::PagedLineInfo l500;
            failures += !require(idx.readLine(499, &l500) && l500.lineNumber1 == 500
                                     && l500.byteOffset == line500Off
                                     && l500.lineEnding == textwindow::LineEndingCrLf
                                     && l500.text.startsWith(QStringLiteral("ROW_0500_ALPHA_")),
                                 "PagedTextIndex::readLine must decode exact mid-file line and byte offset");
            failures += !require(idx.lineForByteOffset(line500Off + 4) == 499
                                     && idx.byteOffsetForLine(499) == line500Off,
                                 "PagedTextIndex offset<->line lookup must round-trip accurately");
            // Touch all pages and verify zero file re-opens and bounded LRU <= 8
            for (int p = 0; p < 1100; p += 137) {
                textwindow::PagedLineInfo tmp;
                failures += !require(idx.readLine(static_cast<quint64>(p), &tmp)
                                         && tmp.lineNumber1 == static_cast<quint64>(p + 1),
                                     "PagedTextIndex random reads must succeed across all pages");
            }
            failures += !require(idx.openCount() == 0 && idx.cachedPageCount() <= textwindow::PagedTextIndex::kMaxCachedPages,
                                 "PagedTextIndex scrolling must perform 0 file reopens and stay within bounded LRU cache");

            // Copy range preserving original EOLs
            bool trunc = false;
            const QString copied = idx.copyRange(498, 0, 500, 8, 1024 * 1024, &trunc);
            failures += !require(!trunc && copied.contains(QStringLiteral("ROW_0499_"))
                                     && copied.contains(QStringLiteral("\r\nROW_0501")),
                                 "PagedTextIndex::copyRange must preserve original line endings across lines");

            // Streaming forward, backward, wrap-around, regex, and invalid regex find
            std::atomic_bool cancelFlag{false};
            textwindow::PagedFindOptions fOpts;
            fOpts.needle = QStringLiteral("needle_token");
            fOpts.caseSensitive = false;
            const auto hitFwd = textwindow::PagedTextIndex::findStreaming(
                pagedPath, idx.encoding(), idx.bomBytes(), idx.fileSize(),
                idx.checkpoints(), idx.totalLines(), 0, 0, fOpts, cancelFlag);
            failures += !require(hitFwd.found && !hitFwd.wrapped && hitFwd.lineIndex0 == 776,
                                 "PagedTextIndex::findStreaming must locate case-insensitive match forward");
            const auto hitWrap = textwindow::PagedTextIndex::findStreaming(
                pagedPath, idx.encoding(), idx.bomBytes(), idx.fileSize(),
                idx.checkpoints(), idx.totalLines(), 900, 0, fOpts, cancelFlag);
            failures += !require(hitWrap.found && hitWrap.wrapped && hitWrap.lineIndex0 == 776,
                                 "PagedTextIndex::findStreaming must wrap around when searching past match");
            fOpts.backwards = true;
            const auto hitBack = textwindow::PagedTextIndex::findStreaming(
                pagedPath, idx.encoding(), idx.bomBytes(), idx.fileSize(),
                idx.checkpoints(), idx.totalLines(), 1000, 0, fOpts, cancelFlag);
            failures += !require(hitBack.found && !hitBack.wrapped && hitBack.lineIndex0 == 776,
                                 "PagedTextIndex::findStreaming must support backward search");
            fOpts.useRegex = true;
            fOpts.needle = QStringLiteral("[invalid");
            const auto hitBadRe = textwindow::PagedTextIndex::findStreaming(
                pagedPath, idx.encoding(), idx.bomBytes(), idx.fileSize(),
                idx.checkpoints(), idx.totalLines(), 0, 0, fOpts, cancelFlag);
            failures += !require(!hitBadRe.found && !hitBadRe.error.isEmpty(),
                                 "PagedTextIndex::findStreaming must report invalid regex cleanly");

            // Close releases Windows file handle immediately so file can be removed
            idx.close();
            failures += !require(!idx.isOpen() && idx.cachedPageCount() == 0 && QFile::remove(pagedPath),
                                 "PagedTextIndex::close must release OS file handle immediately");

            // Empty file + oversized single UTF-8 Chinese line + UTF-16LE BOM
            const QString emptyPath = directory.filePath(QStringLiteral("paged_empty.txt"));
            failures += !require(writeFile(emptyPath, QByteArray()), "empty file write");
            failures += !require(idx.buildIndex(emptyPath) && idx.totalLines() == 0,
                                 "PagedTextIndex must handle empty file with 0 lines");
            idx.close();

            const QString longPath = directory.filePath(QStringLiteral("paged_long.txt"));
            const QByteArray longUtf8 = QString::fromUtf8("超长中文单行测试_").repeated(2500).toUtf8() + "\ntail_ok\n";
            failures += !require(writeFile(longPath, longUtf8), "long line file write");
            failures += !require(idx.buildIndex(longPath) && idx.totalLines() == 2,
                                 "PagedTextIndex must index oversized single line + tail");
            textwindow::PagedLineInfo longLine, tailLine;
            failures += !require(idx.readLine(0, &longLine) && longLine.truncated
                                     && !longLine.text.contains(QChar::ReplacementCharacter)
                                     && idx.readLine(1, &tailLine) && tailLine.text == QStringLiteral("tail_ok"),
                                 "PagedTextIndex must truncate oversized line cleanly without UTF-8 corruption");
            idx.close();

            // v7.11.0 P1-3 regression: >2 MiB (kMaxPageReadBytes) single line followed by normal lines in same 256-line page
            const QString hugePagePath = directory.filePath(QStringLiteral("paged_over2mib_line.txt"));
            QByteArray hugeData(2621440, 'X');
            hugeData.append('\n');
            for (int i = 0; i < 20; ++i) {
                hugeData.append(i == 14
                                    ? QByteArray("after_huge_14_FIND_NEEDLE_AFTER_2MIB\n")
                                    : QStringLiteral("after_huge_%1\n").arg(i, 2, 10, QLatin1Char('0')).toUtf8());
            }
            failures += !require(writeFile(hugePagePath, hugeData), "over-2MiB line file write");
            failures += !require(idx.buildIndex(hugePagePath) && idx.totalLines() == 21,
                                 "PagedTextIndex must index >2 MiB line + 20 normal lines in page 0");
            textwindow::PagedLineInfo h0, h1, h15;
            failures += !require(idx.readLine(0, &h0) && h0.truncated && h0.byteLength == 2621441ull,
                                 "PagedTextIndex must report exact byteLength for >2 MiB line");
            failures += !require(idx.readLine(1, &h1) && !h1.truncated
                                     && h1.text == QStringLiteral("after_huge_00")
                                     && h1.byteOffset == 2621441ull,
                                 "PagedTextIndex must decode line after >2 MiB line without blanking or offset drift");
            failures += !require(idx.readLine(15, &h15)
                                     && h15.text == QStringLiteral("after_huge_14_FIND_NEEDLE_AFTER_2MIB")
                                     && idx.lineForByteOffset(h15.byteOffset) == 15,
                                 "PagedTextIndex must preserve text and lineForByteOffset for later lines in same page");
            textwindow::PagedFindOptions hugeFindOpts;
            hugeFindOpts.needle = QStringLiteral("FIND_NEEDLE_AFTER_2MIB");
            const std::atomic_bool hugeFindCancel{false};
            const auto hugeHit = textwindow::PagedTextIndex::findStreaming(
                hugePagePath, idx.encoding(), idx.bomBytes(), idx.fileSize(), idx.checkpoints(),
                idx.totalLines(), 0, 0, hugeFindOpts, hugeFindCancel);
            failures += !require(hugeHit.found && hugeHit.lineIndex0 == 15 && hugeHit.column == 14,
                                 "PagedTextIndex::findStreaming must find matches on lines after a >2 MiB line");
            idx.close();

            const QString u16Path = directory.filePath(QStringLiteral("paged_u16.txt"));
            QString u16Text;
            for (int i = 1; i <= 300; ++i) u16Text += QStringLiteral("宽字符行_%1\r\n").arg(i);
            failures += !require(writeFile(u16Path, textcodec::encodeText(u16Text, textcodec::Encoding::Utf16Le, true, "\r\n")),
                                 "utf16 file write");
            failures += !require(idx.buildIndex(u16Path) && idx.encoding() == textcodec::Encoding::Utf16Le && idx.totalLines() == 300,
                                 "PagedTextIndex must support UTF-16LE BOM indexing");
            textwindow::PagedLineInfo u16Info;
            failures += !require(idx.readLine(299, &u16Info) && u16Info.text == QString::fromUtf8("宽字符行_300"),
                                 "PagedTextIndex must decode UTF-16LE page lines accurately");
            idx.close();
        }
    }

    if (failures == 0) {
        std::cout << "All text comparer tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
