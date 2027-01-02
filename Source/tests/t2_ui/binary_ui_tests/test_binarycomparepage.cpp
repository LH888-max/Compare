#include "bfc_ui_test_support.h"
#include "binarycomparepage.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "settingsstore.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QSettings>
#include <QTemporaryDir>
#include <QToolButton>
#include <QtTest>

namespace {

bool writeBytes(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && file.write(data) == data.size();
}

} // namespace

class BinaryComparePageTests : public QObject {
    Q_OBJECT

private slots:
    void workflowContractAndZoom();
    void virtualGapAlignmentAndPaint();
    void livePeerDiffAndArrowNavigation();
    void copyBetweenSidesAndUndo();
    void inlineSearchWildcardAndPrefs();
    void navHistoryAndBinaryPatch();
    void v650UnifiedPaintBookmarksAndInspector();
    void v670OverviewBinsAutoLineBytesAndInspector();
    void v930ReadOnlyLockUtf16BothSearchAndInspector();
};

void BinaryComparePageTests::workflowContractAndZoom()
{
    BinaryComparePage page;
    page.resize(1100, 700);
    page.show();
    QCoreApplication::processEvents();

    QString reason;
    QVERIFY2(bfctest::verifyWorkflowPageContract(&page, &page, &reason),
             qPrintable(reason));
}

void BinaryComparePageTests::virtualGapAlignmentAndPaint()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pathA = dir.filePath(QStringLiteral("a.bin"));
    const QString pathB = dir.filePath(QStringLiteral("b.bin"));
    // Left has 20 bytes, Right has 24 bytes (4 bytes inserted at offset 8).
    const QByteArray bytesA = QByteArray::fromHex(
        "0001020304050607"
        "1011121314151617"
        "20212223");
    const QByteArray bytesB = QByteArray::fromHex(
        "0001020304050607"
        "AABBCCDD"
        "1011121314151617"
        "20212223");
    QVERIFY(writeBytes(pathA, bytesA));
    QVERIFY(writeBytes(pathB, bytesB));

    HexViewWidget left;
    HexViewWidget right;
    left.resize(480, 320);
    right.resize(480, 320);
    left.setPeerView(&right);
    right.setPeerView(&left);
    left.setFiles(pathA, pathB, 0, 0, 0);
    right.setFiles(pathB, pathA, 0, 0, 0);

    bincompare::DifferenceRange gapRange;
    gapRange.offsetA = 8;
    gapRange.offsetB = 8;
    gapRange.lengthA = 0;
    gapRange.lengthB = 4;
    const QVector<bincompare::DifferenceRange> diffs = {gapRange};

    left.setAlignmentRanges(diffs, 0, 0, false);
    right.setAlignmentRanges(diffs, 0, 0, true);
    QVERIFY(left.hasAlignmentGaps());
    QVERIFY(right.hasAlignmentGaps());
    QCOMPARE(left.totalVisualBytes(), static_cast<quint64>(24));
    QCOMPARE(right.totalVisualBytes(), static_cast<quint64>(24));
    QCOMPARE(left.logicalToVisualOffset(0), static_cast<quint64>(0));
    QCOMPARE(left.logicalToVisualOffset(8), static_cast<quint64>(12));

    quint64 logical = 0;
    bool isGap = false;
    QVERIFY(!left.visualToLogicalOffset(9, &logical, &isGap));
    QVERIFY(isGap);
    QCOMPARE(logical, static_cast<quint64>(8));
    QVERIFY(left.visualToLogicalOffset(12, &logical, &isGap));
    QCOMPARE(logical, static_cast<quint64>(8));
    QVERIFY(!isGap);

    // Paint both views (including virtual gap cells) without crashing.
    left.show();
    right.show();
    QVERIFY(!left.grab().isNull());
    QVERIFY(!right.grab().isNull());
}

