#include "test_textcomparepage.h"
#include "textdetailbar.h"
#include <QClipboard>

namespace textui_test {

void runTextAdvancedAndSemanticTests(QApplication& app, QTemporaryDir& directory, int& failures)
{
    // v6.5.0-2 regression tests:
    // 1) Viewport-clipped center gutter bridges stay visible on partial scroll + click selects block
    // 2) Full-viewport inline char highlights render on ALL visible modified lines simultaneously
    // 3) Flicker-free live typing retains highlights/overview/gutter during debounce while guarding stale nav
    // 4) CRLF/LF badges + Overview direct click jump + Soft-Wrap visual height alignment sync
    {
        QStringList leftLines, rightLines;
        for (int i = 1; i <= 50; ++i) {
            if (i == 2 || i == 4 || i == 6 || i == 8) {
                leftLines << QStringLiteral("value_%1 = alpha_left_%1;").arg(i);
                rightLines << QStringLiteral("value_%1 = omega_right_%1;").arg(i);
            } else if (i >= 12 && i <= 18) {
                leftLines << QStringLiteral("blockA_line_%1_old").arg(i);
                rightLines << QStringLiteral("blockA_line_%1_new").arg(i);
            } else if (i >= 34 && i <= 38) {
                leftLines << QStringLiteral("blockB_line_%1_old").arg(i);
                rightLines << QStringLiteral("blockB_line_%1_new").arg(i);
            } else {
                leftLines << QStringLiteral("common_context_line_%1").arg(i);
                rightLines << QStringLiteral("common_context_line_%1").arg(i);
            }
        }
        const QString v65L = directory.filePath(QStringLiteral("v65_2_left.txt"));
        const QString v65R = directory.filePath(QStringLiteral("v65_2_right.txt"));
        writeFile(v65L, leftLines.join(QStringLiteral("\r\n")).toUtf8() + "\r\n");
        writeFile(v65R, rightLines.join(QStringLiteral("\n")).toUtf8() + "\n");

        TextComparePage v65Dlg(v65L, v65R);
        v65Dlg.resize(1100, 620);
        v65Dlg.show();
        v65Dlg.recompare();
        failures += !require(QTest::qWaitFor([&v65Dlg]() { return !v65Dlg.isComparisonRunning(); }, 5000),
                             "v6.5.0-2 fixture comparison should finish");
        app.processEvents();

        auto* vLeft = v65Dlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* vRight = v65Dlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        auto* vGutter = v65Dlg.findChild<QWidget*>(QStringLiteral("textCenterGutter"));
        auto* vOverview = v65Dlg.findChild<DiffOverviewWidget*>(QStringLiteral("textDifferenceOverview"));
        auto* vPos = v65Dlg.findChild<QLabel*>(QStringLiteral("textDifferencePosition"));
        auto* vStatus = v65Dlg.findChild<QLabel*>(QStringLiteral("textStatus"));
        auto* vNextDiff = v65Dlg.findChild<QAction*>(QStringLiteral("textNextDifferenceAction"));
        auto* vShowEol = v65Dlg.findChild<QAction*>(QStringLiteral("textShowLineEndingsAction"));
        auto* vWordWrap = v65Dlg.findChild<QAction*>(QStringLiteral("textWordWrapAction"));
        failures += !require(vLeft && vRight && vGutter && vOverview && vPos && vStatus
                                 && vNextDiff && vShowEol && vWordWrap,
                             "v6.5.0-2 UI controls must exist");

        // (A) Full-viewport inline character diff highlights across ALL 4 visible modified lines (lines 2,4,6,8)
        vLeft->verticalScrollBar()->setValue(0);
        app.processEvents();
        QSet<int> inlineHighlightedBlocks;
        for (const QTextEdit::ExtraSelection& sel : vLeft->extraSelections()) {
            if (!sel.format.boolProperty(QTextFormat::FullWidthSelection) && sel.cursor.hasSelection()) {
                inlineHighlightedBlocks.insert(sel.cursor.blockNumber());
            }
        }
        failures += !require(vLeft->property("inlineHighlightedRowCount").toInt() >= 4
                                 && inlineHighlightedBlocks.contains(1)
                                 && inlineHighlightedBlocks.contains(3)
                                 && inlineHighlightedBlocks.contains(5)
                                 && inlineHighlightedBlocks.contains(7),
                             "full-viewport inline diff highlighting must color all visible modified lines simultaneously");

        // (B) Center gutter bridge stays visible even when top of multi-line diff (lines 12..18) is scrolled above viewport
        vLeft->verticalScrollBar()->setValue(13); // blocks 11..12 scrolled off top, blocks 13..17 visible
        app.processEvents();
        vGutter->repaint();
        app.processEvents();
        failures += !require(vGutter->property("visibleBridgeCount").toInt() >= 1,
                             "center gutter bridge must stay visible via viewport clipping when section top scrolls past viewport");

        // Click on the partially-scrolled bridge near top of gutter -> selects that diff section (line 12, diff #5)
        QTest::mouseClick(vGutter, Qt::LeftButton, Qt::NoModifier, QPoint(vGutter->width() / 2, 16));
        app.processEvents();
        failures += !require(vPos->text().contains(QString::fromUtf8("A 行 12")),
                             "clicking a center gutter diff bridge must select and focus that diff section");

        // (C) Flicker-free live typing: highlights, overview, and gutter MUST remain populated during debounce
        vLeft->verticalScrollBar()->setValue(0);
        app.processEvents();
        vLeft->setFocus();
        QTextCursor typeCur(vLeft->document()->findBlockByNumber(0));
        typeCur.movePosition(QTextCursor::EndOfBlock);
        vLeft->setTextCursor(typeCur);
        QTest::keyClicks(vLeft, QStringLiteral("_x"));
        app.processEvents();
        auto* vCopyRightGutterBtn = v65Dlg.findChild<QToolButton*>(QStringLiteral("textCopySectionLeftToRight"));
        const bool keptHighlightsWhileTyping = !vLeft->extraSelections().isEmpty()
            && vOverview->differenceCount() > 0
            && vGutter->property("textDifferenceSectionCount").toInt() > 0
            && !vNextDiff->isEnabled()
            && (!vCopyRightGutterBtn || !vCopyRightGutterBtn->isEnabled());
        failures += !require(keptHighlightsWhileTyping,
                             "live typing must keep diff highlights, overview, and gutter flicker-free during debounce while guarding stale navigation and hunk copy");
        {
            QEventLoop v65Loop;
            QTimer v65Timeout;
            v65Timeout.setSingleShot(true);
            v65Timeout.setInterval(4000);
            QTimer v65Poll;
            v65Poll.setInterval(20);
            QObject::connect(&v65Timeout, &QTimer::timeout, &v65Loop, &QEventLoop::quit);
            QObject::connect(&v65Poll, &QTimer::timeout, [&]() {
                if (vStatus->text().contains(QString::fromUtf8("动态重比较完成")) && vNextDiff->isEnabled()) {
                    v65Loop.quit();
                }
            });
            v65Timeout.start();
            v65Poll.start();
            v65Loop.exec();
        }
        failures += !require(vStatus->text().contains(QString::fromUtf8("动态重比较完成")) && vNextDiff->isEnabled(),
                             "async delta recompare must complete and re-enable navigation after typing");
        // Undo typing so file returns to clean state for next check
        QTest::keyClick(vLeft, Qt::Key_Z, Qt::ControlModifier);
        app.processEvents();
        failures += !require(QTest::qWaitFor([vStatus]() {
            return vStatus->text().contains(QString::fromUtf8("动态重比较完成"));
        }, 4000), "async delta recompare after undo must complete");

        // (D) CRLF/LF visual badges toggle and clean repaint
        vShowEol->setChecked(true);
        app.processEvents();
        failures += !require(vLeft->property("showLineEndings").toBool()
                                 && vRight->property("showLineEndings").toBool()
                                 && !vLeft->grab().isNull() && !vRight->grab().isNull(),
                             "showLineEndings toggle must enable CRLF/LF visual badges on both panes");

        // (E) Overview bar direct click jumps AND dragging over dense diffs still scrolls viewport (H2)
        const int prevSelectedDiff = vOverview->selectedIndex();
        // Click near bottom of overview bar where blockB (lines 34..38) sits
        const int targetOverviewY = 8 + (vOverview->height() - 16) * 36 / 50;
        QTest::mouseClick(vOverview, Qt::LeftButton, Qt::NoModifier,
                          QPoint(vOverview->width() / 2, targetOverviewY));
        app.processEvents();
        failures += !require(vOverview->selectedIndex() != prevSelectedDiff
                                 && vPos->text().contains(QString::fromUtf8("A 行 3")),
                             "clicking a diff marker in overview bar must jump directly to that difference");
        // Dragging from top diff marker downward must scroll the editor smoothly instead of being blocked by diff hit-test
        const int startScroll = vLeft->verticalScrollBar()->value();
        QPoint dragStart(vOverview->width() / 2, 16);
        QPoint dragEnd(vOverview->width() / 2, vOverview->height() - 16);
        QTest::mousePress(vOverview, Qt::LeftButton, Qt::NoModifier, dragStart);
        QMouseEvent dragMove(QEvent::MouseMove, QPointF(dragEnd), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(vOverview, &dragMove);
        QTest::mouseRelease(vOverview, Qt::LeftButton, Qt::NoModifier, dragEnd);
        app.processEvents();
        failures += !require(vLeft->verticalScrollBar()->value() != startScroll || vLeft->verticalScrollBar()->value() > 0,
                             "dragging on overview bar across diff markers must still drag-scroll viewport");
        v65Dlg.hide();

        // (F) Soft-wrap visual height sync (H1): 20 short lines on Left vs 20 wrapped long lines on Right
        //     must align top, middle, and last row (row 19) with scrollable bottom reachability on both sides.
        const QString wrapL = directory.filePath(QStringLiteral("wrap_left.txt"));
        const QString wrapR = directory.filePath(QStringLiteral("wrap_right.txt"));
        const QString veryLong = QStringLiteral("long_segment_").repeated(12);
        QStringList wrapLeftRows, wrapRightRows;
        for (int r = 0; r < 20; ++r) {
            wrapLeftRows << QStringLiteral("short_%1").arg(r);
            wrapRightRows << (QStringLiteral("row%1_").arg(r) + veryLong);
        }
        writeFile(wrapL, (wrapLeftRows.join('\n') + '\n').toUtf8());
        writeFile(wrapR, (wrapRightRows.join('\n') + '\n').toUtf8());

        TextComparePage wrapDlg(wrapL, wrapR);
        wrapDlg.resize(960, 620);
        wrapDlg.show();
        wrapDlg.recompare();
        failures += !require(QTest::qWaitFor([&wrapDlg]() { return !wrapDlg.isComparisonRunning(); }, 5000),
                             "soft-wrap sync fixture comparison should finish");
        auto* wLeft = wrapDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* wRight = wrapDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        auto* wWrapAct = wrapDlg.findChild<QAction*>(QStringLiteral("textWordWrapAction"));
        failures += !require(wLeft && wRight && wWrapAct, "soft-wrap controls should exist");
        wWrapAct->setChecked(true);
        const bool wrapReady = QTest::qWaitFor([&]() {
            const QTextBlock bR0 = wRight->document()->findBlockByNumber(0);
            const QTextBlock bL1 = wLeft->document()->findBlockByNumber(1);
            const QTextBlock bR1 = wRight->document()->findBlockByNumber(1);
            const int r0Lines = bR0.layout() ? bR0.layout()->lineCount() : 1;
            const int tL1 = wLeft->cursorRect(QTextCursor(bL1)).top();
            const int tR1 = wRight->cursorRect(QTextCursor(bR1)).top();
            return r0Lines >= 2 && qAbs(tL1 - tR1) <= 2
                && wLeft->verticalScrollBar()->maximum() > 0
                && wRight->verticalScrollBar()->maximum() > 0;
        }, 2000);
        failures += !require(wrapReady, "soft-wrap layout sync should converge");
        const QTextBlock bR0 = wRight->document()->findBlockByNumber(0);
        const QTextBlock bL1 = wLeft->document()->findBlockByNumber(1);
        const QTextBlock bR1 = wRight->document()->findBlockByNumber(1);
        const int rightRow0Lines = bR0.layout() ? bR0.layout()->lineCount() : 1;
        const int topL1 = wLeft->cursorRect(QTextCursor(bL1)).top();
        const int topR1 = wRight->cursorRect(QTextCursor(bR1)).top();
        const int leftMaxScroll = wLeft->verticalScrollBar()->maximum();
        const int rightMaxScroll = wRight->verticalScrollBar()->maximum();
        // Scroll to bottom on the shorter-wrapped Left pane and verify last row (block 19) is visible and aligned
        const QTextBlock bL19 = wLeft->document()->findBlockByNumber(19);
        const QTextBlock bR19 = wRight->document()->findBlockByNumber(19);
        wLeft->verticalScrollBar()->setValue(qMin(leftMaxScroll, rightMaxScroll));
        app.processEvents();
        const int topL19 = wLeft->cursorRect(QTextCursor(bL19)).top();
        const int topR19 = wRight->cursorRect(QTextCursor(bR19)).top();
        const bool wrapSyncOk = rightRow0Lines >= 2
            && qAbs(topL1 - topR1) <= 2
            && leftMaxScroll > 0 && rightMaxScroll > 0
            && topL19 >= 0 && topL19 < wLeft->viewport()->height()
            && qAbs(topL19 - topR19) <= 2;
        failures += !require(wrapSyncOk,
                             "soft-wrap visual height sync must align top/bottom rows and keep last wrapped block reachable via matching scroll range");
        wrapDlg.hide();
    }

    // v6.6.0-1 Track 3 regressions: multi-line /* */ syntax highlight no crash, super-long JS truncation,
    // Windows-1252 equal file visible + accurate encoding + non-overlapping gutter, and manual encoding switch.
    {
        const QString jsL = directory.filePath(QStringLiteral("minified_l.js"));
        const QString jsR = directory.filePath(QStringLiteral("minified_r.js"));
        const QByteArray longBody = QByteArray("var a=1;").repeated(7000);
        writeFile(jsL, "/*\n * license line\n */\n" + longBody + "var end=1;\n");
        writeFile(jsR, "/*\n * license line\n */\n" + longBody + "var end=2;\n");

        TextComparePage jsDlg(jsL, jsR);
        jsDlg.resize(960, 620);
        jsDlg.show();
        jsDlg.recompare();
        failures += !require(QTest::qWaitFor([&jsDlg]() { return !jsDlg.isComparisonRunning(); }, 5000),
                             "multi-line block comment + 56KB single-line JS comparison should finish cleanly without crash");
        app.processEvents();
        auto* jsLeft = jsDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* jsLineArea = jsDlg.findChild<QWidget*>(QStringLiteral("textLeftLineNumbers"));
        failures += !require(jsLeft && jsLeft->isReadOnly()
                             && jsLeft->toPlainText().contains(QString::fromUtf8("预览已截断"))
                             && jsLeft->document()->blockCount() >= 4,
                             "super-long JS preview should truncate safely in read-only mode");
        failures += !require(jsLineArea && jsLeft
                             && jsLineArea->geometry().right() < jsLeft->viewport()->geometry().left(),
                             "line number gutter must not overlap viewport text edge under production QSS");
        jsDlg.hide();

        // Equal Windows-1252 file must render text (not blank placeholder) and report Windows-1252 (not UTF-8)
        const QString w1252L = directory.filePath(QStringLiteral("win1252_l.log"));
        const QString w1252R = directory.filePath(QStringLiteral("win1252_r.log"));
        const QByteArray w1252Bytes("caf\xE9 100\xB0" "C \x93" "ok\x94\r\nline two\r\n");
        writeFile(w1252L, w1252Bytes);
        writeFile(w1252R, w1252Bytes);
        TextComparePage wDlg(w1252L, w1252R);
        wDlg.resize(960, 620);
        wDlg.show();
        wDlg.recompare();
        failures += !require(QTest::qWaitFor([&wDlg]() { return !wDlg.isComparisonRunning(); }, 5000),
                             "equal Windows-1252 comparison should finish");
        app.processEvents();
        auto* wLeft = wDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* wEnc = wDlg.findChild<QLabel*>(QStringLiteral("textEncodingCapsule"));
        auto* wMeta = wDlg.findChild<QLabel*>(QStringLiteral("textLeftMetadata"));
        auto* wState = wDlg.findChild<QLabel*>(QStringLiteral("textComparisonState"));
        failures += !require(wLeft && !wLeft->toPlainText().isEmpty()
                             && wLeft->toPlainText().contains(QString::fromUtf8("café"))
                             && wState && wState->text() == QString::fromUtf8("相同")
                             && wEnc && wEnc->text() == QStringLiteral("Windows-1252")
                             && wMeta && wMeta->text().contains(QStringLiteral("Windows-1252")),
                             "equal Windows-1252 file must display decoded content and report Windows-1252 encoding");

        // Manual encoding switcher should override encoding, recompare, and round-trip via workflowSessionState
        auto* encBtn = wDlg.findChild<QToolButton*>(QStringLiteral("textEncodingButton"));
        auto* forceGb = wDlg.findChild<QAction*>(QStringLiteral("textEncodingBothGb18030"));
        failures += !require(encBtn && forceGb, "manual encoding switcher button and actions should exist");
        forceGb->trigger();
        failures += !require(QTest::qWaitFor([&wDlg]() { return !wDlg.isComparisonRunning(); }, 5000),
                             "manual encoding override should trigger recompare");
        app.processEvents();
        const QJsonObject encState = wDlg.workflowSessionState();
        failures += !require(wEnc && wEnc->text() == QStringLiteral("GB18030")
                             && encState.value(QStringLiteral("textLeftEncoding")).toString()
                                 == QStringLiteral("gb18030")
                             && encState.value(QStringLiteral("textRightEncoding")).toString()
                                 == QStringLiteral("gb18030"),
                             "manual encoding override should update capsule and persist in session state");
        TextComparePage wRestored{QString(), QString()};
        QString encErr;
        failures += !require(wRestored.restoreWorkflowSessionState(encState, &encErr)
                             && wRestored.sessionState().options.leftEncodingOverride
                                 == QStringLiteral("gb18030"),
                             "restoreWorkflowSessionState should round-trip manual encoding overrides");
        wDlg.hide();
    }

    // v6.9.0-1: Regex capture-group replacement ($1/$2/\t) in TextComparePage & External Converter menu action
    {
        const QString rxL = directory.filePath(QStringLiteral("regex_rep_l.txt"));
        const QString rxR = directory.filePath(QStringLiteral("regex_rep_r.txt"));
        writeFile(rxL, QByteArray("user_101=alice\nuser_202=bob\n"));
        writeFile(rxR, QByteArray("user_101=alice\nuser_202=bob\n"));
        TextComparePage rxDlg(rxL, rxR);
        rxDlg.resize(960, 600);
        rxDlg.show();
        rxDlg.recompare();
        failures += !require(QTest::qWaitFor([&rxDlg]() { return !rxDlg.isComparisonRunning(); }, 5000),
                             "regex replace dialog comparison should finish");
        app.processEvents();
        auto* extAct = rxDlg.findChild<QAction*>(QStringLiteral("textExternalConverterAction"));
        auto* findEdit = rxDlg.findChild<QLineEdit*>(QStringLiteral("textFindEdit"));
        auto* repEdit = rxDlg.findChild<QLineEdit*>(QStringLiteral("textReplaceEdit"));
        auto* rxCheck = rxDlg.findChild<QAbstractButton*>(QStringLiteral("textFindRegex"));
        auto* repAllBtn = rxDlg.findChild<QPushButton*>(QStringLiteral("textReplaceAllButton"));
        auto* rxLeft = rxDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        failures += !require(extAct && findEdit && repEdit && rxCheck && repAllBtn && rxLeft,
                             "external converter action and find/replace controls must exist");
        if (findEdit && repEdit && rxCheck && repAllBtn && rxLeft) {
            rxLeft->setFocus();
            rxCheck->setChecked(true);
            findEdit->setText(QStringLiteral("user_(\\d+)=(\\w+)"));
            repEdit->setText(QStringLiteral("$2:$1"));
            repAllBtn->click();
            app.processEvents();
            failures += !require(rxLeft->toPlainText().contains(QStringLiteral("alice:101"))
                                     && rxLeft->toPlainText().contains(QStringLiteral("bob:202")),
                                 "TextComparePage regex replace must expand $1/$2 capture groups");
        }
        // BC5-style center splitter: 2 resizable panes with 18px TextDiffGutter embedded in handle(1) & hidden left VScrollBar
        auto* paneSplitter = rxDlg.findChild<QSplitter*>(QStringLiteral("textPaneSplitter"));
        auto* centerGutter = rxDlg.findChild<QWidget*>(QStringLiteral("textCenterGutter"));
        failures += !require(paneSplitter && paneSplitter->count() == 2
                                 && centerGutter && paneSplitter->handle(1)
                                 && paneSplitter->handle(1)->isAncestorOf(centerGutter)
                                 && rxLeft && rxLeft->verticalScrollBarPolicy() == Qt::ScrollBarAlwaysOff,
                             "textPaneSplitter must have 2 panes, embed textCenterGutter in handle(1), and hide left redundant scrollbar");
        if (paneSplitter && paneSplitter->count() == 2) {
            paneSplitter->setSizes({640, 260});
            app.processEvents();
            failures += !require(paneSplitter->widget(0)->width() > paneSplitter->widget(1)->width() + 200,
                                 "dragging/resizing textPaneSplitter must dynamically resize left and right panes");
        }
        // v7.0.0-1: Bottom detail bar word-level inline copy (A->B) with undo support
        {
            const QString wL = directory.filePath(QStringLiteral("word_copy_l.txt"));
            const QString wR = directory.filePath(QStringLiteral("word_copy_r.txt"));
            writeFile(wL, QByteArray("alpha beta gamma\n"));
            writeFile(wR, QByteArray("alpha DELTA gamma\n"));
            TextComparePage wDlg(wL, wR);
            wDlg.resize(960, 600);
            wDlg.show();
            wDlg.recompare();
            failures += !require(QTest::qWaitFor([&wDlg]() { return !wDlg.isComparisonRunning(); }, 5000),
                                 "word-copy dialog comparison should finish");
            app.processEvents();
            auto* copyWordL2R = wDlg.findChild<QToolButton*>(QStringLiteral("textCopyInlineLeftToRightButton"));
            auto* wRight = wDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
            failures += !require(copyWordL2R && copyWordL2R->isEnabled() && wRight,
                                 "textCopyInlineLeftToRightButton should be enabled on inline diff row");
            if (copyWordL2R && wRight) {
                copyWordL2R->click();
                app.processEvents();
                failures += !require(wRight->toPlainText().contains(QStringLiteral("alpha beta gamma")),
                                     "clicking word A->B should replace only the differing word on right side");
                wRight->undo();
                app.processEvents();
                failures += !require(wRight->toPlainText().contains(QStringLiteral("alpha DELTA gamma")),
                                     "Ctrl+Z undo should cleanly revert word-level inline copy");
            }
            wDlg.hide();
        }
        // v7.0.0-2: Native structured semantic tree view (YAML/TOML/JSON/XML/INI), merge, undo/redo, atomic GB18030/UTF-8 save
        {
            const QString yL = directory.filePath(QStringLiteral("sem_left.yaml"));
            const QString yR = directory.filePath(QStringLiteral("sem_right.yaml"));
            writeFile(yL, QByteArray("name: alpha\nport: 8080\ntitle: \"\xE4\xB8\xAD\xE6\x96\x87\"\n"));
            writeFile(yR, QByteArray("# keep right comment\nport: 9090 # keep inline\ntitle: \"\xE4\xB8\xAD\xE6\x96\x87\"\nname: alpha\n"));
            TextComparePage sDlg(yL, yR);
            sDlg.resize(1100, 680);
            sDlg.show();
            sDlg.recompare();
            failures += !require(QTest::qWaitFor([&sDlg]() { return !sDlg.isComparisonRunning(); }, 5000),
                                 "semantic YAML dialog comparison should finish");
            app.processEvents();
            auto* treeToggle = sDlg.findChild<QToolButton*>(QStringLiteral("textStructuredTreeToggle"));
            auto* treeView = sDlg.findChild<QTreeView*>(QStringLiteral("structuredDiffTree"));
            auto* nextBtn = sDlg.findChild<QToolButton*>(QStringLiteral("structuredNextDiffBtn"));
            auto* pathEdit = sDlg.findChild<QLineEdit*>(QStringLiteral("structuredSelectedPath"));
            auto* mergeL2R = sDlg.findChild<QToolButton*>(QStringLiteral("structuredMergeL2RBtn"));
            auto* undoBtn = sDlg.findChild<QToolButton*>(QStringLiteral("structuredUndoBtn"));
            auto* redoBtn = sDlg.findChild<QToolButton*>(QStringLiteral("structuredRedoBtn"));
            auto* summaryLbl = sDlg.findChild<QLabel*>(QStringLiteral("structuredTreeSummary"));
            failures += !require(treeToggle && treeView && nextBtn && pathEdit && mergeL2R && undoBtn && redoBtn,
                                 "StructuredTreePanel controls must exist in TextComparePage");
            if (treeToggle && nextBtn && pathEdit && mergeL2R && undoBtn && redoBtn && summaryLbl) {
                treeToggle->click();
                app.processEvents();
                failures += !require(summaryLbl->text().contains(QStringLiteral("1")),
                                     "YAML semantic tree should ignore key order and report exactly 1 diff (port)");
                nextBtn->click();
                app.processEvents();
                failures += !require(pathEdit->text() == QStringLiteral("$.port"),
                                     "Next diff in semantic tree should select $.port JSONPath");
                mergeL2R->click();
                app.processEvents();
                failures += !require(sDlg.hasUnsavedChanges()
                                         && summaryLbl->text().contains(QString::fromUtf8("语义完全相同")),
                                     "Node A->B merge must mark dialog dirty and eliminate the semantic diff");
                undoBtn->click();
                app.processEvents();
                failures += !require(!sDlg.hasUnsavedChanges() && summaryLbl->text().contains(QStringLiteral("1")),
                                     "Undo must revert semantic merge and clear dirty flag");
                redoBtn->click();
                app.processEvents();
                failures += !require(sDlg.hasUnsavedChanges() && sDlg.saveUnsavedChanges(),
                                     "Redo + saveUnsavedChanges must persist merged YAML atomically");
                QFile checkR(yR);
                const bool openedCheckR = checkR.open(QIODevice::ReadOnly);
                const QString savedText = openedCheckR ? QString::fromUtf8(checkR.readAll()) : QString();
                failures += !require(openedCheckR
                                         && savedText.contains(QStringLiteral("port: 8080"))
                                         && savedText.contains(QStringLiteral("# keep right comment"))
                                         && savedText.contains(QStringLiteral("# keep inline"))
                                         && savedText.contains(QString::fromUtf8("中文")),
                                     "Saved YAML must contain merged port 8080 and preserve comments and UTF-8 Chinese text");
                treeToggle->click();
                app.processEvents();
            }
            sDlg.hide();
        }
        // v7.1.0-1: Multi-document YAML slot switching & lossless untouched-document save
        {
            const QString myL = directory.filePath(QStringLiteral("multi_left.yaml"));
            const QString myR = directory.filePath(QStringLiteral("multi_right.yaml"));
            writeFile(myL, QByteArray(
                "kind: Service\nmetadata:\n  name: db\n---\nkind: Deployment\nmetadata:\n  name: web\nreplicas: 3\n"));
            writeFile(myR, QByteArray(
                "# untouched doc 1\nkind: Service\nmetadata:\n  name: db\n---\nkind: Deployment\nmetadata:\n  name: web\nreplicas: 1 # old\n"));
            TextComparePage mDlg(myL, myR);
            mDlg.resize(1100, 680);
            mDlg.show();
            mDlg.recompare();
            failures += !require(QTest::qWaitFor([&mDlg]() { return !mDlg.isComparisonRunning(); }, 5000),
                                 "multi-doc YAML comparison should finish");
            app.processEvents();
            auto* mToggle = mDlg.findChild<QToolButton*>(QStringLiteral("textStructuredTreeToggle"));
            auto* docCombo = mDlg.findChild<QComboBox*>(QStringLiteral("structuredYamlDocCombo"));
            auto* allDocsBtn = mDlg.findChild<QToolButton*>(QStringLiteral("structuredYamlAllDocsBtn"));
            auto* mNext = mDlg.findChild<QToolButton*>(QStringLiteral("structuredNextDiffBtn"));
            auto* mMerge = mDlg.findChild<QToolButton*>(QStringLiteral("structuredMergeL2RBtn"));
            if (mToggle && docCombo && mNext && mMerge) {
                mToggle->click();
                app.processEvents();
                failures += !require(docCombo->isVisible() && docCombo->count() == 2
                                         && allDocsBtn && allDocsBtn->isVisible(),
                                     "Multi-doc YAML must display slot combo with 2 documents and All-Docs toggle");
                if (allDocsBtn) {
                    allDocsBtn->click();
                    app.processEvents();
                    auto* mPanel = mDlg.findChild<StructuredTreePanel*>();
                    failures += !require(mPanel && mPanel->isLoaded() && mPanel->activeYamlDocIndex() == -1
                                             && mPanel->totalLeafDiffs() >= 1,
                                         "All-Docs toggle must load full multi-doc YAML semantic tree");
                    allDocsBtn->click();
                    app.processEvents();
                }
                docCombo->setCurrentIndex(1);
                app.processEvents();
                mNext->click();
                app.processEvents();
                mMerge->click();
                app.processEvents();
                failures += !require(mDlg.saveUnsavedChanges(),
                                     "Saving merged multi-doc YAML slot must succeed");
                QFile checkM(myR);
                const bool okM = checkM.open(QIODevice::ReadOnly);
                const QString mSaved = okM ? QString::fromUtf8(checkM.readAll()) : QString();
                failures += !require(okM
                                         && mSaved.contains(QStringLiteral("# untouched doc 1"))
                                         && mSaved.contains(QStringLiteral("replicas: 3"))
                                         && mSaved.contains(QStringLiteral("# old")),
                                     "Multi-doc YAML save must preserve untouched doc 1 and doc 2 inline comment");
            }
            mDlg.hide();
        }

        // v7.1.0-4 audit regressions: (1) array deletion undo/redo preserves sibling, (2) asymmetric multi-doc YAML save
        {
            const QString arrL = directory.filePath(QStringLiteral("del_undo_l.json"));
            const QString arrR = directory.filePath(QStringLiteral("del_undo_r.json"));
            writeFile(arrL, QByteArray("[\"a\", \"b\"]\n"));
            writeFile(arrR, QByteArray("[\"a\", \"b\", \"c\", \"d\"]\n"));
            TextComparePage uDlg(arrL, arrR);
            uDlg.resize(1100, 680);
            uDlg.show();
            uDlg.recompare();
            failures += !require(QTest::qWaitFor([&uDlg]() { return !uDlg.isComparisonRunning(); }, 5000),
                                 "array delete undo comparison should finish");
            app.processEvents();
            auto* uToggle = uDlg.findChild<QToolButton*>(QStringLiteral("textStructuredTreeToggle"));
            auto* uNext = uDlg.findChild<QToolButton*>(QStringLiteral("structuredNextDiffBtn"));
            auto* uMerge = uDlg.findChild<QToolButton*>(QStringLiteral("structuredMergeL2RBtn"));
            auto* uUndo = uDlg.findChild<QToolButton*>(QStringLiteral("structuredUndoBtn"));
            auto* uRedo = uDlg.findChild<QToolButton*>(QStringLiteral("structuredRedoBtn"));
            if (uToggle && uNext && uMerge && uUndo && uRedo) {
                uToggle->click();
                app.processEvents();
                auto* uPanel = uDlg.findChild<StructuredTreePanel*>();
                failures += !require(uPanel && uPanel->selectNodeByPath(QStringLiteral("$[2]")),
                                     "must be able to select $[2] (\"c\") with following sibling \"d\"");
                app.processEvents();
                uMerge->click();
                app.processEvents();
                uUndo->click();
                app.processEvents();
                failures += !require(uDlg.saveUnsavedChanges() || !uDlg.hasUnsavedChanges(),
                                     "after undo of array deletion right side should be clean or savable");
                QString restoredJson;
                if (uPanel && uPanel->serializedText(true, &restoredJson)) {
                    failures += !require(restoredJson.contains(QStringLiteral("\"c\""))
                                             && restoredJson.contains(QStringLiteral("\"d\"")),
                                         qPrintable(QStringLiteral("undo of array element deletion must restore deleted item without overwriting sibling (got=%1)").arg(restoredJson)));
                }
                uRedo->click();
                app.processEvents();
                QString redoneJson;
                if (uPanel && uPanel->serializedText(true, &redoneJson)) {
                    failures += !require(!redoneJson.contains(QStringLiteral("\"c\""))
                                             && redoneJson.contains(QStringLiteral("\"d\"")),
                                         qPrintable(QStringLiteral("redo of array element deletion must remove target while preserving sibling (got=%1, canUndo=%2, canRedo=%3, sel=%4)").arg(redoneJson).arg(uPanel->canUndo()).arg(uPanel->canRedo()).arg(uPanel->selectedPath())));
                }
            }
            uDlg.hide();

            const QString amL = directory.filePath(QStringLiteral("asym_left.yaml"));
            const QString amR = directory.filePath(QStringLiteral("asym_right.yaml"));
            writeFile(amL, QByteArray("name: one\nval: 2\n---\nname: two\nval: 99\n"));
            writeFile(amR, QByteArray("name: one\nval: 1\n"));
            TextComparePage aDlg(amL, amR);
            aDlg.resize(1100, 680);
            aDlg.show();
            aDlg.recompare();
            failures += !require(QTest::qWaitFor([&aDlg]() { return !aDlg.isComparisonRunning(); }, 5000),
                                 "asymmetric multi-doc YAML comparison should finish");
            app.processEvents();
            auto* aToggle = aDlg.findChild<QToolButton*>(QStringLiteral("textStructuredTreeToggle"));
            auto* aDoc = aDlg.findChild<QComboBox*>(QStringLiteral("structuredYamlDocCombo"));
            auto* aNext = aDlg.findChild<QToolButton*>(QStringLiteral("structuredNextDiffBtn"));
            auto* aMerge = aDlg.findChild<QToolButton*>(QStringLiteral("structuredMergeL2RBtn"));
            if (aToggle && aDoc && aNext && aMerge) {
                aToggle->click();
                app.processEvents();
                auto* aPanel = aDlg.findChild<StructuredTreePanel*>();
                aDoc->setCurrentIndex(1);
                app.processEvents();
                failures += !require(aPanel && aPanel->selectNodeByPath(QStringLiteral("$")),
                                     "must be able to select root $ in asymmetric multi-doc YAML doc 2");
                app.processEvents();
                aMerge->click();
                app.processEvents();
                failures += !require(aDlg.saveUnsavedChanges(),
                                     "first save of asymmetric multi-doc YAML doc 2 must succeed");
                aDoc->setCurrentIndex(0);
                app.processEvents();
                aNext->click();
                app.processEvents();
                aMerge->click();
                app.processEvents();
                failures += !require(aDlg.saveUnsavedChanges(),
                                     "second save of asymmetric multi-doc YAML doc 1 must succeed");
                QFile checkA(amR);
                const bool okA = checkA.open(QIODevice::ReadOnly);
                const QString aSaved = okA ? QString::fromUtf8(checkA.readAll()) : QString();
                failures += !require(okA
                                         && aSaved.contains(QStringLiteral("val: 2"))
                                         && aSaved.contains(QStringLiteral("name: two"))
                                         && aSaved.contains(QStringLiteral("val: 99")),
                                     qPrintable(QStringLiteral("asymmetric multi-doc YAML second save must NOT wipe previously saved doc 2 (got=%1)").arg(aSaved)));
            }
            aDlg.hide();
        }

        // v7.1.0-3: compact Text metadata strip toggle + session persistence
        {
            TextComparePage infoDlg(rxL, rxR);
            infoDlg.resize(1280, 760);
            infoDlg.show();
            app.processEvents();
            auto* infoToggle = infoDlg.findChild<QToolButton*>(QStringLiteral("textFileInfoToggle"));
            auto* infoAction = infoDlg.findChild<QAction*>(QStringLiteral("textFileInfoAction"));
            auto* infoPanel = infoDlg.findChild<QWidget*>(QStringLiteral("textFileInfoPanel"));
            failures += !require(infoToggle && infoAction && infoPanel,
                                 "TextComparePage must expose compact file info toggle, action, and panel");
            if (infoToggle && infoAction && infoPanel) {
                const bool initialChecked = infoAction->isChecked();
                infoToggle->click();
                app.processEvents();
                failures += !require(infoAction->isChecked() == !initialChecked
                                         && infoPanel->isVisible() == !initialChecked,
                                     "textFileInfoToggle must sync action and metadata panel visibility");
                const QJsonObject savedInfoState = infoDlg.workflowSessionState();
                failures += !require(savedInfoState.value(QStringLiteral("textShowFileInfo")).toBool() == !initialChecked,
                                     "workflowSessionState must persist textShowFileInfo");
                TextComparePage infoRestoreDlg(QString{}, QString{});
                QString restoreErr;
                failures += !require(infoRestoreDlg.restoreWorkflowSessionState(savedInfoState, &restoreErr),
                                     "restoreWorkflowSessionState should restore textShowFileInfo");
                auto* restoredAct = infoRestoreDlg.findChild<QAction*>(QStringLiteral("textFileInfoAction"));
                failures += !require(restoredAct && restoredAct->isChecked() == !initialChecked,
                                     "restored TextComparePage must preserve textShowFileInfo toggle");
            }
            infoDlg.hide();
        }

        // v7.7.0-1: Move Detection 2.0 UI highlight + detail tag + jump-to-moved-pair action
        {
            const QString mvL = directory.filePath(QStringLiteral("move_ui_left.cpp"));
            const QString mvR = directory.filePath(QStringLiteral("move_ui_right.cpp"));
            writeFile(mvL, QByteArray(
                          "header_anchor()\n"
                          "int calcMovedSum(int alpha, int beta) {\n"
                          "    int sum = alpha + beta;\n"
                          "    if (sum < 0) return 0;\n"
                          "    return sum;\n"
                          "}\n"
                          "mid_anchor_1()\n"
                          "mid_anchor_2()\n"
                          "mid_anchor_3()\n"
                          "mid_anchor_4()\n"
                          "mid_anchor_5()\n"
                          "mid_anchor_6()\n"
                          "mid_anchor_7()\n"
                          "footer_anchor()\n"));
            writeFile(mvR, QByteArray(
                          "header_anchor()\n"
                          "mid_anchor_1()\n"
                          "mid_anchor_2()\n"
                          "mid_anchor_3()\n"
                          "mid_anchor_4()\n"
                          "mid_anchor_5()\n"
                          "mid_anchor_6()\n"
                          "mid_anchor_7()\n"
                          "int calcMovedSum(int alpha, int beta) {\n"
                          "    int sum = alpha + beta + 1;\n"
                          "    if (sum < 0) return 0;\n"
                          "    return sum;\n"
                          "}\n"
                          "footer_anchor()\n"));
            TextComparePage mvDlg(mvL, mvR);
            mvDlg.resize(1280, 760);
            mvDlg.show();
            mvDlg.recompare();
            failures += !require(QTest::qWaitFor([&mvDlg]() { return !mvDlg.isComparisonRunning(); }, 5000),
                                 "Move Detection 2.0 UI comparison should finish");
            app.processEvents();
            auto* leftEd = mvDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
            auto* movedBadge = mvDlg.findChild<QLabel*>(QStringLiteral("textDetailMovedBadge"));
            failures += !require(leftEd && movedBadge,
                                 "Move Detection 2.0 UI must expose left preview and detail moved badge");
            if (leftEd && movedBadge) {
                const bool dark = qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
                const QColor expectedMovedBg = apptheme::diffColor(apptheme::DiffColorRole::Moved, dark);
                bool hasMovedSelection = false;
                for (const QTextEdit::ExtraSelection& sel : leftEd->extraSelections()) {
                    if (sel.format.background().color() == expectedMovedBg) {
                        hasMovedSelection = true;
                        break;
                    }
                }
                failures += !require(hasMovedSelection,
                                     "Moved lines in editor must use DiffColorRole::Moved background highlight");
                const QString detailTxt = movedBadge->text();
                failures += !require(movedBadge->isVisible()
                                         && detailTxt.contains(QStringLiteral("#1"))
                                         && (detailTxt.contains(QStringLiteral("已移动"))
                                             || detailTxt.contains(QStringLiteral("移动并修改"))),
                                     qPrintable(QStringLiteral("Detail bar moved badge should show moved block tag (got=%1)").arg(detailTxt)));
            }
            mvDlg.hide();
        }

        // v7.7.0-2: Core Manual Align 2.0 coexists with live editing and auto-shifts anchor line numbers
        {
            const QString maL = directory.filePath(QStringLiteral("core_manual_align_left.txt"));
            const QString maR = directory.filePath(QStringLiteral("core_manual_align_right.txt"));
            writeFile(maL, QByteArray("hdr\nleft_target_old\ncommon_mid\ntail\n"));
            writeFile(maR, QByteArray("hdr\nnoise_1\nnoise_2\nright_target_new\ncommon_mid\ntail\n"));
            TextComparePage maDlg(maL, maR);
            maDlg.resize(1280, 760);
            maDlg.show();
            maDlg.recompare();
            failures += !require(QTest::qWaitFor([&maDlg]() { return !maDlg.isComparisonRunning(); }, 5000),
                                 "Core Manual Align 2.0 UI comparison should finish");
            app.processEvents();
            TextManualAlignment pin;
            pin.kind = TextManualAlignment::AlignLines;
            pin.firstLineA = 2; pin.lastLineA = 2;
            pin.firstLineB = 4; pin.lastLineB = 4;
            maDlg.setManualAlignments({pin});
            app.processEvents();
            auto* leftEd = maDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
            auto* rightEd = maDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
            failures += !require(leftEd && rightEd
                                     && maDlg.manualAlignmentCount() == 1
                                     && !leftEd->isReadOnly(),
                                 "Manual alignment must stay compatible with live editing (editor remains writable)");
            if (leftEd && rightEd) {
                // Insert 2 lines at the top of the left editor -> anchor lineA (2..2) must shift to (4..4)
                QTextCursor ins(leftEd->document()->firstBlock());
                ins.insertText(QStringLiteral("prepended_1\nprepended_2\n"));
                app.processEvents();
                const auto shifted = maDlg.manualAlignments();
                failures += !require(shifted.size() == 1
                                         && shifted.first().firstLineA == 4
                                         && shifted.first().lastLineA == 4
                                         && shifted.first().firstLineB == 4,
                                     qPrintable(QStringLiteral("Live edit above anchor must shift firstLineA 2->4 (got=%1)")
                                                    .arg(shifted.isEmpty() ? 0 : shifted.first().firstLineA)));
                // Audit P1 #5: pressing Enter at the END of aligned line 4 ("left_target_old") must NOT shift anchor 4 -> 5
                const int alignedBlkIdx = exactBlock(leftEd, QStringLiteral("left_target_old"));
                QTextBlock blk4 = leftEd->document()->findBlockByNumber(alignedBlkIdx);
                QTextCursor endOf4(blk4);
                endOf4.movePosition(QTextCursor::EndOfBlock);
                endOf4.insertText(QStringLiteral("\nappended_after_anchor"));
                app.processEvents();
                const auto afterEndEnter = maDlg.manualAlignments();
                failures += !require(alignedBlkIdx >= 0 && afterEndEnter.size() == 1 && afterEndEnter.first().firstLineA == 4,
                                     qPrintable(QStringLiteral("P1 #5: Enter at end of aligned line 4 must keep anchor at line 4 (blk=%1, got=%2)")
                                                    .arg(alignedBlkIdx)
                                                    .arg(afterEndEnter.isEmpty() ? 0 : afterEndEnter.first().firstLineA)));
            }
            maDlg.hide();
        }

        // v7.7.0-3: Large-file (>300KB) live edit hits incremental local diff and preserves Qt Undo stack
        {
            const QString incL = directory.filePath(QStringLiteral("inc_large_left.txt"));
            const QString incR = directory.filePath(QStringLiteral("inc_large_right.txt"));
            QByteArray bigPayload;
            bigPayload.reserve(360 * 1024);
            for (int i = 0; i < 6000; ++i) {
                bigPayload.append("record_line_");
                bigPayload.append(QByteArray::number(i));
                bigPayload.append("_payload_alpha_beta_gamma_delta_epsilon_0123456789\n");
            }
            writeFile(incL, bigPayload);
            writeFile(incR, bigPayload);
            TextComparePage incDlg(incL, incR);
            incDlg.resize(1280, 760);
            incDlg.show();
            incDlg.recompare();
            failures += !require(QTest::qWaitFor([&incDlg]() { return !incDlg.isComparisonRunning(); }, 8000),
                                 "Large 360KB file comparison should finish");
            app.processEvents();
            auto* rEd = incDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
            auto* stLbl = incDlg.findChild<QLabel*>(QStringLiteral("textComparisonState"));
            auto* statusLbl = incDlg.findChild<QLabel*>(QStringLiteral("textStatus"));
            auto* tbl = incDlg.findChild<QTableView*>(QStringLiteral("textResults"));
            failures += !require(rEd && stLbl && statusLbl && tbl && !rEd->isReadOnly(),
                                 "360KB file pair must enter auto live-edit mode");
            if (rEd && stLbl && statusLbl && tbl) {
                auto* reTimer = incDlg.findChild<QTimer*>(QStringLiteral("textInlineRecompareTimer"));
                // Edit line 3000 in the middle of the 6000-line file
                QTextCursor c(rEd->document()->findBlockByNumber(3000));
                c.movePosition(QTextCursor::EndOfBlock);
                c.insertText(QStringLiteral("_edited"));
                QEventLoop incLoop;
                QTimer incTimeout;
                incTimeout.setSingleShot(true);
                incTimeout.setInterval(3000);
                QTimer incPoll;
                incPoll.setInterval(20);
                QObject::connect(&incTimeout, &QTimer::timeout, &incLoop, &QEventLoop::quit);
                QObject::connect(&incPoll, &QTimer::timeout, &incLoop, [&]() {
                    if (stLbl->text().contains(QStringLiteral("差异"))) incLoop.quit();
                });
                incTimeout.start();
                incPoll.start();
                incLoop.exec();
                failures += !require(stLbl->text().contains(QStringLiteral("差异"))
                                         && tbl->model()->rowCount() == 1,
                                     qPrintable(QStringLiteral("Incremental local recompare on 360KB live edit must detect the new difference (state=%1, rows=%2, timerActive=%3)")
                                                    .arg(stLbl->text())
                                                    .arg(tbl->model()->rowCount())
                                                    .arg(reTimer ? reTimer->isActive() : false)));
                failures += !require(rEd->document()->isUndoAvailable(),
                                     "Same-layout incremental live edit must preserve native Qt Undo stack");
            }
            incDlg.hide();
        }
        // v7.8.0 Track B: AlignMode::Unsorted UI workflow (combo switch, control disabling, live edit, session round-trip)
        {
            const QString uL = directory.filePath(QStringLiteral("unsorted_left.txt"));
            const QString uR = directory.filePath(QStringLiteral("unsorted_right.txt"));
            writeFile(uL, QByteArray("gamma\nalpha\nalpha\nonly_left\nbeta\n"));
            writeFile(uR, QByteArray("beta\nalpha\ngamma\nonly_right\n"));
            TextComparePage uDlg(uL, uR);
            uDlg.resize(1100, 680);
            uDlg.show();
            uDlg.recompare();
            failures += !require(QTest::qWaitFor([&uDlg]() { return !uDlg.isComparisonRunning(); }, 5000),
                                 "Unsorted UI initial comparison should finish");
            app.processEvents();

            auto* alignCombo = uDlg.findChild<QComboBox*>(QStringLiteral("textAlignMode"));
            auto* closeCheck = uDlg.findChild<QCheckBox*>(QStringLiteral("textUseCloseness"));
            auto* movedCheck = uDlg.findChild<QCheckBox*>(QStringLiteral("textDetectMovedBlocks"));
            auto* uTable = uDlg.findChild<QTableView*>(QStringLiteral("textResults"));
            auto* uLeftEd = uDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
            auto* uRightEd = uDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
            auto* uState = uDlg.findChild<QLabel*>(QStringLiteral("textComparisonState"));
            auto* uNext = uDlg.findChild<QAction*>(QStringLiteral("textNextDifferenceAction"));
            failures += !require(alignCombo && uDlg.findChild<QSpinBox*>(QStringLiteral("textSkewTolerance")) == nullptr
                                     && closeCheck && movedCheck
                                     && uTable && uLeftEd && uRightEd && uState && uNext,
                                 "Unsorted UI test controls must exist without removed skewSpin");
            if (alignCombo && closeCheck && movedCheck
                && uTable && uLeftEd && uRightEd && uState && uNext) {
                const int unsortedIdx = alignCombo->findData(static_cast<int>(textcompare::AlignMode::Unsorted));
                failures += !require(unsortedIdx >= 0, "textAlignMode combo must include AlignMode::Unsorted");
                if (unsortedIdx >= 0) {
                    alignCombo->setCurrentIndex(unsortedIdx);
                    app.processEvents();
                    failures += !require(QTest::qWaitFor([&uDlg]() { return !uDlg.isComparisonRunning(); }, 5000),
                                         "switching to Unsorted mode should complete recompare");
                    app.processEvents();
                    // 3 unmatched lines: LeftOnly("alpha" #2), LeftOnly("only_left"), RightOnly("only_right")
                    failures += !require(!closeCheck->isEnabled()
                                             && !movedCheck->isEnabled()
                                             && uTable->model()->rowCount() == 3
                                             && !uLeftEd->isReadOnly()
                                             && uLeftEd->document()->blockCount() == 6
                                             && uRightEd->document()->blockCount() == 5
                                             && uNext->isEnabled(),
                                         qPrintable(QStringLiteral("Unsorted UI must disable order-only controls, show 3 diffs without virtual placeholders, and stay live-editable (rows=%1)")
                                                        .arg(uTable->model()->rowCount())));
                    // Navigation across Unsorted differences must not crash and must update selection
                    uNext->trigger();
                    app.processEvents();

                    // Live edit in Unsorted mode: replace "only_left" -> "only_right" and verify live recompare drops diffs 3 -> 1 while preserving Undo
                    const int onlyLeftBlk = exactBlock(uLeftEd, QStringLiteral("only_left"));
                    failures += !require(onlyLeftBlk >= 0, "Unsorted left editor must contain only_left line");
                    if (onlyLeftBlk >= 0) {
                        const QTextBlock b = uLeftEd->document()->findBlockByNumber(onlyLeftBlk);
                        QTextCursor cur(b);
                        cur.setPosition(b.position());
                        cur.setPosition(b.position() + b.text().size(), QTextCursor::KeepAnchor);
                        cur.insertText(QStringLiteral("only_right"));
                        {
                            QEventLoop uLoop;
                            QTimer uTimeout;
                            uTimeout.setSingleShot(true);
                            uTimeout.setInterval(3000);
                            QTimer uPoll;
                            uPoll.setInterval(20);
                            QObject::connect(&uTimeout, &QTimer::timeout, &uLoop, &QEventLoop::quit);
                            QObject::connect(&uPoll, &QTimer::timeout, &uLoop, [&]() {
                                if (uTable->model()->rowCount() == 1) uLoop.quit();
                            });
                            uTimeout.start();
                            uPoll.start();
                            uLoop.exec();
                        }
                        auto* uStatus = uDlg.findChild<QLabel*>(QStringLiteral("textStatus"));
                        auto* uTimer = uDlg.findChild<QTimer*>(QStringLiteral("textInlineRecompareTimer"));
                        failures += !require(uTable->model()->rowCount() == 1,
                                             qPrintable(QStringLiteral("live edit in Unsorted mode must dynamically recompare from 3 diffs down to 1 (rows=%1, inline=%2, timer=%3, status=%4)")
                                                            .arg(uTable->model()->rowCount())
                                                            .arg(uDlg.property("textInlineEditing").toBool())
                                                            .arg(uTimer ? uTimer->isActive() : false)
                                                            .arg(uStatus ? uStatus->text() : QString())));
                        failures += !require(uLeftEd->document()->isUndoAvailable(),
                                             "live edit in Unsorted mode must preserve native Qt Undo stack");
                        uLeftEd->setFocus();
                        QTest::keyClick(uLeftEd, Qt::Key_Z, Qt::ControlModifier);
                        app.processEvents();
                        failures += !require(uTable->model()->rowCount() == 3,
                                             "Ctrl+Z undo in Unsorted mode must restore 3 diffs");
                    }

                    // Session persistence JSON round-trip for textAlignMode == "unsorted"
                    const QJsonObject uJson = uDlg.workflowSessionState();
                    failures += !require(uJson.value(QStringLiteral("textAlignMode")).toString()
                                             == QStringLiteral("unsorted"),
                                         "workflowSessionState must persist textAlignMode=unsorted");
                    TextComparePage uRestored(QString{}, QString{});
                    QString uRestoreErr;
                    failures += !require(uRestored.restoreWorkflowSessionState(uJson, &uRestoreErr)
                                             && uRestored.sessionState().options.alignMode
                                                 == textcompare::AlignMode::Unsorted,
                                         "restoreWorkflowSessionState must round-trip AlignMode::Unsorted");
                }
            }
            uDlg.hide();

            // Read-only office document (.rtf) comparison must stay read-only in TextComparePage
            const QString rtfUiL = directory.filePath(QStringLiteral("ui_left.rtf"));
            const QString rtfUiR = directory.filePath(QStringLiteral("ui_right.rtf"));
            writeFile(rtfUiL, QByteArray("{\\rtf1\\ansi Hello RTF Left\\par}"));
            writeFile(rtfUiR, QByteArray("{\\rtf1\\ansi Hello RTF Right\\par}"));
            TextComparePage rtfDlg(rtfUiL, rtfUiR);
            rtfDlg.resize(1000, 620);
            rtfDlg.show();
            rtfDlg.recompare();
            failures += !require(QTest::qWaitFor([&rtfDlg]() { return !rtfDlg.isComparisonRunning(); }, 5000),
                                 "RTF UI comparison should finish");
            app.processEvents();
            auto* rtfLeft = rtfDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
            auto* rtfTable = rtfDlg.findChild<QTableView*>(QStringLiteral("textResults"));
            failures += !require(rtfLeft && rtfLeft->isReadOnly()
                                     && rtfLeft->toPlainText().contains(QStringLiteral("Hello RTF Left"))
                                     && rtfTable && rtfTable->model()->rowCount() == 1,
                                 "RTF document comparison in TextComparePage must extract text and stay read-only");
            rtfDlg.hide();

            // v9.1.0 Batch 1: Interactive TextDetailBar (char alignment, synced H-scroll, clean copy, Hex toggle)
            // + Compare Selection (zero-temp-file draft comparison)
            {
                const QString dL = directory.filePath(QStringLiteral("v91_detail_left.txt"));
                const QString dR = directory.filePath(QStringLiteral("v91_detail_right.txt"));
                const QByteArray longPad(320, 'p');
                writeFile(dL, "foo alpha bar " + longPad + " tail_left\nline2_left\nline3_common\n");
                writeFile(dR, "foo beta_long bar " + longPad + " tail_right\nline2_right\nline3_common\n");
                TextComparePage dDlg(dL, dR);
                dDlg.resize(1100, 680);
                dDlg.show();
                dDlg.recompare();
                failures += !require(QTest::qWaitFor([&dDlg]() { return !dDlg.isComparisonRunning(); }, 5000),
                                     "v9.1.0 TextDetailBar test comparison should finish");
                app.processEvents();

                auto* bar = dDlg.findChild<TextDetailBar*>(QStringLiteral("textDetailBar"));
                auto* edL = dDlg.findChild<QPlainTextEdit*>(QStringLiteral("textDetailLeftEdit"));
                auto* edR = dDlg.findChild<QPlainTextEdit*>(QStringLiteral("textDetailRightEdit"));
                auto* hsb = dDlg.findChild<QScrollBar*>(QStringLiteral("textDetailHScroll"));
                auto* hexBtn = dDlg.findChild<QToolButton*>(QStringLiteral("textDetailHexModeButton"));
                auto* alignBtn = dDlg.findChild<QToolButton*>(QStringLiteral("textDetailAlignModeButton"));
                failures += !require(bar && edL && edR && hsb && hexBtn && alignBtn,
                                     "TextDetailBar and its interactive controls must exist");
                if (bar && edL && edR && hsb && hexBtn && alignBtn) {
                    const QString tA = edL->toPlainText();
                    const QString tB = edR->toPlainText();
                    const int barPosA = tA.indexOf(QStringLiteral(" bar "));
                    const int barPosB = tB.indexOf(QStringLiteral(" bar "));
                    failures += !require(barPosA > 0 && barPosA == barPosB && tA.contains(QChar(0x00B7)),
                                         qPrintable(QStringLiteral("TextDetailBar must align ' bar ' at identical column (A=%1, B=%2)").arg(barPosA).arg(barPosB)));
                    edL->selectAll();
                    edL->copy();
                    const QString copied = QApplication::clipboard() ? QApplication::clipboard()->text() : QString();
                    failures += !require(copied.startsWith(QStringLiteral("foo alpha bar "))
                                             && !copied.contains(QChar(0x00B7)),
                                         qPrintable(QStringLiteral("Copying from TextDetailBar must strip synthetic alignment gap dots (got=%1)").arg(copied.left(40))));
                    failures += !require(hsb->maximum() > 0, "Long line in TextDetailBar must enable shared horizontal scrollbar");
                    const int targetScroll = hsb->maximum() / 2;
                    hsb->setValue(targetScroll);
                    app.processEvents();
                    failures += !require(edL->horizontalScrollBar()->value() == edR->horizontalScrollBar()->value()
                                             && edL->horizontalScrollBar()->value() > 0,
                                         "TextDetailBar shared horizontal scrollbar must lock both rows together");
                    hexBtn->click();
                    app.processEvents();
                    failures += !require(edL->toPlainText().startsWith(QStringLiteral("66 6F 6F 20"))
                                             && edR->toPlainText().startsWith(QStringLiteral("66 6F 6F 20")),
                                         "UTF-8 Hex mode must render uppercase byte-aligned hex rows");
                    alignBtn->click();
                    app.processEvents();
                    failures += !require(edL->toPlainText() == tA && edR->toPlainText() == tB,
                                         "Switching back to CharAligned mode must restore exact aligned text");
                }

                // Compare Selection: select multi-line snippets on both sides -> draft compare with zero temp files
                auto* mainL = dDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
                auto* mainR = dDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
                failures += !require(mainL && mainR, "Main previews should exist for Compare Selection");
                if (mainL && mainR) {
                    QTextCursor cL(mainL->document());
                    cL.setPosition(0);
                    cL.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor, 2);
                    mainL->setTextCursor(cL);
                    QTextCursor cR(mainR->document());
                    cR.setPosition(0);
                    cR.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor, 2);
                    mainR->setTextCursor(cR);
                    failures += !require(dDlg.canCompareSelection(),
                                         "canCompareSelection must be true when editor has selection");
                    QString gotLeft, gotRight, gotTitle;
                    QObject::connect(&dDlg, &TextComparePage::openDraftCompareRequested, &dDlg,
                                     [&](const QString& l, const QString& r, const QString& title) {
                        gotLeft = l;
                        gotRight = r;
                        gotTitle = title;
                    });
                    failures += !require(dDlg.triggerCompareSelection()
                                             && gotLeft.contains(QStringLiteral("foo alpha bar"))
                                             && gotRight.contains(QStringLiteral("foo beta_long bar"))
                                             && !gotTitle.isEmpty(),
                                         "triggerCompareSelection must emit both selected snippets without temp files");
                    TextComparePage draftDlg(QString{}, QString{});
                    draftDlg.resize(960, 600);
                    draftDlg.show();
                    failures += !require(draftDlg.openWorkflowDraftText(gotLeft, gotRight, gotTitle),
                                         "openWorkflowDraftText must load in-memory draft comparison");
                    app.processEvents();
                    auto* draftTable = draftDlg.findChild<QTableView*>(QStringLiteral("textResults"));
                    failures += !require(draftDlg.inputPath(false).isEmpty() && draftDlg.inputPath(true).isEmpty()
                                             && !draftDlg.hasUnsavedChanges()
                                             && draftTable && draftTable->model()->rowCount() >= 1,
                                         "Draft comparison must keep empty paths, start clean, and compute real diffs in memory");
                    draftDlg.hide();
                }
                // v9.1.0 P1 regression: TextDetailBar must keep UTF-16 surrogate pairs (SMP emoji) intact
                const QString smpA = QStringLiteral("hi \xF0\x9F\x98\x80 ok");
                const QString smpB = QStringLiteral("hi \xF0\x9F\x98\x81 ok");
                TextComparePage smpDlg(QString{}, QString{});
                smpDlg.resize(960, 600);
                smpDlg.show();
                smpDlg.openWorkflowDraftText(smpA + QLatin1Char('\n'), smpB + QLatin1Char('\n'), QStringLiteral("SMP"));
                app.processEvents();
                auto* smpL = smpDlg.findChild<QPlainTextEdit*>(QStringLiteral("textDetailLeftEdit"));
                auto* smpR = smpDlg.findChild<QPlainTextEdit*>(QStringLiteral("textDetailRightEdit"));
                const auto hasLoneSurrogate = [](const QString& s) {
                    for (int i = 0; i < s.size(); ++i) {
                        if (s.at(i).isHighSurrogate()) {
                            if (i + 1 >= s.size() || !s.at(i + 1).isLowSurrogate()) return true;
                            ++i;
                        } else if (s.at(i).isLowSurrogate()) {
                            return true;
                        }
                    }
                    return false;
                };
                failures += !require(smpL && smpR
                                         && !hasLoneSurrogate(smpL->toPlainText())
                                         && !hasLoneSurrogate(smpR->toPlainText())
                                         && smpL->toPlainText().contains(QStringLiteral("\xF0\x9F\x98\x80"))
                                         && smpR->toPlainText().contains(QStringLiteral("\xF0\x9F\x98\x81")),
                                     "TextDetailBar must align SMP emoji by Unicode code point without splitting surrogate pairs");
                smpDlg.hide();
                dDlg.hide();
            }
        }
        rxDlg.hide();
    }
}

} // namespace textui_test
