#include "textmergedialog.h"
#include "bfc_ui_test_support.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSpinBox>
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

bool contentRatio(const QWidget& window, const QWidget* content)
{
    const bool enough = content
        && content->height() * 100 >= window.contentsRect().height() * 75;
    if (!enough && content) {
        std::cerr << "MERGE_GEOMETRY window=" << window.width() << 'x' << window.height()
                  << " content=" << content->width() << 'x' << content->height()
                  << " contentY=" << content->mapTo(&window, QPoint(0, 0)).y()
                  << std::endl;
        const QWidget* host = window.findChild<QWidget*>(QStringLiteral("compareSessionShell"));
        if (!host) host = &window;
        for (QWidget* child : host->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
            if (child->isVisible())
                std::cerr << qPrintable(child->objectName()) << " y=" << child->y()
                          << " height=" << child->height() << " hint=" << child->sizeHint().height() << '\n';
        }
        if (const QWidget* header = host->findChild<QWidget*>(QStringLiteral("sessionHeader"))) {
            for (QWidget* child : header->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
                if (child->isVisible())
                    std::cerr << "  header/" << qPrintable(child->objectName()) << " y=" << child->y()
                              << " height=" << child->height() << " hint=" << child->sizeHint().height() << '\n';
            }
        }
    }
    return enough;
}

} // namespace

