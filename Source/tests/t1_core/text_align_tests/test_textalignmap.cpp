#include "textalignmap.h"
#include "textcomparer.h"

#include <QCoreApplication>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    int failures = 0;

    // 1. Standard insertion alignment & lossless placeholder stripping (with trailing newline)
    {
        const QString rawLeft = QStringLiteral("Alpha\ninserted-1\ninserted-2\nbeta\n");
        const QString rawRight = QStringLiteral("Alpha\nbeta\n");
        const textcompare::TextCompareResult cmp = textcompare::compareTextContents(rawLeft, rawRight);
        failures += !require(cmp.ok && cmp.differences.size() == 2,
                             "compareTextContents should detect two left-only lines");

        textcompare::TextAlignMap map;
        QString dispLeft;
        QString dispRight;
        failures += !require(map.buildDisplayTexts(rawLeft, rawRight, cmp.differences,
                                                   &dispLeft, &dispRight),
                             "buildDisplayTexts should align left insertion with right placeholders");
        failures += !require(map.isValid() && map.isAligned() && map.rowCount() == 5,
                             "aligned map should have 5 visual rows including trailing newline block");
        failures += !require(dispLeft == rawLeft
                             && dispRight == QStringLiteral("Alpha\n\n\nbeta\n"),
                             "right display text should contain two virtual placeholder lines");
        failures += !require(!map.isPlaceholder(false, 1) && !map.isPlaceholder(false, 2)
                             && map.isPlaceholder(true, 1) && map.isPlaceholder(true, 2)
                             && !map.isPlaceholder(true, 0) && !map.isPlaceholder(true, 3)
                             && !map.isPlaceholder(true, 4),
                             "placeholder flags should mark only right visual rows 1 and 2");
        failures += !require(map.visualRowForSourceLine(true, 1) == 0
                             && map.visualRowForSourceLine(true, 2) == 3
                             && map.visualRowForSourceLine(true, 3) == 4
                             && map.visualRowForSourceLine(false, 3) == 2,
                             "visualRowForSourceLine should map real source lines accurately");
        failures += !require(map.extractRealText(false, dispLeft) == rawLeft
                             && map.extractRealText(true, dispRight) == rawRight,
                             "extractRealText must strip placeholders and preserve trailing newline losslessly");

        // Nearest real row skipping placeholders in both directions
        failures += !require(map.nearestRealVisualRow(true, 1, +1) == 3
                             && map.nearestRealVisualRow(true, 2, -1) == 0
                             && map.nearestRealVisualRow(true, 1, 0) == 0
                             && map.nearestRealVisualRow(true, 2, 0) == 3,
                             "nearestRealVisualRow should skip placeholder runs cleanly");

        // Materialize placeholder when adopting left hunk to right
        map.materializePlaceholders(true, 1, 2);
        QStringList editedRight = textcompare::TextAlignMap::splitLines(dispRight);
        editedRight[1] = QStringLiteral("inserted-1");
        editedRight[2] = QStringLiteral("inserted-2");
        failures += !require(!map.isPlaceholder(true, 1) && !map.isPlaceholder(true, 2)
                             && map.sourceLineAt(true, 1) == 2
                             && map.sourceLineAt(true, 2) == 3
                             && map.sourceLineAt(true, 3) == 4
                             && map.extractRealText(true, editedRight) == rawLeft,
                             "materializing adopted placeholders should produce exact merged text");
    }

    // 2. Asymmetric trailing newline (left has trailing LF, right has no trailing LF)
    {
        const QString rawLeft = QStringLiteral("one\ntwo\n");
        const QString rawRight = QStringLiteral("one\ntwo");
        const textcompare::TextCompareResult cmp = textcompare::compareTextContents(rawLeft, rawRight);
        textcompare::TextAlignMap map;
        QString dispLeft;
        QString dispRight;
        failures += !require(map.buildDisplayTexts(rawLeft, rawRight, cmp.differences,
                                                   &dispLeft, &dispRight),
                             "asymmetric trailing newline files should align cleanly");
        failures += !require(map.rowCount() == 3
                             && !map.isPlaceholder(false, 2)
                             && map.isPlaceholder(true, 2)
                             && map.extractRealText(false, dispLeft) == rawLeft
                             && map.extractRealText(true, dispRight) == rawRight,
                             "extractRealText must not invent a trailing newline on the side without one");
    }

    // 3. Empty file vs multi-line file (no corruption on empty side)
    {
        const QString rawLeft;
        const QString rawRight = QStringLiteral("first\nsecond\n");
        const textcompare::TextCompareResult cmp = textcompare::compareTextContents(rawLeft, rawRight);
        textcompare::TextAlignMap map;
        QString dispLeft;
        QString dispRight;
        failures += !require(map.buildDisplayTexts(rawLeft, rawRight, cmp.differences,
                                                   &dispLeft, &dispRight),
                             "empty file vs multi-line file should build display texts");
        failures += !require(map.extractRealText(false, dispLeft) == rawLeft
                             && map.extractRealText(true, dispRight) == rawRight,
                             "empty file must stay empty after placeholder stripping");
    }

    // 4. Live editing shifts: onSourceLinesEdited (+delta and -delta)
    {
        const QString rawLeft = QStringLiteral("A\nB\nC\n");
        const QString rawRight = QStringLiteral("A\nB\nC\n");
        textcompare::TextAlignMap map;
        QString dispLeft;
        QString dispRight;
        failures += !require(map.buildDisplayTexts(rawLeft, rawRight, {}, &dispLeft, &dispRight),
                             "equal files should build 4-row aligned map");
        map.onSourceLinesEdited(false, 1, +2);
        failures += !require(map.rowCount() == 6
                             && map.sourceLineAt(false, 0) == 1
                             && map.sourceLineAt(false, 1) == 2
                             && map.sourceLineAt(false, 2) == 3
                             && map.sourceLineAt(false, 3) == 4
                             && map.isPlaceholder(true, 1)
                             && map.isPlaceholder(true, 2)
                             && map.sourceLineAt(true, 3) == 2,
                             "inserting 2 lines on left should add 2 right placeholders and shift source lines");

        // Deleting those 2 lines back should compress double-placeholder rows cleanly
        map.onSourceLinesEdited(false, 2, -2);
        failures += !require(map.rowCount() == 4
                             && map.sourceLineAt(false, 0) == 1
                             && map.sourceLineAt(false, 1) == 2
                             && map.sourceLineAt(true, 1) == 2
                             && !map.hasPlaceholderInRange(true, 0, 3),
                             "deleting the 2 inserted lines should collapse double-placeholder rows");
    }

    // 5. Visual block delta + dematerialize + layout comparison + remapDifferencesBySourceLines
    {
        const QString rawLeft = QStringLiteral("H\nL1\nT\n");
        const QString rawRight = QStringLiteral("H\nT\n");
        const textcompare::TextCompareResult cmp = textcompare::compareTextContents(rawLeft, rawRight);
        textcompare::TextAlignMap map;
        QString dispLeft;
        QString dispRight;
        failures += !require(map.buildDisplayTexts(rawLeft, rawRight, cmp.differences,
                                                   &dispLeft, &dispRight),
                             "baseline diff map should build");

        // Inline char edit on line 1 ("H" -> "H_mod") produces same layout
        const QString editedLeft = QStringLiteral("H_mod\nL1\nT\n");
        const textcompare::TextCompareResult cmp2 = textcompare::compareTextContents(editedLeft, rawRight);
        textcompare::TextAlignMap map2;
        QString dispLeft2;
        QString dispRight2;
        failures += !require(map2.buildDisplayTexts(editedLeft, rawRight, cmp2.differences,
                                                    &dispLeft2, &dispRight2),
                             "modified char diff map should build");
        failures += !require(map.hasSameSideLayout(false, map2)
                             && map.hasSameSideLayout(true, map2),
                             "same-line edits should preserve identical side layouts");

        // applyVisualBlockDelta simulates Enter pressed at row 0 on left
        map.applyVisualBlockDelta(false, 0, +1);
        failures += !require(map.sideRowCount(false) == 5
                             && map.sourceLineAt(false, 0) == 1
                             && map.sourceLineAt(false, 1) == 2
                             && map.sourceLineAt(false, 2) == 3,
                             "applyVisualBlockDelta(+1) should insert real line and renumber");

        // Negative delta removes subsequent merged blocks while preserving surviving block 0
        textcompare::TextAlignMap mergeMap;
        mergeMap.setSideSourceLines(false, {1, 0, 2});
        mergeMap.applyVisualBlockDelta(false, 0, -1);
        failures += !require(mergeMap.sideRowCount(false) == 2
                             && !mergeMap.isPlaceholder(false, 0)
                             && mergeMap.sourceLineAt(false, 0) == 1
                             && mergeMap.sourceLineAt(false, 1) == 2,
                             "applyVisualBlockDelta(-1) should keep surviving startVisualRow real");

        // Dematerialize + restore via setSideSourceLines (undo simulation)
        const QVector<quint64> saved = map.sourceLines(false);
        map.dematerializeToPlaceholders(false, 1, 1);
        failures += !require(map.isPlaceholder(false, 1) && map.sourceLineAt(false, 2) == 2,
                             "dematerializeToPlaceholders should turn real line into placeholder");
        map.setSideSourceLines(false, saved);
        failures += !require(!map.isPlaceholder(false, 1) && map.sourceLineAt(false, 2) == 3,
                             "setSideSourceLines should restore previous source line snapshot");
    }

    if (failures == 0) {
        std::cout << "All TextAlignMap tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
