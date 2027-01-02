#include "textmergepage.h"
#include "structuredmergepanel.h"
#include "textdetailbar.h"
#include "textdiffribbon.h"
#include "textfindbar.h"
#include "textmergewidgets.h"
#include "bfc_ui_test_support.h"

#include <QAbstractButton>
#include <QtTest/QtTest>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QShortcut>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardItemModel>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextBlock>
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
        TextMergePage contractPage{QString{}, QString{}, QString{}};
        QString contractError;
        const bool contractOk = bfctest::verifyWorkflowPageContract(&contractPage, &contractPage, &contractError);
        if (!require(contractOk, contractError.toUtf8().constData())) {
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

    TextMergePage dialog(base, left, right);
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
    QTableView* conflicts = dialog.findChild<QTableView*>(QStringLiteral("conflictTable"));
    failures += !require(dialog.findChild<QTableWidget*>() == nullptr,
                         "merge conflict table should use virtualized QTableView instead of QTableWidget");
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
    QPushButton* useBothRightFirst = dialog.findChild<QPushButton*>(
        QStringLiteral("useBothRightFirstConflictButton"));
    QLabel* conflictPosition = dialog.findChild<QLabel*>(
        QStringLiteral("conflictPositionLabel"));
    QLabel* mergeSummary = dialog.findChild<QLabel*>(
        QStringLiteral("mergeSummaryLabel"));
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
    QDialog* rulesDialog = dialog.findChild<QDialog*>(
        QStringLiteral("textMergeRulesDialog"));
    failures += !require(mergeButton && output && conflicts && saveButton
                         && previousConflict && nextConflict && conflictPosition
                         && useBase && useLeft && useRight && useBoth && useBothRightFirst
                         && mergeSummary
                         && basePreview && leftPreview && rightPreview && contentSplitter
                         && sourceSplitter && outputPane
                         && basePathField && leftPathField && rightPathField
                         && rulesButton && rulesDialog,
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
                         && leftPathField->y() == rightPathField->y()
                         && leftPathField->mapTo(&dialog, QPoint(0, 0)).x()
                             < basePathField->mapTo(&dialog, QPoint(0, 0)).x()
                         && basePathField->mapTo(&dialog, QPoint(0, 0)).x()
                             < rightPathField->mapTo(&dialog, QPoint(0, 0)).x(),
                         "compact merge paths should keep Left|Base|Right aligned directly above the three source panes");
    {
        TextMergePage emptyDlg{QString(), QString(), QString()};
        emptyDlg.resize(760, 520);
        emptyDlg.show();
        app.processEvents();
        auto* emptyConflicts = emptyDlg.findChild<QTableView*>(QStringLiteral("conflictTable"));
        auto* emptyRules = emptyDlg.findChild<QDialog*>(QStringLiteral("textMergeRulesDialog"));
        auto* emptySplitter = emptyDlg.findChild<QSplitter*>(QStringLiteral("mergeContentSplitter"));
        failures += !require(emptyConflicts && !emptyConflicts->isVisible()
                             && emptyRules && !emptyRules->isVisible()
                             && emptySplitter && contentRatio(emptyDlg, emptySplitter),
                             "empty merge dialog should hide auxiliary panels and reserve >=75% for content");
    }
    for (const QSize& size : {QSize(960, 640), QSize(1200, 760)}) {
        dialog.resize(size);
        app.processEvents();
        failures += !require(basePathField->y() == leftPathField->y()
                             && leftPathField->y() == rightPathField->y()
                             && leftPathField->mapTo(&dialog, QPoint(0, 0)).x()
                                 < basePathField->mapTo(&dialog, QPoint(0, 0)).x()
                             && basePathField->mapTo(&dialog, QPoint(0, 0)).x()
                                 < rightPathField->mapTo(&dialog, QPoint(0, 0)).x()
                             && isInside(dialog, basePathField)
                             && isInside(dialog, leftPathField)
                             && isInside(dialog, rightPathField),
                             "wide merge paths should stay aligned Left|Base|Right in one row");
    }
    failures += !require(rulesButton->isVisible() && !rulesDialog->isVisible(),
                         "low-frequency merge rules should start collapsed");
    rulesButton->click();
    app.processEvents();
    failures += !require(rulesDialog->isVisible(),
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
                         "three bounded source previews should be visible");

    // v6.6.0-1 Track 4: pre-filled paths must auto-run 3-way merge WITHOUT clicking mergeButton
    failures += !require(
        QTest::qWaitFor([&]() {
            return !dialog.busy() && output
                && output->toPlainText().contains(QStringLiteral("<<<<<<< LEFT"));
        }, 5000),
        "pre-filled 3-way merge paths should auto-run merge and populate editable conflict markers");
    failures += !require(output && output->toPlainText().contains(QStringLiteral("<<<<<<< LEFT"))
                         && output->toPlainText().contains(QStringLiteral(">>>>>>> RIGHT")),
                         "pre-filled 3-way merge paths should auto-run merge and populate editable conflict markers");
    failures += !require(conflicts && conflicts->model() && conflicts->model()->rowCount() == 1,
                         "conflict table should contain one navigable row");
    // v9.4.0 BC5 restraint: conflict table panel starts hidden by default and opens via View menu toggle
    auto* conflictPanelToggle = dialog.findChild<QAction*>(QStringLiteral("mergeConflictTablePanelToggleAction"));
    failures += !require(!conflicts->isVisible() && conflictPanelToggle && conflictPanelToggle->isCheckable() && !conflictPanelToggle->isChecked(),
                         "conflict table panel should start hidden by default with View menu toggle");
    if (conflictPanelToggle) {
        conflictPanelToggle->setChecked(true);
        app.processEvents();
        failures += !require(conflicts->isVisible(),
                             "toggling conflict list action should reveal conflict table");
        conflictPanelToggle->setChecked(false);
        app.processEvents();
    }
    failures += !require(conflictPosition->text() == QStringLiteral("冲突 1 / 1")
                         && !previousConflict->isEnabled() && !nextConflict->isEnabled()
                         && useBase->isEnabled() && useLeft->isEnabled()
                         && useRight->isEnabled() && useBoth->isEnabled()
                         && useBothRightFirst->isEnabled()
                         && isInside(dialog, previousConflict)
                         && isInside(dialog, nextConflict)
                         && isInside(dialog, useBase) && isInside(dialog, useLeft)
                         && isInside(dialog, useRight) && isInside(dialog, useBoth)
                         && isInside(dialog, useBothRightFirst)
                         && mergeSummary->text().contains(QStringLiteral("冲突"))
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
        return QTest::qWaitFor([&]() { return mergeButton->isEnabled(); }, 5000);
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
    QByteArray longBody;
    longBody.reserve(4500000);
    for (int i = 0; i < 180000; ++i) {
        longBody.append("cancel_line_");
        longBody.append(QByteArray::number(i));
        longBody.append("_payload\n");
    }
    failures += !require(writeFile(longPath, longBody),
                         "write cancelable merge input");
    rightField->setText(longPath);
    bool prompted = restart(QMessageBox::Discard);
    auto* cancelButton = dialog.findChild<QPushButton*>(QStringLiteral("mergeCancelButton"));
    if (cancelButton && dialog.busy()) cancelButton->click();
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
        TextMergePage choiceDialog(base, left, right);
        choiceDialog.resize(760, 520);
        choiceDialog.show();
        QPlainTextEdit* choiceOutput = choiceDialog.findChild<QPlainTextEdit*>(
            QStringLiteral("mergeOutputEdit"));
        QPushButton* choiceButton = choiceDialog.findChild<QPushButton*>(buttonName);
        QTableView* choiceTable = choiceDialog.findChild<QTableView*>(
            QStringLiteral("conflictTable"));
        failures += !require(
            QTest::qWaitFor([&]() {
                return !choiceDialog.busy() && choiceButton && choiceButton->isEnabled()
                    && choiceOutput && choiceOutput->toPlainText().contains(QStringLiteral("<<<<<<< LEFT"));
            }, 5000),
            "single-conflict dialog should finish auto-merge");
        if (choiceButton) choiceButton->click();
        app.processEvents();
        failures += !require(choiceOutput && choiceOutput->toPlainText() == expected
                             && choiceTable && choiceTable->model() && choiceTable->model()->rowCount() == 0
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
    resolveSingleConflict(QStringLiteral("useBothRightFirstConflictButton"),
                          QStringLiteral("alpha\nright\nleft\nomega\n"),
                          "adopting right-then-left should append left content after right content");

    const QString multiBase = directory.filePath(QStringLiteral("multi-base.txt"));
    const QString multiLeft = directory.filePath(QStringLiteral("multi-left.txt"));
    const QString multiRight = directory.filePath(QStringLiteral("multi-right.txt"));
    failures += !require(writeFile(multiBase, "one\ntwo\nmiddle\nfour\nfive\n")
                         && writeFile(multiLeft, "one\nLEFT-TWO\nmiddle\nLEFT-FOUR\nfive\n")
                         && writeFile(multiRight, "one\nRIGHT-TWO\nmiddle\nRIGHT-FOUR\nfive\n"),
                         "two-conflict fixtures should be written");
    TextMergePage multiDialog(multiBase, multiLeft, multiRight);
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
    failures += !require(
        QTest::qWaitFor([&]() { return multiNext && multiNext->isEnabled(); }, 5000),
        "two-conflict merge should complete and enable next conflict button");
    failures += !require(multiPosition && multiPosition->text() == QStringLiteral("冲突 1 / 2")
                         && multiPrevious && multiPrevious->isEnabled()
                         && multiNext && multiNext->isEnabled()
                         && multiPrevious->mapTo(&multiDialog, QPoint(0, 0)).x()
                                < multiNext->mapTo(&multiDialog, QPoint(0, 0)).x(),
                         "two conflicts should expose previous then next navigation");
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
    TextMergePage cleanDialog(base, left, cleanRight);
    cleanDialog.resize(760, 520);
    cleanDialog.show();
    app.processEvents();
    QPushButton* cleanMerge = cleanDialog.findChild<QPushButton*>(QStringLiteral("mergeButton"));
    QPlainTextEdit* cleanOutput = cleanDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("mergeOutputEdit"));
    QTableView* cleanConflicts = cleanDialog.findChild<QTableView*>(
        QStringLiteral("conflictTable"));
    QSplitter* cleanContent = cleanDialog.findChild<QSplitter*>(
        QStringLiteral("mergeContentSplitter"));
    if (cleanMerge) cleanMerge->click();
    failures += !require(
        QTest::qWaitFor([&]() { return cleanMerge && cleanMerge->isEnabled() && !cleanDialog.busy(); }, 5000),
        "clean merge should finish");
    failures += !require(cleanOutput
                         && cleanOutput->toPlainText() == QStringLiteral("alpha\nleft\nomega\n")
                         && cleanConflicts && cleanConflicts->model() && cleanConflicts->model()->rowCount() == 0
                         && !cleanConflicts->isVisible()
                         && contentRatio(cleanDialog, cleanContent),
                         "clean merge should keep the empty conflict table collapsed and content dominant");
    if (!captureDir.isEmpty()) {
        failures += !require(cleanDialog.grab().save(
                                 captureDir + QStringLiteral("/merge_clean.png")),
                             "clean merge layout capture should be saved");
    }

    QPointer<TextMergePage> closeDialog(new TextMergePage(base, left, right));
    closeDialog->resize(760, 520);
    closeDialog->show();
    app.processEvents();
    failures += !require(!closeDialog->hasUnsavedChanges(),
                         "fresh merge dialog should not report unsaved changes");
    QPushButton* closeMerge = closeDialog->findChild<QPushButton*>(QStringLiteral("mergeButton"));
    QPushButton* closeUseLeft = closeDialog->findChild<QPushButton*>(QStringLiteral("useLeftConflictButton"));
    if (closeMerge) closeMerge->click();
    failures += !require(
        QTest::qWaitFor([&]() { return closeUseLeft && closeUseLeft->isEnabled(); }, 5000),
        "close test merge should finish and enable conflict action");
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

        TextMergePage anchorDlg(aBase, aLeft, aRight);
        anchorDlg.show();
        auto* aOutput = anchorDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit"));
        failures += !require(
            QTest::qWaitFor([&]() { return !anchorDlg.busy() && aOutput && !aOutput->toPlainText().isEmpty(); }, 5000),
            "anchor merge dialog should finish initial auto-merge");
        auto* pinLeft = anchorDlg.findChild<QAction*>(QStringLiteral("mergePinLeftAction"));
        auto* pinRight = anchorDlg.findChild<QAction*>(QStringLiteral("mergePinRightAction"));
        auto* undoAlign = anchorDlg.findChild<QAction*>(QStringLiteral("mergeUndoAlignAction"));
        auto* clearAlign = anchorDlg.findChild<QAction*>(QStringLiteral("mergeClearAlignAction"));
        auto* commentCheck = anchorDlg.findChild<QCheckBox*>(QStringLiteral("mergeIgnoreComments"));
        auto* removedLookahead = anchorDlg.findChild<QSpinBox*>(QStringLiteral("mergeLookahead"));
        auto* aBasePreview = anchorDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeBasePreview"));
        auto* aLeftPreview = anchorDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeLeftPreview"));
        auto* aMergeBtn = anchorDlg.findChild<QPushButton*>(QStringLiteral("mergeButton"));

        failures += !require(pinLeft && pinRight && undoAlign && clearAlign && commentCheck
                             && !removedLookahead
                             && !undoAlign->isEnabled() && !clearAlign->isEnabled(),
                             "F1a-4 merge anchor actions and comment toggle should be discoverable without dead lookaheadSpin");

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

        if (commentCheck) commentCheck->setChecked(true);
        const QJsonObject savedState = anchorDlg.sessionState();
        failures += !require(savedState.value(QStringLiteral("mergeIgnoreComments")).toBool()
                             && !savedState.contains(QStringLiteral("mergeLookahead")),
                             "merge sessionState should persist mergeIgnoreComments without dead mergeLookahead");

        if (aMergeBtn) aMergeBtn->click();
        failures += !require(
            QTest::qWaitFor([&]() {
                return aMergeBtn && aMergeBtn->isEnabled() && !anchorDlg.busy()
                    && aOutput && !aOutput->toPlainText().isEmpty();
            }, 5000),
            "anchored re-merge should finish");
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
                             "TextMergePage should mount syntax highlighters on all four text panes");
    }

    // v6.0.0-2: 2-way merge + granular selection adoption
    {
        const QString twoL = directory.filePath(QStringLiteral("ui-two-left.txt"));
        const QString twoR = directory.filePath(QStringLiteral("ui-two-right.txt"));
        failures += !require(writeFile(twoL, "head\nalpha-left\nbeta-left\ntail\n")
                             && writeFile(twoR, "head\nalpha-right\nbeta-right\ntail\n"),
                             "2-way UI fixtures should be written");
        TextMergePage twoDlg{QString(), QString(), QString()};
        twoDlg.resize(760, 520);
        twoDlg.show();
        app.processEvents();
        twoDlg.startTwoWayMerge(twoL, twoR);
        auto* twoOutput = twoDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit"));
        auto* twoLeftPreview = twoDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeLeftPreview"));
        auto* twoAdoptLeft = twoDlg.findChild<QPushButton*>(QStringLiteral("mergeAdoptLeftSelectionButton"));
        auto* twoUseBase = twoDlg.findChild<QPushButton*>(QStringLiteral("useBaseConflictButton"));
        failures += !require(
            QTest::qWaitFor([&]() {
                return !twoDlg.busy() && twoOutput && twoOutput->toPlainText().contains(QStringLiteral("<<<<<<<"));
            }, 5000),
            "2-way merge should complete with conflict markers");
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
        QObject::connect(&twoDlg, &TextMergePage::mergedFileSaved,
                         [&savedSignalPath](const QString& p) { savedSignalPath = p; });
        twoDlg.setOutputPath(boundOut);
        const bool directSaved = twoDlg.saveResult();
        QFile outFile(boundOut);
        const bool readBack = outFile.open(QIODevice::ReadOnly);
        const QString savedContent = readBack ? QString::fromUtf8(outFile.readAll()) : QString();
        failures += !require(gutters.size() == 4
                             && directSaved && savedSignalPath == boundOut
                             && savedContent == QStringLiteral("head\nalpha-left\ntail\n"),
                             "TextMergePage should mount line-number gutters on all 4 panes and save directly to bound outputPath");
    }

    // v6.5.0-3: Gutter source-bar click adoption, full-doc source diff tint, synchronized scroll,
    // >1 MiB full source preview (no 1 MiB truncation), Ctrl+F search/replace, and 2-way anchors UI.
    {
        // 1. Gutter click adoption on both auto-merged section and conflict section + Ctrl+Z undo
        const QString gBase = directory.filePath(QStringLiteral("gutter-base.txt"));
        const QString gLeft = directory.filePath(QStringLiteral("gutter-left.txt"));
        const QString gRight = directory.filePath(QStringLiteral("gutter-right.txt"));
        failures += !require(writeFile(gBase, "common1\nauto-base\ncommon2\nconf-base\ncommon3\n")
                             && writeFile(gLeft, "common1\nauto-left\ncommon2\nconf-left\ncommon3\n")
                             && writeFile(gRight, "common1\nauto-base\ncommon2\nconf-right\ncommon3\n"),
                             "v6.5.0-3 gutter fixtures should be written");
        TextMergePage gDlg(gBase, gLeft, gRight);
        gDlg.resize(960, 640);
        gDlg.show();
        app.processEvents();
        gDlg.startMerge();
        failures += !require(QTest::qWaitFor([&]() { return !gDlg.busy(); }, 5000),
                             "gutter fixture merge should finish");
        auto* gOut = qobject_cast<MergeCodeEdit*>(
            gDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit")));
        auto* gLeftEd = qobject_cast<MergeCodeEdit*>(
            gDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeLeftPreview")));
        auto* gRightEd = qobject_cast<MergeCodeEdit*>(
            gDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeRightPreview")));
        auto* gSummary = gDlg.findChild<QLabel*>(QStringLiteral("mergeSummaryLabel"));
        failures += !require(gOut && gOut->sourceBarEnabled() && gOut->gutterWidget()
                             && gLeftEd && !gLeftEd->extraSelections().isEmpty()
                             && gRightEd && !gRightEd->extraSelections().isEmpty()
                             && gSummary && gSummary->text().contains(QStringLiteral("自动合并 1")),
                             "source panes should show full-doc diff tints and output should enable source bar with summary");

        const auto clickGutter = [&](int blockNum, int col) {
            const QRect cell = gOut->sourceBarCellRect(blockNum, col);
            if (!cell.isValid()) return false;
            const QPoint pt = cell.center();
            QMouseEvent press(QEvent::MouseButtonPress, pt, gOut->gutterWidget()->mapToGlobal(pt),
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(gOut->gutterWidget(), &press);
            app.processEvents();
            return true;
        };
        // Line 1 (0-based) is the auto-merged "auto-left" section; clicking Base col (1) switches it to "auto-base"
        failures += !require(clickGutter(1, 1)
                             && gOut->toPlainText().contains(QStringLiteral("common1\nauto-base\ncommon2\n")),
                             "clicking Base source bar on an auto-merged block should switch it to base content");
        // P0 #2 regression: Ctrl+Z after gutter switch on non-conflict section must keep gutter clickable!
        gOut->undo();
        app.processEvents();
        failures += !require(gOut->toPlainText().contains(QStringLiteral("common1\nauto-left\ncommon2\n"))
                             && gOut->sectionIndexAtBlock(1) >= 0
                             && clickGutter(1, 1)
                             && gOut->toPlainText().contains(QStringLiteral("common1\nauto-base\ncommon2\n")),
                             "undo on non-conflict gutter choice must not invert section bounds or break subsequent clicks");
        // Clicking Left col (0) switches it back to "auto-left"
        failures += !require(clickGutter(1, 0)
                             && gOut->toPlainText().contains(QStringLiteral("common1\nauto-left\ncommon2\n")),
                             "clicking Left source bar should switch block back to left content");
        // Line 3 (0-based) starts the conflict block; clicking Right col (2) resolves conflict to "conf-right"
        failures += !require(clickGutter(3, 2)
                             && gOut->toPlainText() == QStringLiteral("common1\nauto-left\ncommon2\nconf-right\ncommon3\n")
                             && gSummary->text().contains(QStringLiteral("待解 0")),
                             "clicking Right source bar on conflict block should resolve conflict and update summary");
        // Ctrl+Z undo restores conflict markers
        gOut->undo();
        app.processEvents();
        failures += !require(gOut->toPlainText().contains(QStringLiteral("<<<<<<< LEFT"))
                             && gSummary->text().contains(QStringLiteral("待解 1")),
                             "undo after gutter resolution must restore conflict markers and summary count");

        // 2. P0 #1 & P1 #6 regression: Ctrl+F advances across matches while focus stays in findBar_; read-only scope refuses replace
        auto* findAct = gDlg.findChild<QAction*>(QStringLiteral("mergeFindAction"));
        auto* findBar = gDlg.findChild<TextFindBar*>(QStringLiteral("mergeFindBar"));
        failures += !require(findAct && findBar, "merge find action and find bar should exist");
        findAct->trigger();
        app.processEvents();
        findBar->setNeedle(QStringLiteral("common"));
        QMetaObject::invokeMethod(&gDlg, "runFind", Qt::DirectConnection, Q_ARG(bool, false));
        app.processEvents();
        auto* findStatus = findBar->findChild<QLabel*>(QStringLiteral("textFindStatus"));
        const QString firstStatus = findStatus ? findStatus->text() : QString();
        QMetaObject::invokeMethod(&gDlg, "runFind", Qt::DirectConnection, Q_ARG(bool, false));
        app.processEvents();
        const QString secondStatus = findStatus ? findStatus->text() : QString();
        failures += !require(findBar->isVisible()
                             && firstStatus.startsWith(QStringLiteral("1 / "))
                             && secondStatus.startsWith(QStringLiteral("2 / ")),
                             "Ctrl+F must advance from match 1 to match 2 even while focus remains in findBar");

        // Read-only source scope must NOT silently mutate outputEdit_ on replace
        const QString outBeforeReadOnlyReplace = gOut->toPlainText();
        findBar->setCustomScopes({
            {QString::fromUtf8("全部窗格"), 0},
            {QString::fromUtf8("合并结果"), 1},
            {QString::fromUtf8("左侧修改"), 2},
            {QString::fromUtf8("基准文件"), 3},
            {QString::fromUtf8("右侧修改"), 4}
        }, 2);
        QMetaObject::invokeMethod(&gDlg, "runReplace", Qt::DirectConnection, Q_ARG(bool, true));
        app.processEvents();
        failures += !require(gOut->toPlainText() == outBeforeReadOnlyReplace
                             && findStatus->text().contains(QString::fromUtf8("只读")),
                             "runReplace must refuse read-only source scope without modifying outputEdit");

        // P0 #3 regression: substring conflict undo must re-attach exact conflict #1 (never conflict #0)
        {
            const QString sB = directory.filePath(QStringLiteral("sub-base.txt"));
            const QString sL = directory.filePath(QStringLiteral("sub-left.txt"));
            const QString sR = directory.filePath(QStringLiteral("sub-right.txt"));
            failures += !require(writeFile(sB, "a\nc0\nb\nc1\nd\n")
                                 && writeFile(sL, "a\nfoo\nb\nfoo_2\nd\n")
                                 && writeFile(sR, "a\nbar\nb\nbar_2\nd\n"),
                                 "substring conflict fixtures should be written");
            TextMergePage subDlg(sB, sL, sR);
            subDlg.resize(960, 640);
            subDlg.show();
            app.processEvents();
            subDlg.startMerge();
            failures += !require(QTest::qWaitFor([&]() { return !subDlg.busy(); }, 5000),
                                 "substring conflict merge should finish");
            auto* subOut = subDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit"));
            auto* subUseLeft = subDlg.findChild<QPushButton*>(QStringLiteral("useLeftConflictButton"));
            auto* subUseRight = subDlg.findChild<QPushButton*>(QStringLiteral("useRightConflictButton"));
            subUseLeft->click();
            app.processEvents();
            subUseRight->click();
            app.processEvents();
            subOut->undo();
            app.processEvents();
            subUseLeft->click();
            app.processEvents();
            failures += !require(subOut->toPlainText() == QStringLiteral("a\nfoo\nb\nfoo_2\nd\n"),
                                 "undoing conflict #1 whose text is a superstring of conflict #0 must re-attach conflict #1");
        }

        // P0 #4 UI regression: switching preceding no-LF section to Base must not inject double newline
        {
            const QString nlB = directory.filePath(QStringLiteral("ui-nl-base.txt"));
            const QString nlL = directory.filePath(QStringLiteral("ui-nl-left.txt"));
            const QString nlR = directory.filePath(QStringLiteral("ui-nl-right.txt"));
            failures += !require(writeFile(nlB, "x\nb\n")
                                 && writeFile(nlL, "x\na")
                                 && writeFile(nlR, "x\nb\nc\n"),
                                 "no-LF UI gutter fixtures should be written");
            TextMergePage nlDlg(nlB, nlL, nlR);
            nlDlg.resize(960, 640);
            nlDlg.show();
            app.processEvents();
            nlDlg.startMerge();
            failures += !require(QTest::qWaitFor([&]() { return !nlDlg.busy(); }, 5000),
                                 "no-LF UI gutter merge should finish");
            auto* nlOut = qobject_cast<MergeCodeEdit*>(
                nlDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit")));
            const QRect cell = nlOut ? nlOut->sourceBarCellRect(1, 1) : QRect();
            if (cell.isValid()) {
                const QPoint pt = cell.center();
                QMouseEvent press(QEvent::MouseButtonPress, pt, nlOut->gutterWidget()->mapToGlobal(pt),
                                  Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(nlOut->gutterWidget(), &press);
                app.processEvents();
            }
            failures += !require(nlOut && nlOut->toPlainText() == QStringLiteral("x\nb\nc\n"),
                                 "gutter switching no-LF section to Base must not double the trailing newline");
        }

        // 3. Synchronized source scrolling across large 160-line insertion offset
        QByteArray syncBase;
        QByteArray syncLeft;
        QByteArray syncRight;
        for (int i = 0; i < 120; ++i) syncBase += "b-line-" + QByteArray::number(i) + "\n";
        for (int i = 0; i < 10; ++i) syncLeft += "b-line-" + QByteArray::number(i) + "\n";
        for (int i = 0; i < 160; ++i) syncLeft += "left-only-" + QByteArray::number(i) + "\n";
        for (int i = 10; i < 120; ++i) syncLeft += "b-line-" + QByteArray::number(i) + "\n";
        syncRight = syncBase;
        const QString sB = directory.filePath(QStringLiteral("sync-base.txt"));
        const QString sL = directory.filePath(QStringLiteral("sync-left.txt"));
        const QString sR = directory.filePath(QStringLiteral("sync-right.txt"));
        failures += !require(writeFile(sB, syncBase) && writeFile(sL, syncLeft) && writeFile(sR, syncRight),
                             "sync scroll fixtures should be written");
        TextMergePage syncDlg(sB, sL, sR);
        syncDlg.resize(960, 640);
        syncDlg.show();
        app.processEvents();
        syncDlg.startMerge();
        failures += !require(QTest::qWaitFor([&]() { return !syncDlg.busy(); }, 5000),
                             "sync scroll fixture merge should finish");
        auto* sLeftEd = syncDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeLeftPreview"));
        auto* sBaseEd = syncDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeBasePreview"));
        auto* sRightEd = syncDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeRightPreview"));
        // Scroll Left to line 200 (which corresponds to base/right line ~40, NOT line 200!)
        sLeftEd->verticalScrollBar()->setValue(200);
        app.processEvents();
        const int baseScrollVal = sBaseEd->verticalScrollBar()->value();
        const int rightScrollVal = sRightEd->verticalScrollBar()->value();
        failures += !require(baseScrollVal >= 30 && baseScrollVal <= 50
                             && rightScrollVal >= 30 && rightScrollVal <= 50,
                             "synchronized source scroll should map across large 160-line insertion offset");

        // 4. >1.2 MiB source preview must NOT truncate at 1 MiB
        QByteArray bigData;
        bigData.reserve(1300 * 1024);
        const QByteArray chunk = QByteArray("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ--\n");
        while (bigData.size() < 1250 * 1024) bigData.append(chunk);
        bigData.append("TAIL_MARKER_BEYOND_1MIB\n");
        const QString bigPath = directory.filePath(QStringLiteral("over1mib.txt"));
        failures += !require(writeFile(bigPath, bigData), "over-1MiB fixture should be written");
        TextMergePage bigDlg(QString(), bigPath, bigPath);
        bigDlg.show();
        auto* bigLeftEd = bigDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeLeftPreview"));
        failures += !require(
            QTest::qWaitFor([&]() {
                return bigLeftEd && bigLeftEd->toPlainText().contains(QStringLiteral("TAIL_MARKER_BEYOND_1MIB"));
            }, 5000),
            "over-1MiB source preview should load completely");
        const QString bigText = bigLeftEd ? bigLeftEd->toPlainText() : QString();
        failures += !require(bigText.contains(QStringLiteral("TAIL_MARKER_BEYOND_1MIB"))
                             && !bigText.contains(QStringLiteral("1 MiB")),
                             "source preview must load files larger than 1 MiB completely without 1 MiB truncation");

        // 5. 2-way merge manual anchor UI (left <-> right)
        const QString twL = directory.filePath(QStringLiteral("tw-ui-left.txt"));
        const QString twR = directory.filePath(QStringLiteral("tw-ui-right.txt"));
        failures += !require(writeFile(twL, "h\ns\nL1\ns\nend\n")
                             && writeFile(twR, "h\nR0\ns\nR1\ns\nend\n"),
                             "2-way UI anchor fixtures should be written");
        TextMergePage twAnchorDlg(QString(), twL, twR);
        twAnchorDlg.show();
        auto* twOut = twAnchorDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit"));
        auto* twLeftPrev = twAnchorDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeLeftPreview"));
        auto* twRightPrev = twAnchorDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeRightPreview"));
        failures += !require(
            QTest::qWaitFor([&]() {
                return !twAnchorDlg.busy() && twOut && !twOut->toPlainText().isEmpty()
                    && twLeftPrev && !twLeftPrev->toPlainText().isEmpty()
                    && twRightPrev && !twRightPrev->toPlainText().isEmpty();
            }, 5000),
            "2-way anchor dialog should load previews and output");
        app.processEvents();
        QString twErr;
        const bool twOk = twAnchorDlg.addAnchor(true, 2, 5, &twErr);
        const bool twCross = !twAnchorDlg.addAnchor(true, 4, 3, &twErr);
        const bool twEofRejected = !twAnchorDlg.addAnchor(true, 6, 6, &twErr);
        failures += !require(twOk && twCross && twEofRejected && twAnchorDlg.anchorCount() == 1,
                             "2-way merge UI should allow left-to-right anchors, reject crossing and trailing-EOF-empty-block anchors");

        // 6. v6.5.0-5 audit regression: failed re-merge must NOT clobber loaded UTF-8-BOM/CRLF encoding on Save
        const QString encBase = directory.filePath(QStringLiteral("enc-base.txt"));
        const QString encLeft = directory.filePath(QStringLiteral("enc-left.txt"));
        const QString encRight = directory.filePath(QStringLiteral("enc-right.txt"));
        const QString encOut = directory.filePath(QStringLiteral("enc-out.txt"));
        const QByteArray bom("\xEF\xBB\xBF", 3);
        failures += !require(writeFile(encBase, bom + "line1\r\nline2\r\n")
                             && writeFile(encLeft, bom + "line1\r\nleft2\r\n")
                             && writeFile(encRight, bom + "line1\r\nline2\r\n"),
                             "UTF-8 BOM CRLF merge fixtures should be written");
        TextMergePage encDlg(encBase, encLeft, encRight);
        encDlg.setOutputPath(encOut);
        encDlg.show();
        app.processEvents();
        encDlg.startMerge();
        failures += !require(QTest::qWaitFor([&]() { return !encDlg.busy(); }, 5000),
                             "encoding fixture merge should finish");
        // Trigger a failing re-merge (missing right file) while existing result stays loaded
        QFile::remove(encRight);
        QTimer dismissFailedBox;
        dismissFailedBox.setInterval(15);
        QObject::connect(&dismissFailedBox, &QTimer::timeout, [&]() {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                box->accept();
            }
        });
        dismissFailedBox.start();
        encDlg.startMerge();
        failures += !require(
            QTest::qWaitFor([&]() { return !encDlg.busy() && !QApplication::activeModalWidget(); }, 5000),
            "failing re-merge and error dialog should dismiss cleanly");
        dismissFailedBox.stop();
        failures += !require(encDlg.saveUnsavedChanges(),
                             "saving previously merged text after a failed re-merge should succeed");
        QFile savedOut(encOut);
        failures += !require(savedOut.open(QIODevice::ReadOnly), "open saved BOM/CRLF merge output");
        const QByteArray savedBytes = savedOut.readAll();
        failures += !require(savedBytes.startsWith(bom) && savedBytes.contains("\r\n"),
                             "failed re-merge must preserve previously detected BOM and CRLF line endings");

        // 7. v6.6.0-1 Track 4: session restore auto-runs merge + full Chinese labels + right margin
        TextMergePage restoredDlg{QString(), QString(), QString()};
        restoredDlg.resize(960, 640);
        restoredDlg.show();
        QJsonObject st;
        st.insert(QStringLiteral("basePathEdit"), base);
        st.insert(QStringLiteral("leftPathEdit"), left);
        st.insert(QStringLiteral("rightPathEdit"), right);
        st.insert(QStringLiteral("mergeIgnoreWhitespace"), false);
        st.insert(QStringLiteral("mergeIgnoreCase"), false);
        st.insert(QStringLiteral("mergeIgnoreComments"), false);
        QString restoreErr;
        failures += !require(restoredDlg.restoreWorkflowSessionState(st, &restoreErr),
                             "restoreWorkflowSessionState should accept valid 3-way merge paths");
        auto* rOut = restoredDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit"));
        failures += !require(
            QTest::qWaitFor([&]() {
                return !restoredDlg.busy() && rOut && rOut->toPlainText().contains(QStringLiteral("<<<<<<< LEFT"));
            }, 5000),
            "restored merge dialog should auto-run merge");
        auto* rLeftField = restoredDlg.findChild<QWidget*>(QStringLiteral("mergeLeftPathField"));
        auto* rBaseField = restoredDlg.findChild<QWidget*>(QStringLiteral("mergeBasePathField"));
        auto* rRightField = restoredDlg.findChild<QWidget*>(QStringLiteral("mergeRightPathField"));
        const QLabel* lLbl = rLeftField ? rLeftField->findChild<QLabel*>() : nullptr;
        const QLabel* bLbl = rBaseField ? rBaseField->findChild<QLabel*>() : nullptr;
        const QLabel* rLbl = rRightField ? rRightField->findChild<QLabel*>() : nullptr;
        failures += !require(rOut && rOut->toPlainText().contains(QStringLiteral("<<<<<<< LEFT"))
                             && lLbl && lLbl->text() == QString::fromUtf8("左侧")
                             && bLbl && bLbl->text() == QString::fromUtf8("基准")
                             && rLbl && rLbl->text() == QString::fromUtf8("右侧"),
                             "session restore must auto-run 3-way merge and display full Chinese Left/Base/Right labels");
        restoredDlg.hide();

        // 8. v7.7.0-4: Intra-line smart auto-merge UI summary, purple gutter badge & 1-click rollback + Ctrl+Z
        {
            const QString smB = directory.filePath(QStringLiteral("ui-smart-base.cpp"));
            const QString smL = directory.filePath(QStringLiteral("ui-smart-left.cpp"));
            const QString smR = directory.filePath(QStringLiteral("ui-smart-right.cpp"));
            failures += !require(
                writeFile(smB, "hdr\nint calc(int a, int b) // old\ntail\n")
                && writeFile(smL, "hdr\ndouble calc(int a, int b) // old\ntail\n")
                && writeFile(smR, "hdr\nint calc(int a, int b) // new\ntail\n"),
                "v7.7.0-4 smart merge UI fixtures should be written");
            TextMergePage smDlg(smB, smL, smR);
            smDlg.resize(960, 640);
            smDlg.show();
            app.processEvents();
            smDlg.startMerge();
            failures += !require(QTest::qWaitFor([&]() { return !smDlg.busy(); }, 5000),
                                 "smart merge UI fixture should finish");
            auto* smOut = qobject_cast<MergeCodeEdit*>(
                smDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit")));
            auto* smSummary = smDlg.findChild<QLabel*>(QStringLiteral("mergeSummaryLabel"));
            failures += !require(smOut
                                     && smOut->toPlainText() == QStringLiteral("hdr\ndouble calc(int a, int b) // new\ntail\n")
                                     && smSummary && smSummary->text().contains(QStringLiteral("智能合并 1"))
                                     && smSummary->text().contains(QStringLiteral("零冲突")),
                                 "UI must show clean smart intra-line auto-merge with summary count");
            // 1-click rollback on gutter Left col switches smart-merged line back to Left side; Ctrl+Z restores smart result
            const QRect leftCell = smOut ? smOut->sourceBarCellRect(1, 0) : QRect();
            if (leftCell.isValid()) {
                const QPoint pt = leftCell.center();
                QMouseEvent press(QEvent::MouseButtonPress, pt, smOut->gutterWidget()->mapToGlobal(pt),
                                  Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(smOut->gutterWidget(), &press);
                app.processEvents();
            }
            failures += !require(smOut && smOut->toPlainText() == QStringLiteral("hdr\ndouble calc(int a, int b) // old\ntail\n"),
                                 "clicking Left gutter on an AutoMerged line must roll back to Left side");
            if (smOut) smOut->undo();
            app.processEvents();
            failures += !require(smOut && smOut->toPlainText() == QStringLiteral("hdr\ndouble calc(int a, int b) // new\ntail\n"),
                                 "Ctrl+Z after rolling back AutoMerged line must restore smart merged output");

            // v7.11.0 Batch 2: one-click merge minimap toggle + session state round-trip
            auto* mmToggle = smDlg.findChild<QToolButton*>(QStringLiteral("mergeMinimapToggle"));
            auto* mmWidget = smDlg.findChild<QWidget*>(QStringLiteral("mergeOutputMinimap"));
            failures += !require(mmToggle && mmWidget && !mmToggle->isChecked() && !mmWidget->isVisible(),
                                 "merge minimap toggle and widget should exist and start hidden");
            if (mmToggle && mmWidget) {
                mmToggle->click();
                app.processEvents();
                failures += !require(mmToggle->isChecked() && mmWidget->isVisible() && !mmWidget->grab().isNull(),
                                     "clicking merge minimap toggle should show output minimap");
                const QJsonObject mmState = smDlg.sessionState();
                failures += !require(mmState.value(QStringLiteral("mergeShowMinimap")).toBool(),
                                     "merge sessionState must persist mergeShowMinimap");
                TextMergePage mmRestored{QString(), QString(), QString()};
                QString mmErr;
                failures += !require(mmRestored.restoreState(mmState, &mmErr),
                                     "merge restoreState must accept mergeShowMinimap");
                auto* rToggle = mmRestored.findChild<QToolButton*>(QStringLiteral("mergeMinimapToggle"));
                failures += !require(rToggle && rToggle->isChecked(),
                                     "merge restoreState must restore minimap toggle");
            }
            smDlg.hide();
        }

        // 9. v8.0.0 Batch 2: Structured 3-way tree merge UI panel (key-order immunity, node adoption, undo/redo, atomic save)
        {
            const QString sjB = directory.filePath(QStringLiteral("ui-sm-base.json"));
            const QString sjL = directory.filePath(QStringLiteral("ui-sm-left.json"));
            const QString sjR = directory.filePath(QStringLiteral("ui-sm-right.json"));
            const QString sjOut = directory.filePath(QStringLiteral("ui-sm-out.json"));
            failures += !require(
                writeFile(sjB, "{\n  \"host\": \"127.0.0.1\",\n  \"port\": 8080,\n  \"title\": \"base\"\n}\n")
                && writeFile(sjL, "{\n  \"title\": \"left-t\",\n  \"port\": 8080,\n  \"host\": \"0.0.0.0\"\n}\n")
                && writeFile(sjR, "{\"port\":9090,\"host\":\"127.0.0.1\",\"title\":\"right-t\"}\n"),
                "Batch 2 structured tree merge UI JSON fixtures should be written");
            TextMergePage sjDlg(sjB, sjL, sjR);
            sjDlg.setOutputPath(sjOut);
            sjDlg.resize(1040, 680);
            sjDlg.show();
            app.processEvents();
            failures += !require(QTest::qWaitFor([&]() { return !sjDlg.busy(); }, 5000),
                                 "structured tree merge fixture should finish");
            auto* treeToggle = sjDlg.findChild<QToolButton*>(QStringLiteral("mergeStructuredTreeToggle"));
            failures += !require(treeToggle && treeToggle->isEnabled(),
                                 "structured tree merge toggle must be enabled for JSON inputs");
            failures += !require(sjDlg.setStructuredTreeMode(true) && sjDlg.isStructuredTreeMode(),
                                 "TextMergePage must switch into structured 3-way tree merge mode");
            app.processEvents();
            StructuredMergePanel* panel = sjDlg.structuredMergePanel();
            failures += !require(panel && panel->isLoaded() && panel->conflictCount() == 1,
                                 "structured tree panel must auto-merge host/port and report only 1 true conflict on $.title");
            failures += !require(panel->selectNodeByPath(QStringLiteral("$.title"))
                                     && panel->applyChoiceToSelected(semantic::MergeChoice::Right)
                                     && panel->conflictCount() == 0,
                                 "adopting Right on $.title in tree panel must resolve conflict to 0");
            panel->undo();
            failures += !require(panel->conflictCount() == 1,
                                 "undo in structured merge panel must restore conflict count to 1");
            panel->redo();
            failures += !require(panel->conflictCount() == 0,
                                 "redo in structured merge panel must re-resolve conflict to 0");
            failures += !require(sjDlg.saveResult(),
                                 "saving from structured tree merge mode must atomically write output");
            QFile outF(sjOut);
            const QString savedJson = outF.open(QIODevice::ReadOnly) ? QString::fromUtf8(outF.readAll()) : QString();
            semantic::Document parsedSaved;
            failures += !require(semantic::parseDocument(savedJson, textcompare::StructuredFormat::Json, &parsedSaved)
                                     && parsedSaved.ok
                                     && savedJson.contains(QStringLiteral("0.0.0.0"))
                                     && savedJson.contains(QStringLiteral("9090"))
                                     && savedJson.contains(QStringLiteral("right-t")),
                                 "saved JSON from structured tree merge must parse cleanly with all auto-merges and resolved conflict");
            sjDlg.hide();
        }

        // 10. Pre-L2 UI P1-1 regression: clean auto-merge with bound outputPath (--merge / git mergetool)
        // must report hasUnsavedChanges() == true so Ctrl+S saves output and clears dirty state.
        {
            const QString gmB = directory.filePath(QStringLiteral("gm-base.txt"));
            const QString gmL = directory.filePath(QStringLiteral("gm-left.txt"));
            const QString gmR = directory.filePath(QStringLiteral("gm-right.txt"));
            const QString gmOut = directory.filePath(QStringLiteral("gm-out.txt"));
            failures += !require(
                writeFile(gmB, "a\nb\nc\n")
                && writeFile(gmL, "a-left\nb\nc\n")
                && writeFile(gmR, "a\nb\nc-right\n"),
                "git mergetool clean auto-merge fixtures should be written");
            TextMergePage gmDlg(gmB, gmL, gmR);
            gmDlg.setOutputPath(gmOut);
            gmDlg.resize(960, 640);
            gmDlg.show();
            app.processEvents();
            failures += !require(QTest::qWaitFor([&]() { return !gmDlg.busy(); }, 5000),
                                 "git mergetool fixture should finish");
            failures += !require(gmDlg.hasUnsavedChanges(),
                                 "clean auto-merge with bound outputPath must report hasUnsavedChanges() == true before save");
            failures += !require(gmDlg.saveUnsavedChanges() && !gmDlg.hasUnsavedChanges(),
                                 "saveUnsavedChanges() must write bound outputPath and clear dirty state");
            QFile gmCheck(gmOut);
            const QByteArray gmBytes = gmCheck.open(QIODevice::ReadOnly) ? gmCheck.readAll() : QByteArray();
            failures += !require(gmBytes == QByteArray("a-left\nb\nc-right\n"),
                                 "saved git mergetool output must contain cleanly merged content");

            // 11. v9.0.0 Bug 6b regression: no Alt+Shift+R conflict, Alt+Shift+V bound, no dead "save" custom shortcut ID
            bool hasConflictAltShiftR = false;
            bool hasAltShiftV = false;
            const auto shortcuts = gmDlg.findChildren<QShortcut*>();
            for (const QShortcut* sc : shortcuts) {
                if (sc->key() == QKeySequence(QStringLiteral("Alt+Shift+R"))) hasConflictAltShiftR = true;
                if (sc->key() == QKeySequence(QStringLiteral("Alt+Shift+V"))) hasAltShiftV = true;
            }
            bool hasDeadSaveId = false;
            bool hasCtrlS = false;
            for (const QAction* act : gmDlg.actions()) {
                if (act->property("bfcCustomShortcutId").toString() == QLatin1String("save")) hasDeadSaveId = true;
                if (act->shortcut() == QKeySequence::Save) hasCtrlS = true;
            }
            auto* bothRightBtn = gmDlg.findChild<QPushButton*>(QStringLiteral("useBothRightFirstConflictButton"));
            failures += !require(!hasConflictAltShiftR && hasAltShiftV && !hasDeadSaveId && hasCtrlS
                                     && bothRightBtn && bothRightBtn->toolTip().contains(QStringLiteral("Alt+Shift+V")),
                                 "TextMergePage must use Alt+Shift+V (no Alt+Shift+R conflict) and keep Ctrl+S without dead 'save' ID");

            // 12. v9.0.0 Batch 2: Prev/Next Difference navigation (even with 0 conflicts) + importance/replacement rules panel
            auto* prevDiffBtn = gmDlg.findChild<QPushButton*>(QStringLiteral("previousMergeDiffButton"));
            auto* nextDiffBtn = gmDlg.findChild<QPushButton*>(QStringLiteral("nextMergeDiffButton"));
            auto* diffPosLbl = gmDlg.findChild<QLabel*>(QStringLiteral("mergeDiffPositionLabel"));
            auto* conflictBar = gmDlg.findChild<QWidget*>(QStringLiteral("mergeConflictActions"));
            failures += !require(prevDiffBtn && nextDiffBtn && diffPosLbl && conflictBar
                                     && prevDiffBtn->isEnabled() && nextDiffBtn->isEnabled()
                                     && !conflictBar->isVisible()
                                     && diffPosLbl->text().contains(QStringLiteral("2")),
                                 "Clean 3-way merge with 2 auto-merged sections must enable Prev/Next Diff buttons even while conflict bar is hidden");
            if (prevDiffBtn && nextDiffBtn && diffPosLbl) {
                nextDiffBtn->click();
                app.processEvents();
                failures += !require(gmDlg.currentDifferenceIndex() == 0
                                         && diffPosLbl->text() == QStringLiteral("差异 1 / 2"),
                                     "First nextDifference() click should select difference 1 / 2");
                nextDiffBtn->click();
                app.processEvents();
                failures += !require(gmDlg.currentDifferenceIndex() == 1
                                         && diffPosLbl->text() == QStringLiteral("差异 2 / 2"),
                                     "Second nextDifference() click should select difference 2 / 2");
                prevDiffBtn->click();
                app.processEvents();
                failures += !require(gmDlg.currentDifferenceIndex() == 0
                                         && diffPosLbl->text() == QStringLiteral("差异 1 / 2"),
                                     "previousDifference() click should step back to difference 1 / 2");
            }
            gmDlg.hide();

            // Importance & replacement rules panel in TextMergePage eliminates false conflict and persists in sessionState
            const QString rB = directory.filePath(QStringLiteral("v9-rules-b.txt"));
            const QString rL = directory.filePath(QStringLiteral("v9-rules-l.txt"));
            const QString rR = directory.filePath(QStringLiteral("v9-rules-r.txt"));
            failures += !require(
                writeFile(rB, "hdr\nTS=10 data\nver=v1\n")
                && writeFile(rL, "hdr\nTS=20 data\nver=v2\n")
                && writeFile(rR, "hdr\nTS=30 data\nver=v3\n"),
                "v9.0.0 rules merge UI fixtures should be written");
            TextMergePage rDlg(rB, rL, rR);
            rDlg.resize(960, 640);
            rDlg.show();
            app.processEvents();
            failures += !require(QTest::qWaitFor([&]() { return !rDlg.busy(); }, 5000),
                                 "rules merge initial run should finish");
            auto* rOut = rDlg.findChild<QPlainTextEdit*>(QStringLiteral("mergeOutputEdit"));
            failures += !require(rOut && rOut->toPlainText().contains(QStringLiteral("<<<<<<< LEFT")),
                                 "Initial merge without rules should report conflict markers");

            auto* impPanel = rDlg.findChild<QWidget*>(QStringLiteral("mergeImportanceRulesPanel"));
            auto* ignTbl = impPanel ? impPanel->findChild<QTableView*>(QStringLiteral("textUnimportantRulesTable")) : nullptr;
            auto* addIgn = impPanel ? impPanel->findChild<QPushButton*>(QStringLiteral("textAddUnimportantRuleButton")) : nullptr;
            auto* repTbl = impPanel ? impPanel->findChild<QTableView*>(QStringLiteral("textReplacementsTable")) : nullptr;
            auto* addRep = impPanel ? impPanel->findChild<QPushButton*>(QStringLiteral("textAddReplacementButton")) : nullptr;
            auto* ignModel = ignTbl ? qobject_cast<QStandardItemModel*>(ignTbl->model()) : nullptr;
            auto* repModel = repTbl ? qobject_cast<QStandardItemModel*>(repTbl->model()) : nullptr;
            failures += !require(impPanel && ignModel && addIgn && repModel && addRep,
                                 "TextMergePage must expose TextImportanceRulesPanel with unimportant and replacement tables");
            if (ignModel && addIgn && repModel && addRep) {
                addIgn->click();
                failures += !require(ignModel->rowCount() == 1 && ignModel->item(0, 1) != nullptr,
                                     "addIgn should append a row in TextMergePage importance table");
                if (ignModel->rowCount() == 1 && ignModel->item(0, 1)) {
                    ignModel->item(0, 1)->setText(QStringLiteral("TS=\\d+"));
                }
                failures += !require(QTest::qWaitFor([&]() { return !rDlg.busy(); }, 5000),
                                     "rules merge after unimportant rule edit should finish");
                addRep->click();
                failures += !require(repModel->rowCount() == 1 && repModel->item(0, 1) != nullptr && repModel->item(0, 2) != nullptr,
                                     "addRep should append a row in TextMergePage replacement table");
                if (repModel->rowCount() == 1 && repModel->item(0, 1) && repModel->item(0, 2)) {
                    repModel->item(0, 1)->setText(QStringLiteral("v2"));
                    failures += !require(QTest::qWaitFor([&]() { return !rDlg.busy(); }, 5000),
                                         "rules merge after replacement source edit should finish");
                    repModel->item(0, 2)->setText(QStringLiteral("v3"));
                }
                app.processEvents();
                failures += !require(QTest::qWaitFor([&]() { return !rDlg.busy(); }, 5000),
                                     "rules merge after replacement target edit should finish");
                if (rOut->toPlainText().contains(QStringLiteral("<<<<<<< LEFT"))) {
                    rDlg.startMerge();
                    failures += !require(QTest::qWaitFor([&]() { return !rDlg.busy(); }, 5000),
                                         "rules merge explicit re-run should finish");
                }
                failures += !require(!rOut->toPlainText().contains(QStringLiteral("<<<<<<< LEFT")),
                                     "Visual unimportant + replacement rules must resolve false conflict cleanly in TextMergePage");
                const QJsonObject rSess = rDlg.sessionState();
                failures += !require(
                    rSess.value(QStringLiteral("mergeIgnoreRegex")).toString() == QStringLiteral("TS=\\d+")
                        && rSess.value(QStringLiteral("mergeReplacementRules")).toString() == QStringLiteral("v2=>v3"),
                    "TextMergePage sessionState must persist mergeIgnoreRegex and mergeReplacementRules");
                TextMergePage rRestored{QString(), QString(), QString()};
                QString rErr;
                failures += !require(rRestored.restoreState(rSess, &rErr),
                                     "TextMergePage restoreState must restore importance/replacement rules");
                auto* restIgn = rRestored.findChild<QLineEdit*>(QStringLiteral("mergeIgnoreRegex"));
                auto* restRep = rRestored.findChild<QLineEdit*>(QStringLiteral("mergeReplacementRules"));
                failures += !require(restIgn && restIgn->text() == QStringLiteral("TS=\\d+")
                                         && restRep && restRep->text() == QStringLiteral("v2=>v3"),
                                     "Restored TextMergePage must retain mergeIgnoreRegex and mergeReplacementRules");
            }
            rDlg.hide();
        }

        // v9.1.0 Batch 1: 3-way merge Bezier ribbon gutters, in-place conflict quick-adopt pills,
        // and output-line provenance reverse-highlighting
        {
            const QString b91 = directory.filePath(QStringLiteral("v91_base.txt"));
            const QString l91 = directory.filePath(QStringLiteral("v91_left.txt"));
            const QString r91 = directory.filePath(QStringLiteral("v91_right.txt"));
            writeFile(b91, "common_top\nleft_orig\ncommon_mid\nconflict_orig\ncommon_gap\nright_orig\ncommon_end\n");
            writeFile(l91, "common_top\nleft_changed\ncommon_mid\nconflict_left\ncommon_gap\nright_orig\ncommon_end\n");
            writeFile(r91, "common_top\nleft_orig\ncommon_mid\nconflict_right\ncommon_gap\nright_changed\ncommon_end\n");

            TextMergePage m91(b91, l91, r91);
            m91.resize(1200, 760);
            m91.show();
            app.processEvents();
            failures += !require(QTest::qWaitFor([&]() { return !m91.busy(); }, 5000),
                                 "v9.1.0 merge fixture should finish");
            app.processEvents();

            auto* lbGutter = m91.findChild<MergeDiffGutter*>(QStringLiteral("mergeLeftBaseGutter"));
            auto* brGutter = m91.findChild<MergeDiffGutter*>(QStringLiteral("mergeBaseRightGutter"));
            auto* outEd = m91.findChild<MergeCodeEdit*>(QStringLiteral("mergeOutputEdit"));
            auto* lEd = m91.findChild<MergeCodeEdit*>(QStringLiteral("mergeLeftPreview"));
            auto* bEd = m91.findChild<MergeCodeEdit*>(QStringLiteral("mergeBasePreview"));
            auto* rEd = m91.findChild<MergeCodeEdit*>(QStringLiteral("mergeRightPreview"));
            auto* lBadge = m91.findChild<QLabel*>(QStringLiteral("mergeLeftProvenanceBadge"));
            auto* rBadge = m91.findChild<QLabel*>(QStringLiteral("mergeRightProvenanceBadge"));
            failures += !require(lbGutter && brGutter && outEd && lEd && bEd && rEd && lBadge && rBadge
                                     && lbGutter->width() >= 16 && brGutter->width() >= 16
                                     && lbGutter->sectionCount() >= 2 && brGutter->sectionCount() >= 2,
                                 "3-way merge must embed 18px Bezier ribbon gutters between Left-Base and Base-Right");

            // 1. Output-line click reverse-highlights source provenance (Left-only line vs Right-only line)
            if (outEd && lEd && bEd && rEd && lBadge && rBadge) {
                int leftChangedBlk = -1;
                int rightChangedBlk = -1;
                int conflictHeaderBlk = -1;
                for (int blk = 0; blk < outEd->document()->blockCount(); ++blk) {
                    const QString t = outEd->document()->findBlockByNumber(blk).text();
                    if (t == QStringLiteral("left_changed")) leftChangedBlk = blk;
                    else if (t == QStringLiteral("right_changed")) rightChangedBlk = blk;
                    else if (t.startsWith(QStringLiteral("<<<<<<<"))) conflictHeaderBlk = blk;
                }
                failures += !require(leftChangedBlk >= 0 && rightChangedBlk >= 0 && conflictHeaderBlk >= 0,
                                     "v9.1.0 merge output should contain left_changed, right_changed, and conflict header");
                if (leftChangedBlk >= 0) {
                    outEd->setTextCursor(QTextCursor(outEd->document()->findBlockByNumber(leftChangedBlk)));
                    app.processEvents();
                    failures += !require(m91.property("mergeActiveProvenance").toString() == QStringLiteral("left")
                                             && lEd->provenanceStartLine() == 1
                                             && rEd->provenanceStartLine() == -1
                                             && lBadge->isVisible() && !rBadge->isVisible(),
                                         "Clicking a Left-only output line must reverse-highlight Left source pane and badge");
                }
                if (rightChangedBlk >= 0) {
                    outEd->setTextCursor(QTextCursor(outEd->document()->findBlockByNumber(rightChangedBlk)));
                    app.processEvents();
                    failures += !require(m91.property("mergeActiveProvenance").toString() == QStringLiteral("right")
                                             && rEd->provenanceStartLine() == 5
                                             && lEd->provenanceStartLine() == -1
                                             && rBadge->isVisible() && !lBadge->isVisible(),
                                         "Clicking a Right-only output line must reverse-highlight Right source pane and badge");
                }

                // 2. In-place conflict quick-adopt pill click (L+R) resolves conflict & supports Ctrl+Z undo
                if (conflictHeaderBlk >= 0) {
                    outEd->setTextCursor(QTextCursor(outEd->document()->findBlockByNumber(conflictHeaderBlk)));
                    outEd->centerCursor();
                    app.processEvents();
                    const QRect pillLR = outEd->inlineConflictPillRect(conflictHeaderBlk, 3);
                    const QRect pillRL = outEd->inlineConflictPillRect(conflictHeaderBlk, 4);
                    failures += !require(outEd->visibleInlineConflictPillCount() >= 4
                                             && !pillLR.isEmpty() && !pillRL.isEmpty(),
                                         "Active conflict header must expose in-place quick-adopt pills (L/B/R/L+R/R+L)");
                    if (!pillLR.isEmpty()) {
                        QTest::mouseClick(outEd->viewport(), Qt::LeftButton, Qt::NoModifier, pillLR.center());
                        app.processEvents();
                        const QString resolvedText = outEd->toPlainText();
                        failures += !require(!resolvedText.contains(QStringLiteral("<<<<<<<"))
                                                 && resolvedText.contains(QStringLiteral("conflict_left\nconflict_right")),
                                             "Clicking in-place L+R pill must resolve conflict directly to Left+Right");
                        outEd->undo();
                        app.processEvents();
                        failures += !require(outEd->toPlainText().contains(QStringLiteral("<<<<<<<")),
                                             "Undo after in-place conflict pill must restore the conflict block");
                    }
                }
            }

            // v9.3.0 Batch 2 + v9.4.0 BC5 restraint: TextMergePage bottom TextDetailBar (OptionalPanel) & read-only locks
            auto* mergeDetailContainer = m91.findChild<QWidget*>(QStringLiteral("mergeTextDetailContainer"));
            auto* mergeDetailToggle = m91.findChild<QAction*>(QStringLiteral("mergeTextDetailContainerToggleAction"));
            auto* outLockBtn = m91.findChild<QToolButton*>(QStringLiteral("mergeOutputReadOnlyLock"));
            auto* leftLockBtn = m91.findChild<QToolButton*>(QStringLiteral("mergeLeftReadOnlyLock"));
            failures += !require(mergeDetailContainer && !mergeDetailContainer->isVisible()
                                     && mergeDetailToggle && mergeDetailToggle->isCheckable() && !mergeDetailToggle->isChecked()
                                     && m91.detailBar() && m91.detailBar()->leftEditor() && m91.detailBar()->rightEditor()
                                     && outLockBtn && leftLockBtn,
                                 "TextMergePage must keep bottom TextDetailBar hidden by default and expose View menu toggle & read-only locks");
            if (mergeDetailToggle) {
                mergeDetailToggle->setChecked(true);
                app.processEvents();
                failures += !require(mergeDetailContainer && mergeDetailContainer->isVisible(),
                                     "Enabling View menu detail toggle must reveal TextMergePage TextDetailBar");
                mergeDetailToggle->setChecked(false);
                app.processEvents();
            }
            m91.setSlotReadOnly(2, true);
            m91.setSlotReadOnly(0, true);
            app.processEvents();
            failures += !require(m91.isSlotReadOnly(2) && m91.isSlotReadOnly(0) && !m91.isSlotReadOnly(1)
                                     && outEd && outEd->isReadOnly()
                                     && !m91.adoptSelectionFrom(false),
                                 "Locking merge output slot must make output editor read-only and block adoptSelectionFrom");
            m91.setSlotReadOnly(2, false);
            m91.setSlotReadOnly(0, false);
            app.processEvents();
            failures += !require(!m91.isSlotReadOnly(2) && outEd && !outEd->isReadOnly(),
                                 "Unlocking merge output slot must restore editability");
            m91.hide();
        }
    }

    if (failures == 0) std::cout << "All text merge dialog tests passed" << std::endl;
    return failures == 0 ? 0 : 1;
}