int main(int argc, char* argv[])
{
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!require(testApp.isValid(), "UI test sandbox should initialize")) return 1;
    QApplication& app = testApp.app();
    {
        TextMergeDialog contractPage{QString{}, QString{}, QString{}};
        QString contractError;
        if (!require(bfctest::verifyWorkflowPageContract(&contractPage, &contractPage, &contractError),
                     contractError.toUtf8().constData())) {
            return 1;
        }
    }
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
                         && contentRatio(dialog, contentSplitter),
                         "default merge layout should hide auxiliary panels and reserve 75 percent for content");
    for (const QSize& size : {QSize(960, 640), QSize(1200, 760)}) {
        dialog.resize(size);
        app.processEvents();
        failures += !require(contentRatio(dialog, contentSplitter)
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

    // v6.1.0-4: Manual edit OUTSIDE conflict must keep dynamic conflict tracking alive!
    output->moveCursor(QTextCursor::End);
    output->insertPlainText(QStringLiteral("manual edit"));
    app.processEvents();
    QMetaObject::invokeMethod(&dialog, "jumpToConflict", Qt::DirectConnection,
                              Q_ARG(int, 0), Q_ARG(int, 0));
    failures += !require(useBase->isEnabled() && useLeft->isEnabled()
                         && useRight->isEnabled() && useBoth->isEnabled()
                         && conflictPosition->text() == QStringLiteral("冲突 1 / 1")
                         && !output->extraSelections().isEmpty(),
                         "manual edits outside conflicts must preserve dynamic conflict navigation");
    // Verify resolving via UseLeft preserves Ctrl+Z undo stack and undo restores the conflict!
    useLeft->click();
    app.processEvents();
    const bool resolvedClean = !output->toPlainText().contains(QStringLiteral("<<<<<<<"))
        && output->toPlainText().contains(QStringLiteral("manual edit"))
        && output->document()->isUndoAvailable();
    output->undo();
    app.processEvents();
    const bool undoneRestored = output->toPlainText().contains(QStringLiteral("<<<<<<<"))
        && conflictPosition->text() == QStringLiteral("冲突 1 / 1")
        && useLeft->isEnabled();
    failures += !require(resolvedClean && undoneRestored,
                         "applyConflictChoice must preserve Ctrl+Z undo and re-attach conflict markers on undo");
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(
                                 captureDir + QStringLiteral("/merge_conflict_invalidated.png")),
                             "conflict layout capture after manual edit should be saved");
    }
    failures += !require(mergeButton && mergeButton->isEnabled(),
                         "controls should be restored after background merge");

    const auto restart = [&](QMessageBox::StandardButton choice) {
        bool seen = false;
        QTimer answer;
        answer.setSingleShot(true);
        QObject::connect(&answer, &QTimer::timeout, [&] {
            auto* box = qobject_cast<QMessageBox*>(app.activeModalWidget());
            seen = box && box->text().contains(QStringLiteral("替换当前编辑结果"))
                && box->defaultButton() == box->button(QMessageBox::Cancel);
            if (box && box->button(choice)) box->button(choice)->click();
        });
        answer.start(0);
        mergeButton->click();
        return seen;
    };
    const auto waitMerge = [&] {
        timer.restart();
        while (!mergeButton->isEnabled() && timer.elapsed() < 5000) {
            app.processEvents();
            QThread::msleep(2);
        }
        return mergeButton->isEnabled();
    };
    output->selectAll();
    output->insertPlainText(QStringLiteral("MANUAL REVIEW EDIT"));
    const QString edit = output->toPlainText();
    failures += !require(restart(QMessageBox::Cancel) && output->toPlainText() == edit
                         && output->document()->isModified() && mergeButton->isEnabled(),
                         "canceling a restart must preserve unsaved manual edits");

    auto* rightField = dialog.findChild<QLineEdit*>(QStringLiteral("rightPathEdit"));
    rightField->setText(directory.filePath("missing.txt"));
    bool sawFailure = false;
    QTimer dismissFailure;
    QObject::connect(&dismissFailure, &QTimer::timeout, [&] {
        auto* box = qobject_cast<QMessageBox*>(app.activeModalWidget());
        if (box && box->icon() == QMessageBox::Critical) {
            sawFailure = true;
            box->accept();
        }
    });
    dismissFailure.start(10);
    failures += !require(restart(QMessageBox::Discard) && waitMerge() && sawFailure
                         && output->toPlainText() == edit && output->document()->isModified()
                         && saveButton->isEnabled(), "failed restart must preserve the last editable result");
    dismissFailure.stop();
    const QString longPath = directory.filePath("cancel-merge.txt");
    failures += !require(writeFile(longPath, QByteArray("a line of text\n").repeated(120000)),
                         "write cancelable merge input");
    rightField->setText(longPath);
    bool prompted = restart(QMessageBox::Discard);
    auto* cancelButton = dialog.findChild<QPushButton*>(QStringLiteral("mergeCancelButton"));
    if (cancelButton) cancelButton->click();
    failures += !require(prompted && cancelButton && waitMerge() && output->toPlainText() == edit
                         && output->document()->isModified() && saveButton->isEnabled(),
                         "canceling an active restart must restore the editable previous result");
    rightField->setText(right);

    const QString savedPath = directory.filePath("saved-edit.txt");
    QTimer saveDialog;
    QObject::connect(&saveDialog, &QTimer::timeout, [&] {
        if (auto* picker = qobject_cast<QFileDialog*>(app.activeModalWidget())) {
            picker->selectFile(savedPath);
            QMetaObject::invokeMethod(picker, "accept", Qt::QueuedConnection);
            saveDialog.stop();
        }
    });
    saveDialog.start(10);
    prompted = restart(QMessageBox::Save);
    saveDialog.stop();
    QFile savedEdit(savedPath);
    failures += !require(prompted && waitMerge() && savedEdit.open(QIODevice::ReadOnly)
                         && savedEdit.readAll() == edit.toUtf8()
                         && output->toPlainText().contains(QStringLiteral("<<<<<<< LEFT"))
                         && !output->document()->isModified(),
                         "save before restart must persist the edited result before replacing it");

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
                         && contentRatio(cleanDialog, cleanContent),
                         "clean merge should keep the empty conflict table collapsed and content dominant");
    if (!captureDir.isEmpty()) {
        failures += !require(cleanDialog.grab().save(
                                 captureDir + QStringLiteral("/merge_clean.png")),
                             "clean merge layout capture should be saved");
    }

    QPointer<TextMergeDialog> closeDialog(new TextMergeDialog(base, left, right));
    closeDialog->resize(760, 520);
    closeDialog->show();
    app.processEvents();
    failures += !require(!closeDialog->hasUnsavedChanges(),
                         "fresh merge dialog should not report unsaved changes");
    QPushButton* closeMerge = closeDialog->findChild<QPushButton*>(QStringLiteral("mergeButton"));
    QPushButton* closeUseLeft = closeDialog->findChild<QPushButton*>(QStringLiteral("useLeftConflictButton"));
    if (closeMerge) closeMerge->click();
    timer.restart();
    while (timer.elapsed() < 5000 && (!closeUseLeft || !closeUseLeft->isEnabled())) {
        app.processEvents();
        QThread::msleep(5);
    }
    failures += !require(!closeDialog->hasUnsavedChanges(),
                         "unmodified merge output should remain clean before conflict choices");
    if (closeUseLeft) closeUseLeft->click();
    app.processEvents();
    failures += !require(closeDialog->hasUnsavedChanges(),
                         "resolving a conflict should mark merge output unsaved");

    const auto tryClose = [&](QMessageBox::StandardButton choice) {
        bool seen = false;
        QTimer answer;
        answer.setSingleShot(true);
        QObject::connect(&answer, &QTimer::timeout, [&] {
            auto* box = qobject_cast<QMessageBox*>(app.activeModalWidget());
            seen = box && box->windowTitle() == QStringLiteral("合并结果尚未保存")
                && box->text().contains(QStringLiteral("未保存修改"))
                && box->defaultButton() == box->button(QMessageBox::Cancel);
            if (box && box->button(choice)) box->button(choice)->click();
        });
        answer.start(0);
        const bool closed = closeDialog && closeDialog->close();
        app.processEvents();
        return seen && closed == (choice != QMessageBox::Cancel);
    };
    failures += !require(tryClose(QMessageBox::Cancel) && closeDialog && closeDialog->isVisible(),
                         "canceling close must keep unsaved merge dialog open");
    failures += !require(tryClose(QMessageBox::Discard) && closeDialog.isNull(),
                         "discarding on close must allow merge dialog to close");
    if (closeDialog) delete closeDialog;

    // F1a-4: Manual alignment UI actions, anchor highlighting, undo/clear, and ignoreComments persistence
    {
        const QString aBase = directory.filePath(QStringLiteral("anchor_base.txt"));
        const QString aLeft = directory.filePath(QStringLiteral("anchor_left.txt"));
        const QString aRight = directory.filePath(QStringLiteral("anchor_right.txt"));
        QByteArray aLeftData = "alpha\n";
        for (int i = 0; i < 10; ++i) aLeftData += "ins-" + QByteArray::number(i) + "\n";
        aLeftData += "mark\ntail\n";
        failures += !require(writeFile(aBase, "alpha\nb1\nb2\nmark\ntail\n")
                             && writeFile(aLeft, aLeftData)
                             && writeFile(aRight, "alpha\nb1\nb2\nmark\ntail-r\n"),
                             "anchor UI fixtures should be written");

        TextMergeDialog anchorDlg(aBase, aLeft, aRight);
        anchorDlg.show();
        app.processEvents();
        auto* pinLeft = anchorDlg.findChild<QAction*>(QStringLiteral("mergePinLeftAction"));
        auto* pinRight = anchorDlg.findChild<QAction*>(QStringLiteral("mergePinRightAction"));
        auto* undoAlign = anchorDlg.findChild<QAction*>(QStringLiteral("mergeUndoAlignAction"));
        auto* clearAlign = anchorDlg.findChild<QAction*>(QStringLiteral("mergeClearAlignAction"));
        auto* commentCheck = anchorDlg.findChild<QCheckBox*>(QStringLiteral("mergeIgnoreComments"));
        auto* lookahead = anchorDlg.findChild<QSpinBox*>(QStringLiteral("mergeLookahead"));
        auto* aBasePreview = anchorDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeBasePreview"));
        auto* aLeftPreview = anchorDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeLeftPreview"));
        auto* aMergeBtn = anchorDlg.findChild<QPushButton*>(QStringLiteral("mergeButton"));
        auto* aOutput = anchorDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit"));

        failures += !require(pinLeft && pinRight && undoAlign && clearAlign && commentCheck
                             && !undoAlign->isEnabled() && !clearAlign->isEnabled(),
                             "F1a-4 merge anchor actions and comment toggle should be discoverable");

        QString anchorErr;
        const bool added1 = anchorDlg.addAnchor(false, 4, 12, &anchorErr);
        const bool rejectedCross = !anchorDlg.addAnchor(false, 5, 10, &anchorErr);
        app.processEvents();
        failures += !require(added1 && rejectedCross
                             && anchorErr.contains(QString::fromUtf8("交叉"))
                             && anchorDlg.anchorCount() == 1
                             && undoAlign->isEnabled() && clearAlign->isEnabled()
                             && aBasePreview && !aBasePreview->extraSelections().isEmpty()
                             && aLeftPreview && !aLeftPreview->extraSelections().isEmpty(),
                             "addAnchor should highlight anchored lines and reject crossing anchors in Chinese");

        if (lookahead) lookahead->setValue(2);
        if (commentCheck) commentCheck->setChecked(true);
        const QJsonObject savedState = anchorDlg.sessionState();
        failures += !require(savedState.value(QStringLiteral("mergeIgnoreComments")).toBool(),
                             "merge sessionState should persist mergeIgnoreComments");

        if (aMergeBtn) aMergeBtn->click();
        timer.restart();
        while (timer.elapsed() < 5000 && (!aMergeBtn || !aMergeBtn->isEnabled()
                                          || !aOutput || aOutput->toPlainText().isEmpty())) {
            app.processEvents();
            QThread::msleep(5);
        }
        failures += !require(aOutput
                             && aOutput->toPlainText().contains(QStringLiteral("ins-9\nmark\ntail-r\n"))
                             && !aOutput->toPlainText().contains(QStringLiteral("<<<<<<<")),
                             "running merge with manual anchor should cleanly align and merge without conflict");

        anchorDlg.undoAnchor();
        failures += !require(anchorDlg.anchorCount() == 0,
                             "undoAnchor should revert the previous manual anchor");
        failures += !require(anchorDlg.findChild<QObject*>(QStringLiteral("mergeBaseSyntaxHighlighter")) != nullptr
                             && anchorDlg.findChild<QObject*>(QStringLiteral("mergeLeftSyntaxHighlighter")) != nullptr
                             && anchorDlg.findChild<QObject*>(QStringLiteral("mergeRightSyntaxHighlighter")) != nullptr
                             && anchorDlg.findChild<QObject*>(QStringLiteral("mergeOutputSyntaxHighlighter")) != nullptr,
                             "TextMergeDialog should mount syntax highlighters on all four text panes");
    }

    // v6.0.0-2: 2-way merge + granular selection adoption
    {
        const QString twoL = directory.filePath(QStringLiteral("ui-two-left.txt"));
        const QString twoR = directory.filePath(QStringLiteral("ui-two-right.txt"));
        failures += !require(writeFile(twoL, "head\nalpha-left\nbeta-left\ntail\n")
                             && writeFile(twoR, "head\nalpha-right\nbeta-right\ntail\n"),
                             "2-way UI fixtures should be written");
        TextMergeDialog twoDlg{QString(), QString(), QString()};
        twoDlg.resize(760, 520);
        twoDlg.show();
        app.processEvents();
        twoDlg.startTwoWayMerge(twoL, twoR);
        auto* twoOutput = twoDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit"));
        auto* twoLeftPreview = twoDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeLeftPreview"));
        auto* twoAdoptLeft = twoDlg.findChild<QPushButton*>(QStringLiteral("mergeAdoptLeftSelectionButton"));
        auto* twoUseBase = twoDlg.findChild<QPushButton*>(QStringLiteral("useBaseConflictButton"));
        timer.restart();
        while (timer.elapsed() < 5000 && (!twoOutput || !twoOutput->toPlainText().contains(QStringLiteral("<<<<<<<")))) {
            app.processEvents();
            QThread::msleep(5);
        }
        failures += !require(twoOutput && twoOutput->toPlainText().contains(QStringLiteral("<<<<<<<"))
                             && twoUseBase && !twoUseBase->isEnabled()
                             && twoAdoptLeft && twoAdoptLeft->isEnabled(),
                             "2-way merge UI should disable useBase and enable selection adoption");
        // Select just "alpha-left\n" in left preview and adopt it into the active conflict
        QTextCursor c = twoLeftPreview->textCursor();
        const int idx = twoLeftPreview->toPlainText().indexOf(QStringLiteral("alpha-left\n"));
        c.setPosition(idx);
        c.setPosition(idx + 11, QTextCursor::KeepAnchor);
        twoLeftPreview->setTextCursor(c);
        twoAdoptLeft->click();
        app.processEvents();
        failures += !require(twoOutput->toPlainText() == QStringLiteral("head\nalpha-left\ntail\n"),
                             "adopting left selection should replace active conflict with exact selected text");

        // v6.1.0-4: Line-number gutters on source/output panes + bound outputPath direct save + mergedFileSaved signal
        const auto gutters = twoDlg.findChildren<QWidget*>(QStringLiteral("mergeLineNumberArea"));
        const QString boundOut = directory.filePath(QStringLiteral("bound_merge_out.txt"));
        QString savedSignalPath;
        QObject::connect(&twoDlg, &TextMergeDialog::mergedFileSaved,
                         [&savedSignalPath](const QString& p) { savedSignalPath = p; });
        twoDlg.setOutputPath(boundOut);
        const bool directSaved = twoDlg.saveResult();
        QFile outFile(boundOut);
        const bool readBack = outFile.open(QIODevice::ReadOnly);
        const QString savedContent = readBack ? QString::fromUtf8(outFile.readAll()) : QString();
        failures += !require(gutters.size() == 4
                             && directSaved && savedSignalPath == boundOut
                             && savedContent == QStringLiteral("head\nalpha-left\ntail\n"),
                             "TextMergeDialog should mount line-number gutters on all 4 panes and save directly to bound outputPath");
    }

    if (failures == 0) std::cout << "All text merge dialog tests passed" << std::endl;
    return failures == 0 ? 0 : 1;
}
