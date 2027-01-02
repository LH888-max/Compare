#include "test_textcomparepage.h"

namespace textui_test {

void runTextEditingAndPatchTests(QApplication& app,
                                 QTemporaryDir& directory,
                                 const QString& leftPath,
                                 const QString& rightPath,
                                 bool windowFrameCaptureMode,
                                 int& failures)
{
    const QString textCaptureDir = qEnvironmentVariable("TEXT_INLINE_CAPTURE_DIR");
    const auto saveParityCapture = [&](QWidget& widget, const QString& stem) {
        return textui_test::saveParityCapture(app, widget, stem, windowFrameCaptureMode, nullptr);
    };
    const QString sectionLeftPath = directory.filePath(QStringLiteral("section-left.txt"));
    const QString sectionRightPath = directory.filePath(QStringLiteral("section-right.txt"));
    failures += !require(
        writeFile(sectionLeftPath,
                  QByteArray("same\nleft-one\nleft-two\nsame\nleft-last\n"))
            && writeFile(sectionRightPath,
                         QByteArray("same\nright-one\nright-two\nsame\nright-last\n")),
        "section copy fixtures should be written");
    TextComparePage sectionDialog(sectionLeftPath, sectionRightPath);
    sectionDialog.setWindowTitle(QStringLiteral("V3.34 差异段复制验证"));
    sectionDialog.resize(920, 680);
    sectionDialog.show();
    app.processEvents();
    QToolButton* sectionStart = sectionDialog.findChild<QToolButton*>(
        QStringLiteral("textStartButton"));
    QTableView* sectionTable = sectionDialog.findChild<QTableView*>(
        QStringLiteral("textResults"));
    QToolButton* sectionCopyRight = sectionDialog.findChild<QToolButton*>(
        QStringLiteral("textCopySectionLeftToRight"));
    QToolButton* sectionToolbarCopy = sectionDialog.findChild<QToolButton*>(
        QStringLiteral("textToolbarCopy"));
    QAction* sectionHexDetails = sectionDialog.findChild<QAction*>(
        QStringLiteral("textHexDetailsAction"));
    QAction* sectionAlignmentDetails = sectionDialog.findChild<QAction*>(
        QStringLiteral("textAlignmentDetailsAction"));
    QPlainTextEdit* sectionDetailLeft = sectionDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("textDetailLeftEdit"));
    QPlainTextEdit* sectionDetailRight = sectionDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("textDetailRightEdit"));
    QLabel* sectionStatus = sectionDialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    if (sectionStart) sectionStart->click();
    QEventLoop sectionLoop;
    QTimer sectionTimeout;
    sectionTimeout.setSingleShot(true);
    sectionTimeout.setInterval(5000);
    QTimer sectionPoll;
    sectionPoll.setInterval(20);
    QObject::connect(&sectionTimeout, &QTimer::timeout,
                     &sectionLoop, &QEventLoop::quit);
    QObject::connect(&sectionPoll, &QTimer::timeout, [&]() {
        if (sectionTable && sectionTable->model()->rowCount() == 3
            && sectionStart && sectionStart->isEnabled()) {
            sectionLoop.quit();
        }
    });
    sectionTimeout.start();
    sectionPoll.start();
    sectionLoop.exec();
    failures += !require(sectionTable && sectionTable->model()->rowCount() == 3
                         && sectionCopyRight && sectionCopyRight->isVisible()
                         && sectionCopyRight->isEnabled()
                         && sectionToolbarCopy && sectionToolbarCopy->isEnabled()
                         && sectionHexDetails && !sectionHexDetails->isChecked()
                         && sectionAlignmentDetails && !sectionAlignmentDetails->isChecked()
                         && sectionToolbarCopy->toolTip().contains(QString::fromUtf8("2 行")),
                         "two adjacent differences should form one copyable section");
    sectionAlignmentDetails->setChecked(true);
    app.processEvents();
    failures += !require(sectionDetailLeft && sectionDetailRight
                         && (sectionDetailLeft->toPlainText().contains(QChar(0x00B7))
                             || sectionDetailRight->toPlainText().contains(QChar(0x00B7))),
                         "alignment details should expose real character gaps for the current modified line");
    sectionAlignmentDetails->setChecked(false);
    app.processEvents();
    if (!textCaptureDir.isEmpty()) {
        failures += !require(saveParityCapture(
                                 sectionDialog, QStringLiteral("V3.34_TEXT_SECTION_COPY")),
                             "V3.34 section copy screenshot should be saved");
        failures += !require(saveParityCapture(
                                 sectionDialog, QStringLiteral("V3.34_TEXT_STACKED_DETAILS")),
                             "V3.34 stacked full-width details screenshot should be saved");
        sectionHexDetails->setChecked(true);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 sectionDialog, QStringLiteral("V3.34_TEXT_HEX_DETAILS")),
                             "V3.34 read-only hex details screenshot should be saved");
        sectionHexDetails->setChecked(false);
        app.processEvents();
        sectionAlignmentDetails->setChecked(true);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 sectionDialog, QStringLiteral("V3.34_TEXT_ALIGNMENT_DETAILS")),
                             "V3.34 bounded character alignment screenshot should be saved");
        sectionAlignmentDetails->setChecked(false);
        app.processEvents();
    }
    const int holdMilliseconds = qEnvironmentVariableIntValue("TEXT_UI_HOLD_MS");
    if (holdMilliseconds > 0) {
        QEventLoop holdLoop;
        QTimer::singleShot(holdMilliseconds, &holdLoop, &QEventLoop::quit);
        holdLoop.exec();
    }
    if (sectionCopyRight) sectionCopyRight->click();
    app.processEvents();
    QPlainTextEdit* sectionRightPreview = sectionDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("textRightPreview"));
    QToolButton* sectionSaveRight = sectionDialog.findChild<QToolButton*>(
        QStringLiteral("textRightPathSavePlaceholder"));
    const QString adoptedSection = QStringLiteral(
        "same\nleft-one\nleft-two\nsame\nright-last\n");
    failures += !require(sectionDialog.property("textInlineEditing").toBool()
                         && sectionRightPreview
                         && sectionRightPreview->toPlainText() == adoptedSection,
                         "one arrow action should adopt the adjacent two-line section inline without spawning a legacy popup");
    if (sectionSaveRight) sectionSaveRight->click();
    app.processEvents();
    failures += !require(readFile(sectionRightPath) == adoptedSection.toUtf8()
                         && !sectionDialog.hasUnsavedChanges()
                         && sectionTable->model()->rowCount() == 1
                         && sectionStatus
                         && sectionToolbarCopy->isEnabled(),
                         "saving the inline adopted section should update the file and keep live diff in sync");

    const QString limitedLeftPath = directory.filePath(QStringLiteral("limited-left.txt"));
    const QString limitedRightPath = directory.filePath(QStringLiteral("limited-right.txt"));
    failures += !require(writeFile(limitedLeftPath, QByteArray("left-1\nleft-2\n"))
                         && writeFile(limitedRightPath, QByteArray("right-1\nright-2\n")),
                         "limited result fixtures should be written");
    TextComparePage limitedDialog(limitedLeftPath, limitedRightPath);
    limitedDialog.resize(920, 680);
    limitedDialog.show();
    app.processEvents();
    QToolButton* limitedStart = limitedDialog.findChild<QToolButton*>(
        QStringLiteral("textStartButton"));
    QTableView* limitedTable = limitedDialog.findChild<QTableView*>(
        QStringLiteral("textResults"));
    QToolButton* limitedArrow = limitedDialog.findChild<QToolButton*>(
        QStringLiteral("textCopySectionLeftToRight"));
    QToolButton* limitedCopy = limitedDialog.findChild<QToolButton*>(
        QStringLiteral("textToolbarCopy"));
    texttask::TextSessionState limitedState = limitedDialog.sessionState();
    limitedState.options.maxDifferences = 1;
    limitedState.options.stopAfterMaxDifferences = true;
    QString limitedRestoreErr;
    failures += !require(limitedDialog.restoreSessionState(limitedState, &limitedRestoreErr),
                         "restoring partial-retention session state should succeed");
    if (limitedStart) limitedStart->click();
    QEventLoop limitedLoop;
    QTimer limitedTimeout;
    limitedTimeout.setSingleShot(true);
    limitedTimeout.setInterval(5000);
    QTimer limitedPoll;
    limitedPoll.setInterval(20);
    QObject::connect(&limitedTimeout, &QTimer::timeout,
                     &limitedLoop, &QEventLoop::quit);
    QObject::connect(&limitedPoll, &QTimer::timeout, [&]() {
        if (limitedTable && limitedTable->model()->rowCount() == 1
            && limitedStart && limitedStart->isEnabled()) {
            limitedLoop.quit();
        }
    });
    limitedTimeout.start();
    limitedPoll.start();
    limitedLoop.exec();
    failures += !require(limitedArrow && limitedArrow->isVisible()
                         && !limitedArrow->isEnabled()
                         && limitedCopy && !limitedCopy->isEnabled()
                         && limitedCopy->toolTip().contains(QString::fromUtf8("部分差异")),
                         "partial retained results should expose but disable unsafe section copying");

    const QString inlineLeftPath = directory.filePath(QStringLiteral("inline-left.xml"));
    const QString inlineRightPath = directory.filePath(QStringLiteral("inline-right.xml"));
    QString inlineLeftText;
    QString inlineRightText;
    for (int line = 1; line <= 200; ++line) {
        if (line == 100) {
            const QString prefix = QString(2200, QLatin1Char('x'));
            inlineLeftText += prefix + QString::fromUtf8("<项目  id=\"10\">相同内容</项目>\n");
            inlineRightText += prefix + QString::fromUtf8("<项目 id=\"11\">相同内容</项目>\n");
        } else {
            inlineLeftText += QStringLiteral("same line %1\n").arg(line);
            inlineRightText += QStringLiteral("same line %1\n").arg(line);
        }
    }
    failures += !require(writeFile(inlineLeftPath, inlineLeftText.toUtf8())
                         && writeFile(inlineRightPath, inlineRightText.toUtf8()),
                         "long Chinese XML fixtures should be written");
    TextComparePage inlineDialog(inlineLeftPath, inlineRightPath);
    inlineDialog.resize(760, 480);
    QPalette darkPalette = inlineDialog.palette();
    darkPalette.setColor(QPalette::Base, QColor(32, 32, 32));
    darkPalette.setColor(QPalette::Text, Qt::white);
    inlineDialog.setPalette(darkPalette);
    inlineDialog.show();
    app.processEvents();
    QCheckBox* inlineIgnoreWhitespace = inlineDialog.findChild<QCheckBox*>(
        QStringLiteral("textIgnoreWhitespace"));
    QToolButton* inlineStart = inlineDialog.findChild<QToolButton*>(
        QStringLiteral("textStartButton"));
    QToolButton* inlineFilterAll = inlineDialog.findChild<QToolButton*>(
        QStringLiteral("textFilterAll"));
    QPlainTextEdit* inlineLeftPreview = inlineDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("textLeftPreview"));
    QPlainTextEdit* inlineRightPreview = inlineDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("textRightPreview"));
    QTableView* inlineTable = inlineDialog.findChild<QTableView*>(
        QStringLiteral("textResults"));
    QLabel* inlineDetail = inlineDialog.findChild<QLabel*>(
        QStringLiteral("textDifferenceDetail"));
    QAction* inlineHexDetails = inlineDialog.findChild<QAction*>(
        QStringLiteral("textHexDetailsAction"));
    QPlainTextEdit* inlineDetailLeft = inlineDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("textDetailLeftEdit"));
    QPushButton* inlineEditModeButton = inlineDialog.findChild<QPushButton*>(
        QStringLiteral("textEditButton"));
    QToolButton* inlineLeftSave = inlineDialog.findChild<QToolButton*>(
        QStringLiteral("textLeftPathSavePlaceholder"));
    QToolButton* inlineRightSave = inlineDialog.findChild<QToolButton*>(
        QStringLiteral("textRightPathSavePlaceholder"));
    QToolButton* inlineNextDifference = inlineDialog.findChild<QToolButton*>(
        QStringLiteral("textNextDifference"));
    QLabel* inlineStatus = inlineDialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    QLabel* inlineEditMode = inlineDialog.findChild<QLabel*>(QStringLiteral("textEditMode"));
    if (inlineIgnoreWhitespace) inlineIgnoreWhitespace->setChecked(true);
    if (inlineStart) inlineStart->click();
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(5000);
    timeout.start();
    QEventLoop inlineLoop;
    QTimer inlinePoll;
    inlinePoll.setInterval(20);
    QObject::connect(&timeout, &QTimer::timeout, &inlineLoop, &QEventLoop::quit);
    QObject::connect(&inlinePoll, &QTimer::timeout, [&]() {
        if (inlineTable && inlineTable->model()->rowCount() == 1
            && inlineStart && inlineStart->isEnabled()) {
            inlineLoop.quit();
        }
    });
    inlinePoll.start();
    inlineLoop.exec();

    const bool darkInlinePalette = qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const apptheme::Tokens inlineTk = apptheme::tokens(darkInlinePalette);
    const QColor expectedInlineBg = darkInlinePalette
        ? apptheme::diffColor(apptheme::DiffColorRole::Different, true)
        : apptheme::blendOver(QColor(inlineTk.danger.red(), inlineTk.danger.green(), inlineTk.danger.blue(), 46), inlineTk.surface);
    const QColor expectedInlineFg = inlineTk.dangerText;
    bool leftCharacterHighlight = false;
    bool rightCharacterHighlight = false;
    if (inlineLeftPreview && inlineRightPreview) {
        for (const QTextEdit::ExtraSelection& selection : inlineLeftPreview->extraSelections()) {
            leftCharacterHighlight = leftCharacterHighlight
                || (selection.cursor.selectedText() == QStringLiteral("0")
                    && selection.format.background().color() == expectedInlineBg
                    && selection.format.foreground().color() == expectedInlineFg);
        }
        for (const QTextEdit::ExtraSelection& selection : inlineRightPreview->extraSelections()) {
            rightCharacterHighlight = rightCharacterHighlight
                || (selection.cursor.selectedText() == QStringLiteral("1")
                    && selection.format.background().color() == expectedInlineBg
                    && selection.format.foreground().color() == expectedInlineFg);
        }
    }
    failures += !require(inlineTable && inlineTable->model()->rowCount() == 1
                          && leftCharacterHighlight && rightCharacterHighlight
                          && inlineDetail && !inlineDetail->isVisible()
                          && inlineDetail->text().contains(QString::fromUtf8("当前行内差异：1 段"))
                          && inlineDetail->text().contains(QString::fromUtf8("A 列"))
                          && inlineDetail->text().contains(QString::fromUtf8("B 列"))
                          && inlineLeftPreview->horizontalScrollBar()->value() > 0
                          && inlineRightPreview->horizontalScrollBar()->value() > 0,
                         "dark Chinese XML preview should reveal the changed character and bounded detail");
    if (inlineHexDetails) inlineHexDetails->setChecked(true);
    app.processEvents();
    failures += !require(inlineHexDetails && inlineHexDetails->isChecked()
                         && inlineDetailLeft
                         && inlineDetailLeft->toPlainText().contains(QStringLiteral("78 78 78"))
                         && inlineDetailLeft->toPlainText().contains(QStringLiteral("(+"))
                         && inlineDetailLeft->toPlainText().size() < 6400,
                         "hex details should cap long retained lines instead of expanding with input length");

    if (!textCaptureDir.isEmpty()) {
        failures += !require(inlineDialog.grab().save(
                                 textCaptureDir + QStringLiteral("/V3.34_TEXT_INLINE_DIFF.png")),
                             "inline difference screenshot should be saved");
    }

    if (inlineFilterAll) inlineFilterAll->click();
    app.processEvents();
    if (inlineLeftPreview && inlineRightPreview) {
        QScrollBar* leftHorizontal = inlineLeftPreview->horizontalScrollBar();
        QScrollBar* rightHorizontal = inlineRightPreview->horizontalScrollBar();
        QScrollBar* leftVertical = inlineLeftPreview->verticalScrollBar();
        QScrollBar* rightVertical = inlineRightPreview->verticalScrollBar();
        leftHorizontal->setValue(leftHorizontal->maximum() / 3);
        leftVertical->setValue(leftVertical->maximum() / 4);
        app.processEvents();
        const bool leftDrivesRight = leftHorizontal->maximum() > 0
            && leftVertical->maximum() > 0
            && rightHorizontal->value() == qMin(leftHorizontal->value(), rightHorizontal->maximum())
            && qAbs(rightVertical->value() * leftVertical->maximum()
                    - leftVertical->value() * rightVertical->maximum())
                <= qMax(1, leftVertical->maximum());
        rightHorizontal->setValue(rightHorizontal->maximum() * 2 / 3);
        rightVertical->setValue(rightVertical->maximum() * 3 / 4);
        app.processEvents();
        const bool rightDrivesLeft =
            leftHorizontal->value() == qMin(rightHorizontal->value(), leftHorizontal->maximum())
            && qAbs(leftVertical->value() * rightVertical->maximum()
                    - rightVertical->value() * leftVertical->maximum())
                <= qMax(1, rightVertical->maximum());
        failures += !require(inlineFilterAll && inlineFilterAll->isChecked()
                             && leftDrivesRight && rightDrivesLeft,
                             "both text panes should synchronize horizontal and vertical scrolling");
    }

    if (inlineEditModeButton) inlineEditModeButton->click();
    app.processEvents();
    failures += !require(inlineEditModeButton
                         && inlineDialog.property("textInlineEditing").toBool()
                         && inlineLeftPreview && !inlineLeftPreview->isReadOnly()
                         && inlineRightPreview && !inlineRightPreview->isReadOnly()
                         && inlineLeftPreview->toPlainText() == inlineLeftText
                         && inlineRightPreview->toPlainText() == inlineRightText
                         && inlineFilterAll && inlineFilterAll->isChecked()
                         && inlineFilterAll->isEnabled()
                         && inlineLeftSave && !inlineLeftSave->isEnabled()
                         && inlineRightSave && !inlineRightSave->isEnabled()
                         && inlineEditMode
                         && inlineEditMode->text().contains(QString::fromUtf8("编辑")),
                         "main text panes should switch from aligned read-only preview to raw editable files");

    const QString inlineAddedText = QString::fromUtf8("主窗格未保存修改");
    if (inlineLeftPreview) {
        inlineLeftPreview->moveCursor(QTextCursor::End);
        inlineLeftPreview->insertPlainText(inlineAddedText);
    }
    app.processEvents();
    const texttask::TextSessionState dirtySnapshot = inlineDialog.sessionState();
    failures += !require(inlineLeftSave && inlineLeftSave->isEnabled()
                         && inlineRightSave && !inlineRightSave->isEnabled()
                         && inlineNextDifference && !inlineNextDifference->isEnabled()
                         && dirtySnapshot.dirty
                         && inlineStatus
                         && inlineStatus->text().contains(QString::fromUtf8("旧差异导航已失效"))
                         && inlineEditMode->text().contains(QString::fromUtf8("左未保存")),
                         "typing in the main pane should immediately invalidate navigation and expose side-specific dirty state");

    QEventLoop inlineRecompareLoop;
    QTimer inlineRecompareTimeout;
    inlineRecompareTimeout.setSingleShot(true);
    inlineRecompareTimeout.setInterval(3000);
    QTimer inlineRecomparePoll;
    inlineRecomparePoll.setInterval(20);
    QObject::connect(&inlineRecompareTimeout, &QTimer::timeout,
                     &inlineRecompareLoop, &QEventLoop::quit);
    QObject::connect(&inlineRecomparePoll, &QTimer::timeout, [&]() {
        if (inlineStatus
            && inlineStatus->text().contains(QString::fromUtf8("动态重比较完成"))) {
            inlineRecompareLoop.quit();
        }
    });
    inlineRecompareTimeout.start();
    inlineRecomparePoll.start();
    inlineRecompareLoop.exec();
    failures += !require(inlineStatus
                         && inlineStatus->text().contains(QString::fromUtf8("动态重比较完成"))
                         && inlineNextDifference && inlineNextDifference->isEnabled(),
                         "main-pane debounce should rebuild differences from current unsaved content");

