#include "textincrementaldiff.h"
#include "textcomparer.h"

#include <QElapsedTimer>
#include <QString>
#include <QStringList>

#include <iostream>
#include <random>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
        return false;
    }
    return true;
}

bool resultsEquivalent(const textcompare::TextCompareResult& a,
                       const textcompare::TextCompareResult& b)
{
    if (a.ok != b.ok || a.equal != b.equal) return false;
    if (a.differences.size() != b.differences.size()) return false;
    if (a.progress.differencesFound != b.progress.differencesFound) return false;
    if (a.progress.minorFound != b.progress.minorFound) return false;
    for (int i = 0; i < a.differences.size(); ++i) {
        const auto& da = a.differences.at(i);
        const auto& db = b.differences.at(i);
        if (da.kind != db.kind
            || da.lineA != db.lineA
            || da.lineB != db.lineB
            || da.insertionLineA != db.insertionLineA
            || da.insertionLineB != db.insertionLineB
            || da.offsetA != db.offsetA
            || da.offsetB != db.offsetB
            || da.textA != db.textA
            || da.textB != db.textB
            || da.minor != db.minor
            || da.moved != db.moved
            || da.movedModified != db.movedModified
            || da.movedBlockId != db.movedBlockId
            || da.movedPairLine != db.movedPairLine) {
            return false;
        }
    }
    return true;
}

QString joinWithLf(const QStringList& lines)
{
    if (lines.isEmpty()) return QString();
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

} // namespace

