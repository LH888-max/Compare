#include "textcomparepage.h"
#include "textcodec.h"
#include "bfc_ui_test_support.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QPlainTextEdit>
#include <QTableView>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextCursor>
#include <QToolButton>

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

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool waitCompareDone(TextComparePage& dialog, int timeoutMs = 5000)
{
    return QTest::qWaitFor([&]() { return !dialog.isComparisonRunning(); }, timeoutMs);
}

} // namespace

int main(int argc, char* argv[])
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!require(testApp.isValid(), "UI test sandbox should initialize")) return 1;
    QApplication& app = testApp.app();
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) return 1;

    const QString left = directory.filePath(QStringLiteral("left.txt"));
    const QString right = directory.filePath(QStringLiteral("right.txt"));
    const QString altRight = directory.filePath(QStringLiteral("alt-right.txt"));
    const QByteArray bom("\xEF\xBB\xBF", 3);
    int failures = 0;
    failures += !require(writeFile(left, bom + QByteArray("left\r\nline\r\nCASE\r\n"))
                         && writeFile(right, QByteArray("right\nline\ncase\n"))
                         && writeFile(altRight, QByteArray("left\nline\nCASE\n")),
                         "unified live-edit fixtures should be written");

    TextComparePage dialog(left, right);
    dialog.resize(1200, 720);
    dialog.show();
    app.processEvents();
    dialog.recompare();
    failures += !require(waitCompareDone(dialog), "initial text compare should finish");

    auto* leftEdit = dialog.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    auto* rightEdit = dialog.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
    auto* leftCombo = dialog.findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    auto* rightCombo = dialog.findChild<QComboBox*>(QStringLiteral("textRightPath"));
    auto* saveLeft = dialog.findChild<QToolButton*>(QStringLiteral("textLeftPathSavePlaceholder"));
    auto* saveRight = dialog.findChild<QToolButton*>(QStringLiteral("textRightPathSavePlaceholder"));
    auto* filterAll = dialog.findChild<QToolButton*>(QStringLiteral("textFilterAll"));
    auto* detailArea = dialog.findChild<QWidget*>(QStringLiteral("textDetailArea"));
    auto* leftRuler = dialog.findChild<QLabel*>(QStringLiteral("textLeftRulerPosition"));
    auto* rightRuler = dialog.findChild<QLabel*>(QStringLiteral("textRightRulerPosition"));
    auto* ignoreCase = dialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreCase"));
    auto* copyRight = dialog.findChild<QAction*>(QStringLiteral("textCopySectionToRightAction"));
    auto* copyLeft = dialog.findChild<QAction*>(QStringLiteral("textCopySectionToLeftAction"));
    auto* nextDiff = dialog.findChild<QAction*>(QStringLiteral("textNextDifferenceAction"));
    auto* prevDiff = dialog.findChild<QAction*>(QStringLiteral("textPreviousDifferenceAction"));
    auto* table = dialog.findChild<QTableView*>(QStringLiteral("textResults"));
    auto* status = dialog.findChild<QLabel*>(QStringLiteral("textStatus"));

    failures += !require(leftEdit && rightEdit && leftCombo && rightCombo, "core text widgets should exist");
    failures += !require(saveLeft && saveRight && filterAll && detailArea, "live-edit buttons and detail bar should exist");
    failures += !require(leftRuler && rightRuler && ignoreCase && table && status, "rulers and rule controls should exist");
    failures += !require(copyRight && copyLeft && nextDiff && prevDiff, "copy and nav actions should exist");
    if (failures > 0) return 1;
    failures += !require(dialog.property("textInlineEditing").toBool(), "files <=64 MiB should enter live-edit mode automatically");
    failures += !require(!leftEdit->isReadOnly() && !rightEdit->isReadOnly(), "both panes should be immediately editable");
    failures += !require(leftCombo->isEnabled() && rightCombo->isEnabled(), "path combos stay enabled in live-edit mode");
    failures += !require(filterAll->isChecked(), "default preview filter should show All lines");
    failures += !require(detailArea->isVisible(), "bottom aligned char-diff bar should default visible");
    failures += !require(!dialog.hasUnsavedChanges(), "freshly loaded live-edit buffers start clean");
    failures += !require(table->model()->rowCount() == 2, "initial comparison should find 2 differing lines");

    // Cursor tracking updates ruler dynamically
    QTextCursor moveCur(leftEdit->document()->findBlockByNumber(1));
    moveCur.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, 2);
    leftEdit->setTextCursor(moveCur);
    app.processEvents();
    failures += !require(leftRuler->text() == QStringLiteral("2:3"), "cursor move should update left ruler line:col");

    // Rule toggle auto-recompares (enable hide-minor toggle so case-only difference is hidden)
    auto* filterMinor = dialog.findChild<QToolButton*>(QStringLiteral("textFilterMinor"));
    if (filterMinor) filterMinor->setChecked(true);
    ignoreCase->setChecked(true);
    app.processEvents();
    failures += !require(table->model()->rowCount() == 1, "toggling Ignore Case with hideMinor should auto-recompare");
    ignoreCase->setChecked(false);
    if (filterMinor) filterMinor->setChecked(false);
    app.processEvents();
    failures += !require(table->model()->rowCount() == 2, "untoggling Ignore Case should restore 2 differences");

    // Drop when clean replaces input directly
    dialog.dropFiles({altRight}, rightEdit, QPointF(10, 10));
    failures += !require(waitCompareDone(dialog), "dropping replacement file when clean should auto-compare");
    failures += !require(dialog.inputPath(true) == altRight, "right path should update after clean drop");
    failures += !require(table->model()->rowCount() == 0, "identical replacement file should yield 0 differences");

    // Restore original pair & test inline hunk copy + BOM/CRLF preservation on save
    dialog.dropFiles({left, right}, leftEdit, QPointF(10, 10));
    failures += !require(waitCompareDone(dialog), "dropping original pair should auto-compare");
    failures += !require(table->model()->rowCount() == 2, "restored pair should have 2 differences");
    copyRight->trigger();
    app.processEvents();
    failures += !require(dialog.hasUnsavedChanges(), "inline hunk copy should mark right buffer modified");
    failures += !require(rightEdit->document()->firstBlock().text() == QStringLiteral("left"),
                         "copying first hunk left-to-right should update right line 1");
    failures += !require(table->model()->rowCount() == 1, "live recompare after copy should leave 1 remaining difference");

    // Drop blocked when unsaved edits exist
    dialog.dropFiles({altRight}, rightEdit, QPointF(10, 10));
    app.processEvents();
    failures += !require(dialog.inputPath(true) == right, "drop must not overwrite unsaved edits");
    failures += !require(status->text().contains(QString::fromUtf8("未保存")), "blocked drop should report unsaved edits");

    // Edit left pane directly & save preserving UTF-8 BOM + CRLF
    QTextCursor leftCur(leftEdit->document()->findBlockByNumber(1));
    leftCur.movePosition(QTextCursor::EndOfBlock);
    leftCur.insertText(QStringLiteral("-edited"));
    app.processEvents();
    failures += !require(saveLeft->isEnabled() && saveRight->isEnabled(), "both save buttons should be enabled");
    saveLeft->click();
    app.processEvents();
    const QByteArray savedLeft = readFile(left);
    failures += !require(savedLeft.startsWith(bom), "saving left file must preserve UTF-8 BOM");
    failures += !require(savedLeft.contains("line-edited\r\n"), "saving left file must preserve CRLF line endings");
    saveRight->click();
    app.processEvents();
    const QByteArray savedRight = readFile(right);
    failures += !require(!savedRight.startsWith(bom), "saving right file must preserve no-BOM encoding");
    failures += !require(savedRight.startsWith("left\n") && !savedRight.contains("\r\n"),
                         "saving right file must preserve LF line endings");
    failures += !require(!dialog.hasUnsavedChanges(), "saving both sides should clear unsaved state");

    // One-sided deletion inline copy
    const QString delLeft = directory.filePath(QStringLiteral("del-left.txt"));
    const QString delRight = directory.filePath(QStringLiteral("del-right.txt"));
    failures += !require(writeFile(delLeft, QByteArray("same\nonly-left\nend\n"))
                         && writeFile(delRight, QByteArray("same\nend\n")),
                         "one-sided fixtures should be written");
    dialog.dropFiles({delLeft, delRight}, leftEdit, QPointF(10, 10));
    failures += !require(waitCompareDone(dialog), "one-sided compare should finish");
    failures += !require(table->model()->rowCount() == 1, "one-sided pair should report 1 difference");
    copyLeft->trigger();
    app.processEvents();
    failures += !require(dialog.hasUnsavedChanges(), "copying empty right side to left should mark left modified");
    saveLeft->click();
    app.processEvents();
    failures += !require(readFile(delLeft) == QByteArray("same\nend\n"),
                         "saving deletion copy should remove the extra left line cleanly");

    // Batch 4 deep interaction coverage:
    // 1. Live undo/redo synchronization after inline edit and hunk copy
    {
        const QString uLeft = directory.filePath(QStringLiteral("undo-left.txt"));
        const QString uRight = directory.filePath(QStringLiteral("undo-right.txt"));
        failures += !require(writeFile(uLeft, QByteArray("head\norig-left\ntail\n"))
                             && writeFile(uRight, QByteArray("head\norig-right\ntail\n")),
                             "undo/redo live-edit fixtures should be written");
        dialog.dropFiles({uLeft, uRight}, leftEdit, QPointF(10, 10));
        failures += !require(waitCompareDone(dialog) && table->model()->rowCount() == 1,
                             "undo/redo fixture pair should show 1 difference");

        copyRight->trigger();
        app.processEvents();
        failures += !require(dialog.hasUnsavedChanges()
                                 && rightEdit->document()->findBlockByNumber(1).text() == QStringLiteral("orig-left")
                                 && table->model()->rowCount() == 0,
                             "copying differing line left-to-right should resolve difference to 0");
        rightEdit->setFocus();
        QTest::keyClick(rightEdit, Qt::Key_Z, Qt::ControlModifier);
        failures += !require(
            QTest::qWaitFor([&]() { return table->model()->rowCount() == 1; }, 2000),
            "Ctrl+Z undo after live hunk copy should restore 1 difference");
        failures += !require(rightEdit->document()->findBlockByNumber(1).text() == QStringLiteral("orig-right"),
                             "undo should restore original right line text");
        QTest::keyClick(rightEdit, Qt::Key_Y, Qt::ControlModifier);
        failures += !require(
            QTest::qWaitFor([&]() { return table->model()->rowCount() == 0; }, 2000),
            "Ctrl+Y redo should re-apply copied line and restore 0 differences");
        saveRight->click();
        app.processEvents();
        failures += !require(!dialog.hasUnsavedChanges()
                                 && readFile(uRight) == QByteArray("head\norig-left\ntail\n"),
                             "saving after redo should persist exact content and clear dirty state");
    }

    // 2. GB18030 + CRLF and UTF-16LE BOM lossless round-trip editing
    {
        const QString gbLeft = directory.filePath(QStringLiteral("gb18030-left.txt"));
        const QString u16Right = directory.filePath(QStringLiteral("utf16-right.txt"));
        const QByteArray gbOrig = textcodec::encodeText(
            QString::fromUtf8("中文第一行\r\n第二行旧值\r\n"),
            textcodec::Encoding::Gb18030, false, QByteArrayLiteral("\r\n"));
        const QByteArray u16Orig = textcodec::encodeText(
            QString::fromUtf8("中文第一行\r\n第二行新值\r\n"),
            textcodec::Encoding::Utf16Le, true, QByteArrayLiteral("\r\n"));
        failures += !require(!gbOrig.isEmpty() && !u16Orig.isEmpty()
                                 && writeFile(gbLeft, gbOrig) && writeFile(u16Right, u16Orig),
                             "GB18030 and UTF-16LE fixtures should encode and write");
        dialog.dropFiles({gbLeft, u16Right}, leftEdit, QPointF(10, 10));
        failures += !require(waitCompareDone(dialog) && table->model()->rowCount() == 1,
                             "cross-encoding pair should detect 1 differing line");

        QTextCursor c(leftEdit->document()->findBlockByNumber(1));
        c.movePosition(QTextCursor::EndOfBlock);
        c.insertText(QString::fromUtf8("-已改"));
        QTextCursor rc(rightEdit->document()->findBlockByNumber(1));
        rc.movePosition(QTextCursor::EndOfBlock);
        rc.insertText(QString::fromUtf8("-右侧"));
        app.processEvents();
        saveLeft->click();
        saveRight->click();
        app.processEvents();

        const QByteArray savedGb = readFile(gbLeft);
        const QByteArray savedU16 = readFile(u16Right);
        QString decGbText;
        textcodec::Encoding decGbEnc = textcodec::Encoding::Utf8;
        bool decGbBom = false;
        QString decU16Text;
        textcodec::Encoding decU16Enc = textcodec::Encoding::Utf8;
        bool decU16Bom = false;
        failures += !require(textcodec::decodeBytes(savedGb, &decGbText, &decGbEnc, &decGbBom)
                                 && decGbEnc == textcodec::Encoding::Gb18030
                                 && !decGbBom
                                 && textcodec::detectLineEnding(decGbText) == QByteArrayLiteral("\r\n")
                                 && decGbText.contains(QString::fromUtf8("第二行旧值-已改")),
                             "live-edit save must preserve GB18030 encoding and CRLF");
        failures += !require(textcodec::decodeBytes(savedU16, &decU16Text, &decU16Enc, &decU16Bom)
                                 && decU16Enc == textcodec::Encoding::Utf16Le
                                 && decU16Bom && savedU16.startsWith(QByteArray("\xFF\xFE", 2))
                                 && decU16Text.contains(QString::fromUtf8("第二行新值-右侧")),
                             "live-edit save must preserve UTF-16LE BOM encoding and content");
    }

    // 3. Filter views (All / Diffs / Same), F6 manual alignment cancel, and Ctrl+F2 line bookmarks
    {
        const QString fLeft = directory.filePath(QStringLiteral("filter-left.txt"));
        const QString fRight = directory.filePath(QStringLiteral("filter-right.txt"));
        failures += !require(writeFile(fLeft, QByteArray("same-1\ndiff-L\nsame-2\ndiff-L2\n"))
                             && writeFile(fRight, QByteArray("same-1\ndiff-R\nsame-2\ndiff-R2\n")),
                             "filter and bookmark fixtures should be written");
        dialog.dropFiles({fLeft, fRight}, leftEdit, QPointF(10, 10));
        failures += !require(waitCompareDone(dialog) && table->model()->rowCount() == 2,
                             "filter fixture should show 2 differences");

        auto* filterDiff = dialog.findChild<QToolButton*>(QStringLiteral("textFilterDifferences"));
        auto* filterSame = dialog.findChild<QToolButton*>(QStringLiteral("textFilterSame"));
        auto* alignAct = dialog.findChild<QAction*>(QStringLiteral("textAlignWithAction"));
        auto* bookmarkAct = dialog.findChild<QAction*>(QStringLiteral("textToggleLineBookmarkAction"));
        auto* nextBookmarkAct = dialog.findChild<QAction*>(QStringLiteral("textNextBookmarkAction"));
        auto* alignBanner = dialog.findChild<QWidget*>(QStringLiteral("textManualAlignBanner"));
        failures += !require(filterDiff && filterSame && alignAct && bookmarkAct && nextBookmarkAct && alignBanner,
                             "filter toggles, F6 align action, and bookmark actions should exist");

        // Switching filter views while editing must not corrupt unsaved buffer
        QTextCursor editCur(leftEdit->document()->findBlockByNumber(1));
        editCur.movePosition(QTextCursor::EndOfBlock);
        editCur.insertText(QStringLiteral("-live"));
        failures += !require(
            QTest::qWaitFor([&]() { return dialog.hasUnsavedChanges(); }, 1000),
            "inline edit should mark left buffer modified");
        filterDiff->click();
        app.processEvents();
        filterSame->click();
        app.processEvents();
        filterAll->click();
        app.processEvents();
        failures += !require(leftEdit->toPlainText().contains(QStringLiteral("diff-L-live"))
                                 && dialog.hasUnsavedChanges(),
                             "switching All/Diff/Same filters must preserve unsaved live edits");

        // F6 manual alignment enters pending state with banner, Esc cancels cleanly
        leftEdit->setFocus();
        leftEdit->setTextCursor(QTextCursor(leftEdit->document()->findBlockByNumber(0)));
        alignAct->trigger();
        app.processEvents();
        failures += !require(alignBanner->isVisible(),
                             "triggering F6 align should reveal manual alignment guidance banner");
        QTest::keyClick(leftEdit, Qt::Key_Escape);
        app.processEvents();
        failures += !require(!alignBanner->isVisible(),
                             "pressing Esc should cancel pending F6 manual alignment");

        // Ctrl+F2 quick bookmark toggle & F2 jump
        leftEdit->setTextCursor(QTextCursor(leftEdit->document()->findBlockByNumber(2)));
        bookmarkAct->trigger();
        app.processEvents();
        leftEdit->setTextCursor(QTextCursor(leftEdit->document()->findBlockByNumber(0)));
        nextBookmarkAct->trigger();
        app.processEvents();
        failures += !require(leftEdit->textCursor().blockNumber() == 2,
                             "Ctrl+F2 bookmark and F2 next bookmark should jump to bookmarked line");

        // Save cleanly so test exits with zero dirty buffers
        saveLeft->click();
        app.processEvents();
        failures += !require(!dialog.hasUnsavedChanges(), "final save should clear dirty state");
    }

    return failures == 0 ? 0 : 1;
}
