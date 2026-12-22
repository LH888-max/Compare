#include "textcomparedialog.h"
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

bool waitCompareDone(TextCompareDialog& dialog, int timeoutMs = 5000)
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

    TextCompareDialog dialog(left, right);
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

    return failures == 0 ? 0 : 1;
}