int main()
{
    int failures = 0;

    // 1. Differential Fuzz: 120 random edits (insert, delete, replace on both sides)
    //    asserting 100% equivalence between IncrementalDiffSession and full compareTextContents
    {
        QStringList leftLines;
        QStringList rightLines;
        for (int i = 0; i < 160; ++i) {
            const QString line = QStringLiteral("line_%1_payload_value_%2").arg(i, 4, 10, QLatin1Char('0')).arg(i * 7);
            leftLines.append(line);
            rightLines.append(line);
        }
        // Seed initial differences
        rightLines[25] = QStringLiteral("line_0025_modified_initially");
        rightLines.insert(80, QStringLiteral("initial_right_inserted_line"));

        textcompare::TextCompareOptions opts;
        opts.alignMode = textcompare::AlignMode::Standard;
        opts.detectMovedBlocks = true;

        QString leftText = joinWithLf(leftLines);
        QString rightText = joinWithLf(rightLines);
        const auto baseRes = textcompare::compareTextContents(leftText, rightText, opts);
        textcompare::IncrementalDiffSession session;
        failures += !require(session.reset(leftText, rightText, opts, baseRes),
                             "IncrementalDiffSession::reset must succeed on standard text");

        std::mt19937 rng(20261223u);
        int incrementalHits = 0;
        for (int step = 0; step < 120; ++step) {
            const bool rightSide = (rng() % 2) == 1;
            QStringList& target = rightSide ? rightLines : leftLines;
            const int op = static_cast<int>(rng() % 3); // 0=replace, 1=insert, 2=delete
            if (target.size() < 20) continue;
            const int pos = static_cast<int>(rng() % static_cast<unsigned>(target.size() - 5)) + 2;
            if (op == 0) {
                target[pos] = QStringLiteral("edited_step_%1_pos_%2").arg(step).arg(pos);
            } else if (op == 1) {
                target.insert(pos, QStringLiteral("inserted_step_%1_pos_%2").arg(step).arg(pos));
            } else {
                target.removeAt(pos);
            }
            leftText = joinWithLf(leftLines);
            rightText = joinWithLf(rightLines);
            const auto fullRes = textcompare::compareTextContents(leftText, rightText, opts);
            const auto incRes = session.updateFromTexts(leftText, rightText, opts);
            if (incRes.applied) {
                ++incrementalHits;
                if (!resultsEquivalent(incRes.result, fullRes)) {
                    std::cerr << "Mismatch at fuzz step " << step
                              << " incDiffs=" << incRes.result.differences.size()
                              << " fullDiffs=" << fullRes.differences.size() << std::endl;
                    ++failures;
                    break;
                }
            } else {
                failures += !require(session.reset(leftText, rightText, opts, fullRes),
                                     "Fallback reset after incremental decline must succeed");
            }
        }
        failures += !require(incrementalHits >= 100,
                             "Differential fuzz should hit incremental fast path on >= 100/120 local edits");
    }

    // 2. Cross-line lex state guard: opening a /* comment must trigger safe fallback (applied=false)
    {
        QStringList lines;
        for (int i = 0; i < 60; ++i) {
            lines.append(QStringLiteral("int var_%1 = %1;").arg(i));
        }
        const QString leftText = joinWithLf(lines);
        QStringList rightLines = lines;
        QString rightText = joinWithLf(rightLines);

        textcompare::TextCompareOptions opts;
        opts.ignoreComments = true;
        opts.languageHintPath = QStringLiteral("sample.cpp");
        const auto baseRes = textcompare::compareTextContents(leftText, rightText, opts);
        textcompare::IncrementalDiffSession session;
        failures += !require(session.reset(leftText, rightText, opts, baseRes),
                             "Session with ignoreComments must initialize");

        // Local single-line comment edit does NOT flip multiline LexState -> fast-path succeeds
        rightLines[30] = QStringLiteral("int var_30 = 30; // harmless inline comment");
        const auto inlineCommentRes = session.updateFromTexts(leftText, joinWithLf(rightLines), opts);
        failures += !require(inlineCommentRes.applied && inlineCommentRes.result.ok,
                             "Single-line comment edit must stay on incremental fast-path");

        // Opening an unclosed multiline comment flips LexState -> MUST safely decline (applied=false)
        rightLines[20] = QStringLiteral("/* open block comment");
        const auto blockCommentRes = session.updateFromTexts(leftText, joinWithLf(rightLines), opts);
        failures += !require(!blockCommentRes.applied,
                             "Unclosed multiline /* comment must trigger safe full-compare fallback");
    }

    // 3. Large-file performance benchmark: 80,000 lines (~5 MiB per side) local edit latency
    {
        QStringList leftLines;
        leftLines.reserve(80000);
        for (int i = 0; i < 80000; ++i) {
            leftLines.append(QStringLiteral("record_%1_alpha_beta_gamma_delta_epsilon_value_%2")
                                 .arg(i, 6, 10, QLatin1Char('0')).arg(i * 13));
        }
        QStringList rightLines = leftLines;
        rightLines[1000] = QStringLiteral("record_001000_changed_early");
        rightLines[70000] = QStringLiteral("record_070000_changed_late");

        const QString leftText = joinWithLf(leftLines);
        const QString rightText = joinWithLf(rightLines);
        textcompare::TextCompareOptions opts;
        const auto baseRes = textcompare::compareTextContents(leftText, rightText, opts);
        textcompare::IncrementalDiffSession session;
        failures += !require(session.reset(leftText, rightText, opts, baseRes),
                             "80k-line session must initialize");

        textcompare::EditDelta edit;
        edit.rightSide = true;
        edit.startLine0 = 40000;
        edit.removedLineCount = 1;
        edit.insertedLines << QStringLiteral("record_040000_live_typed_line");

        QElapsedTimer timer;
        timer.start();
        const auto incRes = session.applyEdit(edit, opts);
        const qint64 incMs = timer.elapsed();

        rightLines[40000] = QStringLiteral("record_040000_live_typed_line");
        const auto fullRes = textcompare::compareTextContents(leftText, joinWithLf(rightLines), opts);

        failures += !require(incRes.applied && resultsEquivalent(incRes.result, fullRes),
                             "80k-line incremental edit must be 100% equivalent to full compare");
        failures += !require(incMs < 150,
                             "80k-line incremental edit should complete well under 150 ms");
        std::cout << "80k-line incremental edit latency: " << incMs << " ms" << std::endl;
    }

    // 4. Audit P0 #1 regression: hideMinor + suppressed minor orphan must NEVER misalign anchors
    {
        QStringList lLines, rLines;
        lLines.append(QString()); // suppressed blank orphan line at top
        for (int i = 1; i <= 25; ++i) {
            lLines.append(QStringLiteral("body_line_%1").arg(i));
            rLines.append(QStringLiteral("body_line_%1").arg(i));
        }
        textcompare::TextCompareOptions hmOpts;
        hmOpts.hideMinor = true;
        hmOpts.orphansImportant = false;
        const QString lTxt = joinWithLf(lLines);
        const QString rTxt = joinWithLf(rLines);
        const auto baseRes = textcompare::compareTextContents(lTxt, rTxt, hmOpts);
        textcompare::IncrementalDiffSession s;
        // Must decline incremental reset cleanly (rather than shifting anchors off by 1)
        const bool okReset = s.reset(lTxt, rTxt, hmOpts, baseRes);
        failures += !require(!okReset,
                             "P0 #1: reset() must decline when hideMinor suppresses orphan lines");
    }

    // 5. Audit P0 #2 regression: EOF no-trailing-LF double Enter + typing must not create 0-byte phantom segments
    {
        textcompare::TextCompareOptions eofOpts;
        const QString initL = QStringLiteral("a\nb");
        const QString initR = QStringLiteral("a\nb");
        const auto baseRes = textcompare::compareTextContents(initL, initR, eofOpts);
        textcompare::IncrementalDiffSession s;
        failures += !require(s.reset(initL, initR, eofOpts, baseRes), "EOF session init");
        const QString step1L = QStringLiteral("a\nb\n\n");
        const auto full1 = textcompare::compareTextContents(step1L, initR, eofOpts);
        const auto inc1 = s.updateFromTexts(step1L, initR, eofOpts);
        if (inc1.applied) {
            failures += !require(resultsEquivalent(inc1.result, full1),
                                 "P0 #2 step1: EOF double-Enter incremental must equal full compare");
        } else {
            s.reset(step1L, initR, eofOpts, full1);
        }
        const QString step2L = QStringLiteral("a\nb\n\nx");
        const auto full2 = textcompare::compareTextContents(step2L, initR, eofOpts);
        const auto inc2 = s.updateFromTexts(step2L, initR, eofOpts);
        if (inc2.applied) {
            failures += !require(resultsEquivalent(inc2.result, full2),
                                 "P0 #2 step2: typing after EOF double-Enter must not spawn phantom line 5");
        }
    }

    // 6. Audit P1 #4 regression: toggling detectMovedBlocks off and deleting moved peer must clear stale moved* fields
    {
        QStringList lLines, rLines;
        lLines << QStringLiteral("unique_long_moved_identifier_statement();");
        for (int i = 0; i < 15; ++i) {
            lLines << QStringLiteral("common_anchor_line_%1").arg(i);
            rLines << QStringLiteral("common_anchor_line_%1").arg(i);
        }
        rLines << QStringLiteral("unique_long_moved_identifier_statement();");
        textcompare::TextCompareOptions mvOpts;
        mvOpts.detectMovedBlocks = true;
        const QString lTxt = joinWithLf(lLines);
        const QString rTxt = joinWithLf(rLines);
        const auto baseRes = textcompare::compareTextContents(lTxt, rTxt, mvOpts);
        textcompare::IncrementalDiffSession s;
        failures += !require(s.reset(lTxt, rTxt, mvOpts, baseRes), "Move clear session init");

        // Deleting the moved peer on right leaves 1 diff -> annotateMovedBlocks must clear stale moved=true
        rLines.removeLast();
        const QString rTxtDel = joinWithLf(rLines);
        const auto fullDel = textcompare::compareTextContents(lTxt, rTxtDel, mvOpts);
        const auto incDel = s.updateFromTexts(lTxt, rTxtDel, mvOpts);
        failures += !require(incDel.applied && resultsEquivalent(incDel.result, fullDel)
                                 && incDel.result.differences.size() == 1
                                 && !incDel.result.differences.first().moved
                                 && incDel.result.differences.first().movedBlockId == 0,
                             "P1 #4: deleting moved peer must clear moved/movedBlockId/movedPairLine on remaining diff");

        // Toggling detectMovedBlocks off must decline stale incremental cache
        mvOpts.detectMovedBlocks = false;
        const auto toggleRes = s.updateFromTexts(lTxt, rTxtDel, mvOpts);
        failures += !require(!toggleRes.applied,
                             "P1 #4: toggling detectMovedBlocks must fall back cleanly instead of reusing stale move flags");
    }

    // 7. v7.8.0 Track B: AlignMode::Unsorted declines local incremental diff (global multiset requires full O(N) hash compare)
    {
        textcompare::TextCompareOptions uOpts;
        uOpts.alignMode = textcompare::AlignMode::Unsorted;
        const QString uL = QStringLiteral("c\na\nb\n");
        const QString uR = QStringLiteral("a\nb\nc\n");
        const auto uRes = textcompare::compareTextContents(uL, uR, uOpts);
        textcompare::IncrementalDiffSession uSession;
        failures += !require(uRes.ok && uRes.equal && !uSession.reset(uL, uR, uOpts, uRes),
                             "IncrementalDiffSession::reset must decline AlignMode::Unsorted cleanly");
    }

    if (failures == 0) {
        std::cout << "All incremental diff tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
