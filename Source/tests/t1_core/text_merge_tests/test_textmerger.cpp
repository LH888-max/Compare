#include "textmerger.h"
#include "textcodec.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) std::cerr << "FAILED: " << message << std::endl;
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
    if (!require(directory.isValid(), "temporary directory should be valid")) return 1;
    const QString base = directory.filePath(QStringLiteral("base.txt"));
    const QString left = directory.filePath(QStringLiteral("left.txt"));
    const QString right = directory.filePath(QStringLiteral("right.txt"));
    int failures = 0;

    failures += !require(writeFile(base, "one\ntwo\nthree\n")
                         && writeFile(left, "one\nLEFT\nthree\n")
                         && writeFile(right, "one\ntwo\nRIGHT\n"),
                         "independent fixtures should be written");
    textmerge::TextMergeResult result = textmerge::mergeTextFiles(base, left, right);
    failures += !require(result.ok && result.clean && result.conflicts.isEmpty()
                         && result.mergedText == QByteArray("one\nLEFT\nRIGHT\n"),
                         "independent left and right edits should merge cleanly");

    failures += !require(writeFile(left, "one\nSAME\nthree\n")
                         && writeFile(right, "one\nSAME\nthree\n"),
                         "identical edit fixtures should be written");
    result = textmerge::mergeTextFiles(base, left, right);
    failures += !require(result.ok && result.clean
                         && result.mergedText == QByteArray("one\nSAME\nthree\n"),
                         "identical edits should be emitted once");

    failures += !require(writeFile(left, "one\nLEFT\nthree\n")
                         && writeFile(right, "one\nRIGHT\nthree\n"),
                         "conflict fixtures should be written");
    result = textmerge::mergeTextFiles(base, left, right);
    failures += !require(result.ok && !result.clean && result.conflicts.size() == 1
                         && result.conflicts.first().baseStartLine == 2
                         && result.conflicts.first().baseEndLine == 2
                         && result.conflicts.first().baseText == QByteArray("two\n")
                         && result.conflicts.first().leftText == QByteArray("LEFT\n")
                         && result.conflicts.first().rightText == QByteArray("RIGHT\n")
                         && result.mergedText.mid(
                                static_cast<int>(result.conflicts.first().outputOffset),
                                static_cast<int>(result.conflicts.first().outputLength))
                            == QByteArray("<<<<<<< LEFT\nLEFT\n||||||| BASE\ntwo\n=======\nRIGHT\n>>>>>>> RIGHT\n")
                         && result.mergedText.contains("<<<<<<< LEFT\nLEFT\n")
                         && result.mergedText.contains("||||||| BASE\ntwo\n")
                         && result.mergedText.contains("=======\nRIGHT\n")
                         && result.mergedText.contains(">>>>>>> RIGHT\n"),
                         "overlapping edits should produce one explicit conflict");

    failures += !require(writeFile(left, "zero\none\ntwo\nthree\n")
                         && writeFile(right, "one\ntwo\nthree\nfour\n"),
                         "insertion fixtures should be written");
    result = textmerge::mergeTextFiles(base, left, right);
    failures += !require(result.ok && result.clean
                         && result.mergedText == QByteArray("zero\none\ntwo\nthree\nfour\n"),
                         "independent boundary insertions should merge cleanly");

    failures += !require(writeFile(left, "one\nthree\n")
                         && writeFile(right, "one\ntwo\nthree\n"),
                         "deletion fixtures should be written");
    result = textmerge::mergeTextFiles(base, left, right);
    failures += !require(result.ok && result.clean
                         && result.mergedText == QByteArray("one\nthree\n"),
                         "one-sided deletion should merge cleanly");

    failures += !require(writeFile(left, "one\n  TWO  \nthree\n")
                         && writeFile(right, "one\ntwo\nthree\n"),
                         "normalization fixtures should be written");
    textmerge::TextMergeOptions normalizedOptions;
    normalizedOptions.ignoreWhitespace = true;
    normalizedOptions.ignoreCase = true;
    result = textmerge::mergeTextFiles(base, left, right, normalizedOptions);
    failures += !require(result.ok && result.clean && result.mergedText == QByteArray("one\ntwo\nthree\n"),
                         "ignored whitespace and case should not create a conflict");

    result = textmerge::mergeTextFiles(base, left, right,
                                       textmerge::TextMergeOptions(), []() { return true; });
    failures += !require(result.canceled && !result.ok,
                         "immediate cancellation should stop the merge");

    textmerge::TextMergeOptions limitedOptions;
    limitedOptions.maxInputBytes = 1;
    result = textmerge::mergeTextFiles(base, left, right, limitedOptions);
    failures += !require(!result.ok && result.error.contains(QString::fromUtf8("内存上限")),
                         "input byte limit should be enforced before reading");

    const QString output = directory.filePath(QStringLiteral("result.txt"));
    QString error;
    atomicwriter::FileSnapshot mergedSnap;
    failures += !require(textmerge::saveMergedText(output, QByteArray("merged\n"), &error, nullptr, &mergedSnap),
                         "merged output should be saved atomically");
    QFile saved(output);
    failures += !require(saved.open(QIODevice::ReadOnly) && saved.readAll() == QByteArray("merged\n"),
                         "saved output should match exactly");
    saved.close();
    // External modification must be rejected when saving with expectedSnapshot
    failures += !require(writeFile(output, QByteArray("externally-changed\n")),
                         "external modification fixture should be written");
    QString conflictErr;
    failures += !require(!textmerge::saveMergedText(output, QByteArray("local-overwrite\n"), &conflictErr, &mergedSnap),
                         "saveMergedText must reject externally modified target when expectedSnapshot is supplied");
    failures += !require(conflictErr.contains(QString::fromUtf8("外部")),
                         "external modification error should explain conflict in Chinese");

    // F1a-4: Manual alignment anchors + ignoreComments in 3-way text merge
    {
        QByteArray baseAnchorData = "alpha\nbody-1\nbody-2\nanchor-target\ntail\n";
        QByteArray leftAnchorData = "alpha\n";
        for (int i = 0; i < 10; ++i) {
            leftAnchorData += QByteArray("left-ins-") + QByteArray::number(i) + "\n";
        }
        leftAnchorData += "anchor-target\ntail\n";
        QByteArray rightAnchorData = "alpha\nbody-1\nbody-2\nanchor-target\ntail-right\n";
        failures += !require(writeFile(base, baseAnchorData)
                             && writeFile(left, leftAnchorData)
                             && writeFile(right, rightAnchorData),
                             "anchor merge fixtures should be written");

        textmerge::TextMergeOptions anchoredOpts;
        anchoredOpts.lookaheadLines = 2;
        const auto autoAligned = textmerge::mergeTextFiles(base, left, right, anchoredOpts);
        failures += !require(autoAligned.ok && autoAligned.clean
                             && autoAligned.mergedText.contains("left-ins-9\nanchor-target\ntail-right\n")
                             && autoAligned.summary.autoLeftCount == 1
                             && autoAligned.summary.autoRightCount == 1,
                             "Patience/Myers engine should cleanly align shifts beyond lookahead=2 without manual anchor");

        // v6.5.0-3: Large 250-line insertion + 120-line deletion (far beyond old 64-line window)
        {
            QByteArray bigBase;
            for (int i = 0; i < 160; ++i) {
                bigBase += "base-line-" + QByteArray::number(i) + "\n";
            }
            QByteArray bigLeft;
            for (int i = 0; i < 20; ++i) {
                bigLeft += "base-line-" + QByteArray::number(i) + "\n";
            }
            for (int i = 0; i < 250; ++i) {
                bigLeft += "left-inserted-" + QByteArray::number(i) + "\n";
            }
            for (int i = 20; i < 160; ++i) {
                bigLeft += "base-line-" + QByteArray::number(i) + "\n";
            }
            QByteArray bigRight;
            for (int i = 0; i < 30; ++i) {
                bigRight += "base-line-" + QByteArray::number(i) + "\n";
            }
            for (int i = 150; i < 160; ++i) {
                bigRight += "base-line-" + QByteArray::number(i) + "\n";
            }
            bigRight += "right-tail-edit\n";
            const QString bBig = directory.filePath(QStringLiteral("big-base.txt"));
            const QString lBig = directory.filePath(QStringLiteral("big-left.txt"));
            const QString rBig = directory.filePath(QStringLiteral("big-right.txt"));
            failures += !require(writeFile(bBig, bigBase)
                                 && writeFile(lBig, bigLeft)
                                 && writeFile(rBig, bigRight),
                                 "large-shift merge fixtures should be written");
            const auto bigRes = textmerge::mergeTextFiles(bBig, lBig, rBig);
            failures += !require(bigRes.ok && bigRes.clean
                                 && bigRes.mergedText.contains("left-inserted-249\nbase-line-20\n")
                                 && !bigRes.mergedText.contains("base-line-100\n")
                                 && bigRes.mergedText.endsWith("base-line-159\nright-tail-edit\n")
                                 && bigRes.summary.autoLeftCount >= 1
                                 && bigRes.summary.autoRightCount >= 1
                                 && !bigRes.sections.isEmpty(),
                                 "250-line insertion and 120-line deletion must merge cleanly without losing sync");
        }

        // Manual anchor in 3-way merge pins specified lines and still merges cleanly
        textmerge::MergeAnchor pin;
        pin.rightSide = false;
        pin.baseLine = 4;
        pin.sideLine = 12;
        anchoredOpts.anchors.append(pin);
        const auto anchored = textmerge::mergeTextFiles(base, left, right, anchoredOpts);
        failures += !require(anchored.ok && anchored.clean
                             && anchored.mergedText.contains("left-ins-9\nanchor-target\ntail-right\n"),
                             "manual anchor pinning base line 4 to left line 12 should merge cleanly");

        // Crossing anchors must be rejected with Chinese diagnostic
        textmerge::TextMergeOptions crossOpts;
        crossOpts.anchors.append(textmerge::MergeAnchor{false, 2, 5});
        crossOpts.anchors.append(textmerge::MergeAnchor{false, 4, 3});
        const auto crossRes = textmerge::mergeTextFiles(base, left, right, crossOpts);
        failures += !require(!crossRes.ok && crossRes.error.contains(QString::fromUtf8("交叉")),
                             "crossing merge anchors must be rejected with Chinese error");

        // ignoreComments prevents false conflicts on comment-only edits
        failures += !require(writeFile(base, "int x = 1; // base\n")
                             && writeFile(left, "int x = 1; // left note\n")
                             && writeFile(right, "int x = 1; // right note\n"),
                             "comment merge fixtures should be written");
        textmerge::TextMergeOptions commentOpts;
        commentOpts.ignoreComments = true;
        const auto commentMerge = textmerge::mergeTextFiles(base, left, right, commentOpts);
        failures += !require(commentMerge.ok && commentMerge.clean,
                             "ignoreComments should allow comment-only 3-way edits to merge cleanly");
        // V5.4-2: 3-way merge of GB18030 and UTF-16 LE Chinese files
        const QByteArray gbBase = textcodec::encodeText(
            QString::fromUtf8("第一行\r\n基准内容\r\n第三行\r\n"),
            textcodec::Encoding::Gb18030, false, QByteArray("\r\n"));
        const QByteArray gbLeft = textcodec::encodeText(
            QString::fromUtf8("第一行\r\n左侧修改\r\n第三行\r\n"),
            textcodec::Encoding::Gb18030, false, QByteArray("\r\n"));
        const QByteArray u16Right = textcodec::encodeText(
            QString::fromUtf8("第一行\r\n基准内容\r\n右侧新增\r\n"),
            textcodec::Encoding::Utf16Le, true, QByteArray("\r\n"));
        failures += !require(writeFile(base, gbBase)
                             && writeFile(left, gbLeft)
                             && writeFile(right, u16Right),
                             "multi-encoding merge fixtures should be written");
        const auto multiMerge = textmerge::mergeTextFiles(base, left, right);
        failures += !require(multiMerge.ok && multiMerge.clean
                             && multiMerge.detectedEncoding == textcodec::Encoding::Gb18030
                             && multiMerge.detectedLineEnding == QByteArray("\r\n")
                             && QString::fromUtf8(multiMerge.mergedText).contains(QString::fromUtf8("左侧修改"))
                             && QString::fromUtf8(multiMerge.mergedText).contains(QString::fromUtf8("右侧新增")),
                             "GB18030 and UTF-16 LE files should merge cleanly and report detected encoding/EOL");

        // Fix-2 regression: base missing trailing newline must not fuse lines or break conflict marker
        const QString noNlBase = directory.filePath(QStringLiteral("nonl-base.txt"));
        const QString noNlLeft = directory.filePath(QStringLiteral("nonl-left.txt"));
        const QString noNlRight = directory.filePath(QStringLiteral("nonl-right.txt"));
        failures += !require(writeFile(noNlBase, "a\nb")
                             && writeFile(noNlLeft, "a\nb\nc")
                             && writeFile(noNlRight, "a\nb"),
                             "no-trailing-newline fixtures should be written");
        const auto noNlClean = textmerge::mergeTextFiles(noNlBase, noNlLeft, noNlRight);
        failures += !require(noNlClean.ok && noNlClean.clean
                             && noNlClean.mergedText == QByteArray("a\nb\nc"),
                             "merging append onto base without trailing newline must not fuse lines");

        failures += !require(writeFile(noNlRight, "a\nb\nd"),
                             "no-trailing-newline conflict right fixture should be written");
        const auto noNlConflict = textmerge::mergeTextFiles(noNlBase, noNlLeft, noNlRight);
        failures += !require(noNlConflict.ok && !noNlConflict.clean
                             && noNlConflict.mergedText.contains("\n<<<<<<< "),
                             "conflict at EOF without trailing newline must place marker on a new line");

        // v6.0.0-2: 2-way merge (empty basePath)
        const QString twoL = directory.filePath(QStringLiteral("two-left.txt"));
        const QString twoR = directory.filePath(QStringLiteral("two-right.txt"));
        failures += !require(writeFile(twoL, "keep1\nleft-only\nkeep2\n")
                             && writeFile(twoR, "keep1\nright-only\nkeep2\n"),
                             "2-way merge fixtures should be written");
        const auto twoMerge = textmerge::mergeTextFiles(QString(), twoL, twoR);
        failures += !require(twoMerge.ok && !twoMerge.clean
                             && twoMerge.conflicts.size() == 1
                             && twoMerge.conflicts.first().leftText == QByteArray("left-only\n")
                             && twoMerge.conflicts.first().rightText == QByteArray("right-only\n")
                             && twoMerge.mergedText.startsWith("keep1\n<<<<<<< ")
                             && twoMerge.mergedText.endsWith("keep2\n"),
                             "2-way merge with empty basePath should preserve common lines and mark diffs as conflicts");

        failures += !require(writeFile(twoR, "keep1\nleft-only\nkeep2\n"),
                             "2-way identical fixture should be written");
        const auto twoClean = textmerge::mergeTextFiles(QString(), twoL, twoR);
        failures += !require(twoClean.ok && twoClean.clean
                             && twoClean.mergedText == QByteArray("keep1\nleft-only\nkeep2\n"),
                             "2-way merge of identical files should succeed cleanly");

        // v6.5.0-3: 2-way merge with manual anchors (disambiguating repeated lines + crossing rejection)
        {
            const QString aTwoL = directory.filePath(QStringLiteral("two-anchor-left.txt"));
            const QString aTwoR = directory.filePath(QStringLiteral("two-anchor-right.txt"));
            failures += !require(writeFile(aTwoL, "hdr\nsep\nA1\nsep\nA2\n")
                                 && writeFile(aTwoR, "hdr\nB0\nsep\nB1\nsep\nA2\n"),
                                 "2-way anchor fixtures should be written");
            textmerge::TextMergeOptions twoAnchorOpts;
            twoAnchorOpts.anchors.append(textmerge::MergeAnchor{true, 2, 5});
            const auto twoAnchored = textmerge::mergeTextFiles(QString(), aTwoL, aTwoR, twoAnchorOpts);
            failures += !require(twoAnchored.ok && !twoAnchored.clean
                                 && twoAnchored.conflicts.size() == 2
                                 && twoAnchored.mergedText.contains("sep\n"),
                                 "2-way merge should honor manual anchors splitting around pinned lines");

            textmerge::TextMergeOptions twoCrossOpts;
            twoCrossOpts.anchors.append(textmerge::MergeAnchor{true, 2, 5});
            twoCrossOpts.anchors.append(textmerge::MergeAnchor{true, 4, 3});
            const auto twoCross = textmerge::mergeTextFiles(QString(), aTwoL, aTwoR, twoCrossOpts);
            failures += !require(!twoCross.ok && twoCross.error.contains(QString::fromUtf8("交叉")),
                                 "2-way merge must reject crossing manual anchors");
        }

        // v6.5.0-3: Section metadata & summary completeness across all 5 SectionSource types
        {
            const QString sBase = directory.filePath(QStringLiteral("sec-base.txt"));
            const QString sLeft = directory.filePath(QStringLiteral("sec-left.txt"));
            const QString sRight = directory.filePath(QStringLiteral("sec-right.txt"));
            failures += !require(writeFile(sBase, "c1\nl0\nc2\nr0\nc3\nb0\nc4\nx0\nc5\n")
                                 && writeFile(sLeft, "c1\nL1\nc2\nr0\nc3\nBOTH\nc4\nXL\nc5\n")
                                 && writeFile(sRight, "c1\nl0\nc2\nR1\nc3\nBOTH\nc4\nXR\nc5\n"),
                                 "section metadata fixtures should be written");
            const auto secRes = textmerge::mergeTextFiles(sBase, sLeft, sRight);
            bool hasCommon = false, hasLeft = false, hasRight = false, hasBothSame = false, hasConflict = false;
            quint64 coveredBytes = 0;
            for (const auto& sec : secRes.sections) {
                coveredBytes += sec.outputLength;
                if (sec.source == textmerge::SectionSource::Common) hasCommon = true;
                else if (sec.source == textmerge::SectionSource::Left) hasLeft = true;
                else if (sec.source == textmerge::SectionSource::Right) hasRight = true;
                else if (sec.source == textmerge::SectionSource::BothSame) hasBothSame = true;
                else if (sec.source == textmerge::SectionSource::Conflict) hasConflict = true;
            }
            failures += !require(secRes.ok && !secRes.clean
                                 && hasCommon && hasLeft && hasRight && hasBothSame && hasConflict
                                 && secRes.summary.autoLeftCount == 1
                                 && secRes.summary.autoRightCount == 1
                                 && secRes.summary.autoBothSameCount == 1
                                 && secRes.summary.conflictCount == 1
                                 && coveredBytes == static_cast<quint64>(secRes.mergedText.size()),
                                 "3-way merge sections and summary should classify all 5 sources and cover 100% of merged output");

            // P0 #4 regression: no orphan newline bytes when ensureBreak fires after EOF-without-LF section
            const QString nbB = directory.filePath(QStringLiteral("nb-base.txt"));
            const QString nbL = directory.filePath(QStringLiteral("nb-left.txt"));
            const QString nbR = directory.filePath(QStringLiteral("nb-right.txt"));
            failures += !require(writeFile(nbB, "x\nb\n")
                                 && writeFile(nbL, "x\na")
                                 && writeFile(nbR, "x\nb\nc\n"),
                                 "no-LF ensureBreak fixtures should be written");
            const auto nbRes = textmerge::mergeTextFiles(nbB, nbL, nbR);
            quint64 nbCovered = 0;
            for (const auto& s : nbRes.sections) nbCovered += s.outputLength;
            failures += !require(nbRes.ok && nbRes.clean
                                 && nbRes.mergedText == QByteArray("x\na\nc\n")
                                 && nbCovered == static_cast<quint64>(nbRes.mergedText.size()),
                                 "ensureBreak newline must belong to preceding section with 100% contiguous byte coverage");
        }

        // v6.6.0-1 Track 4 regressions:
        // (1) Same-origin left-insert [p, p) + right-delete/modify [p, q) must conflict (not silently bypass)
        {
            const QString soB = directory.filePath(QStringLiteral("same-origin-base.txt"));
            const QString soL = directory.filePath(QStringLiteral("same-origin-left.txt"));
            const QString soR = directory.filePath(QStringLiteral("same-origin-right.txt"));
            failures += !require(writeFile(soB, "h\norig\ntail\n")
                                 && writeFile(soL, "h\nleft-inserted\norig\ntail\n")
                                 && writeFile(soR, "h\nright-modified\ntail\n"),
                                 "same-origin insert+modify fixtures should be written");
            const auto soMod = textmerge::mergeTextFiles(soB, soL, soR);
            failures += !require(soMod.ok && !soMod.clean && soMod.conflicts.size() == 1,
                                 "same-origin left-insert + right-modify must emit a conflict");

            failures += !require(writeFile(soR, "h\ntail\n"),
                                 "same-origin insert+delete right fixture should be written");
            const auto soDel = textmerge::mergeTextFiles(soB, soL, soR);
            failures += !require(soDel.ok && !soDel.clean && soDel.conflicts.size() == 1,
                                 "same-origin left-insert + right-delete must emit a conflict");

            // Symmetric: right-insert [p, p) + left-delete [p, q)
            failures += !require(writeFile(soL, "h\ntail\n")
                                 && writeFile(soR, "h\nright-inserted\norig\ntail\n"),
                                 "symmetric same-origin fixtures should be written");
            const auto soSym = textmerge::mergeTextFiles(soB, soL, soR);
            failures += !require(soSym.ok && !soSym.clean && soSym.conflicts.size() == 1,
                                 "same-origin right-insert + left-delete must emit a conflict");

            // Adjacent edits [1, 2) vs [2, 3) must still auto-merge cleanly without false conflict
            failures += !require(writeFile(soB, "a\nb\nc\nd\n")
                                 && writeFile(soL, "a\nB_LEFT\nc\nd\n")
                                 && writeFile(soR, "a\nb\nC_RIGHT\nd\n"),
                                 "adjacent edit fixtures should be written");
            const auto adjRes = textmerge::mergeTextFiles(soB, soL, soR);
            failures += !require(adjRes.ok && adjRes.clean
                                 && adjRes.mergedText == QByteArray("a\nB_LEFT\nC_RIGHT\nd\n"),
                                 "adjacent non-overlapping edits must still merge cleanly");
        }

        // (2) Pure ASCII base inherits GB18030 / UTF-8 BOM from Left/Right and normalizes mixed CRLF/LF
        {
            const QString eB = directory.filePath(QStringLiteral("ascii-base.h"));
            const QString eL = directory.filePath(QStringLiteral("gbk-crlf-left.h"));
            const QString eR = directory.filePath(QStringLiteral("bom-lf-right.h"));
            const QByteArray asciiBase("line1\r\nline2\r\nline3\r\nno_eof_nl");
            const QByteArray gbkLeft = textcodec::encodeText(
                QString::fromUtf8("line1\r\n左侧中文注释\r\nline3\r\nno_eof_nl"),
                textcodec::Encoding::Gb18030, false, QByteArray("\r\n"));
            const QByteArray bomRight = textcodec::encodeText(
                QString::fromUtf8("line1\nline2\n右侧中文注释\nno_eof_nl"),
                textcodec::Encoding::Utf8Bom, true, QByteArray("\n"));
            failures += !require(writeFile(eB, asciiBase)
                                 && writeFile(eL, gbkLeft)
                                 && writeFile(eR, bomRight),
                                 "mixed ASCII/GBK/BOM CRLF/LF fixtures should be written");
            const auto mixRes = textmerge::mergeTextFiles(eB, eL, eR);
            const QByteArray expectedMix =
                QString::fromUtf8("line1\r\n左侧中文注释\r\n右侧中文注释\r\nno_eof_nl").toUtf8();
            failures += !require(mixRes.ok && mixRes.clean
                                 && mixRes.detectedEncoding == textcodec::Encoding::Utf8Bom
                                 && mixRes.detectedBom
                                 && mixRes.detectedLineEnding == QByteArray("\r\n")
                                 && mixRes.mergedText == expectedMix,
                                 "pure ASCII base with GBK CRLF left and UTF-8 BOM LF right must preserve BOM, normalize EOL to CRLF, and keep missing EOF newline");

            // Pure ASCII base + GB18030 left + pure ASCII right -> must preserve GB18030
            failures += !require(writeFile(eR, asciiBase), "ascii right fixture should be written");
            const auto gbOnlyRes = textmerge::mergeTextFiles(eB, eL, eR);
            failures += !require(gbOnlyRes.ok && gbOnlyRes.clean
                                 && gbOnlyRes.detectedEncoding == textcodec::Encoding::Gb18030
                                 && !gbOnlyRes.detectedBom
                                 && gbOnlyRes.detectedLineEnding == QByteArray("\r\n"),
                                 "pure ASCII base with GB18030 left and ASCII right must inherit GB18030");
        }

        // v7.7.0-4: Intra-Hunk Smart 3-Way Merge (L1 zdiff3 refinement, L2 non-overlapping token merge,
        // strict conflict safety guards, and L3 optional whitespace deference)
        {
            const QString smB = directory.filePath(QStringLiteral("smart-base.cpp"));
            const QString smL = directory.filePath(QStringLiteral("smart-left.cpp"));
            const QString smR = directory.filePath(QStringLiteral("smart-right.cpp"));

            // (a) L2: Strict non-overlapping token edits on the same line -> clean AutoMerged
            failures += !require(
                writeFile(smB, "int computePrice(int count, int unit) // 基准注释\n")
                && writeFile(smL, "double computePrice(int count, int unit) // 基准注释\n")
                && writeFile(smR, "int computePrice(int count, int unit) // 更新说明\n"),
                "smart intra-line fixtures should be written");
            const auto intraRes = textmerge::mergeTextFiles(smB, smL, smR);
            const QByteArray expectedIntra =
                QString::fromUtf8("double computePrice(int count, int unit) // 更新说明\n").toUtf8();
            failures += !require(intraRes.ok && intraRes.clean
                                     && intraRes.summary.autoMergedCount == 1
                                     && intraRes.mergedText == expectedIntra,
                                 "strict non-overlapping intra-line edits must auto-merge cleanly with UTF-8 preservation");

            // (b) L2 Safety Guard: overlapping edits, same-point insertion, and quote edits MUST stay Conflict
            failures += !require(
                writeFile(smB, "items = [];\n")
                && writeFile(smL, "items = [alpha];\n")
                && writeFile(smR, "items = [beta];\n"),
                "same-point token insertion fixtures should be written");
            const auto samePtRes = textmerge::mergeTextFiles(smB, smL, smR);
            failures += !require(samePtRes.ok && !samePtRes.clean && samePtRes.conflicts.size() == 1,
                                 "same-point intra-line insertion must NEVER guess order and must remain Conflict");

            failures += !require(
                writeFile(smB, "const char* msg = \"hello world\";\n")
                && writeFile(smL, "const char* msg = \"hi\" + \" world\";\n")
                && writeFile(smR, "const char* msg = \"hello\" + \" earth\";\n"),
                "dual quote-modifying fixtures should be written");
            const auto quoteRes = textmerge::mergeTextFiles(smB, smL, smR);
            failures += !require(quoteRes.ok && !quoteRes.clean && quoteRes.conflicts.size() == 1,
                                 "both sides altering quote tokens must stay Conflict");

            // (c) L1 zdiff3 prefix/suffix both-same trimming + minimal true conflict shrinking
            failures += !require(
                writeFile(smB, "top\nold_body\nbottom\n")
                && writeFile(smL, "top\nshared_new_head\nleft_only_val\nshared_new_tail\nbottom\n")
                && writeFile(smR, "top\nshared_new_head\nright_only_val\nshared_new_tail\nbottom\n"),
                "zdiff3 trimming fixtures should be written");
            const auto z3Res = textmerge::mergeTextFiles(smB, smL, smR);
            failures += !require(z3Res.ok && !z3Res.clean && z3Res.conflicts.size() == 1
                                     && z3Res.conflicts.first().leftText == QByteArray("left_only_val\n")
                                     && z3Res.conflicts.first().rightText == QByteArray("right_only_val\n")
                                     && z3Res.summary.autoBothSameCount >= 2,
                                 "zdiff3 refinement must trim identical both-side prefix/suffix out of conflict block");

            // (d) L3 optional whitespace deference: off by default -> conflict; enabled -> AutoMerged
            failures += !require(
                writeFile(smB, "int x=1;\n")
                && writeFile(smL, "int   x = 1;\n")
                && writeFile(smR, "int x=2;\n"),
                "whitespace deference fixtures should be written");
            const auto wsDefOff = textmerge::mergeTextFiles(smB, smL, smR);
            textmerge::TextMergeOptions wsOnOpts;
            wsOnOpts.preferSubstantiveOverWhitespace = true;
            const auto wsDefOn = textmerge::mergeTextFiles(smB, smL, smR, wsOnOpts);
            failures += !require(wsDefOff.ok && !wsDefOff.clean
                                     && wsDefOn.ok && wsDefOn.clean
                                     && wsDefOn.mergedText == QByteArray("int x=2;\n")
                                     && wsDefOn.summary.autoMergedCount == 1,
                                 "preferSubstantiveOverWhitespace must stay off by default and resolve when opted in");

            // (e) Audit P0 #3 & P1 #8 regressions: comment-out, EOF-newline strip, one-side quote,
            //     and ignoreWhitespace identifier-merge must NEVER silently auto-merge
            failures += !require(
                writeFile(smB, "return foo(alpha, beta);\n")
                && writeFile(smL, "// return foo(alpha, beta);\n")
                && writeFile(smR, "return foo(alpha, gamma);\n"),
                "comment-out conflict fixtures should be written");
            const auto commentOutRes = textmerge::mergeTextFiles(smB, smL, smR);
            failures += !require(commentOutRes.ok && !commentOutRes.clean && commentOutRes.conflicts.size() == 1,
                                 "P0 #3: commenting out a line on Left while editing Right must stay Conflict");

            failures += !require(
                writeFile(smB, "a = 1; b = 2;\n")
                && writeFile(smL, "a = 10; b = 2;")
                && writeFile(smR, "a = 1; b = 20;\n"),
                "EOF newline strip conflict fixtures should be written");
            const auto eolStripRes = textmerge::mergeTextFiles(smB, smL, smR);
            failures += !require(eolStripRes.ok && !eolStripRes.clean && eolStripRes.conflicts.size() == 1,
                                 "P0 #3: stripping EOF newline on one side during intra-line edit must stay Conflict");

            failures += !require(
                writeFile(smB, "log(tag, count);\n")
                && writeFile(smL, "log(\"tag\", count);\n")
                && writeFile(smR, "log(tag, total);\n"),
                "single-side quote edit fixtures should be written");
            const auto oneQuoteRes = textmerge::mergeTextFiles(smB, smL, smR);
            failures += !require(oneQuoteRes.ok && !oneQuoteRes.clean && oneQuoteRes.conflicts.size() == 1,
                                 "P0 #3: modifying quotes on even one side must stay Conflict");

            failures += !require(
                writeFile(smB, "int x = 1;\n")
                && writeFile(smL, "intx = 1;\n")
                && writeFile(smR, "int y = 1;\n"),
                "ignoreWhitespace identifier-merge fixtures should be written");
            textmerge::TextMergeOptions igWsOpts;
            igWsOpts.ignoreWhitespace = true;
            const auto igWsRes = textmerge::mergeTextFiles(smB, smL, smR, igWsOpts);
            failures += !require(igWsRes.ok && !igWsRes.clean && igWsRes.conflicts.size() == 1,
                                 "P1 #8: ignoreWhitespace must use simplified() and never collapse 'int x' into 'intx'");

            // (f) v9.0.0 Batch 2: Unimportant text patterns & equivalent replacement rules in 3-way merge
            failures += !require(
                writeFile(smB, "header\nTS=100 payload\nver=v1\nfooter\n")
                && writeFile(smL, "header\nTS=200 payload\nver=v2\nfooter\n")
                && writeFile(smR, "header\nTS=300 payload\nver=v3\nfooter\n"),
                "v9.0.0 ignorePatterns & replacementRules merge fixtures should be written");
            const auto withoutRules = textmerge::mergeTextFiles(smB, smL, smR);
            failures += !require(withoutRules.ok && !withoutRules.clean && withoutRules.conflicts.size() >= 1,
                                 "without importance/replacement rules, differing TS & ver lines should conflict");
            textmerge::TextMergeOptions rulesOpts;
            rulesOpts.ignorePatterns = {QStringLiteral("TS=\\d+")};
            rulesOpts.replacementRules = {QStringLiteral("v2=>v3")};
            const auto withRules = textmerge::mergeTextFiles(smB, smL, smR, rulesOpts);
            failures += !require(withRules.ok && withRules.clean && withRules.conflicts.isEmpty(),
                                 "ignorePatterns + replacementRules should resolve unimportant/equivalent changes cleanly with 0 conflicts");
            textmerge::TextMergeOptions badRxOpts;
            badRxOpts.ignorePatterns = {QStringLiteral("[unclosed")};
            const auto badRxRes = textmerge::mergeTextFiles(smB, smL, smR, badRxOpts);
            failures += !require(!badRxRes.ok && !badRxRes.error.isEmpty(),
                                 "invalid regex in TextMergeOptions::ignorePatterns must return clear error");
        }
    }

    if (failures == 0) std::cout << "All text merger tests passed" << std::endl;
    return failures == 0 ? 0 : 1;
}
