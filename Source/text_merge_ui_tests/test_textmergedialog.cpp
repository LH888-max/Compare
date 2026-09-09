#include "textmergedialog.h"

#include <QAbstractButton>
#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QWidget>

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

bool isInside(const QWidget& container, const QWidget* child)
{
    if (!child || !child->isVisibleTo(&container)) return false;
    const QRect childRect(child->mapTo(&container, QPoint(0, 0)), child->size());
    return container.rect().contains(childRect);
}

bool contentHasAtLeast75Percent(const QWidget& window, const QWidget* content)
{
    const bool enough = content
        && content->height() * 100 >= window.contentsRect().height() * 75;
    if (!enough && content) {
        std::cerr << "MERGE_GEOMETRY window=" << window.width() << 'x' << window.height()
                  << " content=" << content->width() << 'x' << content->height()
                  << " contentY=" << content->mapTo(&window, QPoint(0, 0)).y()
                  << std::endl;
    }
    return enough;
}

} // namespace

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) return 1;
    const QString base = directory.filePath(QStringLiteral("base.txt"));
    const QString left = directory.filePath(QStringLiteral("left.txt"));
    const QString right = directory.filePath(QStringLiteral("right.txt"));
    int failures = 0;
    failures += !require(writeFile(base, "alpha\nbase\nomega\n")
                         && writeFile(left, "alpha\nleft\nomega\n")
                         && writeFile(right, "alpha\nright\nomega\n"),
                         "dialog fixtures should be written");

    TextMergeDialog dialog(base, left, right);
    dialog.resize(760, 520);
    dialog.show();
    app.processEvents();
    QPushButton* mergeButton = dialog.findChild<QPushButton*>(QStringLiteral("mergeButton"));
    QPlainTextEdit* output = dialog.findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit"));
    QPlainTextEdit* basePreview = dialog.findChild<QPlainTextEdit*>(
        QStringLiteral("mergeBasePreview"));
    QPlainTextEdit* leftPreview = dialog.findChild<QPlainTextEdit*>(
        QStringLiteral("mergeLeftPreview"));
    QPlainTextEdit* rightPreview = dialog.findChild<QPlainTextEdit*>(
        QStringLiteral("mergeRightPreview"));
    QTableWidget* conflicts = dialog.findChild<QTableWidget*>(QStringLiteral("conflictTable"));
    QPushButton* saveButton = dialog.findChild<QPushButton*>(QStringLiteral("mergeSaveButton"));
    QPushButton* previousConflict = dialog.findChild<QPushButton*>(
        QStringLiteral("previousConflictButton"));
    QPushButton* nextConflict = dialog.findChild<QPushButton*>(
        QStringLiteral("nextConflictButton"));
    QPushButton* useBase = dialog.findChild<QPushButton*>(
        QStringLiteral("useBaseConflictButton"));
    QPushButton* useLeft = dialog.findChild<QPushButton*>(
        QStringLiteral("useLeftConflictButton"));
    QPushButton* useRight = dialog.findChild<QPushButton*>(
        QStringLiteral("useRightConflictButton"));
    QPushButton* useBoth = dialog.findChild<QPushButton*>(
        QStringLiteral("useBothConflictButton"));
    QLabel* conflictPosition = dialog.findChild<QLabel*>(
        QStringLiteral("conflictPositionLabel"));
    QSplitter* contentSplitter = dialog.findChild<QSplitter*>(
        QStringLiteral("mergeContentSplitter"));
    QSplitter* sourceSplitter = dialog.findChild<QSplitter*>(
        QStringLiteral("mergeSourceSplitter"));
    QWidget* outputPane = dialog.findChild<QWidget*>(QStringLiteral("mergeOutputPane"));
    QWidget* basePathField = dialog.findChild<QWidget*>(
        QStringLiteral("mergeBasePathField"));
    QWidget* leftPathField = dialog.findChild<QWidget*>(
        QStringLiteral("mergeLeftPathField"));
    QWidget* rightPathField = dialog.findChild<QWidget*>(
        QStringLiteral("mergeRightPathField"));
    QToolButton* rulesButton = dialog.findChild<QToolButton*>(
        QStringLiteral("mergeRulesToggle"));
    QWidget* rulesWidget = dialog.findChild<QWidget*>(
        QStringLiteral("mergeRulesWidget"));
    failures += !require(mergeButton && output && conflicts && saveButton
                         && previousConflict && nextConflict && conflictPosition
                         && useBase && useLeft && useRight && useBoth
                         && basePreview && leftPreview && rightPreview && contentSplitter
                         && sourceSplitter && outputPane
                         && basePathField && leftPathField && rightPathField
                         && rulesButton && rulesWidget,
                         "merge controls should be discoverable");
    failures += !require(sourceSplitter->widget(0)->isAncestorOf(leftPreview)
                         && sourceSplitter->widget(1)->isAncestorOf(basePreview)
                         && sourceSplitter->widget(2)->isAncestorOf(rightPreview)
                         && outputPane->isAncestorOf(output),
                         "merge content should follow official left-center-right inputs over an explicit editable output");
    failures += !require(dialog.width() == 760 && dialog.height() == 520
                         && isInside(dialog, mergeButton)
                         && isInside(dialog, basePathField)
                         && isInside(dialog, leftPathField)
                         && isInside(dialog, rightPathField)
                         && basePathField->y() == leftPathField->y()
                         && leftPathField->y() == rightPathField->y(),
                         "compact merge paths should keep the official left-center-right row complete");
    failures += !require(!conflicts->isVisible() && !rulesWidget->isVisible()
                         && contentHasAtLeast75Percent(dialog, contentSplitter),
                         "default merge layout should hide auxiliary panels and reserve 75 percent for content");
    for (const QSize& size : {QSize(960, 640), QSize(1200, 760)}) {
        dialog.resize(size);
        app.processEvents();
        failures += !require(contentHasAtLeast75Percent(dialog, contentSplitter)
                             && basePathField->y() == leftPathField->y()
                             && leftPathField->y() == rightPathField->y()
                             && isInside(dialog, basePathField)
                             && isInside(dialog, leftPathField)
                             && isInside(dialog, rightPathField),
                             "wide merge paths should share one row while preserving the content ratio");
    }
    failures += !require(rulesButton->isVisible() && !rulesWidget->isVisible(),
                         "low-frequency merge rules should start collapsed");
    rulesButton->click();
    app.processEvents();
    failures += !require(rulesWidget->isVisible(),
                         "merge rules should remain available on demand");
    rulesButton->click();
    dialog.resize(760, 520);
    app.processEvents();
    const QList<int> contentSizes = contentSplitter->sizes();
    failures += !require(contentSizes.size() == 2
                         && contentSizes.at(0) * 100 >= 35 * (contentSizes.at(0) + contentSizes.at(1))
                         && contentSizes.at(1) * 100 >= 35 * (contentSizes.at(0) + contentSizes.at(1)),
                         "source and result panes should both receive a useful default share");
    const QString captureDir = qEnvironmentVariable("MERGE_LAYOUT_CAPTURE_DIR");
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(
                                 captureDir + QStringLiteral("/merge_default.png")),
                             "default merge layout capture should be saved");
    }
    failures += !require(basePreview && basePreview->isReadOnly()
                         && basePreview->toPlainText().contains(QStringLiteral("base"))
                         && leftPreview->toPlainText().contains(QStringLiteral("left"))
                         && rightPreview->toPlainText().contains(QStringLiteral("right")),
                         "three bounded source previews should be visible before merging");
    if (mergeButton) mergeButton->click();

    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 5000
           && (!output || !output->toPlainText().contains(QStringLiteral("<<<<<<< LEFT")))) {
        app.processEvents();
        QThread::msleep(5);
    }
    failures += !require(output && output->toPlainText().contains(QStringLiteral("<<<<<<< LEFT"))
                         && output->toPlainText().contains(QStringLiteral(">>>>>>> RIGHT")),
                         "background merge should populate editable conflict markers");
    failures += !require(conflicts && conflicts->rowCount() == 1,
                         "conflict table should contain one navigable row");
    failures += !require(conflicts->isVisible(),
                         "conflict table should appear only when conflicts exist");
    failures += !require(conflictPosition->text() == QStringLiteral("冲突 1 / 1")
                         && !previousConflict->isEnabled() && !nextConflict->isEnabled()
                         && useBase->isEnabled() && useLeft->isEnabled()
                         && useRight->isEnabled() && useBoth->isEnabled()
                         && isInside(dialog, previousConflict)
                         && isInside(dialog, nextConflict)
                         && isInside(dialog, useBase) && isInside(dialog, useLeft)
                         && isInside(dialog, useRight) && isInside(dialog, useBoth)
                         && !output->extraSelections().isEmpty(),
                         "current conflict should be highlighted with complete actions inside the compact window");
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(
                                 captureDir + QStringLiteral("/merge_conflict_active.png")),
                             "active conflict layout capture should be saved");
    }
    bool residualWarningSeen = false;
    QTimer::singleShot(0, [&residualWarningSeen]() {
        QMessageBox* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        residualWarningSeen = box && box->windowTitle() == QStringLiteral("仍有冲突标记")
            && box->defaultButton()
            && box->standardButton(box->defaultButton()) == QMessageBox::Cancel;
        if (box && box->button(QMessageBox::Cancel)) {
            box->button(QMessageBox::Cancel)->click();
        }
    });
    saveButton->click();
    failures += !require(residualWarningSeen,
                         "saving unresolved markers should require confirmation and default to cancel");

    output->moveCursor(QTextCursor::End);
    output->insertPlainText(QStringLiteral("manual edit"));
    app.processEvents();
    const int editedCursorPosition = output->textCursor().position();
    QMetaObject::invokeMethod(&dialog, "jumpToConflict", Qt::DirectConnection,
                              Q_ARG(int, 0), Q_ARG(int, 0));
    failures += !require(!useBase->isEnabled() && !useLeft->isEnabled()
                         && !useRight->isEnabled() && !useBoth->isEnabled()
                         && !previousConflict->isEnabled() && !nextConflict->isEnabled()
                         && conflictPosition->text().contains(QStringLiteral("内容已编辑"))
                         && output->extraSelections().isEmpty()
                         && output->textCursor().position() == editedCursorPosition,
                         "manual edits should immediately invalidate all old-offset conflict actions");
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(
                                 captureDir + QStringLiteral("/merge_conflict_invalidated.png")),
                             "invalidated conflict layout capture should be saved");
    }
    failures += !require(mergeButton && mergeButton->isEnabled(),
                         "controls should be restored after background merge");

    const auto resolveSingleConflict = [&](const QString& buttonName,
                                           const QString& expected,
                                           const char* message) {
        TextMergeDialog choiceDialog(base, left, right);
        choiceDialog.resize(760, 520);
        choiceDialog.show();
        app.processEvents();
        QPushButton* choiceMerge = choiceDialog.findChild<QPushButton*>(
            QStringLiteral("mergeButton"));
        QPlainTextEdit* choiceOutput = choiceDialog.findChild<QPlainTextEdit*>(
            QStringLiteral("mergeOutputEdit"));
        QPushButton* choiceButton = choiceDialog.findChild<QPushButton*>(buttonName);
        QTableWidget* choiceTable = choiceDialog.findChild<QTableWidget*>(
            QStringLiteral("conflictTable"));
        if (choiceMerge) choiceMerge->click();
        QElapsedTimer choiceTimer;
        choiceTimer.start();
        while (choiceTimer.elapsed() < 5000
               && (!choiceButton || !choiceButton->isEnabled())) {
            app.processEvents();
            QThread::msleep(5);
        }
        if (choiceButton) choiceButton->click();
        app.processEvents();
        failures += !require(choiceOutput && choiceOutput->toPlainText() == expected
                             && choiceTable && choiceTable->rowCount() == 0
                             && !choiceOutput->toPlainText().contains(QStringLiteral("<<<<<<<")),
                             message);
    };
    resolveSingleConflict(QStringLiteral("useBaseConflictButton"),
                          QStringLiteral("alpha\nbase\nomega\n"),
                          "adopting base should replace the complete marker block");
    resolveSingleConflict(QStringLiteral("useLeftConflictButton"),
                          QStringLiteral("alpha\nleft\nomega\n"),
                          "adopting left should replace the complete marker block");
    resolveSingleConflict(QStringLiteral("useRightConflictButton"),
                          QStringLiteral("alpha\nright\nomega\n"),
                          "adopting right should replace the complete marker block");
    resolveSingleConflict(QStringLiteral("useBothConflictButton"),
                          QStringLiteral("alpha\nleft\nright\nomega\n"),
                          "adopting both should append right content after left content");

    const QString multiBase = directory.filePath(QStringLiteral("multi-base.txt"));
    const QString multiLeft = directory.filePath(QStringLiteral("multi-left.txt"));
    const QString multiRight = directory.filePath(QStringLiteral("multi-right.txt"));
    failures += !require(writeFile(multiBase, "one\ntwo\nmiddle\nfour\nfive\n")
                         && writeFile(multiLeft, "one\nLEFT-TWO\nmiddle\nLEFT-FOUR\nfive\n")
                         && writeFile(multiRight, "one\nRIGHT-TWO\nmiddle\nRIGHT-FOUR\nfive\n"),
                         "two-conflict fixtures should be written");
    TextMergeDialog multiDialog(multiBase, multiLeft, multiRight);
    multiDialog.resize(760, 520);
    multiDialog.show();
    app.processEvents();
    QPushButton* multiMerge = multiDialog.findChild<QPushButton*>(QStringLiteral("mergeButton"));
    QPushButton* multiPrevious = multiDialog.findChild<QPushButton*>(
        QStringLiteral("previousConflictButton"));
    QPushButton* multiNext = multiDialog.findChild<QPushButton*>(
        QStringLiteral("nextConflictButton"));
    QPushButton* multiUseLeft = multiDialog.findChild<QPushButton*>(
        QStringLiteral("useLeftConflictButton"));
    QPushButton* multiUseRight = multiDialog.findChild<QPushButton*>(
        QStringLiteral("useRightConflictButton"));
    QLabel* multiPosition = multiDialog.findChild<QLabel*>(
        QStringLiteral("conflictPositionLabel"));
    QPlainTextEdit* multiOutput = multiDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("mergeOutputEdit"));
    if (multiMerge) multiMerge->click();
    timer.restart();
    while (timer.elapsed() < 5000
           && (!multiNext || !multiNext->isEnabled())) {
        app.processEvents();
        QThread::msleep(5);
    }
    failures += !require(multiPosition && multiPosition->text() == QStringLiteral("冲突 1 / 2")
                         && multiPrevious && multiPrevious->isEnabled()
                         && multiNext && multiNext->isEnabled()
                         && multiNext->mapTo(&multiDialog, QPoint(0, 0)).x()
                                < multiPrevious->mapTo(&multiDialog, QPoint(0, 0)).x(),
                         "two conflicts should expose next then previous navigation");
    if (multiNext) multiNext->click();
    failures += !require(multiPosition->text() == QStringLiteral("冲突 2 / 2"),
                         "next conflict should advance the current position");
    if (multiPrevious) multiPrevious->click();
    failures += !require(multiPosition->text() == QStringLiteral("冲突 1 / 2"),
                         "previous conflict should return to the prior position");
    if (multiUseLeft) multiUseLeft->click();
    failures += !require(multiPosition->text() == QStringLiteral("冲突 1 / 1")
                         && multiOutput->toPlainText().contains(QStringLiteral("LEFT-TWO")),
                         "resolving the first conflict should retain navigation to the shifted second conflict");
    if (multiUseRight) multiUseRight->click();
    failures += !require(multiOutput->toPlainText()
                             == QStringLiteral("one\nLEFT-TWO\nmiddle\nRIGHT-FOUR\nfive\n"),
                         "shifted conflict offsets should remain exact after a prior replacement");

    const QString cleanRight = directory.filePath(QStringLiteral("clean-right.txt"));
    failures += !require(writeFile(cleanRight, "alpha\nbase\nomega\n"),
                         "clean merge fixture should be written");
    TextMergeDialog cleanDialog(base, left, cleanRight);
    cleanDialog.resize(760, 520);
    cleanDialog.show();
    app.processEvents();
    QPushButton* cleanMerge = cleanDialog.findChild<QPushButton*>(QStringLiteral("mergeButton"));
    QPlainTextEdit* cleanOutput = cleanDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("mergeOutputEdit"));
    QTableWidget* cleanConflicts = cleanDialog.findChild<QTableWidget*>(
        QStringLiteral("conflictTable"));
    QSplitter* cleanContent = cleanDialog.findChild<QSplitter*>(
        QStringLiteral("mergeContentSplitter"));
    if (cleanMerge) cleanMerge->click();
    timer.restart();
    while (timer.elapsed() < 5000
           && (!cleanMerge || !cleanMerge->isEnabled())) {
        app.processEvents();
        QThread::msleep(5);
    }
    failures += !require(cleanOutput
                         && cleanOutput->toPlainText() == QStringLiteral("alpha\nleft\nomega\n")
                         && cleanConflicts && cleanConflicts->rowCount() == 0
                         && !cleanConflicts->isVisible()
                         && contentHasAtLeast75Percent(cleanDialog, cleanContent),
                         "clean merge should keep the empty conflict table collapsed and content dominant");
    if (!captureDir.isEmpty()) {
        failures += !require(cleanDialog.grab().save(
                                 captureDir + QStringLiteral("/merge_clean.png")),
                             "clean merge layout capture should be saved");
    }

    if (failures == 0) std::cout << "All text merge dialog tests passed" << std::endl;
    return failures == 0 ? 0 : 1;
}