void BinaryComparePageTests::livePeerDiffAndArrowNavigation()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pathA = dir.filePath(QStringLiteral("left.bin"));
    const QString pathB = dir.filePath(QStringLiteral("right.bin"));
    QByteArray payload(48, char(0x20));
    QVERIFY(writeBytes(pathA, payload));
    QVERIFY(writeBytes(pathB, payload));

    BinaryComparePage page;
    page.resize(1100, 680);
    page.show();
    page.openPair(pathA, pathB, true);
    QProgressBar* bar = page.findChild<QProgressBar*>(QStringLiteral("binaryProgressBar"));
    QVERIFY(bar != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(bar->value(), bar->maximum(), 8000);

    HexViewWidget* left = page.leftHexView();
    HexViewWidget* right = page.rightHexView();
    QVERIFY(left && right);

    // Edit byte 0 on left in memory: peer view must see it immediately without saving to disk.
    QVERIFY(left->replaceByte(0, 0xFF));
    QVERIFY(left->hasEdits());
    QCOMPARE(left->readBytesAt(0, 1), QByteArray::fromHex("FF"));
    QVERIFY(!right->grab().isNull());

    // Up/Down arrow navigation without Shift moves cursor by +/- bytesPerLine (16).
    left->setLineBytes(16);
    left->selectLogicalOffset(2);
    QCOMPARE(left->selectionStart(), static_cast<quint64>(2));
    QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
    QCoreApplication::sendEvent(left, &down);
    QCOMPARE(left->selectionStart(), static_cast<quint64>(18));
    QCOMPARE(left->selectionLength(), static_cast<quint64>(1));

    QKeyEvent up(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
    QCoreApplication::sendEvent(left, &up);
    QCOMPARE(left->selectionStart(), static_cast<quint64>(2));
    QCOMPARE(left->selectionLength(), static_cast<quint64>(1));

    // Shift+Down extends selection across 16 bytes.
    QKeyEvent shiftDown(QEvent::KeyPress, Qt::Key_Down, Qt::ShiftModifier);
    QCoreApplication::sendEvent(left, &shiftDown);
    QCOMPARE(left->selectionStart(), static_cast<quint64>(2));
    QCOMPARE(left->selectionLength(), static_cast<quint64>(17));

    // Data inspector bar updates with current offset.
    QLabel* inspectorLeftRow = page.findChild<QLabel*>(QStringLiteral("hexInspectorLeftRow"));
    QVERIFY(inspectorLeftRow != nullptr);
    QVERIFY(inspectorLeftRow->toolTip().contains(QStringLiteral("i8:")));
}

void BinaryComparePageTests::copyBetweenSidesAndUndo()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pathA = dir.filePath(QStringLiteral("copy_a.bin"));
    const QString pathB = dir.filePath(QStringLiteral("copy_b.bin"));
    QVERIFY(writeBytes(pathA, QByteArray::fromHex("1122334455667788")));
    QVERIFY(writeBytes(pathB, QByteArray::fromHex("1122AABB55667788")));

    BinaryComparePage page;
    page.resize(1100, 680);
    page.show();
    page.openPair(pathA, pathB, true);
    QProgressBar* bar = page.findChild<QProgressBar*>(QStringLiteral("binaryProgressBar"));
    QVERIFY(bar != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(bar->value(), bar->maximum(), 8000);

    HexViewWidget* left = page.leftHexView();
    HexViewWidget* right = page.rightHexView();
    QVERIFY(left && right);

    // Copy Right -> Left via current diff block (no manual selection needed).
    page.copyRightToLeft();
    QVERIFY(left->hasEdits());
    QCOMPARE(left->readBytesAt(2, 2), QByteArray::fromHex("AABB"));
    QVERIFY(left->undoEdit());
    QCOMPARE(left->readBytesAt(2, 2), QByteArray::fromHex("3344"));

    // Select bytes [2..3] on left via Shift+Right and copy Left -> Right.
    left->selectLogicalOffset(2);
    QKeyEvent shiftRight(QEvent::KeyPress, Qt::Key_Right, Qt::ShiftModifier);
    QCoreApplication::sendEvent(left, &shiftRight);
    QCOMPARE(left->selectionLength(), static_cast<quint64>(2));
    page.copyLeftToRight();
    QVERIFY(right->hasEdits());
    QCOMPARE(right->readBytesAt(2, 2), QByteArray::fromHex("3344"));

    // Undo restores right side cleanly in one step.
    QVERIFY(right->undoEdit());
    QCOMPARE(right->readBytesAt(2, 2), QByteArray::fromHex("AABB"));
    QVERIFY(!right->hasEdits());
}

void BinaryComparePageTests::inlineSearchWildcardAndPrefs()
{
    // 1. HexSearchBar wildcard parsing
    QByteArray pat;
    QByteArray mask;
    QString err;
    QVERIFY(HexSearchBar::parseHexSearchPattern(QStringLiteral("DE ?? A? ?F"), &pat, &mask, &err));
    QCOMPARE(pat.size(), 4);
    QCOMPARE(mask.size(), 4);
    QCOMPARE(static_cast<unsigned char>(mask[0]), static_cast<unsigned char>(0xFF));
    QCOMPARE(static_cast<unsigned char>(mask[1]), static_cast<unsigned char>(0x00));
    QCOMPARE(static_cast<unsigned char>(mask[2]), static_cast<unsigned char>(0xF0));
    QCOMPARE(static_cast<unsigned char>(mask[3]), static_cast<unsigned char>(0x0F));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pathA = dir.filePath(QStringLiteral("search_a.bin"));
    const QString pathB = dir.filePath(QStringLiteral("search_b.bin"));
    QVERIFY(writeBytes(pathA, QByteArray::fromHex("0011DE77A52F9988")));
    QVERIFY(writeBytes(pathB, QByteArray::fromHex("0011DE77A52F9988")));

    {
        BinaryComparePage page;
        page.resize(1100, 680);
        page.show();
        page.openPair(pathA, pathB, true);
        QProgressBar* bar = page.findChild<QProgressBar*>(QStringLiteral("binaryProgressBar"));
        QTRY_COMPARE_WITH_TIMEOUT(bar->value(), bar->maximum(), 8000);

        // Open inline search bar, search wildcard pattern "DE ?? A? ?F".
        page.openFindBar(false);
        auto* searchBar = page.findChild<HexSearchBar*>(QStringLiteral("hexSearchBar"));
        QVERIFY(searchBar != nullptr && searchBar->isVisible());
        auto* input = searchBar->findChild<QLineEdit*>(QStringLiteral("hexSearchInput"));
        QVERIFY(input != nullptr);
        input->setText(QStringLiteral("DE ?? A? ?F"));
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QCoreApplication::sendEvent(input, &enter);

        QLabel* status = page.findChild<QLabel*>(QStringLiteral("binaryStatusLabel"));
        QTRY_VERIFY_WITH_TIMEOUT(status->text().contains(QStringLiteral("00000002")), 5000);

        // Toggle ASCII column off & change bytes-per-line to 8; verify persisted to QSettings.
        auto* asciiCheck = page.findChild<QCheckBox*>(QStringLiteral("binaryShowAscii"));
        QVERIFY(asciiCheck != nullptr);
        asciiCheck->setChecked(false);
        QVERIFY(!page.leftHexView()->showAsciiColumn());
        auto* lineBytes = page.findChild<QLineEdit*>(QStringLiteral("binaryLineBytes"));
        QVERIFY(lineBytes != nullptr);
        lineBytes->setText(QStringLiteral("8"));
        QVERIFY(QMetaObject::invokeMethod(lineBytes, "editingFinished", Qt::DirectConnection));
    }

    // New page loads persisted preferences from sandboxed QSettings.
    BinaryComparePage restored;
    QVERIFY(!restored.leftHexView()->showAsciiColumn());
    auto* restoredLineBytes = restored.findChild<QLineEdit*>(QStringLiteral("binaryLineBytes"));
    QVERIFY(restoredLineBytes != nullptr);
    QCOMPARE(restoredLineBytes->text(), QStringLiteral("8"));
}

void BinaryComparePageTests::navHistoryAndBinaryPatch()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pathA = dir.filePath(QStringLiteral("hist_a.bin"));
    const QString pathB = dir.filePath(QStringLiteral("hist_b.bin"));
    const QString patchPath = dir.filePath(QStringLiteral("hist.bfcpatch"));

    QByteArray dataA(256, char(0x10));
    QByteArray dataB = dataA;
    dataB[16] = char(0xAA);
    dataB[64] = char(0xCC);
    dataB[128] = char(0xBB);
    QVERIFY(writeBytes(pathA, dataA));
    QVERIFY(writeBytes(pathB, dataB));

    BinaryComparePage page;
    page.resize(1100, 680);
    page.show();
    page.openPair(pathA, pathB, true);
    QProgressBar* bar = page.findChild<QProgressBar*>(QStringLiteral("binaryProgressBar"));
    QVERIFY(bar != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(bar->value(), bar->maximum(), 8000);

    // Compare lands on diff #0 (16); jump to diff #1 (64) and diff #2 (128) -> verify Back/Forward
    const quint64 offset0 = page.currentLogicalOffset();
    auto* nextDiffAct = page.findChild<QAction*>(QStringLiteral("binaryNextDifferenceAction"));
    QVERIFY(nextDiffAct != nullptr);
    nextDiffAct->trigger();
    QCoreApplication::processEvents();
    const quint64 offset1 = page.currentLogicalOffset();
    nextDiffAct->trigger();
    QCoreApplication::processEvents();
    const quint64 offset2 = page.currentLogicalOffset();
    QVERIFY(offset0 != offset1 && offset1 != offset2);
    QVERIFY(page.navHistorySize() >= 3);
    QVERIFY(page.navigateHistoryBack());
    QCOMPARE(page.currentLogicalOffset(), offset1);
    QVERIFY(page.navigateHistoryBack());
    QCOMPARE(page.currentLogicalOffset(), offset0);
    QVERIFY(page.navigateHistoryForward());
    QCOMPARE(page.currentLogicalOffset(), offset1);
    QVERIFY(page.navigateHistoryForward());
    QCOMPARE(page.currentLogicalOffset(), offset2);

    // Export binary patch & apply forward/reverse
    QString err;
    QVERIFY2(page.exportBinaryPatchTo(patchPath, &err), qPrintable(err));
    QVERIFY2(page.applyBinaryPatchFile(patchPath, false, false, &err), qPrintable(err));
    QTRY_VERIFY_WITH_TIMEOUT(!page.busy(), 8000);
    QFile fA(pathA);
    QVERIFY(fA.open(QIODevice::ReadOnly));
    QCOMPARE(fA.readAll(), dataB);
    fA.close();

    QVERIFY2(page.applyBinaryPatchFile(patchPath, false, true, &err), qPrintable(err));
    QTRY_VERIFY_WITH_TIMEOUT(!page.busy(), 8000);
    QVERIFY(fA.open(QIODevice::ReadOnly));
    QCOMPARE(fA.readAll(), dataA);
}

void BinaryComparePageTests::v650UnifiedPaintBookmarksAndInspector()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pathA = dir.filePath(QStringLiteral("plain_a.bin"));
    const QString pathB = dir.filePath(QStringLiteral("plain_b.bin"));
    QByteArray dataA(96, char(0x11));
    QByteArray dataB = dataA;
    dataB[5] = char(0x22);
    dataB[0x25] = char(0x77);
    QVERIFY(writeBytes(pathA, dataA));
    QVERIFY(writeBytes(pathB, dataB));

    BinaryComparePage page;
    page.resize(1100, 680);
    page.show();
    page.openPair(pathA, pathB, true);
    QProgressBar* bar = page.findChild<QProgressBar*>(QStringLiteral("binaryProgressBar"));
    QVERIFY(bar != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(bar->value(), bar->maximum(), 8000);

    HexViewWidget* leftHex = page.leftHexView();
    HexViewWidget* rightHex = page.rightHexView();
    QVERIFY(leftHex && rightHex && !leftHex->hasAlignmentGaps());

    // 1. Default (non-gap) paint branch must visually render first pending nibble "A_"
    leftHex->selectLogicalOffset(5);
    leftHex->setFocus();
    QCoreApplication::processEvents();
    const QImage beforeNibble = leftHex->viewport()->grab().toImage();
    QTest::keyClick(leftHex, Qt::Key_A);
    QCoreApplication::processEvents();
    const QImage afterNibble = leftHex->viewport()->grab().toImage();
    QVERIFY2(beforeNibble != afterNibble,
             "First hex nibble 'A_' must visibly render in default non-gap paint branch");
    QTest::keyClick(leftHex, Qt::Key_F);
    QCoreApplication::processEvents();
    QCOMPARE(leftHex->readBytesAt(5, 1), QByteArray::fromHex("AF"));

    // 2. Toggle bookmark binds to selected cursor byte (0x25), not viewport top (0x00), and syncs to Hex canvas
    leftHex->selectLogicalOffset(0x25);
    QCoreApplication::processEvents();
    auto* bmAct = page.findChild<QAction*>(QStringLiteral("binaryToggleBookmarkAction"));
    QVERIFY(bmAct != nullptr);
    bmAct->trigger();
    QCoreApplication::processEvents();
    QVERIFY2(leftHex->bookmarks().contains(0x25) && !leftHex->bookmarks().contains(0),
             "Bookmark must bind to selected cursor byte offset instead of viewport top");
    QVERIFY2(rightHex->bookmarks().contains(0x25),
             "Right hex canvas must receive synced bookmark offset");

    // 3. Clicking column header (y=4) must NOT overwrite selected byte offset
    const quint64 beforeHeaderClick = leftHex->selectedLogicalOffset();
    QTest::mouseClick(leftHex->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(120, 4));
    QCoreApplication::processEvents();
    QCOMPARE(leftHex->selectedLogicalOffset(), beforeHeaderClick);

    // 4. Bookmark stepping across LeftOnly insertion gap must advance cleanly without looping
    const QString insPathA = dir.filePath(QStringLiteral("ins_a.bin"));
    const QString insPathB = dir.filePath(QStringLiteral("ins_b.bin"));
    QByteArray insA(16, char(0x30));
    insA.append(QByteArray(16, char(0xAA)));
    insA.append(QByteArray(32, char(0x40)));
    QByteArray insB(16, char(0x30));
    insB.append(QByteArray(32, char(0x40)));
    QVERIFY(writeBytes(insPathA, insA));
    QVERIFY(writeBytes(insPathB, insB));
    page.openPair(insPathA, insPathB, true);
    QTRY_COMPARE_WITH_TIMEOUT(bar->value(), bar->maximum(), 8000);
    leftHex->selectLogicalOffset(0x15);
    QCoreApplication::processEvents();
    bmAct->trigger();
    leftHex->selectLogicalOffset(0x28);
    QCoreApplication::processEvents();
    bmAct->trigger();
    auto* nextBmAct = page.findChild<QAction*>(QStringLiteral("binaryNextBookmarkAction"));
    QVERIFY(nextBmAct != nullptr);
    leftHex->selectLogicalOffset(0x00);
    QCoreApplication::processEvents();
    nextBmAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(page.currentLogicalOffset(), quint64(0x15));
    nextBmAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(page.currentLogicalOffset(), quint64(0x28));

    // 5. Report shortcut must not conflict with Command Palette Ctrl+Shift+P, and inspector shows full tooltip
    auto* reportAct = page.findChild<QAction*>(QStringLiteral("viewReportAction"));
    QVERIFY(reportAct != nullptr);
    QVERIFY(reportAct->shortcut() != QKeySequence(QStringLiteral("Ctrl+Shift+P")));
    auto* inspectorLeftRow = page.findChild<QLabel*>(QStringLiteral("hexInspectorLeftRow"));
    QVERIFY(inspectorLeftRow != nullptr);
    QVERIFY(inspectorLeftRow->toolTip().contains(QStringLiteral("ASCII:")));
    QVERIFY(inspectorLeftRow->toolTip().contains(QStringLiteral("UTF-8:")));
    QVERIFY(inspectorLeftRow->toolTip().contains(QStringLiteral("UTF-16LE:")));

    // 6. v6.6.0-2: UTF-8/UTF-16 true decoding in Data Inspector, UTF-8 text replace,
    // search with unsaved edits, 24h formatted metadata, and initial viewModeLabel text.
    const QString utfPathA = dir.filePath(QStringLiteral("utf_a.bin"));
    const QString utfPathB = dir.filePath(QStringLiteral("utf_b.bin"));
    QByteArray utfData;
    utfData.append(QString::fromUtf8("中文").toUtf8());
    utfData.append(QByteArray("hello world"));
    utfData.append(QByteArray("\x2D\x4E", 2)); // '中' in UTF-16LE
    QVERIFY(writeBytes(utfPathA, utfData));
    QVERIFY(writeBytes(utfPathB, utfData));
    page.openPair(utfPathA, utfPathB, true);
    QTRY_COMPARE_WITH_TIMEOUT(bar->value(), bar->maximum(), 8000);
    leftHex->selectLogicalOffset(0);
    QCoreApplication::processEvents();
    QVERIFY2(inspectorLeftRow->toolTip().contains(QString::fromUtf8("UTF-8:'中'(U+4E2D)")),
             qPrintable(inspectorLeftRow->toolTip()));
    leftHex->selectLogicalOffset(static_cast<quint64>(utfData.size() - 2));
    QCoreApplication::processEvents();
    QVERIFY2(inspectorLeftRow->toolTip().contains(QString::fromUtf8("UTF-16LE:'中'(U+4E2D)")),
             qPrintable(inspectorLeftRow->toolTip()));
    auto* viewModeLbl = page.findChild<QLabel*>(QStringLiteral("viewModeLabel"));
    QVERIFY(viewModeLbl != nullptr && viewModeLbl->text() == QString::fromUtf8("显示：全部内容"));
    auto* leftInfo = page.findChild<QLabel*>(QStringLiteral("paneInfoLabel"));
    QVERIFY(leftInfo != nullptr && !leftInfo->text().contains(QStringLiteral("AM"))
            && !leftInfo->text().contains(QStringLiteral("PM")));

    // Edit a byte and verify search + UTF-8 text replace still works with unsaved edits
    QVERIFY(leftHex->replaceBytes(0, QByteArray(1, char(0x21))));
    QVERIFY(page.hasUnsavedEdits());
    auto* searchBar = page.findChild<HexSearchBar*>(QStringLiteral("hexSearchBar"));
    auto* fmtCombo = searchBar ? searchBar->findChild<QComboBox*>(QStringLiteral("hexSearchFormat")) : nullptr;
    auto* findEdit = searchBar ? searchBar->findChild<QLineEdit*>(QStringLiteral("hexSearchInput")) : nullptr;
    auto* replEdit = searchBar ? searchBar->findChild<QLineEdit*>(QStringLiteral("hexReplaceInput")) : nullptr;
    auto* nextFindBtn = searchBar ? searchBar->findChild<QToolButton*>(QStringLiteral("hexFindNextButton")) : nullptr;
    auto* replOneBtn = searchBar ? searchBar->findChild<QToolButton*>(QStringLiteral("hexReplaceOneButton")) : nullptr;
    QVERIFY(fmtCombo && findEdit && replEdit && nextFindBtn && replOneBtn);
    fmtCombo->setCurrentIndex(1); // UTF-8 text mode
    findEdit->setText(QStringLiteral("hello"));
    nextFindBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(!page.busy() && replOneBtn->isEnabled(), 5000);
    replEdit->setText(QStringLiteral("HELLO"));
    replOneBtn->click();
    QCoreApplication::processEvents();
    QCOMPARE(leftHex->readBytesAt(6, 5), QByteArray("HELLO"));
}

void BinaryComparePageTests::v670OverviewBinsAutoLineBytesAndInspector()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pathA = dir.filePath(QStringLiteral("dense_a.bin"));
    const QString pathB = dir.filePath(QStringLiteral("dense_b.bin"));
    QByteArray dataA(256 * 1024, char(0x00));
    QByteArray dataB = dataA;
    // Create >20 spaced diffs early + diffs near the very end (95%-100%)
    for (int i = 0; i < 40; ++i) {
        dataB[i * 128] = char(0xAA);
    }
    dataB[dataB.size() - 64] = char(0xFF);
    dataB[dataB.size() - 1] = char(0xEE);
    QVERIFY(writeBytes(pathA, dataA));
    QVERIFY(writeBytes(pathB, dataB));

    // Core engine must keep full-file overview bins even past maxDifferences limit
    bincompare::CompareOptions opts;
    opts.maxDifferences = 10;
    opts.stopAfterMaxDifferences = false;
    opts.buildFullOverview = true;
    opts.bufferSize = 64 * 1024;
    opts.progressIntervalBytes = 64 * 1024;
    const bincompare::CompareResult res = bincompare::compareFiles(
        pathA.toUtf8().toStdString(), pathB.toUtf8().toStdString(), opts);
    QVERIFY(res.ok);
    QVERIFY(res.maxDifferencesReached);
    QCOMPARE(res.overviewBins.size(), bincompare::CompareResult::kOverviewBinCount);
    QVERIFY2(res.overviewBins.back() > 0, "tail overview bin must be marked even after maxDifferences cap");

    settingsstore::writeBinaryBytesPerLine(16);
    BinaryComparePage page;
    page.resize(2560, 1100);
    page.show();
    QCoreApplication::processEvents();
    QCOMPARE(page.leftHexView()->bytesPerLine(), 32);

    page.resize(1000, 680);
    QCoreApplication::processEvents();
    QCOMPARE(page.leftHexView()->bytesPerLine(), 16);

    page.openPair(pathA, pathB, true);
    QProgressBar* bar = page.findChild<QProgressBar*>(QStringLiteral("binaryProgressBar"));
    QVERIFY(bar != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(bar->value(), bar->maximum(), 8000);
    auto* inspBar = page.findChild<QFrame*>(QStringLiteral("hexDataInspector"));
    auto* leftRow = page.findChild<QLabel*>(QStringLiteral("hexInspectorLeftRow"));
    auto* rightRow = page.findChild<QLabel*>(QStringLiteral("hexInspectorRightRow"));
    QVERIFY(inspBar != nullptr && leftRow != nullptr && rightRow != nullptr);
    // v9.4.0 BC5 restraint: HexInspectorBar starts hidden by default and opens via View menu toggle
    QVERIFY(!inspBar->isVisible());
    auto* inspToggle = page.findChild<QAction*>(QStringLiteral("hexDataInspectorToggleAction"));
    QVERIFY(inspToggle != nullptr && inspToggle->isCheckable() && !inspToggle->isChecked());
    inspToggle->setChecked(true);
    QCoreApplication::processEvents();
    QVERIFY(inspBar->isVisible());
    QVERIFY2(leftRow->toolTip().contains(QStringLiteral("i8:"))
                 && leftRow->toolTip().contains(QStringLiteral("UTF-8:"))
                 && leftRow->toolTip().contains(QStringLiteral("Bits:")),
             qPrintable(leftRow->toolTip()));
    // Structured multi-column HexInspectorBar with optional FILETIME/GUID toggle
    QVERIFY(rightRow->isVisible());
    QVERIFY(rightRow->toolTip().contains(QStringLiteral("Bits:")));
    auto* moreTypesBtn = page.findChild<QToolButton*>(QStringLiteral("hexInspectorMoreTypesButton"));
    auto* extRows = page.findChild<QWidget*>(QStringLiteral("hexInspectorExtendedRows"));
    QVERIFY(moreTypesBtn != nullptr && extRows != nullptr);
    QVERIFY(!moreTypesBtn->isChecked() && !extRows->isVisible());
    moreTypesBtn->setChecked(true);
    QCoreApplication::processEvents();
    QVERIFY(extRows->isVisible());
    moreTypesBtn->setChecked(false);
    // Bytes at offset 0x10..0x1F are equal in pathA & pathB -> 0 differing fields; byte at 0 differs -> >0 differing fields
    page.leftHexView()->selectLogicalOffset(0x10);
    QCoreApplication::processEvents();
    QCOMPARE(inspBar->property("inspectorDiffFieldCount").toInt(), 0);
    page.leftHexView()->selectLogicalOffset(0);
    QCoreApplication::processEvents();
    QVERIFY(inspBar->property("inspectorDiffFieldCount").toInt() > 0);
    inspToggle->setChecked(false);
    QCoreApplication::processEvents();
    QVERIFY(!inspBar->isVisible());
    // Completed progress bar auto-hides while retaining value() == maximum()
    QTRY_VERIFY_WITH_TIMEOUT(!bar->isVisible(), 1500);
}

void BinaryComparePageTests::v930ReadOnlyLockUtf16BothSearchAndInspector()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pathA = dir.filePath(QStringLiteral("ro_a.bin"));
    const QString pathB = dir.filePath(QStringLiteral("ro_b.bin"));

    // 16-byte header: 2025-01-01T00:00:00Z Windows FILETIME (133801632000000000ULL LE)
    // + 8 fixed bytes for deterministic GUID, then UTF-16LE "hello" in A and UTF-8 "ONLY_IN_RIGHT" in B.
    const quint64 ft2025 = 133801632000000000ULL;
    QByteArray header16;
    for (int i = 0; i < 8; ++i) {
        header16.append(static_cast<char>((ft2025 >> (i * 8)) & 0xFF));
    }
    header16.append(QByteArray::fromHex("1122334455667788"));
    QByteArray dataA = header16;
    dataA.append(QByteArray("\x68\x00\x65\x00\x6C\x00\x6C\x00\x6F\x00", 10)); // UTF-16LE "hello"
    dataA.append(QByteArray(32, char(0x20)));
    QByteArray dataB = header16;
    dataB.append(QByteArray(10, char(0x55)));
    dataB.append(QByteArray("ONLY_IN_RIGHT"));
    dataB.append(QByteArray(19, char(0x20)));
    QVERIFY(writeBytes(pathA, dataA));
    QVERIFY(writeBytes(pathB, dataB));

    // 1. Static UTF-16LE / UTF-16BE case-insensitive pattern encoding unit assertions
    QByteArray pat, mask;
    HexSearchBar::encodeTextSearchPattern(
        QStringLiteral("Ab"), HexSearchBar::SearchFormat::Utf16Le, true, &pat, &mask);
    QCOMPARE(pat, QByteArray::fromHex("41004200"));
    QCOMPARE(mask, QByteArray::fromHex("DFFF DFFF"));
    HexSearchBar::encodeTextSearchPattern(
        QStringLiteral("Ab"), HexSearchBar::SearchFormat::Utf16Be, true, &pat, &mask);
    QCOMPARE(pat, QByteArray::fromHex("00410042"));
    QCOMPARE(mask, QByteArray::fromHex("FFDF FFDF"));

    BinaryComparePage page;
    page.resize(1280, 760);
    page.show();
    page.openPair(pathA, pathB, true);
    auto* bar = page.findChild<QProgressBar*>(QStringLiteral("binaryProgressBar"));
    QVERIFY(bar != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(bar->value(), bar->maximum(), 8000);

    // 2. HexInspectorBar u64 / Windows FILETIME / Microsoft GUID
    page.leftHexView()->selectLogicalOffset(0);
    QCoreApplication::processEvents();
    auto* leftRow = page.findChild<QLabel*>(QStringLiteral("hexInspectorLeftRow"));
    QVERIFY(leftRow != nullptr);
    const QString tip = leftRow->toolTip();
    QVERIFY2(tip.contains(QStringLiteral("u64:133801632000000000")), qPrintable(tip));
    QVERIFY2(tip.contains(QStringLiteral("FILETIME:2025-01-01 00:00:00")), qPrintable(tip));
    QVERIFY2(tip.contains(QStringLiteral("GUID:{")) && tip.contains(QStringLiteral("-1122-334455667788}")), qPrintable(tip));

    // 3. Per-side read-only lock blocks editing, copyLeftToRight, insert, and delete on locked side
    auto* rightLockBtn = page.findChild<QToolButton*>(QStringLiteral("binaryRightReadOnlyLock"));
    QVERIFY(rightLockBtn != nullptr);
    page.setSideReadOnly(true, true);
    QCoreApplication::processEvents();
    QVERIFY(page.isSideReadOnly(true));
    QVERIFY(!page.isSideReadOnly(false));
    QVERIFY(rightLockBtn->isChecked());
    const QByteArray rightBefore = page.rightHexView()->readBytesAt(16, 10);
    page.leftHexView()->selectLogicalOffset(16);
    page.copyLeftToRight();
    QCoreApplication::processEvents();
    QCOMPARE(page.rightHexView()->readBytesAt(16, 10), rightBefore);
    QVERIFY(!page.hasUnsavedEdits());

    page.rightHexView()->setFocus();
    page.rightHexView()->selectLogicalOffset(16);
    QTest::keyClick(page.rightHexView(), Qt::Key_A);
    page.insertSelectedByte();
    page.deleteSelectedByte();
    QCoreApplication::processEvents();
    QVERIFY(!page.hasUnsavedEdits());

    // Unlock restores editing and copyLeftToRight
    page.setSideReadOnly(true, false);
    QCoreApplication::processEvents();
    QVERIFY(!page.isSideReadOnly(true));
    QVERIFY(!rightLockBtn->isChecked());

    // 4. UTF-16LE case-insensitive search + TargetMode::Both fallback to right pane
    auto* searchBar = page.findChild<HexSearchBar*>(QStringLiteral("hexSearchBar"));
    auto* nextFindBtn = searchBar ? searchBar->findChild<QToolButton*>(QStringLiteral("hexFindNextButton")) : nullptr;
    QVERIFY(searchBar != nullptr && nextFindBtn != nullptr);
    page.openFindBar(false);
    searchBar->setTargetMode(HexSearchBar::TargetMode::Left);
    searchBar->setSearchFormat(HexSearchBar::SearchFormat::Utf16Le);
    searchBar->setCaseInsensitive(true);
    searchBar->setPatternText(QStringLiteral("HeLlO"));
    nextFindBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(!page.busy() && page.currentLogicalOffset() == 16, 5000);

    // Search in TargetMode::Both for a UTF-8 token that exists ONLY in right file B
    searchBar->setTargetMode(HexSearchBar::TargetMode::Both);
    searchBar->setSearchFormat(HexSearchBar::SearchFormat::Utf8);
    searchBar->setCaseInsensitive(false);
    searchBar->setPatternText(QStringLiteral("ONLY_IN_RIGHT"));
    nextFindBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(!page.busy() && page.currentLogicalOffset() == 26, 5000);

    // Regression (v9.3.0 P1-4): Both-sides mode clicking Next repeatedly must step past match #1
    searchBar->setPatternText(QStringLiteral(" "));
    nextFindBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(!page.busy(), 5000);
    const quint64 firstSpaceOffset = page.currentLogicalOffset();
    nextFindBtn->click();
    QTRY_VERIFY_WITH_TIMEOUT(!page.busy() && page.currentLogicalOffset() > firstSpaceOffset, 5000);
}

int main(int argc, char* argv[])
{
    bfctest::BfcUiTestApp testApp(argc, argv, true);
    BinaryComparePageTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "test_binarycomparepage.moc"
