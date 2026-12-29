#include "test_textcomparepage.h"
#include "apptheme.h"

namespace textui_test {

void runTextNavAndAlignmentTests(TextNavContext& ctx, int& failures)
{
    QApplication& app = ctx.app;
    TextComparePage& dialog = ctx.dialog;
    const QString& leftPath = ctx.leftPath;
    const QString& rightPath = ctx.rightPath;
    const QByteArray& leftTextFixture = ctx.leftTextFixture;
    const QByteArray& rightTextFixture = ctx.rightTextFixture;
    const bool windowFrameCaptureMode = ctx.windowFrameCaptureMode;
    QToolButton* advanced = ctx.advanced;
    QToolButton* start = ctx.start;
    QPushButton* exportButton = ctx.exportButton;
    QPushButton* editButton = ctx.editButton;
    QLabel* status = ctx.status;
    QLabel* comparisonState = ctx.comparisonState;
    QLabel* editMode = ctx.editMode;
    QLabel* loadTime = ctx.loadTime;
    QMenuBar* menuBar = ctx.menuBar;
    QLabel* position = ctx.position;
    QLabel* detail = ctx.detail;
    QToolButton* previousDifference = ctx.previousDifference;
    QToolButton* nextDifference = ctx.nextDifference;
    QPushButton* differenceList = ctx.differenceList;
    QToolButton* overflow = ctx.overflow;
    QTableView* table = ctx.table;
    QPlainTextEdit* leftPreview = ctx.leftPreview;
    QPlainTextEdit* rightPreview = ctx.rightPreview;
    DiffOverviewWidget* overview = ctx.overview;
    QWidget* gutter = ctx.gutter;
    QWidget* leftLineNumbers = ctx.leftLineNumbers;
    QWidget* rightLineNumbers = ctx.rightLineNumbers;
    QWidget* leftPane = ctx.leftPane;
    QWidget* rightPane = ctx.rightPane;
    QWidget* mainContent = ctx.mainContent;
    QWidget* topArea = ctx.topArea;
    QWidget* detailArea = ctx.detailArea;
    QWidget* statusBar = ctx.statusBar;
    QToolButton* filterAll = ctx.filterAll;
    QToolButton* filterDifferences = ctx.filterDifferences;
    QToolButton* filterSame = ctx.filterSame;
    QToolButton* filterContext = ctx.filterContext;
    QToolButton* filterMinor = ctx.filterMinor;
    QToolButton* toolbarHome = ctx.toolbarHome;
    QToolButton* toolbarSessions = ctx.toolbarSessions;
    QToolButton* toolbarSwap = ctx.toolbarSwap;
    QToolButton* toolbarCopy = ctx.toolbarCopy;
    QToolButton* copySectionLeftToRight = ctx.copySectionLeftToRight;
    QToolButton* copySectionRightToLeft = ctx.copySectionRightToLeft;
    QLabel* encodingCapsule = ctx.encodingCapsule;
    QAction* copyRightAction = ctx.copyRightAction;
    QAction* copyLeftAction = ctx.copyLeftAction;
    QAction* previousDifferenceAction = ctx.previousDifferenceAction;
    QAction* nextDifferenceAction = ctx.nextDifferenceAction;
    QAction* hexDetailsAction = ctx.hexDetailsAction;
    QAction* alignmentDetailsAction = ctx.alignmentDetailsAction;
    QAction* toggleBookmark3Action = ctx.toggleBookmark3Action;
    QAction* goToBookmark3Action = ctx.goToBookmark3Action;
    QAction* toggleBookmark4Action = ctx.toggleBookmark4Action;
    QAction* clearBookmarksAction = ctx.clearBookmarksAction;
    QAction* alignWithAction = ctx.alignWithAction;
    QAction* isolateLinesAction = ctx.isolateLinesAction;
    QAction* undoManualAlignmentAction = ctx.undoManualAlignmentAction;
    QAction* redoManualAlignmentAction = ctx.redoManualAlignmentAction;
    QAction* clearManualAlignmentsAction = ctx.clearManualAlignmentsAction;
    QAction* fileInfoAction = ctx.fileInfoAction;
    QAction* thumbnailAction = ctx.thumbnailAction;
    QAction* lineNumbersAction = ctx.lineNumbersAction;
    QAction* visibleWhitespaceAction = ctx.visibleWhitespaceAction;
    QAction* syntaxHighlightingAction = ctx.syntaxHighlightingAction;
    QAction* wordWrapAction = ctx.wordWrapAction;
    QAction* rulerAction = ctx.rulerAction;
    QAction* toolbarAction = ctx.toolbarAction;
    QAction* textDetailsAction = ctx.textDetailsAction;
    QLabel* leftLineDetail = ctx.leftLineDetail;
    QLabel* rightLineDetail = ctx.rightLineDetail;
    QWidget* leftRuler = ctx.leftRuler;
    QWidget* rightRuler = ctx.rightRuler;
    QLabel* leftRulerPosition = ctx.leftRulerPosition;
    QLabel* rightRulerPosition = ctx.rightRulerPosition;
    QLabel* leftRulerFormat = ctx.leftRulerFormat;
    QLabel* rightRulerFormat = ctx.rightRulerFormat;
    QObject* leftSyntaxHighlighter = ctx.leftSyntaxHighlighter;
    QObject* rightSyntaxHighlighter = ctx.rightSyntaxHighlighter;
    QVector<int>& beforeRows = ctx.beforeRows;
    QVector<int>& afterRows = ctx.afterRows;
    const int markedBlock = 10;
    filterAll->click();
    app.processEvents();
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(
        leftPreview->document()->findBlockByNumber(markedBlock)));
    leftPreview->centerCursor();
    app.processEvents();
    toggleBookmark3Action->trigger();
    app.processEvents();
    const QVector<QPair<int, quint64> > numberedBookmarks = dialog.textBookmarks();
    const QImage bookmarkImage = leftLineNumbers->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    int purpleBookmarkPixels = 0;
    const QRgb expectedBookmarkRgb = apptheme::bookmarkColor(false).rgb();
    for (int y = 0; y < bookmarkImage.height(); ++y) {
        const QRgb* pixels = reinterpret_cast<const QRgb*>(
            bookmarkImage.constScanLine(y));
        for (int x = 0; x < bookmarkImage.width(); ++x) {
            if (pixels[x] == expectedBookmarkRgb) ++purpleBookmarkPixels;
        }
    }
    failures += !require(numberedBookmarks.size() == 1
                         && numberedBookmarks.constFirst().first == 3
                         && numberedBookmarks.constFirst().second
                                == static_cast<quint64>(markedBlock + 1)
                         && goToBookmark3Action->isEnabled()
                         && clearBookmarksAction->isEnabled()
                         && purpleBookmarkPixels > 0
                         && status->text().contains(QString::fromUtf8("已添加文本书签 3")),
                         "Text bookmark 3 should bind to the current comparison line and paint a numbered purple marker");
    filterDifferences->click();
    app.processEvents();
    leftPreview->setTextCursor(QTextCursor(leftPreview->document()->firstBlock()));
    goToBookmark3Action->trigger();
    app.processEvents();
    failures += !require(leftPreview->textCursor().blockNumber() == markedBlock
                         && filterAll->isChecked()
                         && status->text().contains(QString::fromUtf8("文本书签 3")),
                         "Go To Text bookmark should reveal a filtered line and restore its cursor");
    toggleBookmark4Action->trigger();
    app.processEvents();
    failures += !require(dialog.textBookmarks().size() == 1
                         && dialog.textBookmarks().constFirst().first == 4
                         && !goToBookmark3Action->isEnabled(),
                         "a comparison line should carry only one numbered Text bookmark");
    clearBookmarksAction->trigger();
    app.processEvents();
    failures += !require(dialog.textBookmarks().isEmpty()
                         && !clearBookmarksAction->isEnabled()
                         && status->text() == QString::fromUtf8("已清空全部文本书签。"),
                         "Clear Text Bookmarks should remove every marker with Chinese feedback");
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(
        leftPreview->document()->findBlockByNumber(4)));
    toggleBookmark3Action->trigger();
    rightPreview->setFocus();
    rightPreview->setTextCursor(QTextCursor(
        rightPreview->document()->findBlockByNumber(4)));
    toggleBookmark4Action->trigger();
    app.processEvents();
    failures += !require(dialog.textBookmarks().size() == 2
                         && dialog.textBookmarks().at(0).first == 3
                         && dialog.textBookmarks().at(0).second == quint64(5)
                         && dialog.textBookmarks().at(1).first == 4
                         && dialog.textBookmarks().at(1).second == quint64(2),
                         "bookmarks should record true file line numbers even across alignment placeholders");
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(
        leftPreview->document()->findBlockByNumber(4)));
    toggleBookmark4Action->trigger();
    app.processEvents();
    failures += !require(dialog.textBookmarks().size() == 1
                         && dialog.textBookmarks().constFirst().first == 4
                         && dialog.textBookmarks().constFirst().second == quint64(5),
                         "toggling a new bookmark on the same true file line should replace the existing one");
    clearBookmarksAction->trigger();
    app.processEvents();
    filterAll->click();
    app.processEvents();
    QTextBlock manualSourceFirst = leftPreview->document()->findBlockByNumber(5);
    QTextBlock manualSourceLast = leftPreview->document()->findBlockByNumber(6);
    const QString manualSourceFirstText = manualSourceFirst.text();
    const QString manualSourceLastText = manualSourceLast.text();
    QTextCursor manualSourceCursor(manualSourceFirst);
    manualSourceCursor.setPosition(manualSourceLast.position()
                                       + manualSourceLast.length() - 1,
                                   QTextCursor::KeepAnchor);
    leftPreview->setFocus();
    leftPreview->setTextCursor(manualSourceCursor);
    alignWithAction->trigger();
    app.processEvents();
    failures += !require(dialog.property("textManualAlignmentPending").toBool()
                         && dialog.manualAlignmentCount() == 0
                         && status->text().contains(QString::fromUtf8("请单击右侧目标行")),
                         "Align With should enter a Chinese two-step target mode for a multi-line selection");
    QTextBlock manualTargetBlock = rightPreview->document()->findBlockByNumber(8);
    const QString manualTargetFirstText = manualTargetBlock.text();
    const QString manualTargetSecondText = manualTargetBlock.next().text();
    rightPreview->setTextCursor(QTextCursor(manualTargetBlock));
    rightPreview->centerCursor();
    app.processEvents();
    QTest::mouseClick(rightPreview->viewport(), Qt::LeftButton, Qt::NoModifier,
                      rightPreview->cursorRect(QTextCursor(manualTargetBlock)).center());
    app.processEvents();
    const int remappedBlock = exactBlock(leftPreview, manualSourceFirstText);
    if (remappedBlock >= 0) {
        leftPreview->setTextCursor(QTextCursor(
            leftPreview->document()->findBlockByNumber(remappedBlock)));
        leftPreview->centerCursor();
        app.processEvents();
    }
    const QImage leftManualMarkerImage = leftLineNumbers->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    const QImage rightManualMarkerImage = rightLineNumbers->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    int tealManualMarkerPixels = 0;
    for (const QImage& image : {leftManualMarkerImage, rightManualMarkerImage}) {
        for (int y = 0; y < image.height(); ++y) {
            const QRgb* pixels = reinterpret_cast<const QRgb*>(image.constScanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                if (pixels[x] == qRgb(0, 137, 123)) ++tealManualMarkerPixels;
            }
        }
    }
    failures += !require(dialog.manualAlignmentCount() == 1
                          && !dialog.property("textManualAlignmentPending").toBool()
                          && undoManualAlignmentAction->isEnabled()
                          && clearManualAlignmentsAction->isEnabled()
                          && leftPreview->document()->blockCount()
                                 == rightPreview->document()->blockCount()
                          && exactBlock(leftPreview, manualSourceFirstText)
                                 == exactBlock(rightPreview, manualTargetFirstText)
                          && exactBlock(leftPreview, manualSourceLastText)
                                 == exactBlock(rightPreview, manualTargetSecondText)
                          && readFile(leftPath) == leftTextFixture
                          && readFile(rightPath) == rightTextFixture
                          && tealManualMarkerPixels > 0
                          && status->text().contains(QString::fromUtf8("已手工对齐"))
                          && status->text().contains(QString::fromUtf8("文件内容未修改")),
                          "manual alignment should remap the bounded preview and paint teal source-line markers");
    const int alignedSourceBlock = exactBlock(leftPreview, manualSourceFirstText);
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(
        leftPreview->document()->findBlockByNumber(alignedSourceBlock)));
    toggleBookmark3Action->trigger();
    filterDifferences->click();
    nextDifference->click();
    app.processEvents();
    failures += !require(dialog.textBookmarks().size() == 1
                          && dialog.textBookmarks().constFirst().second == quint64(6)
                          && filterDifferences->isChecked()
                          && visibleBlockCount(leftPreview) == visibleBlockCount(rightPreview)
                          && position->text().contains(QString::fromUtf8("差异"))
                          && (copyRightAction->isEnabled()
                              || copyLeftAction->isEnabled()),
                          "manual alignment should preserve bookmarks, filtering, difference navigation, and copy actions");
    clearBookmarksAction->trigger();
    filterAll->click();
    app.processEvents();
    undoManualAlignmentAction->trigger();
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 0
                         && redoManualAlignmentAction->isEnabled()
                         && status->text().contains(QString::fromUtf8("已撤销")),
                         "manual alignment undo should restore the previous preview rule set");
    redoManualAlignmentAction->trigger();
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1
                          && status->text().contains(QString::fromUtf8("已重做")),
                          "manual alignment redo should restore the rule");
    const int overlappingSourceBlock = exactBlock(
        leftPreview, manualSourceFirstText);
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(
        leftPreview->document()->findBlockByNumber(overlappingSourceBlock)));
    alignWithAction->trigger();
    rightPreview->setTextCursor(QTextCursor(rightPreview->document()->firstBlock()));
    rightPreview->centerCursor();
    app.processEvents();
    QTest::mouseClick(rightPreview->viewport(), Qt::LeftButton, Qt::NoModifier,
                      rightPreview->cursorRect(QTextCursor(
                          rightPreview->document()->firstBlock())).center());
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1
                          && dialog.property("textManualAlignmentPending").toBool()
                          && status->text().contains(QString::fromUtf8("交叉或重叠")),
                          "overlapping manual alignment rules should be rejected in Chinese");
    const int laterLeftBlock = exactBlock(
        leftPreview, QStringLiteral("implementation"));
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(
        leftPreview->document()->findBlockByNumber(laterLeftBlock)));
    alignWithAction->trigger();
    rightPreview->setTextCursor(QTextCursor(rightPreview->document()->firstBlock()));
    rightPreview->centerCursor();
    app.processEvents();
    QTest::mouseClick(rightPreview->viewport(), Qt::LeftButton, Qt::NoModifier,
                      rightPreview->cursorRect(QTextCursor(
                          rightPreview->document()->firstBlock())).center());
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1
                          && dialog.property("textManualAlignmentPending").toBool()
                          && status->text().contains(QString::fromUtf8("交叉或重叠")),
                          "crossing manual alignment rules should be rejected in Chinese");
    clearManualAlignmentsAction->trigger();
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 0
                         && undoManualAlignmentAction->isEnabled()
                         && status->text().contains(QString::fromUtf8("已清空全部手工对齐")),
                         "Clear Manual Alignments should be undoable and use Chinese feedback");

    QTextCursor isolateCursor(rightPreview->document()->findBlockByNumber(4));
    rightPreview->setFocus();
    rightPreview->setTextCursor(isolateCursor);
    isolateLinesAction->trigger();
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1
                         && status->text().contains(QString::fromUtf8("已隔离右侧"))
                          && status->text().contains(QString::fromUtf8("文件内容未修改")),
                          "Isolate should create a right-side standalone display group without editing text");
    // In v7.7.0-2 live-editing mode, cursor is kept off placeholders; verify clicking the left
    // isolation placeholder opposite the isolated "beta" line is rejected in Chinese without adding a rule.
    const int isoBetaBlock = exactBlock(rightPreview, QStringLiteral("beta"));
    rightPreview->setFocus();
    rightPreview->setTextCursor(QTextCursor(rightPreview->document()->findBlockByNumber(0)));
    alignWithAction->trigger();
    app.processEvents();
    leftPreview->verticalScrollBar()->setValue(0);
    app.processEvents();
    QTextBlock isoPlaceholderBlock = leftPreview->document()->findBlockByNumber(isoBetaBlock);
    QTest::mouseClick(leftPreview->viewport(), Qt::LeftButton, Qt::NoModifier,
                      leftPreview->cursorRect(QTextCursor(isoPlaceholderBlock)).center());
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1
                          && isoBetaBlock >= 0
                          && isoPlaceholderBlock.text().isEmpty()
                          && status->text().contains(QString::fromUtf8("占位行")),
                          "manual alignment should reject an isolation placeholder in Chinese");
    clearManualAlignmentsAction->trigger();
    app.processEvents();

    QTextBlock reverseRightFirst = rightPreview->document()->findBlockByNumber(8);
    QTextBlock reverseRightLast = rightPreview->document()->findBlockByNumber(9);
    QTextCursor reverseRightCursor(reverseRightLast);
    reverseRightCursor.setPosition(reverseRightLast.position()
                                       + reverseRightLast.length() - 1);
    reverseRightCursor.setPosition(reverseRightFirst.position(),
                                   QTextCursor::KeepAnchor);
    rightPreview->setFocus();
    rightPreview->setTextCursor(reverseRightCursor);
    alignWithAction->trigger();
    QTextBlock reverseLeftTarget = leftPreview->document()->findBlockByNumber(11);
    leftPreview->setTextCursor(QTextCursor(reverseLeftTarget));
    leftPreview->centerCursor();
    app.processEvents();
    QTest::mouseClick(leftPreview->viewport(), Qt::LeftButton, Qt::NoModifier,
                      leftPreview->cursorRect(QTextCursor(reverseLeftTarget)).center());
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1
                          && !dialog.property("textManualAlignmentPending").toBool()
                          && status->text().contains(QString::fromUtf8("已手工对齐")),
                          "a reverse selection starting on the right should align to a left target");
    clearManualAlignmentsAction->trigger();
    app.processEvents();

    QTextBlock sameSideBlock = leftPreview->document()->findBlockByNumber(4);
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(sameSideBlock));
    alignWithAction->trigger();
    app.processEvents();
    QTest::mouseClick(leftPreview->viewport(), Qt::LeftButton, Qt::NoModifier,
                      leftPreview->cursorRect(QTextCursor(sameSideBlock)).center());
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 0
                         && dialog.property("textManualAlignmentPending").toBool()
                         && status->text().contains(QString::fromUtf8("目标必须位于另一侧")),
                         "same-side manual alignment targets should be rejected in Chinese while keeping target mode active");
    QTextBlock validTargetBlock = rightPreview->document()->findBlockByNumber(7);
    rightPreview->setTextCursor(QTextCursor(validTargetBlock));
    rightPreview->centerCursor();
    app.processEvents();
    QTest::mouseClick(rightPreview->viewport(), Qt::LeftButton, Qt::NoModifier,
                      rightPreview->cursorRect(QTextCursor(validTargetBlock)).center());
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1,
                         "an opposite-side click should complete the pending manual alignment");
    const int rowsBeforeReload = table->model()->rowCount();
    beforeRows.clear();
    afterRows.clear();
    start->click();
    failures += !require(!beforeRows.isEmpty() && !afterRows.isEmpty()
                         && rowsBeforeReload > 0
                         && beforeRows.first() == rowsBeforeReload && afterRows.first() == 0,
                         "clearing for reload must notify while old rows are still accessible");
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 0
                         && !dialog.property("textManualAlignmentPending").toBool()
                         && !alignWithAction->isEnabled(),
                         "Reload should synchronously clear manual alignment rules before comparing");
    QEventLoop manualReloadLoop;
    QTimer manualReloadTimeout;
    manualReloadTimeout.setSingleShot(true);
    manualReloadTimeout.setInterval(5000);
    QObject::connect(&manualReloadTimeout, &QTimer::timeout,
                     &manualReloadLoop, &QEventLoop::quit);
    QTimer manualReloadPoll;
    manualReloadPoll.setInterval(20);
    QObject::connect(&manualReloadPoll, &QTimer::timeout, [&]() {
        if (table->model()->rowCount() == 6 && start->isEnabled()) {
            manualReloadLoop.quit();
        }
    });
    manualReloadTimeout.start();
    manualReloadPoll.start();
    manualReloadLoop.exec();
    failures += !require(start->isEnabled() && alignWithAction->isEnabled()
                         && dialog.manualAlignmentCount() == 0,
                         "manual alignment actions should return after Reload without restoring stale rules");
    filterDifferences->click();
    app.processEvents();
    dialog.resize(920, 680);
    app.processEvents();
    const QList<QToolButton*> officialToolbarOrder = {
        toolbarHome, toolbarSessions, filterAll, filterDifferences, filterSame,
        filterContext, filterMinor, advanced, toolbarCopy,
        previousDifference, nextDifference, toolbarSwap, start
    };
    bool toolbarOrderMatches = true;
    int previousToolbarX = -1;
    for (QToolButton* button : officialToolbarOrder) {
        const int x = button->mapTo(&dialog, QPoint(0, 0)).x();
        toolbarOrderMatches = toolbarOrderMatches && button->isVisible()
            && button->toolButtonStyle() == Qt::ToolButtonTextBesideIcon
            && button->height() >= 24 && button->height() <= 44
            && button->width() >= 28
            && !button->icon().isNull() && x > previousToolbarX;
        previousToolbarX = x;
    }
    failures += !require(toolbarOrderMatches
                          && filterMinor->isEnabled()
                          && filterMinor->isCheckable()
                          && encodingCapsule->isVisible()
                          && toolbarCopy->isEnabled()
                          && filterMinor->toolTip().contains(QString::fromUtf8("不重要差异"))
                          && encodingCapsule->text().contains(QStringLiteral("UTF-8"))
                          && toolbarCopy->toolTip().contains(QString::fromUtf8("3 行"))
                          && copyRightAction->isEnabled()
                          && copyLeftAction->isEnabled()
                          && nextDifferenceAction->isEnabled()
                          && previousDifferenceAction->isEnabled(),
                          "920px toolbar should follow the official visible order with real section copy actions");
    QWidget* filterSegment = dialog.findChild<QWidget*>(QStringLiteral("textFilterSegment"));
    const QColor expectedThumbBg = apptheme::tokens(false).surface;
    const QImage selectedFilterImage = (filterSegment ? filterSegment->grab(filterDifferences->geometry())
                                                      : filterDifferences->grab())
        .toImage().convertToFormat(QImage::Format_ARGB32);
    int selectedFilterPixels = 0;
    for (int y = 0; y < selectedFilterImage.height(); ++y) {
        const QRgb* pixels = reinterpret_cast<const QRgb*>(
            selectedFilterImage.constScanLine(y));
        for (int x = 0; x < selectedFilterImage.width(); ++x) {
            const QColor px(pixels[x]);
            if (qAbs(px.red() - expectedThumbBg.red()) <= 8
                && qAbs(px.green() - expectedThumbBg.green()) <= 8
                && qAbs(px.blue() - expectedThumbBg.blue()) <= 8) {
                ++selectedFilterPixels;
            }
        }
    }
    failures += !require(filterSegment != nullptr
                          && filterDifferences->property("segmentedItem").toBool()
                          && selectedFilterPixels
                              > selectedFilterImage.width() * selectedFilterImage.height() / 4
                          && menuBar->styleSheet().isEmpty(),
                         "text toolbar should use SegmentedGroup thumb surface and global QMenuBar QSS");
    const QImage overviewImage = overview->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    int overviewRedTickPixels = 0;
    for (int y = 0; y < overviewImage.height(); ++y) {
        const QRgb* pixels = reinterpret_cast<const QRgb*>(
            overviewImage.constScanLine(y));
        for (int x = 0; x < overviewImage.width(); ++x) {
            const QColor pixelColor(pixels[x]);
            if (pixelColor.red() >= 230
                && pixelColor.green() <= 160
                && pixelColor.blue() <= 160) {
                ++overviewRedTickPixels;
            }
        }
    }
    const qreal overviewDpr = overviewImage.devicePixelRatio();
    const int minimumOverviewRedPixels = qRound(50 * overviewDpr * overviewDpr);
    const int maximumOverviewRedPixels = qRound(350 * overviewDpr * overviewDpr);
    failures += !require(overview->differenceCount() == 6
                          && overview->selectedIndex() == 0
                          && overview->width() == 16
                          && overview->palette().color(QPalette::Base)
                              == apptheme::tokens(false).canvas
                          && overview->palette().color(QPalette::AlternateBase)
                              == apptheme::tokens(false).elevated
                          && overview->differenceColor() == apptheme::tokens(false).danger
                          && overview->selectedDifferenceColor() == apptheme::accentColor(false)
                          && overview->currentMarkerVisible()
                          && overview->toolTip().contains(QString::fromUtf8("蓝色小三角"))
                          && overview->property("textOverviewLineBased").toBool()
                          && overview->property("textOverviewUnitCount").toULongLong()
                              == static_cast<qulonglong>(qMax(leftPreview->document()->blockCount(),
                                                              rightPreview->document()->blockCount()))
                          && overview->property("textOverviewUnitCount").toULongLong()
                              > static_cast<qulonglong>(overview->differenceCount())
                          && overviewRedTickPixels >= minimumOverviewRedPixels
                          && overviewRedTickPixels <= maximumOverviewRedPixels
                          && gutter->width() == 18
                         && gutter->property("textDifferenceRowCount").toInt() == 6
                         && gutter->property("textDifferenceSectionCount").toInt() == 2
                         && menuBar->height() + topArea->height() + 2 == 128
                         && detailArea->height() >= 50
                         && statusBar->height() == 26
                         && isInside(*statusBar, status)
                         && isInside(*statusBar, comparisonState)
                         && isInside(*statusBar, editMode)
                         && isInside(*statusBar, loadTime)
                         && status->geometry().right() < comparisonState->geometry().left()
                         && comparisonState->geometry().right() < editMode->geometry().left()
                         && editMode->geometry().right() < loadTime->geometry().left()
                         && qAbs(leftPane->width() - rightPane->width()) <= 2
                         && leftLineNumbers->isVisible() && rightLineNumbers->isVisible()
                         && copySectionLeftToRight->isVisible()
                         && copySectionRightToLeft->isVisible()
                         && copySectionLeftToRight->isEnabled()
                         && copySectionRightToLeft->isEnabled()
                         && isInside(*leftLineNumbers, copySectionLeftToRight)
                         && isInside(*rightLineNumbers, copySectionRightToLeft)
                         && copySectionLeftToRight->accessibleName()
                             == QString::fromUtf8("将当前差异段复制到右侧")
                         && copySectionRightToLeft->accessibleName()
                             == QString::fromUtf8("将当前差异段复制到左侧")
                         && copySectionLeftToRight->toolTip().contains(QString::fromUtf8("就地采纳"))
                         && leftPreview->document()->blockCount()
                             == rightPreview->document()->blockCount()
                         && !position->isVisible()
                         && !detail->isVisible()
                         && leftLineDetail->text().startsWith(QString::fromUtf8("» "))
                         && rightLineDetail->text().startsWith(QString::fromUtf8("» "))
                         && !leftLineDetail->text().contains(QString::fromUtf8("A 行"))
                         && !rightLineDetail->text().contains(QString::fromUtf8("B 行"))
                         && leftLineDetail->text().contains(QStringLiteral("inserted"))
                         && rightLineDetail->text().contains(QString::fromUtf8("<缺失>"))
                         && leftRulerPosition->text() == QStringLiteral("2:1")
                         && rightRulerPosition->text() == QStringLiteral("-:-")
                         && !leftRulerFormat->text().isEmpty()
                         && leftRulerFormat->text() != QString::fromUtf8("默认文本")
                         && !rightRulerFormat->text().isEmpty()
                         && rightRulerFormat->text() != QString::fromUtf8("默认文本")
                         && leftRuler->height() >= 22 && rightRuler->height() >= 22,
                         "text workspace should expose the measured overview, aligned panes, gutter, line numbers, ruler and Beyond Compare style compact line details");
    QWidget* detailBar = dialog.findChild<QWidget*>(QStringLiteral("textDetailBar"));
    QPlainTextEdit* detailLeftEdit = dialog.findChild<QPlainTextEdit*>(QStringLiteral("textDetailLeftEdit"));
    QPlainTextEdit* detailRightEdit = dialog.findChild<QPlainTextEdit*>(QStringLiteral("textDetailRightEdit"));
    QToolButton* detailAlignBtn = dialog.findChild<QToolButton*>(QStringLiteral("textDetailAlignModeButton"));
    QToolButton* detailHexBtn = dialog.findChild<QToolButton*>(QStringLiteral("textDetailHexModeButton"));
    failures += !require(detailBar && detailLeftEdit && detailRightEdit && detailAlignBtn && detailHexBtn
                         && detailBar->isVisible() && detailLeftEdit->isVisible() && detailRightEdit->isVisible()
                         && detailLeftEdit->geometry().width() == detailRightEdit->geometry().width()
                         && detailLeftEdit->mapTo(detailArea, QPoint(0, 0)).y()
                             < detailRightEdit->mapTo(detailArea, QPoint(0, 0)).y()
                         && isInside(*detailArea, detailLeftEdit)
                         && isInside(*detailArea, detailRightEdit)
                         && detailLeftEdit->toPlainText().contains(QStringLiteral("inserted"))
                         && detailRightEdit->toPlainText().contains(QString::fromUtf8("<缺失>")),
                         "interactive TextDetailBar should replace static labels with two stacked selectable aligned rows");
    const auto centeredIn = [](const QWidget* container, const QWidget* child) {
        const int childCenter = child->mapTo(const_cast<QWidget*>(container), QPoint(0, 0)).x()
            + child->width() / 2;
        return qAbs(childCenter - container->width() / 2) <= 2;
    };
    failures += !require(centeredIn(leftRuler, leftRulerFormat)
                         && centeredIn(rightRuler, rightRulerFormat),
                         "ruler format labels should stay centered like the Beyond Compare line detail ruler");
    nextDifference->click();
    app.processEvents();
    failures += !require(position->text().contains(QString::fromUtf8("差异 4 / 6"))
                         && leftRulerPosition->text() == QStringLiteral("15:1"),
                         "Next Section should jump to the first row of the next continuous difference section");
    previousDifference->click();
    app.processEvents();
    failures += !require(position->text().contains(QString::fromUtf8("差异 1 / 6"))
                         && leftRulerPosition->text() == QStringLiteral("2:1"),
                         "Previous Section should return to the first row of the previous continuous difference section");
    nextDifferenceAction->trigger();
    app.processEvents();
    failures += !require(position->text().contains(QString::fromUtf8("差异 2 / 6"))
                         && leftRulerPosition->text() == QStringLiteral("3:1"),
                         "Next Difference should step within the current continuous section instead of skipping to the next section");
    previousDifferenceAction->trigger();
    app.processEvents();
    failures += !require(position->text().contains(QString::fromUtf8("差异 1 / 6"))
                         && leftRulerPosition->text() == QStringLiteral("2:1"),
                         "Previous Difference should step back to the previous retained difference row");
    const bool darkPreview = leftPreview->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor keywordColor = TextSyntaxHighlighter::keywordColor(darkPreview);
    const QColor commentColor = TextSyntaxHighlighter::commentColor(darkPreview);
    const bool keywordMatches = hasFormattedText(leftPreview, QStringLiteral("procedure"),
                                                  keywordColor, QFont::Bold);
    if (!keywordMatches) {
        std::cerr << "syntax preview base=" << qPrintable(leftPreview->palette().color(QPalette::Base).name())
                  << " app base=" << qPrintable(app.palette().color(QPalette::Base).name())
                  << " document parent=" << leftPreview->document()->parent()->metaObject()->className()
                  << " hasDarkKeyword=" << hasFormattedText(leftPreview, QStringLiteral("procedure"),
                                                              TextSyntaxHighlighter::keywordColor(true), QFont::Bold) << std::endl;
    }
    failures += !require(hasFormattedText(leftPreview, QStringLiteral("// tracks"),
                                          commentColor)
                         && hasFormattedText(rightPreview, QStringLiteral("// tracks"),
                                             commentColor)
                         && keywordMatches,
                         "Syntax Highlighting should color source comments and bold Pascal keywords");
    syntaxHighlightingAction->setChecked(false);
    app.processEvents();
    failures += !require(!leftSyntaxHighlighter->property(
                              "syntaxHighlightingEnabled").toBool()
                         && !rightSyntaxHighlighter->property(
                              "syntaxHighlightingEnabled").toBool()
                         && !hasFormattedText(leftPreview, QStringLiteral("// tracks"),
                                              commentColor),
                         "turning off Syntax Highlighting should remove lexical colors");
    syntaxHighlightingAction->setChecked(true);
    app.processEvents();
    failures += !require(leftSyntaxHighlighter->property(
                             "syntaxHighlightingEnabled").toBool()
                         && rightSyntaxHighlighter->property(
                             "syntaxHighlightingEnabled").toBool()
                         && hasFormattedText(leftPreview, QStringLiteral("// tracks"),
                                             commentColor),
                         "turning Syntax Highlighting back on should restore lexical colors");
    QToolButton* gutterCopyRight = gutter->findChild<QToolButton*>(
        QStringLiteral("textGutterCopyRight"));
    QToolButton* gutterCopyLeft = gutter->findChild<QToolButton*>(
        QStringLiteral("textGutterCopyLeft"));
    failures += !require(gutter->width() >= 16 && gutter->width() <= 24
                         && gutterCopyRight == nullptr && gutterCopyLeft == nullptr,
                         "center diff ribbon gutter should be 16-24px wide without duplicate hover copy buttons");
    failures += !require(copyArrowCount(dialog,
                                               QStringLiteral("textCopySectionLeftToRight")) == 2
                         && copyArrowCount(dialog,
                                                  QStringLiteral("textCopySectionRightToLeft")) == 2,
                         "all visible difference sections should expose real gutter copy arrows");
    hexDetailsAction->setChecked(true);
    app.processEvents();
    failures += !require(hexDetailsAction->isChecked()
                         && detailHexBtn && detailHexBtn->isChecked()
                         && detailLeftEdit && detailLeftEdit->toPlainText().contains(QStringLiteral("69 6E 73 65 72 74 65 64"))
                         && detailRightEdit && detailRightEdit->toPlainText().contains(QString::fromUtf8("<缺失>"))
                         && leftLineDetail->text().contains(QStringLiteral("69 6E 73 65 72 74 65 64"))
                         && leftLineDetail->text().contains(QStringLiteral("UTF-8"))
                         && rightLineDetail->text().contains(QString::fromUtf8("<缺失>")),
                         "hex details should show synchronized UTF-8 hex bytes in TextDetailBar and preserve missing-side semantics");
    hexDetailsAction->setChecked(false);
    app.processEvents();
    failures += !require(detailAlignBtn && detailAlignBtn->isChecked()
                         && detailLeftEdit && detailLeftEdit->toPlainText().contains(QStringLiteral("inserted"))
                         && leftLineDetail->text().contains(QStringLiteral("inserted"))
                         && !leftLineDetail->text().contains(QStringLiteral("UTF-8")),
                         "disabling hex details should restore the current character-aligned text line");
    hexDetailsAction->setChecked(true);
    alignmentDetailsAction->setChecked(true);
    app.processEvents();
    failures += !require(alignmentDetailsAction->isChecked()
                         && !hexDetailsAction->isChecked()
                         && leftLineDetail->text().contains(QString::fromUtf8("对齐"))
                         && rightLineDetail->text().contains(QString::fromUtf8("<缺失>"))
                         && leftLineDetail->toolTip().contains(QString::fromUtf8("· 表示")),
                         "alignment details should be exclusive with hex and preserve missing-side semantics");
    alignmentDetailsAction->setChecked(false);
    app.processEvents();
    const QString textCaptureDir = qEnvironmentVariable("TEXT_INLINE_CAPTURE_DIR");
    const auto saveParityCapture = [&](QWidget& widget, const QString& stem) {
        return textui_test::saveParityCapture(app, widget, stem, windowFrameCaptureMode, overflow);
    };
    app.processEvents();
    const int differenceLeftVisible = visibleBlockCount(leftPreview);
    const int differenceRightVisible = visibleBlockCount(rightPreview);
    const int leftFoldCount = foldedPlaceholderCount(leftPreview);
    const int rightFoldCount = foldedPlaceholderCount(rightPreview);
    failures += !require(filterDifferences->isChecked()
                          && differenceLeftVisible == 6
                          && differenceRightVisible == 6
                          && leftFoldCount > 0 && leftFoldCount == rightFoldCount,
                          "differences filter should show aligned differences and filtered-line summaries");
    const QImage filteredSummaryImage = leftPreview->viewport()->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    const bool darkFold = leftPreview->palette().color(QPalette::Base).lightnessF() < 0.5;
    const apptheme::Tokens foldTk = apptheme::tokens(darkFold);
    int filteredBackgroundPixels = 0;
    int filteredPillPixels = 0;
    for (int y = 0; y < filteredSummaryImage.height(); ++y) {
        const QRgb* pixels = reinterpret_cast<const QRgb*>(
            filteredSummaryImage.constScanLine(y));
        for (int x = 0; x < filteredSummaryImage.width(); ++x) {
            if (pixels[x] == foldTk.sunken.rgb()) ++filteredBackgroundPixels;
            if (pixels[x] == foldTk.elevated.rgb()) ++filteredPillPixels;
        }
    }
    if (!windowFrameCaptureMode) {
        if (filteredBackgroundPixels <= 500 || filteredPillPixels <= 100) {
            std::cerr << "filtered summary pixels: background=" << filteredBackgroundPixels
                      << " pill=" << filteredPillPixels << std::endl;
        }
        failures += !require(filteredBackgroundPixels > 500
                              && filteredPillPixels > 100,
                              "filtered-line summaries should render modern Fluent 2 fold strip and pill");
    }
    if (!textCaptureDir.isEmpty()) {
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_FILTERED_LINES")),
                             "V3.34 filtered-line screenshot should be saved");
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_COMPARE")),
                             "V3.34 text comparison screenshot should be saved in the differences-first state");
        toolbarAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_TOOLBAR_HIDDEN")),
                             "V3.34 hidden Toolbar screenshot should be saved");
        toolbarAction->setChecked(true);
        app.processEvents();
        lineNumbersAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_LINE_NUMBERS_HIDDEN")),
                             "V3.34 hidden Line Numbers screenshot should be saved");
        lineNumbersAction->setChecked(true);
        app.processEvents();
        visibleWhitespaceAction->setChecked(true);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_VISIBLE_WHITESPACE")),
                             "V3.34 Visible Whitespace screenshot should be saved");
        visibleWhitespaceAction->setChecked(false);
        app.processEvents();
        syntaxHighlightingAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_SYNTAX_HIGHLIGHTING_OFF")),
                             "V3.34 Syntax Highlighting off screenshot should be saved");
        syntaxHighlightingAction->setChecked(true);
        app.processEvents();
        wordWrapAction->setChecked(true);
        app.processEvents();
        const auto wrappedLineCount = [](QPlainTextEdit* preview,
                                         const QString& needle) {
            for (QTextBlock block = preview->document()->firstBlock();
                 block.isValid(); block = block.next()) {
                if (block.text().contains(needle) && block.layout()) {
                    return block.layout()->lineCount();
                }
            }
            return 0;
        };
        failures += !require(
            wrappedLineCount(leftPreview, QStringLiteral("FVisibleSectionCount")) > 1
                && wrappedLineCount(rightPreview,
                                    QStringLiteral("FDisplaySectionCount")) > 1,
            "Word Wrap should split the long visible difference on both text panes");
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_WORD_WRAP")),
                             "V3.34 Word Wrap screenshot should be saved");
        wordWrapAction->setChecked(false);
        app.processEvents();
        thumbnailAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_THUMBNAIL_HIDDEN")),
                             "V3.34 hidden Thumbnail screenshot should be saved");
        thumbnailAction->setChecked(true);
        app.processEvents();
        fileInfoAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_FILE_INFO_HIDDEN")),
                             "V3.34 hidden File Info screenshot should be saved");
        fileInfoAction->setChecked(true);
        app.processEvents();
        textDetailsAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_DETAILS_HIDDEN")),
                             "V3.34 hidden Text Details screenshot should be saved");
        textDetailsAction->setChecked(true);
        app.processEvents();
        rulerAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_RULER_HIDDEN")),
                             "V3.34 hidden Ruler screenshot should be saved");
        rulerAction->setChecked(true);
        app.processEvents();
    }
    const QPoint foldedPoint = firstFoldPoint(leftPreview);
    if (foldedPoint.x() >= 0) {
        QTest::mouseClick(leftPreview->viewport(), Qt::LeftButton,
                          Qt::NoModifier, foldedPoint);
        app.processEvents();
    }
    failures += !require(foldedPoint.x() >= 0
                          && visibleBlockCount(leftPreview) > differenceLeftVisible
                          && visibleBlockCount(rightPreview) > differenceRightVisible
                          && visibleBlockCount(leftPreview)
                              == visibleBlockCount(rightPreview)
                          && foldedPlaceholderCount(leftPreview) == leftFoldCount - 1
                          && foldedPlaceholderCount(rightPreview) == rightFoldCount - 1,
                          "clicking a filtered-line summary should expand the same run on both sides");
    filterDifferences->click();
    app.processEvents();
    filterSame->click();
    app.processEvents();
    const int sameLeftVisible = visibleBlockCount(leftPreview);
    const int sameRightVisible = visibleBlockCount(rightPreview);
    failures += !require(filterSame->isChecked()
                         && sameLeftVisible == sameRightVisible
                         && sameLeftVisible > 20,
                         "same filter should hide the aligned difference row while preserving dense matching text");
    filterContext->click();
    app.processEvents();
    const int contextLeftVisible = visibleBlockCount(leftPreview);
    const int contextRightVisible = visibleBlockCount(rightPreview);
    failures += !require(filterContext->isChecked()
                         && contextLeftVisible == contextRightVisible
                         && contextLeftVisible >= 4
                         && contextLeftVisible < sameLeftVisible,
                         "context filter should restore only the nearby lines around the difference");
    filterAll->click();
    app.processEvents();
    failures += !require(filterAll->isChecked()
                         && mainContent->height() > detailArea->height()
                         && detailArea->height() > statusBar->height(),
                         "all filter and content-first vertical hierarchy should remain explicit");
    failures += !require(previousDifference->isEnabled() && nextDifference->isEnabled(),
                         "main text workspace should expose direct difference navigation");
    failures += !require(!table->isVisible() && differenceList->isEnabled(),
                         "difference list should stay hidden until the user requests it");
    differenceList->click();
    app.processEvents();
    failures += !require(table->isVisible(),
                         "the user should be able to reveal the difference list on demand");
    failures += !require(exportButton->isEnabled(),
                         "text report export should enable after comparison completes");
    failures += !require(editButton->isEnabled(),
                         "bounded two-pane editor should enable when comparison is idle");
    failures += !require(table->model()->index(0, 0).data().toString() == QString::fromUtf8("仅左侧")
                         && table->model()->index(0, 1).data().toString() == QStringLiteral("2")
                         && table->model()->index(0, 3).data().toString() == QStringLiteral("0x6"),
                         "dialog should render the inserted line and byte offset");
    failures += !require(comparisonState->text() == QString::fromUtf8("差异")
                         && status->toolTip().contains(QString::fromUtf8("左右文本存在差异"))
                         && status->accessibleDescription() == status->toolTip(),
                         "bookmark feedback should preserve the full comparison conclusion metadata");
    failures += !require(!detail->isVisible()
                         && detail->text() == QString::fromUtf8("当前差异详情：整行仅左侧存在")
                         && detail->toolTip() == detail->text(),
                         "current difference detail should keep a hidden explanation for a one-sided line without occupying the line-details panel");

    bool opened = false;
    quint64 openedA = 0;
    quint64 openedB = 0;
    QObject::connect(&dialog, &TextComparePage::openOffsetsRequested,
                     [&](const QString& left, const QString& right,
                         quint64 offsetA, quint64 offsetB) {
        opened = left == leftPath && right == rightPath;
        openedA = offsetA;
        openedB = offsetB;
    });
    QMetaObject::invokeMethod(&dialog,
                              "openSelectedOffset",
                              Qt::DirectConnection,
                              Q_ARG(int, 0),
                              Q_ARG(int, 0));
    failures += !require(opened && openedA == 6 && openedB == 6,
                         "double-click handler should hand byte offsets to the main window");

    // v7.9.0 Batch 4: Optional dual-pane code minimap toggle, painting, and session round-trip
    QAction* minimapAct = dialog.findChild<QAction*>(QStringLiteral("textMinimapAction"));
    QWidget* leftMini = dialog.findChild<QWidget*>(QStringLiteral("textLeftMinimap"));
    QWidget* rightMini = dialog.findChild<QWidget*>(QStringLiteral("textRightMinimap"));
    failures += !require(minimapAct != nullptr && leftMini != nullptr && rightMini != nullptr
                         && !minimapAct->isChecked() && !leftMini->isVisible() && !rightMini->isVisible(),
                         "dual-pane code minimap should exist and default to hidden");
    minimapAct->setChecked(true);
    app.processEvents();
    failures += !require(leftMini->isVisible() && rightMini->isVisible()
                         && leftMini->width() >= 48 && rightMini->width() >= 48,
                         "enabling textMinimapAction should show both minimap panes");
    const QPixmap miniGrab = leftMini->grab();
    failures += !require(!miniGrab.isNull() && miniGrab.width() > 0 && miniGrab.height() > 0,
                         "minimap should render a valid non-empty pixmap");
    QTest::mouseClick(leftMini, Qt::LeftButton, Qt::NoModifier, QPoint(leftMini->width() / 2, leftMini->height() - 4));
    app.processEvents();
    const QJsonObject miniState = dialog.workflowSessionState();
    failures += !require(miniState.value(QStringLiteral("textShowMinimap")).toBool(),
                         "workflowSessionState should persist textShowMinimap=true");
    minimapAct->setChecked(false);
    app.processEvents();
    QString restoreErr;
    failures += !require(dialog.restoreWorkflowSessionState(miniState, &restoreErr)
                         && minimapAct->isChecked() && leftMini->isVisible(),
                         "restoreWorkflowSessionState should restore textShowMinimap=true");
    // Regression lock: SessionRulesDialog Tab 1 (advancedWidget) must stay visible after startCompare()
    if (auto* rulesBtn = dialog.findChild<QPushButton*>(QStringLiteral("textAdvancedButton"))) {
        rulesBtn->click();
        app.processEvents();
        if (auto* rulesDlg = dialog.findChild<QDialog*>(QStringLiteral("textRulesDialog"))) {
            QWidget* tab1 = dialog.findChild<QWidget*>(QStringLiteral("textAdvancedPanel"));
            failures += !require(rulesDlg->isVisible() && (!tab1 || tab1->isVisible()),
                                 "SessionRulesDialog Tab 1 must remain visible after running startCompare");
            rulesDlg->hide();
            app.processEvents();
        }
    }
    // Tiny-height minimap paint must not assert or crash
    leftMini->resize(64, 8);
    const QPixmap tinyGrab = leftMini->grab();
    failures += !require(!tinyGrab.isNull(), "tiny-height minimap grab should stay safe");
    minimapAct->setChecked(false);
    app.processEvents();

}

} // namespace textui_test