#ifdef Q_OS_WIN
    const QByteArray beforeSave = readFile(inlineLeftPath);
    const HANDLE saveLock = CreateFileW(
        reinterpret_cast<LPCWSTR>(inlineLeftPath.utf16()), GENERIC_READ, FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (!require(saveLock != INVALID_HANDLE_VALUE && inlineLeftSave && inlineLeftPreview,
                 "the save retry fixture requires a shared reader and an edited page")) {
        if (saveLock != INVALID_HANDLE_VALUE) CloseHandle(saveLock);
        ++failures;
        return;
    }
    QString saveError;
    QTimer::singleShot(0, &inlineDialog, [&] {
        if (auto* box = inlineDialog.findChild<QMessageBox*>()) {
            saveError = box->text();
            box->accept();
        }
    });
    inlineLeftSave->click();
    app.processEvents();
    CloseHandle(saveLock);
    failures += !require(saveError.contains(QStringLiteral("保存"))
                         && !saveError.contains(QFileInfo(inlineLeftPath).absolutePath())
                         && !saveError.contains(QDir::toNativeSeparators(inlineLeftPath))
                         && inlineLeftPreview->document()->isModified() && inlineLeftSave->isEnabled()
                         && readFile(inlineLeftPath) == beforeSave,
                         "a denied replacement should keep the original file, edits and Chinese retry diagnostic");
#endif
    if (inlineLeftSave) inlineLeftSave->click();
    app.processEvents();
    failures += !require(inlineLeftPreview && !inlineLeftPreview->document()->isModified()
                         && inlineLeftSave && !inlineLeftSave->isEnabled()
                         && inlineEditMode->text() == QString::fromUtf8("实时编辑")
                         && QString::fromUtf8(readFile(inlineLeftPath))
                             == inlineLeftText + inlineAddedText,
                         "main-pane save should atomically persist only the modified side");

    // F1a-1: Clipboard / in-memory buffer comparison, swap, case rule toggle, save-as, and file+clipboard hybrid
    {
        const QString emptyPath;
        TextComparePage clipDialog(emptyPath, emptyPath);
        clipDialog.show();
        app.processEvents();
        auto* clipLeft = clipDialog.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* clipRight = clipDialog.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        auto* clipState = clipDialog.findChild<QLabel*>(QStringLiteral("textComparisonState"));
        auto* clipLeftMeta = clipDialog.findChild<QLabel*>(QStringLiteral("textLeftMetadata"));
        auto* clipRightMeta = clipDialog.findChild<QLabel*>(QStringLiteral("textRightMetadata"));
        auto* clipLeftSave = clipDialog.findChild<QToolButton*>(QStringLiteral("textLeftPathSavePlaceholder"));
        auto* clipIgnoreCase = clipDialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreCase"));
        auto* clipSwap = clipDialog.findChild<QAction*>(QStringLiteral("textSwapAction"));
        auto* clipPasteLeft = clipDialog.findChild<QAction*>(QStringLiteral("textPasteLeftAction"));
        auto* clipPasteRight = clipDialog.findChild<QAction*>(QStringLiteral("textPasteRightAction"));
        auto* clipSmart = clipDialog.findChild<QAction*>(QStringLiteral("textCompareClipboardAction"));

        const bool loadedLeft = clipDialog.setBufferText(
            false, QStringLiteral("Alpha\nBeta\n"), true);
        const bool loadedRight = clipDialog.setBufferText(
            true, QStringLiteral("alpha\nBeta\n"), true);
        app.processEvents();
        failures += !require(loadedLeft && loadedRight
                             && clipDialog.property("textClipboardMode").toBool()
                             && clipDialog.property("textInlineEditing").toBool()
                             && clipPasteLeft && clipPasteRight && clipSmart
                             && clipLeft && !clipLeft->isReadOnly()
                             && clipRight && !clipRight->isReadOnly()
                             && clipLeftMeta && clipLeftMeta->text().contains(QString::fromUtf8("剪贴板"))
                             && clipRightMeta && clipRightMeta->text().contains(QString::fromUtf8("剪贴板"))
                             && clipState && clipState->text().contains(QString::fromUtf8("差异"))
                             && clipLeftSave && clipLeftSave->isEnabled(),
                             "clipboard buffer compare should enter editable mode, detect differences, and enable save-as");

        if (clipIgnoreCase) clipIgnoreCase->setChecked(true);
        app.processEvents();
        failures += !require(clipState && clipState->text() == QString::fromUtf8("仅次要差异"),
                             "toggling ignore-case in clipboard mode should immediately recompare as minor-only");

        if (clipIgnoreCase) clipIgnoreCase->setChecked(false);
        app.processEvents();
        if (clipSwap) clipSwap->trigger();
        app.processEvents();
        failures += !require(clipLeft && clipRight
                             && clipLeft->toPlainText() == QStringLiteral("alpha\nBeta\n")
                             && clipRight->toPlainText() == QStringLiteral("Alpha\nBeta\n")
                             && clipState && clipState->text().contains(QString::fromUtf8("差异")),
                             "swapping in clipboard mode should swap both in-memory buffers and recompare");

        const QString savedClipPath = directory.filePath(QStringLiteral("clipboard_saved_left.txt"));
        const bool savedClip = clipDialog.saveInlineTo(false, savedClipPath);
        app.processEvents();
        failures += !require(savedClip
                             && QString::fromUtf8(readFile(savedClipPath))
                                 == QStringLiteral("alpha\nBeta\n")
                             && clipDialog.inputPath(false) == savedClipPath,
                             "saving a clipboard buffer to a path should write atomically and bind the path");

        // Hybrid: real file on left + clipboard text on right
        TextComparePage hybridDialog(savedClipPath, emptyPath);
        hybridDialog.show();
        app.processEvents();
        const bool hybridOk = hybridDialog.setBufferText(
            true, QStringLiteral("alpha\nGamma\n"), true);
        app.processEvents();
        auto* hybridLeft = hybridDialog.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* hybridRight = hybridDialog.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        auto* hybridState = hybridDialog.findChild<QLabel*>(QStringLiteral("textComparisonState"));
        failures += !require(hybridOk && hybridLeft && hybridRight && hybridState
                             && hybridLeft->toPlainText() == QStringLiteral("alpha\nBeta\n")
                             && hybridRight->toPlainText() == QStringLiteral("alpha\nGamma\n")
                             && hybridState->text().contains(QString::fromUtf8("差异")),
                             "hybrid file-plus-clipboard comparison should load the disk file alongside the clipboard text");

        // F1a-2: Alignment options UI + session state round-trip (without removed skewSpin engine knob)
        auto* alignCombo = clipDialog.findChild<QComboBox*>(QStringLiteral("textAlignMode"));
        auto* closeCheck = clipDialog.findChild<QCheckBox*>(QStringLiteral("textUseCloseness"));
        auto* neverCheck = clipDialog.findChild<QCheckBox*>(QStringLiteral("textNeverAlignDiffs"));
        failures += !require(alignCombo && alignCombo->count() == 5
                             && clipDialog.findChild<QSpinBox*>(QStringLiteral("textSkewTolerance")) == nullptr
                             && closeCheck && closeCheck->isChecked()
                             && neverCheck && !neverCheck->isChecked(),
                             "alignment rule controls should be present with expected defaults");
        if (alignCombo) alignCombo->setCurrentIndex(2); // Patience
        if (neverCheck) neverCheck->setChecked(true);
        app.processEvents();
        const texttask::TextSessionState alignState = clipDialog.sessionState();
        failures += !require(alignState.options.alignMode == textcompare::AlignMode::Patience
                             && alignState.options.neverAlignDiffs,
                             "sessionState should capture alignment mode and neverAlignDiffs");

        TextComparePage restoredAlign(emptyPath, emptyPath);
        QString restoreErr;
        const bool restoredOk = restoredAlign.restoreSessionState(alignState, &restoreErr);
        const texttask::TextSessionState restoredState = restoredAlign.sessionState();
        failures += !require(restoredOk
                             && restoredState.options.alignMode == textcompare::AlignMode::Patience
                             && restoredState.options.neverAlignDiffs,
                             "restoreSessionState should round-trip alignment rule controls");

        // F1a-3: Granular whitespace/EOL/comments/regex controls + minor difference filter toggle
        TextComparePage minorDialog(emptyPath, emptyPath);
        minorDialog.show();
        app.processEvents();
        auto* leadCheck = minorDialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreLeadWs"));
        auto* innerCheck = minorDialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreInnerWs"));
        auto* trailCheck = minorDialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreTrailWs"));
        auto* eolCheck = minorDialog.findChild<QCheckBox*>(QStringLiteral("textCompareEol"));
        auto* commentCheck = minorDialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreComments"));
        auto* orphanCheck = minorDialog.findChild<QCheckBox*>(QStringLiteral("textOrphansImportant"));
        auto* regexEdit = minorDialog.findChild<QLineEdit*>(QStringLiteral("textIgnoreRegex"));
        auto* minorBtn = minorDialog.findChild<QToolButton*>(QStringLiteral("textFilterMinor"));
        auto* minorState = minorDialog.findChild<QLabel*>(QStringLiteral("textComparisonState"));

        failures += !require(leadCheck && innerCheck && trailCheck && eolCheck
                             && commentCheck && orphanCheck && regexEdit && minorBtn && minorState
                             && minorBtn->isEnabled() && minorBtn->isCheckable() && !minorBtn->isChecked()
                             && orphanCheck->isChecked(),
                             "F1a-3 granular rules controls and minor toggle should exist with hideMinor OFF by default");

        minorDialog.setBufferText(
            false, QStringLiteral("2026-12-01 int x = 1; // old\n"), true);
        minorDialog.setBufferText(
            true, QStringLiteral("2026-12-02 int x = 1; // new\n"), true);
        if (commentCheck) commentCheck->setChecked(true);
        if (regexEdit) {
            regexEdit->setText(QStringLiteral("\\d{4}-\\d{2}-\\d{2}"));
            QMetaObject::invokeMethod(regexEdit, "editingFinished");
        }
        app.processEvents();
        failures += !require(minorState && minorState->text() == QString::fromUtf8("仅次要差异"),
                             "default unchecked minor filter should reveal unimportant differences as minor-only");

        if (minorBtn) minorBtn->setChecked(true);
        app.processEvents();
        failures += !require(minorState && minorState->text() == QString::fromUtf8("相同"),
                             "checking minor filter should treat comments + regex differences as equal");

        if (minorBtn) minorBtn->setChecked(false);
        app.processEvents();
        failures += !require(minorState && minorState->text() == QString::fromUtf8("仅次要差异"),
                             "unchecking minor filter should reveal unimportant differences again");

        const texttask::TextSessionState minorSession = minorDialog.sessionState();
        TextComparePage minorRestored(emptyPath, emptyPath);
        QString minorErr;
        const bool minorRestoredOk = minorRestored.restoreSessionState(minorSession, &minorErr);
        const texttask::TextSessionState minorRoundTrip = minorRestored.sessionState();
        failures += !require(minorRestoredOk
                             && minorRoundTrip.options.ignoreComments
                             && !minorRoundTrip.options.hideMinor
                             && minorRoundTrip.options.ignorePatterns.size() == 1
                             && minorRoundTrip.options.ignorePatterns.first()
                                 == QStringLiteral("\\d{4}-\\d{2}-\\d{2}"),
                             "sessionState should round-trip F1a-3 comment, regex, and hideMinor rules");

        // v8.0.1 Batch 3: BC5 visual TextImportanceRulesPanel (unimportant rules table + Find->Replace table)
        auto* addRepBtn = minorDialog.findChild<QPushButton*>(QStringLiteral("textAddReplacementButton"));
        auto* repTable = minorDialog.findChild<QTableView*>(QStringLiteral("textReplacementsTable"));
        auto* repBacking = minorDialog.findChild<QLineEdit*>(QStringLiteral("textReplacementRules"));
        auto* unimpTable = minorDialog.findChild<QTableView*>(QStringLiteral("textUnimportantRulesTable"));
        failures += !require(addRepBtn && repTable && repBacking && unimpTable
                             && unimpTable->model() && unimpTable->model()->rowCount() == 1
                             && unimpTable->model()->index(0, 1).data().toString()
                                 == QStringLiteral("\\d{4}-\\d{2}-\\d{2}"),
                             "BC5 visual unimportant rules table should sync from backing regex");
        if (addRepBtn && repTable && repTable->model() && repBacking) {
            addRepBtn->click();
            app.processEvents();
            QAbstractItemModel* repModel = repTable->model();
            repModel->setData(repModel->index(0, 1), QStringLiteral("v1_api"));
            repModel->setData(repModel->index(0, 2), QStringLiteral("v2_api"));
            app.processEvents();
            failures += !require(repBacking->text() == QStringLiteral("v1_api=>v2_api")
                                 && minorDialog.sessionState().options.replacementRules
                                     == QStringList{QStringLiteral("v1_api=>v2_api")},
                                 "BC5 visual Find->Replace table should sync cleanly to replacementRules");
        }
    }

    // V5.5-U3a + v6.1.0-4: Multi-language syntax detection (including YAML, Shell, PowerShell, CMake, Plain)
    failures += !require(TextSyntaxHighlighter::detectLang(QStringLiteral("main.cpp")) == SyntaxLang::Cpp
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("app.ts")) == SyntaxLang::Js
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("script.py")) == SyntaxLang::Python
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("data.json")) == SyntaxLang::Json
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("page.html")) == SyntaxLang::Xml
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("README.md")) == SyntaxLang::Markdown
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("config.yaml")) == SyntaxLang::Yaml
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("settings.ini")) == SyntaxLang::Ini
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("deploy.sh")) == SyntaxLang::Shell
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("build.ps1")) == SyntaxLang::PowerShell
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("CMakeLists.txt")) == SyntaxLang::CMake
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("query.sql")) == SyntaxLang::Sql
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("unit1.pas")) == SyntaxLang::Pascal
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("readme.txt")) == SyntaxLang::Plain,
                         "multi-language syntax highlighter should detect all languages cleanly");

    // v6.1.0-4: TextFindBar right-pane focus, true file line number, whole-word, dual-side match count,
    // intra-line multi-char diff navigation, and JSON structured badge + normalized export
    {
        const QString fLeft = directory.filePath(QStringLiteral("v614_left.txt"));
        const QString fRight = directory.filePath(QStringLiteral("v614_right.txt"));
        writeFile(fLeft,
                  "alpha\n"
                  "only-left-1\n"
                  "only-left-2\n"
                  "foo bar foo baz\n"
                  "wording word wordy\n");
        writeFile(fRight,
                  "alpha\n"
                  "foo QUX foo ZZZ\n"
                  "wording word wordy\n"
                  "rightToken target\n");

        TextComparePage fDlg(fLeft, fRight);
        fDlg.resize(1000, 650);
        fDlg.show();
        app.processEvents();
        auto* startBtn = fDlg.findChild<QToolButton*>(QStringLiteral("textStartButton"));
        if (startBtn) startBtn->click();
        failures += !require(QTest::qWaitFor([&fDlg]() { return !fDlg.isComparisonRunning(); }, 5000),
                             "TextFindBar fixture comparison should finish");
        app.processEvents();

        auto* rPrev = fDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        auto* findBar = fDlg.findChild<TextFindBar*>(QStringLiteral("textFindBar"));
        auto* findEdit = fDlg.findChild<QLineEdit*>(QStringLiteral("textFindEdit"));
        auto* findNextBtn = fDlg.findChild<QToolButton*>(QStringLiteral("textFindNextButton"));
        auto* findWhole = fDlg.findChild<QAbstractButton*>(QStringLiteral("textFindWholeWord"));
        auto* findScope = fDlg.findChild<QComboBox*>(QStringLiteral("textFindScope"));
        auto* findStatus = fDlg.findChild<QLabel*>(QStringLiteral("textFindStatus"));
        failures += !require(rPrev && findBar && findEdit && findNextBtn && findWhole && findScope && findStatus,
                             "TextFindBar controls should exist with expected objectNames");

        // 1. Focus right pane, open find bar, verify right pane is targeted & true file line number reported (line 4, not display row 6!)
        rPrev->setFocus();
        app.processEvents();
        findBar->open(false);
        findEdit->setText(QStringLiteral("rightToken"));
        findNextBtn->click();
        app.processEvents();
        failures += !require(findStatus->text().contains(QStringLiteral("1 / 1"))
                             && findStatus->text().contains(QStringLiteral("右"))
                             && findStatus->text().contains(QStringLiteral("第 4 行")),
                             "TextFindBar should preserve right-pane focus and report true file line number");

        // 2. Whole-word + dual-side match count
        findWhole->setChecked(true);
        findScope->setCurrentIndex(findScope->findData(static_cast<int>(TextFindBar::Scope::BothPanes)));
        findEdit->setText(QStringLiteral("word"));
        findNextBtn->click();
        app.processEvents();
        failures += !require(findStatus->text().contains(QStringLiteral("/ 2")),
                             "Whole-word dual-side search should match exactly 2 standalone 'word' tokens across both panes");

        // 3. Intra-line multi-char diff navigation on modified line ("foo bar foo baz" vs "foo QUX foo ZZZ")
        auto* nextDiffAct = fDlg.findChild<QAction*>(QStringLiteral("textNextDifferenceAction"));
        auto* nextInlineBtn = fDlg.findChild<QToolButton*>(QStringLiteral("textNextInlineDiffButton"));
        auto* inlinePosLbl = fDlg.findChild<QLabel*>(QStringLiteral("textInlineDiffPosLabel"));
        // Jump to the modified row (index 2: line 4 vs line 2)
        for (int tries = 0; tries < 5 && fDlg.inlineSegmentCount() < 2; ++tries) {
            if (nextDiffAct) nextDiffAct->trigger();
            app.processEvents();
        }
        const int segCount = fDlg.inlineSegmentCount();
        const int beforeSeg = fDlg.currentInlineSegmentIndex();
        if (nextInlineBtn) nextInlineBtn->click();
        app.processEvents();
        const int afterSeg = fDlg.currentInlineSegmentIndex();
        failures += !require(segCount >= 2 && beforeSeg == 0 && afterSeg == 1
                             && inlinePosLbl && inlinePosLbl->text().contains(QStringLiteral("2 /")),
                             "Intra-line navigation should step between multiple char diffs on the same line");

        // 4. JSON structured badge & one-click normalized export
        const QString jsonL = directory.filePath(QStringLiteral("norm_left.json"));
        const QString jsonR = directory.filePath(QStringLiteral("norm_right.json"));
        writeFile(jsonL, "{\"b\":2,\"a\":1}");
        writeFile(jsonR, "{\"a\":1,\"b\":3}");
        TextComparePage jDlg(jsonL, jsonR);
        jDlg.resize(1000, 650);
        jDlg.show();
        auto* structCombo = jDlg.findChild<QComboBox*>(QStringLiteral("textStructuredFormatCombo"));
        if (structCombo) {
            structCombo->setCurrentIndex(structCombo->findData(static_cast<int>(textcompare::StructuredFormat::Json)));
        }
        auto* jStart = jDlg.findChild<QToolButton*>(QStringLiteral("textStartButton"));
        if (jStart) jStart->click();
        failures += !require(QTest::qWaitFor([&jDlg]() { return !jDlg.isComparisonRunning(); }, 5000),
                             "Structured JSON comparison should finish");
        app.processEvents();
        auto* badge = jDlg.findChild<QLabel*>(QStringLiteral("textStructuredBadge"));
        auto* exportNormBtn = jDlg.findChild<QPushButton*>(QStringLiteral("textExportNormalizedButton"));
        const QString outL = directory.filePath(QStringLiteral("exported_left.json"));
        const QString outR = directory.filePath(QStringLiteral("exported_right.json"));
        QString exportErr;
        const bool exported = jDlg.exportNormalizedFiles(outL, outR, &exportErr);
        QFile fOutL(outL);
        const bool openedOut = fOutL.open(QIODevice::ReadOnly);
        const QString outLText = openedOut ? QString::fromUtf8(fOutL.readAll()) : QString();
        failures += !require(badge && badge->isVisible() && badge->text().contains(QStringLiteral("JSON"))
                             && exportNormBtn && exportNormBtn->isEnabled()
                             && exported && openedOut && outLText.indexOf(QStringLiteral("\"a\"")) < outLText.indexOf(QStringLiteral("\"b\"")),
                             "Structured JSON comparison should display badge and export canonicalized files");
    }

    // v6.0.1 regression: Ctrl+Wheel font zoom must work even under global QSS stylesheet
    {
        app.setStyleSheet(apptheme::buildStyleSheet(false));
        TextComparePage zoomDlg(leftPath, rightPath);
        zoomDlg.resize(900, 600);
        zoomDlg.show();
        app.processEvents();
        auto* leftP = zoomDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* rightP = zoomDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        const int beforePt = leftP ? leftP->font().pointSize() : -1;
        if (leftP && leftP->viewport()) {
            QWheelEvent wheelUp(QPointF(20, 20), QPointF(20, 20), QPoint(0, 0), QPoint(0, 120),
                                Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(leftP->viewport(), &wheelUp);
            app.processEvents();
        }
        const int afterPt = leftP ? leftP->font().pointSize() : -1;
        const int rightAfterPt = rightP ? rightP->font().pointSize() : -1;
        failures += !require(leftP && rightP && beforePt > 0
                             && afterPt == beforePt + 1
                             && rightAfterPt == afterPt,
                             "Ctrl+Wheel zoom should increase font pointSize in sync on both panes under global QSS");
    }

    // v6.2.0-1: Aligned live editing (placeholders, hatching, cursor skip, boundary guard,
    // 300ms async recompare without cursor yank, filter views, hunk adopt + Ctrl+Z/Y + lossless GB18030+CRLF save)
    {
        const QString alLeftPath = directory.filePath(QStringLiteral("v620_align_left.txt"));
        const QString alRightPath = directory.filePath(QStringLiteral("v620_align_right.txt"));
        const QString alLeftContent = QString::fromUtf8(
            "中文首行\r\nins-1\r\nins-2\r\n中文中行\r\nins-3\r\n中文尾行\r\n");
        const QString alRightContent = QString::fromUtf8(
            "中文首行\r\n中文中行\r\n中文尾行\r\n");
        const QByteArray gbLeftBytes = textcodec::encodeText(
            alLeftContent, textcodec::Encoding::Gb18030, false, QByteArrayLiteral("\r\n"));
        const QByteArray gbRightBytes = textcodec::encodeText(
            alRightContent, textcodec::Encoding::Gb18030, false, QByteArrayLiteral("\r\n"));
        failures += !require(
            !gbLeftBytes.isEmpty() && !gbRightBytes.isEmpty()
                && writeFile(alLeftPath, gbLeftBytes)
                && writeFile(alRightPath, gbRightBytes),
            "v6.2.0-1 GB18030+CRLF aligned fixtures should encode and write cleanly");

        TextComparePage alDlg(alLeftPath, alRightPath);
        alDlg.resize(1040, 680);
        alDlg.show();
        app.processEvents();
        auto* alStart = alDlg.findChild<QToolButton*>(QStringLiteral("textStartButton"));
        auto* alEditBtn = alDlg.findChild<QPushButton*>(QStringLiteral("textEditButton"));
        auto* alLeft = alDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* alRight = alDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        auto* alFilterAll = alDlg.findChild<QToolButton*>(QStringLiteral("textFilterAll"));
        auto* alFilterDiff = alDlg.findChild<QToolButton*>(QStringLiteral("textFilterDifferences"));
        auto* alFilterSame = alDlg.findChild<QToolButton*>(QStringLiteral("textFilterSame"));
        auto* alFilterCtx = alDlg.findChild<QToolButton*>(QStringLiteral("textFilterContext"));
        auto* alCopyRightAct = alDlg.findChild<QAction*>(QStringLiteral("textCopySectionToRightAction"));
        auto* alRightSave = alDlg.findChild<QToolButton*>(QStringLiteral("textRightPathSavePlaceholder"));
        auto* alStatus = alDlg.findChild<QLabel*>(QStringLiteral("textStatus"));
        auto* alState = alDlg.findChild<QLabel*>(QStringLiteral("textComparisonState"));
        failures += !require(alStart && alEditBtn && alLeft && alRight && alFilterAll
                             && alFilterDiff && alFilterSame && alFilterCtx
                             && alCopyRightAct && alRightSave && alStatus && alState,
                             "v6.2.0-1 aligned dialog controls should exist");

        if (alStart) alStart->click();
        failures += !require(QTest::qWaitFor([&alDlg]() { return !alDlg.isComparisonRunning(); }, 5000),
                             "v6.2.0-1 aligned comparison should finish");
        app.processEvents();

        auto hasHatchAtBlock = [](QPlainTextEdit* ed, int blk) {
            if (!ed) return false;
            for (const QTextEdit::ExtraSelection& s : ed->extraSelections()) {
                if (s.cursor.blockNumber() == blk
                    && s.format.background().style() == Qt::BDiagPattern) {
                    return true;
                }
            }
            return false;
        };

        if (alEditBtn) alEditBtn->click();
        app.processEvents();
        failures += !require(
            alDlg.property("textInlineEditing").toBool()
                && !alLeft->isReadOnly() && !alRight->isReadOnly()
                && alLeft->document()->blockCount() == 7
                && alRight->document()->blockCount() == 7
                && hasHatchAtBlock(alRight, 1) && hasHatchAtBlock(alRight, 2)
                && hasHatchAtBlock(alRight, 4)
                && alFilterAll->isEnabled() && alFilterDiff->isEnabled()
                && alFilterSame->isEnabled() && alFilterCtx->isEnabled()
                && alCopyRightAct->isEnabled(),
            "entering inline edit must preserve alignment, placeholder hatching, filter views, and hunk copy");

        // Cursor skips placeholder rows 1..2 on Down and back to 0 on Up
        alRight->setFocus();
        alRight->setTextCursor(QTextCursor(alRight->document()->findBlockByNumber(0)));
        app.processEvents();
        QTest::keyClick(alRight, Qt::Key_Down);
        app.processEvents();
        const int afterDownBlock = alRight->textCursor().blockNumber();
        QTest::keyClick(alRight, Qt::Key_Up);
        app.processEvents();
        const int afterUpBlock = alRight->textCursor().blockNumber();
        failures += !require(afterDownBlock == 3 && afterUpBlock == 0,
                             "arrow keys should skip over virtual alignment placeholder rows");

        // Boundary Backspace at row 3 col 0 and Delete at row 0 end must be blocked
        alRight->setTextCursor(QTextCursor(alRight->document()->findBlockByNumber(3)));
        QTest::keyClick(alRight, Qt::Key_Backspace);
        app.processEvents();
        const bool backspaceBlocked = alRight->document()->blockCount() == 7
            && alStatus->text().contains(QString::fromUtf8("占位行"));
        QTextCursor endOfRow0(alRight->document()->findBlockByNumber(0));
        endOfRow0.movePosition(QTextCursor::EndOfBlock);
        alRight->setTextCursor(endOfRow0);
        QTest::keyClick(alRight, Qt::Key_Delete);
        app.processEvents();
        const bool deleteBlocked = alRight->document()->blockCount() == 7
            && alStatus->text().contains(QString::fromUtf8("占位行"));
        failures += !require(backspaceBlocked && deleteBlocked,
                             "Backspace and Delete across placeholder boundaries must be blocked cleanly");

        // Live typing on Left row 5 + debounce recompare without hatching flicker or cursor yank
        auto* alTimer = alDlg.findChild<QTimer*>(QStringLiteral("textInlineRecompareTimer"));
        int timerFiredCount = 0;
        if (alTimer) {
            QObject::connect(alTimer, &QTimer::timeout, [&timerFiredCount]() { ++timerFiredCount; });
        }
        alLeft->setFocus();
        QTextCursor leftTail(alLeft->document()->findBlockByNumber(5));
        leftTail.movePosition(QTextCursor::EndOfBlock);
        alLeft->setTextCursor(leftTail);
        QTest::keyClicks(alLeft, QStringLiteral("!"));
        app.processEvents();
        const bool timerArmedAfterType = alTimer && alTimer->isActive();
        const QString typedLine = alLeft->document()->findBlockByNumber(5).text();
        const bool hatchKeptWhileDebouncing = hasHatchAtBlock(alRight, 1) && hasHatchAtBlock(alRight, 4);
        QEventLoop alDebounceLoop;
        QTimer alDebounceTimeout;
        alDebounceTimeout.setSingleShot(true);
        alDebounceTimeout.setInterval(3000);
        QTimer alDebouncePoll;
        alDebouncePoll.setInterval(20);
        QObject::connect(&alDebounceTimeout, &QTimer::timeout, &alDebounceLoop, &QEventLoop::quit);
        QObject::connect(&alDebouncePoll, &QTimer::timeout, [&]() {
            if (alStatus->text().contains(QString::fromUtf8("动态重比较完成"))) {
                alDebounceLoop.quit();
            }
        });
        alDebounceTimeout.start();
        alDebouncePoll.start();
        alDebounceLoop.exec();
        const int cursorBlockAfterDebounce = alLeft->textCursor().blockNumber();
        failures += !require(typedLine == QString::fromUtf8("中文尾行!")
                             && timerArmedAfterType && timerFiredCount >= 1
                             && hatchKeptWhileDebouncing
                             && alStatus->text().contains(QString::fromUtf8("动态重比较完成"))
                             && cursorBlockAfterDebounce == 5
                             && alLeft->document()->blockCount() == alRight->document()->blockCount()
                             && !alRight->document()->isModified(),
                             "300ms async recompare must keep hatching flicker-free and not yank cursor");

        // Undo the typed '!' on Left via Ctrl+Z
        QTest::keyClick(alLeft, Qt::Key_Z, Qt::ControlModifier);
        app.processEvents();
        failures += !require(!alLeft->document()->isModified()
                             && alLeft->document()->findBlockByNumber(5).text()
                                 == QString::fromUtf8("中文尾行"),
                             "Ctrl+Z after 300ms recompare must preserve native undo stack");

        // Filter views work cleanly during aligned live editing
        alFilterDiff->click();
        app.processEvents();
        const bool foldedInEdit = alLeft->document()->findBlockByNumber(0).userState() > 0;
        alFilterAll->click();
        app.processEvents();
        const bool unfoldedInEdit = alLeft->document()->findBlockByNumber(0).userState() <= 0;
        failures += !require(foldedInEdit && unfoldedInEdit,
                             "filter views should fold and unfold cleanly during aligned live editing");

        // In-place hunk adoption of first section (ins-1, ins-2) to Right, then Ctrl+Z, then Ctrl+Y, then GB18030+CRLF save
        auto* alNextDiff = alDlg.findChild<QAction*>(QStringLiteral("textNextDifferenceAction"));
        auto* alTable = alDlg.findChild<QTableView*>(QStringLiteral("textResults"));
        if (alTable && alTable->model()->rowCount() > 0) {
            alTable->selectRow(0);
            QMetaObject::invokeMethod(alTable, "clicked", Q_ARG(QModelIndex, alTable->model()->index(0, 0)));
            app.processEvents();
        } else if (alNextDiff) {
            alNextDiff->trigger();
            app.processEvents();
        }
        alCopyRightAct->trigger();
        app.processEvents();
        const bool adoptedOk = alRight->document()->isModified()
            && alRight->document()->findBlockByNumber(1).text() == QStringLiteral("ins-1")
            && alRight->document()->findBlockByNumber(2).text() == QStringLiteral("ins-2")
            && !hasHatchAtBlock(alRight, 1) && !hasHatchAtBlock(alRight, 2)
            && hasHatchAtBlock(alRight, 4);
        failures += !require(adoptedOk,
                             "adopting LeftOnly hunk in edit mode should materialize placeholders in-place while keeping remaining placeholders");

        // Ctrl+Z on Right must restore BOTH empty text AND placeholder status (no ghost blank lines!)
        alRight->setFocus();
        QTest::keyClick(alRight, Qt::Key_Z, Qt::ControlModifier);
        app.processEvents();
        const bool undoRestoredPlaceholders = !alRight->document()->isModified()
            && alRight->document()->findBlockByNumber(1).text().isEmpty()
            && alRight->document()->findBlockByNumber(2).text().isEmpty()
            && hasHatchAtBlock(alRight, 1) && hasHatchAtBlock(alRight, 2);
        failures += !require(undoRestoredPlaceholders,
                             "Ctrl+Z after hunk adoption must restore virtual placeholder rows and clean state");

        // Ctrl+Y Redo restores adopted hunk, then save Right -> GB18030 + CRLF with ZERO ghost blank line for ins-3
        QTest::keyClick(alRight, Qt::Key_Y, Qt::ControlModifier);
        app.processEvents();
        if (alRightSave) alRightSave->click();
        app.processEvents();
        const QByteArray savedRightBytes = readFile(alRightPath);
        QString decodedRight;
        textcodec::Encoding detectedEnc = textcodec::Encoding::Utf8;
        bool detectedBom = false;
        const bool decodedOk = textcodec::decodeBytes(
            savedRightBytes, &decodedRight, &detectedEnc, &detectedBom);
        const QString expectedMerged = QString::fromUtf8(
            "中文首行\r\nins-1\r\nins-2\r\n中文中行\r\n中文尾行\r\n");
        failures += !require(!alRight->document()->isModified()
                             && decodedOk
                             && detectedEnc == textcodec::Encoding::Gb18030
                             && !detectedBom
                             && decodedRight == expectedMerged,
                             "saving after aligned hunk adoption must preserve GB18030+CRLF and strip remaining virtual placeholders losslessly");

        // Regex find ^$ must not match virtual placeholder row 4 on Right
        auto* alFindBar = alDlg.findChild<TextFindBar*>(QStringLiteral("textFindBar"));
        auto* alFindEdit = alDlg.findChild<QLineEdit*>(QStringLiteral("textFindEdit"));
        auto* alFindRegex = alDlg.findChild<QAbstractButton*>(QStringLiteral("textFindRegex"));
        auto* alFindScope = alDlg.findChild<QComboBox*>(QStringLiteral("textFindScope"));
        auto* alFindStatus = alDlg.findChild<QLabel*>(QStringLiteral("textFindStatus"));
        if (alFindBar && alFindEdit && alFindRegex && alFindScope && alFindStatus) {
            alFindBar->open(false);
            alFindRegex->setChecked(true);
            alFindScope->setCurrentIndex(alFindScope->findData(static_cast<int>(TextFindBar::Scope::RightOnly)));
            alFindEdit->setText(QStringLiteral("^$"));
            app.processEvents();
            failures += !require(!alFindStatus->text().contains(QStringLiteral("共 2")),
                                 "regex search should skip virtual alignment placeholder rows");
        }
    }

    // --- v6.3.0-1: Unified Diff Patch export/apply, rule presets dialog, bookmark cycling & manual alignment persistence ---
    {
        const QString pLeftPath = directory.filePath(QStringLiteral("v63_left.txt"));
        const QString pRightPath = directory.filePath(QStringLiteral("v63_right.txt"));
        const QString pPatchPath = directory.filePath(QStringLiteral("v63_out.patch"));
        const QString pLeftText = QString::fromUtf8("line1\n[2026-12-13 10:00:00] val=old\nline3\nline4\nline5\n");
        const QString pRightText = QString::fromUtf8("line1\n[2026-12-13 12:34:56] val=new\nline3\nline4\nline5\n");
        failures += !require(writeFile(pLeftPath, pLeftText.toUtf8())
                             && writeFile(pRightPath, pRightText.toUtf8()),
                             "v6.3 patch UI fixtures should be written");

        TextComparePage v63Dlg(pLeftPath, pRightPath);
        v63Dlg.show();
        failures += !require(QTest::qWaitFor([&v63Dlg]() { return v63Dlg.isVisible(); }, 1000),
                             "v6.3 text dialog should become visible");
        auto* v63Recompare = v63Dlg.findChild<QAction*>(QStringLiteral("textRecompareAction"));
        if (v63Recompare) v63Recompare->trigger();
        failures += !require(QTest::qWaitFor([&v63Dlg]() { return !v63Dlg.isComparisonRunning(); }, 5000),
                             "v6.3 text comparison should finish");

        // Export patch from dialog & verify TextPatchDialog Export/Apply widgets
        QString patchErr;
        failures += !require(v63Dlg.exportUnifiedPatchTo(pPatchPath, 2, &patchErr),
                             "exportUnifiedPatchTo should write a valid patch file");
        const QString exportedPatch = QString::fromUtf8(readFile(pPatchPath));
        failures += !require(exportedPatch.contains(QStringLiteral("@@ "))
                             && exportedPatch.contains(QStringLiteral("-"))
                             && exportedPatch.contains(QStringLiteral("+")),
                             "exported patch should contain unified diff hunks");

        TextPatchDialog exportDlg(TextPatchDialog::Mode::ExportPatch,
                                  pLeftPath, pRightPath, pLeftText, pRightText);
        failures += !require(exportDlg.generatedPatch().contains(QStringLiteral("val=new")),
                             "TextPatchDialog export mode should render live unified diff preview");

        // Apply exported patch to left side -> left file becomes equal to right file
        failures += !require(v63Dlg.applyUnifiedPatchFromText(exportedPatch, false, false, &patchErr),
                             "applyUnifiedPatchFromText should apply patch to left file");
        failures += !require(QTest::qWaitFor([&v63Dlg]() { return !v63Dlg.isComparisonRunning(); }, 5000),
                             "recompare after patch apply should finish");
        failures += !require(QString::fromUtf8(readFile(pLeftPath)) == pRightText,
                             "applying patch forward to left file should match right file");

        // Reverse apply restores original left file
        failures += !require(v63Dlg.applyUnifiedPatchFromText(exportedPatch, false, true, &patchErr),
                             "reverse applyUnifiedPatchFromText should restore left file");
        failures += !require(QTest::qWaitFor([&v63Dlg]() { return !v63Dlg.isComparisonRunning(); }, 5000),
                             "recompare after reverse patch should finish");
        failures += !require(QString::fromUtf8(readFile(pLeftPath)) == pLeftText,
                             "reverse patch should restore original left file content");

        // Rule presets dialog check & result pattern sync
        TextRulePresetsDialog presetsDlg{QString()};
        auto* pList = presetsDlg.findChild<QListWidget*>(QStringLiteral("rulePresetsList"));
        failures += !require(pList != nullptr && pList->count() >= 10,
                             "TextRulePresetsDialog should list at least 10 built-in presets");
        if (pList && pList->count() > 0) {
            pList->item(0)->setCheckState(Qt::Checked);
            app.processEvents();
            failures += !require(!presetsDlg.resultPatternString().isEmpty(),
                                 "checking a rule preset should emit its regex pattern");
        }

        // Bookmark cycling F2 / Shift+F2 actions
        auto* nextBmAct = v63Dlg.findChild<QAction*>(QStringLiteral("textNextBookmarkAction"));
        auto* prevBmAct = v63Dlg.findChild<QAction*>(QStringLiteral("textPrevBookmarkAction"));
        v63Dlg.setTextBookmarks({qMakePair(1, quint64(2)), qMakePair(2, quint64(4))});
        app.processEvents();
        failures += !require(nextBmAct != nullptr && prevBmAct != nullptr
                             && nextBmAct->isEnabled() && prevBmAct->isEnabled(),
                             "next/previous bookmark cycling actions should be enabled when bookmarks exist");
        auto* v63Left = v63Dlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        if (v63Left) {
            v63Left->setTextCursor(QTextCursor(v63Left->document()->findBlockByNumber(0)));
            v63Dlg.stepBookmark(1);
            app.processEvents();
            const int firstJump = v63Left->textCursor().blockNumber();
            v63Dlg.stepBookmark(1);
            app.processEvents();
            const int secondJump = v63Left->textCursor().blockNumber();
            v63Dlg.stepBookmark(-1);
            app.processEvents();
            const int backJump = v63Left->textCursor().blockNumber();
            failures += !require(firstJump == 1 && secondJump == 3 && backJump == 1,
                                 "stepBookmark should cycle forward and backward across ordered bookmark lines");
        }

        // Manual alignments session state JSON round-trip
        TextManualAlignment ma;
        ma.kind = TextManualAlignment::AlignLines;
        ma.firstLineA = 2;
        ma.lastLineA = 2;
        ma.firstLineB = 3;
        ma.lastLineB = 3;
        v63Dlg.setManualAlignments({ma});
        const QJsonObject savedState = v63Dlg.workflowSessionState();
        TextComparePage restoredDlg{QString(), QString()};
        QString restoreErr;
        failures += !require(restoredDlg.restoreWorkflowSessionState(savedState, &restoreErr)
                             && restoredDlg.manualAlignmentCount() == 1
                             && restoredDlg.manualAlignments().first() == ma,
                             "textManualAlignments should round-trip through workflowSessionState");

        // v9.2.0 Batch 3: F6 visual manual alignment banner/Esc + Ctrl+F2 quick line bookmark
        {
            v63Dlg.setManualAlignments({});
            app.processEvents();
            auto* alignAct = v63Dlg.findChild<QAction*>(QStringLiteral("textAlignWithAction"));
            auto* alignBanner = v63Dlg.findChild<QFrame*>(QStringLiteral("textManualAlignBanner"));
            auto* alignCancelBtn = v63Dlg.findChild<QPushButton*>(QStringLiteral("textManualAlignCancelButton"));
            auto* quickBmAct = v63Dlg.findChild<QAction*>(QStringLiteral("textToggleLineBookmarkAction"));
            auto* v63Right = v63Dlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
            failures += !require(alignAct && alignAct->shortcut() == QKeySequence(Qt::Key_F6)
                                     && alignBanner && alignCancelBtn
                                     && quickBmAct && quickBmAct->shortcut() == QKeySequence(QStringLiteral("Ctrl+F2")),
                                 "F6 manual alignment action/banner and Ctrl+F2 quick bookmark action must exist");
            if (alignAct && alignBanner && alignCancelBtn && quickBmAct && v63Left && v63Right) {
                v63Dlg.show();
                app.processEvents();
                v63Left->setFocus();
                v63Left->setTextCursor(QTextCursor(v63Left->document()->findBlockByNumber(1)));
                alignAct->trigger();
                app.processEvents();
                failures += !require(v63Dlg.property("textManualAlignmentPending").toBool()
                                         && alignBanner->isVisible()
                                         && v63Right->viewport()->cursor().shape() == Qt::CrossCursor,
                                     "F6 alignWith should enter visual alignment mode with banner and crosshair cursor");

                // Esc cancels pending visual alignment mode cleanly
                QTest::keyClick(v63Left, Qt::Key_Escape);
                app.processEvents();
                failures += !require(!v63Dlg.property("textManualAlignmentPending").toBool()
                                         && !alignBanner->isVisible()
                                         && v63Right->viewport()->cursor().shape() != Qt::CrossCursor,
                                     "Esc must cancel pending F6 visual manual alignment mode");

                // Ctrl+F2 quick bookmark toggle adds then removes bookmark on current line
                v63Dlg.setTextBookmarks({});
                app.processEvents();
                v63Left->setTextCursor(QTextCursor(v63Left->document()->findBlockByNumber(2)));
                quickBmAct->trigger();
                app.processEvents();
                failures += !require(v63Dlg.textBookmarks().size() == 1
                                         && v63Dlg.textBookmarks().first().second == 3,
                                     "Ctrl+F2 quick bookmark should add bookmark on current line 3");
                quickBmAct->trigger();
                app.processEvents();
                failures += !require(v63Dlg.textBookmarks().isEmpty(),
                                     "triggering Ctrl+F2 again on same line should remove the line bookmark");
            }
        }

        // v7.11.0 Batch 2: one-click text minimap toggle, default minor-diff layering, draft syntax sniffing & clean close
        auto* mmBtn = v63Dlg.findChild<QToolButton*>(QStringLiteral("textMinimapToggle"));
        auto* mmL = v63Dlg.findChild<QWidget*>(QStringLiteral("textLeftMinimap"));
        auto* mmR = v63Dlg.findChild<QWidget*>(QStringLiteral("textRightMinimap"));
        failures += !require(mmBtn && mmL && mmR && !mmBtn->isChecked() && !mmL->isVisible(),
                             "one-click text minimap toggle should exist and default off");
        if (mmBtn && mmL && mmR) {
            mmBtn->click();
            app.processEvents();
            failures += !require(mmBtn->isChecked() && mmL->isVisible() && mmR->isVisible(),
                                 "clicking textMinimapToggle should reveal both minimaps");
            mmBtn->click();
            app.processEvents();
            failures += !require(!mmL->isVisible() && !mmR->isVisible(),
                                 "clicking textMinimapToggle again should hide both minimaps");
        }
        TextComparePage draftDlg{QString(), QString()};
        draftDlg.show();
        auto* defTrail = draftDlg.findChild<QCheckBox*>(QStringLiteral("textIgnoreTrailWs"));
        auto* defComm = draftDlg.findChild<QCheckBox*>(QStringLiteral("textIgnoreComments"));
        failures += !require(defTrail && defTrail->isChecked() && defComm && defComm->isChecked(),
                             "BC5 minor-diff layering should default trailing-ws and comment diffs to minor");
        draftDlg.setBufferText(false, QStringLiteral("{\"a\": 1, \"b\": 2}\n"), true);
        draftDlg.setBufferText(true, QStringLiteral("{\"a\": 1, \"b\": 2}   \n"), true);
        app.processEvents();
        auto* draftState = draftDlg.findChild<QLabel*>(QStringLiteral("textComparisonState"));
        auto* draftLeftEdit = draftDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        if (draftLeftEdit) draftLeftEdit->insertPlainText(QStringLiteral(" "));
        app.processEvents();
        failures += !require(draftState && draftState->text() == QString::fromUtf8("仅次要差异")
                             && !draftDlg.hasUnsavedChanges()
                             && TextSyntaxHighlighter::sniffLangFromContent(QStringLiteral("{\"k\": 1}")) == SyntaxLang::Json
                             && TextSyntaxHighlighter::sniffLangFromContent(QStringLiteral("#include <vector>\nint main() {}")) == SyntaxLang::Cpp,
                             "blank draft should sniff syntax, classify trailing-ws as minor, and close without unsaved modal");

        // v9.3.0 Batch 2: Per-side read-only lock & visual bookmark list popover
        auto* v63RightRo = v63Dlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        auto* rightLockBtn = v63Dlg.findChild<QToolButton*>(QStringLiteral("textRightReadOnlyLock"));
        failures += !require(v63RightRo && rightLockBtn && !v63Dlg.isSideReadOnly(true),
                             "textRightReadOnlyLock button should exist and start unlocked");
        v63Dlg.setSideReadOnly(true, true);
        app.processEvents();
        failures += !require(v63Dlg.isSideReadOnly(true)
                             && !v63Dlg.isSideReadOnly(false)
                             && v63RightRo && v63RightRo->isReadOnly()
                             && rightLockBtn && rightLockBtn->isChecked(),
                             "locking right side must make right preview read-only and check lock button");
        v63Dlg.setSideReadOnly(true, false);
        app.processEvents();
        failures += !require(!v63Dlg.isSideReadOnly(true)
                             && v63RightRo && !v63RightRo->isReadOnly(),
                             "unlocking right side must restore live editing");

        v63Dlg.setTextBookmarks({{1, 2}, {2, 4}});
        app.processEvents();
        v63Dlg.showBookmarkListPopover();
        app.processEvents();
        auto* bmPopover = v63Dlg.findChild<QFrame*>(QStringLiteral("textBookmarkPopover"));
        auto* bmClearBtn = bmPopover ? bmPopover->findChild<QPushButton*>(QStringLiteral("textBookmarkPopoverClearBtn")) : nullptr;
        failures += !require(bmPopover && bmPopover->isVisible() && bmClearBtn && bmClearBtn->isEnabled(),
                             "showBookmarkListPopover should open visible bookmark popover with enabled clear button");
        if (bmClearBtn) {
            bmClearBtn->click();
            app.processEvents();
        }
        failures += !require(v63Dlg.textBookmarks().isEmpty(),
                             "clicking clear in bookmark popover should remove all text bookmarks");
        if (bmPopover) bmPopover->close();
    }

}

} // namespace textui_test
