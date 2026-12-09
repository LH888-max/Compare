#include "texteditdialog.h"
#include "bfc_ui_test_support.h"

#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTest>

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
    const QByteArray bom("\xEF\xBB\xBF", 3);
    int failures = 0;
    failures += !require(writeFile(left, bom + QByteArray("left\r\nline\r\n"))
                         && writeFile(right, QByteArray("right\nline\n")),
                         "editor fixtures should be written");

    textcompare::TextDifference difference;
    difference.kind = textcompare::Modified;
    difference.lineA = 1;
    difference.lineB = 1;
    QVector<textcompare::TextDifference> differences;
    differences.append(difference);
    TextEditDialog dialog(left, right, differences);
    dialog.resize(1200, 720);
    dialog.show();
    app.processEvents();
    QPlainTextEdit* leftEditor = dialog.findChild<QPlainTextEdit*>(QStringLiteral("leftTextEditor"));
    QPlainTextEdit* rightEditor = dialog.findChild<QPlainTextEdit*>(QStringLiteral("rightTextEditor"));
    QPushButton* saveLeft = dialog.findChild<QPushButton*>(QStringLiteral("saveLeftTextButton"));
    QPushButton* nextDifference = dialog.findChild<QPushButton*>(
        QStringLiteral("nextTextDifferenceButton"));
    QPushButton* copyLeftToRight = dialog.findChild<QPushButton*>(
        QStringLiteral("copyTextDifferenceLeftToRightButton"));
    QComboBox* searchSide = dialog.findChild<QComboBox*>(QStringLiteral("textSearchSide"));
    QSpinBox* goToLine = dialog.findChild<QSpinBox*>(QStringLiteral("textGoToLine"));
    QPushButton* goToLineButton = dialog.findChild<QPushButton*>(
        QStringLiteral("goToTextLineButton"));
    QPushButton* undoSelected = dialog.findChild<QPushButton*>(
        QStringLiteral("undoSelectedTextButton"));
    QPushButton* redoSelected = dialog.findChild<QPushButton*>(
        QStringLiteral("redoSelectedTextButton"));
    QLabel* cursorPosition = dialog.findChild<QLabel*>(QStringLiteral("textCursorPosition"));
    QLineEdit* searchInput = dialog.findChild<QLineEdit*>(QStringLiteral("textSearchInput"));
    QLineEdit* replaceInput = dialog.findChild<QLineEdit*>(QStringLiteral("textReplaceInput"));
    QPushButton* findNext = dialog.findChild<QPushButton*>(QStringLiteral("nextTextMatchButton"));
    QPushButton* replaceAll = dialog.findChild<QPushButton*>(QStringLiteral("replaceAllTextButton"));
    QLabel* searchStatus = dialog.findChild<QLabel*>(QStringLiteral("textSearchStatus"));
    QLabel* differenceStatus = dialog.findChild<QLabel*>(QStringLiteral("textDifferenceStatus"));
    QLabel* editStatus = dialog.findChild<QLabel*>(QStringLiteral("textEditStatus"));
    QWidget* commandRow = dialog.findChild<QWidget*>(QStringLiteral("textEditCommandRow"));
    QWidget* searchRow = dialog.findChild<QWidget*>(QStringLiteral("textEditSearchRow"));
    QSplitter* contentSplitter = dialog.findChild<QSplitter*>(
        QStringLiteral("textEditContentSplitter"));
    QLabel* leftFileInfo = dialog.findChild<QLabel*>(QStringLiteral("leftTextFileInfo"));
    QLabel* rightFileInfo = dialog.findChild<QLabel*>(QStringLiteral("rightTextFileInfo"));
    failures += !require(leftEditor && rightEditor && saveLeft && nextDifference && copyLeftToRight
                         && leftEditor->toPlainText().contains(QStringLiteral("left"))
                         && rightEditor->toPlainText().contains(QStringLiteral("right")),
                         "two editable panes should load both documents");
    failures += !require(nextDifference && nextDifference->isEnabled(),
                         "retained differences should enable editor navigation");
    if (nextDifference) nextDifference->click();
    failures += !require(leftEditor && leftEditor->textCursor().blockNumber() == 0
                         && rightEditor && rightEditor->textCursor().blockNumber() == 0,
                         "next difference should align both editor cursors");
    failures += !require(copyLeftToRight && copyLeftToRight->isEnabled(),
                         "a selected modified difference should enable line copying");
    if (copyLeftToRight && rightEditor) {
        copyLeftToRight->click();
        failures += !require(rightEditor->document()->firstBlock().text() == QStringLiteral("left")
                             && !nextDifference->isEnabled()
                             && !copyLeftToRight->isEnabled(),
                             "copying the selected modified line should update the target and invalidate stale differences");
    }
    failures += !require(searchSide && goToLine && goToLineButton && undoSelected && redoSelected
                         && cursorPosition
                         && searchInput && replaceInput && findNext && replaceAll && searchStatus
                         && differenceStatus && editStatus
                         && commandRow && searchRow && contentSplitter
                         && leftFileInfo && rightFileInfo,
                         "bounded editor search and replace controls should exist");
    failures += !require(commandRow->y() < searchRow->y()
                         && searchRow->y() < contentSplitter->y()
                         && contentSplitter->height() * 100 >= dialog.contentsRect().height() * 65
                         && leftFileInfo->y() < leftEditor->y()
                         && rightFileInfo->y() < rightEditor->y(),
                         "editor should present commands and search above a dominant two-pane content area with file information");
    const QString captureDir = qEnvironmentVariable("TEXT_EDIT_LAYOUT_CAPTURE_DIR");
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(
                                 captureDir + QStringLiteral("/text_edit_default.png")),
                             "default text edit layout capture should be saved");
    }
    if (searchSide && goToLine && goToLineButton && rightEditor) {
        searchSide->setCurrentIndex(1);
        goToLine->setValue(2);
        goToLineButton->click();
        failures += !require(rightEditor->textCursor().blockNumber() == 1
                             && cursorPosition->text().contains(QStringLiteral("2:1")),
                             "go to line should position the chosen pane and update line-column status");
    }
    if (searchSide && searchInput && findNext && rightEditor) {
        searchSide->setCurrentIndex(1);
        searchInput->setText(QStringLiteral("line"));
        rightEditor->moveCursor(QTextCursor::Start);
        findNext->click();
        failures += !require(rightEditor->textCursor().selectedText() == QStringLiteral("line")
                             && rightEditor->textCursor().blockNumber() == 1,
                             "find next should select the requested text in the chosen pane");
    }
    if (replaceInput && replaceAll && rightEditor) {
        searchInput->setText(QStringLiteral("i"));
        replaceInput->setText(QStringLiteral("I"));
        replaceAll->click();
        failures += !require(rightEditor->toPlainText() == QStringLiteral("left\nlIne\n")
                             && searchStatus->text().contains(QStringLiteral("1")),
                             "replace all should update every match in the chosen pane");
        failures += !require(undoSelected->isEnabled(),
                             "the chosen modified pane should enable undo");
        undoSelected->click();
        failures += !require(rightEditor->toPlainText() == QStringLiteral("left\nline\n")
                             && redoSelected->isEnabled(),
                             "undo should act on the explicitly chosen pane and enable redo");
        redoSelected->click();
        failures += !require(rightEditor->toPlainText() == QStringLiteral("left\nlIne\n"),
                             "redo should restore the chosen pane edit");
    }
    if (leftEditor && saveLeft) {
        leftEditor->setPlainText(QStringLiteral("changed\nline\n"));
        leftEditor->document()->setModified(true);
        app.processEvents();
        failures += !require(!nextDifference->isEnabled(),
                             "editing should invalidate stale difference navigation");
        QTest::qWait(450);
        failures += !require(nextDifference->isEnabled()
                             && differenceStatus->text().contains(QString::fromUtf8("已高亮"))
                             && editStatus->text().contains(QString::fromUtf8("动态重比较完成")),
                             "bounded arbitrary edits should automatically restore current difference navigation");
        saveLeft->click();
    }
    const QByteArray savedLeft = readFile(left);
    if (savedLeft != bom + QByteArray("changed\r\nline\r\n")) {
        std::cerr << "Saved left hex: " << savedLeft.toHex().constData() << std::endl;
    }
    failures += !require(savedLeft == bom + QByteArray("changed\r\nline\r\n"),
                         "left save should preserve BOM and CRLF through the GUI");
    failures += !require(rightEditor && rightEditor->isEnabled(),
                         "right editor should remain independently editable");

    const QString oneLeft = directory.filePath(QStringLiteral("one-left.txt"));
    const QString oneRight = directory.filePath(QStringLiteral("one-right.txt"));
    failures += !require(writeFile(oneLeft, QByteArray("alpha\ninserted\nbeta\n"))
                         && writeFile(oneRight, QByteArray("alpha\nbeta\n")),
                         "one-sided merge fixtures should be written");
    textcompare::TextDifference leftOnly;
    leftOnly.kind = textcompare::LeftOnly;
    leftOnly.lineA = 2;
    leftOnly.insertionLineB = 2;
    QVector<textcompare::TextDifference> oneSidedDifferences;
    oneSidedDifferences.append(leftOnly);
    TextEditDialog oneSidedDialog(oneLeft, oneRight, oneSidedDifferences);
    QPlainTextEdit* oneRightEditor = oneSidedDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("rightTextEditor"));
    QPushButton* oneNext = oneSidedDialog.findChild<QPushButton*>(
        QStringLiteral("nextTextDifferenceButton"));
    QPushButton* adoptLeft = oneSidedDialog.findChild<QPushButton*>(
        QStringLiteral("copyTextDifferenceLeftToRightButton"));
    if (oneNext) oneNext->click();
    if (adoptLeft) adoptLeft->click();
    failures += !require(oneRightEditor
                         && oneRightEditor->toPlainText()
                             == QStringLiteral("alpha\ninserted\nbeta\n")
                         && oneNext && !oneNext->isEnabled(),
                         "adopting a left-only line should insert it at the recorded right anchor");
    TextEditDialog deletionDialog(oneLeft, oneRight, oneSidedDifferences);
    QPlainTextEdit* deletionLeftEditor = deletionDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("leftTextEditor"));
    QPushButton* deletionNext = deletionDialog.findChild<QPushButton*>(
        QStringLiteral("nextTextDifferenceButton"));
    QPushButton* adoptRight = deletionDialog.findChild<QPushButton*>(
        QStringLiteral("copyTextDifferenceRightToLeftButton"));
    if (deletionNext) deletionNext->click();
    if (adoptRight) adoptRight->click();
    failures += !require(deletionLeftEditor
                         && deletionLeftEditor->toPlainText() == QStringLiteral("alpha\nbeta\n")
                         && deletionNext && !deletionNext->isEnabled(),
                         "adopting the absent right side should delete the left-only line");

    const QString multiLeft = directory.filePath(QStringLiteral("multi-left.txt"));
    const QString multiRight = directory.filePath(QStringLiteral("multi-right.txt"));
    failures += !require(writeFile(multiLeft, QByteArray("left-one\nleft-two\n"))
                         && writeFile(multiRight, QByteArray("right-one\nright-two\n")),
                         "multi-merge fixtures should be written");
    textcompare::TextDifference secondDifference = difference;
    secondDifference.lineA = 2;
    secondDifference.lineB = 2;
    QVector<textcompare::TextDifference> multipleDifferences;
    multipleDifferences.append(difference);
    multipleDifferences.append(secondDifference);
    TextEditDialog multipleDialog(multiLeft, multiRight, multipleDifferences);
    QPlainTextEdit* multipleRightEditor = multipleDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("rightTextEditor"));
    QPushButton* multipleNext = multipleDialog.findChild<QPushButton*>(
        QStringLiteral("nextTextDifferenceButton"));
    QPushButton* multipleAdoptLeft = multipleDialog.findChild<QPushButton*>(
        QStringLiteral("copyTextDifferenceLeftToRightButton"));
    if (multipleNext) multipleNext->click();
    if (multipleAdoptLeft) multipleAdoptLeft->click();
    failures += !require(multipleNext && multipleNext->isEnabled(),
                         "a controlled merge should preserve remaining difference navigation");
    if (multipleNext) multipleNext->click();
    failures += !require(multipleRightEditor
                         && multipleRightEditor->textCursor().blockNumber() == 1,
                         "remaining difference navigation should keep its corrected line");
    if (multipleAdoptLeft) multipleAdoptLeft->click();
    failures += !require(multipleRightEditor
                         && multipleRightEditor->toPlainText()
                             == QStringLiteral("left-one\nleft-two\n")
                         && multipleNext && !multipleNext->isEnabled(),
                         "multiple controlled merges should resolve retained differences in sequence");
    TextEditDialog sectionDialog(multiLeft, multiRight, multipleDifferences);
    QPlainTextEdit* sectionRightEditor = sectionDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("rightTextEditor"));
    failures += !require(sectionDialog.copyDifferenceSection(0, 2, true)
                         && sectionRightEditor
                         && sectionRightEditor->toPlainText()
                             == QStringLiteral("left-one\nleft-two\n"),
                         "copying a difference section should adopt every retained line in one action");
    failures += !require(!sectionDialog.copyDifferenceSection(0, 1, true),
                         "a resolved section should not allow a stale range to be copied again");
    TextEditDialog manualDialog(multiLeft, multiRight, multipleDifferences);
    QPlainTextEdit* manualRightEditor = manualDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("rightTextEditor"));
    QPushButton* manualNext = manualDialog.findChild<QPushButton*>(
        QStringLiteral("nextTextDifferenceButton"));
    QPushButton* manualAdoptLeft = manualDialog.findChild<QPushButton*>(
        QStringLiteral("copyTextDifferenceLeftToRightButton"));
    if (manualNext) manualNext->click();
    if (manualAdoptLeft) manualAdoptLeft->click();
    if (manualRightEditor) manualRightEditor->insertPlainText(QStringLiteral("manual"));
    app.processEvents();
    failures += !require(manualNext && !manualNext->isEnabled(),
                         "arbitrary editing after a controlled merge should invalidate remaining differences");
    QTest::qWait(450);
    QLabel* manualStatus = manualDialog.findChild<QLabel*>(QStringLiteral("textEditStatus"));
    failures += !require(manualNext && manualNext->isEnabled()
                         && manualStatus
                         && manualStatus->text().contains(QString::fromUtf8("动态重比较完成")),
                         "dynamic recomparison should rebuild navigation after mixed controlled and manual edits");

    if (failures == 0) std::cout << "All text edit dialog tests passed" << std::endl;
    return failures == 0 ? 0 : 1;
}
