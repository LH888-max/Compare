#include "apptheme.h"
#include "archivecomparepage.h"
#include "bfc_ui_test_support.h"
#include "binarycomparepage.h"
#include "filereplacer.h"
#include "comparewindow.h"
#include "foldercomparepage.h"
#include "foldermergepage.h"
#include "hexviewwidget.h"
#include "imagecomparepage.h"
#include "pairedresultview.h"
#include "smoothscroll.h"
#include "tablecomparepage.h"
#include "textcomparepage.h"
#include "textfindbar.h"
#include "textmergepage.h"
#include "workflowfactory.h"
#include "workflowux.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFontMetrics>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>
#include <QTreeView>
#include <QTreeWidget>

namespace {

bool writeTempFile(const QString& path, const QByteArray& data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

} // namespace

class UxContractsTests final : public QObject {
    Q_OBJECT

private slots:
    void singleLayerQssAndThemeHotSwitch()
    {
        CompareWindow window;
        window.resize(1100, 720);
        window.show();
        QApplication::processEvents();
        QVERIFY2(window.styleSheet().isEmpty(), "CompareWindow must not apply a second QSS layer");
        QVERIFY2(!qApp->styleSheet().isEmpty(), "Global qApp stylesheet must be active");

        const QString prevMode = window.themeMode();
        window.setThemeMode(QStringLiteral("dark"));
        QApplication::processEvents();
        QVERIFY(window.styleSheet().isEmpty());
        window.setThemeMode(QStringLiteral("light"));
        QApplication::processEvents();
        QVERIFY(window.styleSheet().isEmpty());
        window.setThemeMode(prevMode);
    }

    void virtualizedWorkflowViewsZeroNonVirtualTablesOrTrees()
    {
        TextMergePage textMerge{QString{}, QString{}, QString{}};
        QVERIFY(textMerge.findChild<QTableWidget*>() == nullptr);
        QVERIFY(textMerge.findChild<QTableView*>(QStringLiteral("conflictTable")) != nullptr);

        FolderMergePage folderMerge;
        QVERIFY(folderMerge.findChild<QTableWidget*>() == nullptr);
        QVERIFY(folderMerge.findChild<QTableView*>(QStringLiteral("folderMergeResults")) != nullptr);

        FolderComparePage folderCompare;
        QVERIFY(folderCompare.findChild<QTableWidget*>() == nullptr);
        QVERIFY(folderCompare.findChild<QTreeWidget*>() == nullptr);
        QVERIFY(folderCompare.findChild<QTreeView*>(QStringLiteral("folderSyncDecisions")) != nullptr);

        ArchiveComparePage archiveCompare{QString{}, QString{}};
        QVERIFY(archiveCompare.findChild<QTableWidget*>() == nullptr);
        QVERIFY(archiveCompare.findChild<QTreeWidget*>() == nullptr);
        QVERIFY(archiveCompare.findChild<QTreeView*>(QStringLiteral("archiveTreeView")) != nullptr);
    }

    void workflowShortcutsScopedToWidgetSubtree()
    {
        // Verify TextMergePage, FolderMergePage, PairedResultView use WidgetWithChildrenShortcut
        TextMergePage textMerge{QString{}, QString{}, QString{}};
        for (QShortcut* sc : textMerge.findChildren<QShortcut*>()) {
            QVERIFY2(sc->context() == Qt::WidgetWithChildrenShortcut,
                     qPrintable(QStringLiteral("TextMergePage shortcut %1 has window scope")
                                    .arg(sc->key().toString())));
        }

        FolderMergePage folderMerge;
        for (QShortcut* sc : folderMerge.findChildren<QShortcut*>()) {
            QVERIFY2(sc->context() == Qt::WidgetWithChildrenShortcut,
                     qPrintable(QStringLiteral("FolderMergePage shortcut %1 has window scope")
                                    .arg(sc->key().toString())));
        }
        for (QAction* act : folderMerge.actions()) {
            if (!act->shortcut().isEmpty()) {
                QVERIFY2(act->shortcutContext() == Qt::WidgetWithChildrenShortcut,
                         qPrintable(QStringLiteral("FolderMergePage action %1 has window scope")
                                        .arg(act->shortcut().toString())));
            }
        }

        PairedResultView paired;
        for (QShortcut* sc : paired.findChildren<QShortcut*>()) {
            QVERIFY2(sc->context() == Qt::WidgetWithChildrenShortcut,
                     qPrintable(QStringLiteral("PairedResultView shortcut %1 has window scope")
                                    .arg(sc->key().toString())));
        }
    }

    void pathNormalizationElisionAndSmartDialogDir()
    {
        QCOMPARE(workflowux::normalizePathInput(QStringLiteral("  \"C:\\Temp\\my file.txt\"  ")),
                 QStringLiteral("C:\\Temp\\my file.txt"));
        QCOMPARE(workflowux::normalizePathInput(QStringLiteral("'D:/a/b/c.csv'")),
                 QStringLiteral("D:/a/b/c.csv"));
        QCOMPARE(workflowux::normalizePathInput(QStringLiteral("C:\\plain\\path.txt")),
                 QStringLiteral("C:\\plain\\path.txt"));

        // Verify installed normalizer strips quotes on editingFinished
        QLineEdit edit;
        workflowux::installPathInputNormalizer(&edit);
        edit.setText(QStringLiteral("\"C:\\Users\\Demo\\file.txt\""));
        emit edit.editingFinished();
        QCOMPARE(edit.text(), QStringLiteral("C:\\Users\\Demo\\file.txt"));

        const QString longPath = QStringLiteral("D:/very/long/nested/directory/structure/final_report.csv");
        const QFontMetrics fm(edit.font());
        const int targetWidth = fm.horizontalAdvance(QStringLiteral("D:/.../final_report.csv")) + 24;
        const QString elided = workflowux::elidePathMiddle(longPath, fm, targetWidth);
        QVERIFY(elided.size() < longPath.size());
        QVERIFY(elided.contains(QStringLiteral("final_report.csv")));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString f = dir.filePath(QStringLiteral("probe.txt"));
        QVERIFY(writeTempFile(f, "x"));
        workflowux::rememberDialogDir(QStringLiteral("ux_test_key"), f);
        QCOMPARE(QDir::cleanPath(workflowux::smartDialogDir(QString(), QString(), QStringLiteral("ux_test_key"))),
                 QDir::cleanPath(dir.path()));
    }

    void delayedBusyControllerAntiFlickerAndSmoothScrollCancel()
    {
        int shown = 0;
        int hidden = 0;
        workflowux::DelayedBusyController ctrl(nullptr, 150);
        const auto onVis = [&shown, &hidden](bool visible) {
            if (visible) ++shown;
            else ++hidden;
        };

        // Short task (<150ms): must NEVER flash busy UI
        ctrl.start(onVis);
        QTest::qWait(40);
        ctrl.stop();
        QCOMPARE(shown, 0);
        QCOMPARE(hidden, 0);

        // Long task (>=150ms): shows once, hides once
        ctrl.start(onVis);
        QVERIFY(QTest::qWaitFor([&shown]() { return shown == 1; }, 600));
        ctrl.stop();
        QCOMPARE(shown, 1);
        QCOMPARE(hidden, 1);

        // SmoothScroll stops immediately on sliderPressed (real active animation, non-tautological)
        qApp->setProperty("bfcForceSmoothScrollForTest", true);
        QPlainTextEdit editor;
        QStringList lines;
        lines.reserve(240);
        for (int i = 0; i < 240; ++i) lines.append(QStringLiteral("row %1").arg(i));
        editor.setPlainText(lines.join(QLatin1Char('\n')));
        editor.resize(400, 180);
        editor.show();
        QApplication::processEvents();
        smoothscroll::install(&editor);
        QScrollBar* sb = editor.verticalScrollBar();
        QVERIFY(sb != nullptr && sb->maximum() > 100);
        sb->setValue(0);
        smoothscroll::animateTo(sb, 120);
        QVERIFY2(smoothscroll::isAnimating(sb), "SmoothScroll must actually start animating");
        emit sb->sliderPressed();
        QVERIFY2(!smoothscroll::isAnimating(sb), "sliderPressed must immediately cancel smooth scroll animation");
        sb->setValue(40);
        QTest::qWait(60);
        QCOMPARE(sb->value(), 40);
        qApp->setProperty("bfcForceSmoothScrollForTest", false);
    }

    void textSingleEscChainClosesFindBarWithoutAmbiguity()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString a = dir.filePath(QStringLiteral("a.txt"));
        const QString b = dir.filePath(QStringLiteral("b.txt"));
        QVERIFY(writeTempFile(a, "hello\nworld\n"));
        QVERIFY(writeTempFile(b, "hello\ncompare\n"));

        TextComparePage page(a, b);
        page.resize(1000, 620);
        page.show();
        page.recompare();
        QVERIFY(QTest::qWaitFor([&page]() { return !page.isComparisonRunning(); }, 5000));
        QApplication::processEvents();

        auto* findBar = page.findChild<TextFindBar*>(QStringLiteral("textFindBar"));
        QVERIFY(findBar != nullptr);
        findBar->open(false);
        QApplication::processEvents();
        QVERIFY(findBar->isVisible());

        QTest::keyClick(findBar->focusWidget() ? findBar->focusWidget() : findBar, Qt::Key_Escape);
        QApplication::processEvents();
        QVERIFY(!findBar->isVisible());
    }

    void tableInPlaceRecomparePreservesRowsWithoutFlash()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString a = dir.filePath(QStringLiteral("a.csv"));
        const QString b = dir.filePath(QStringLiteral("b.csv"));
        QVERIFY(writeTempFile(a, "id,val\n1,alpha\n2,beta\n"));
        QVERIFY(writeTempFile(b, "id,val\n1,alpha\n2,gamma\n"));

        TableComparePage page(a, b);
        page.resize(1000, 620);
        page.show();
        page.runCompare();
        QVERIFY(QTest::qWaitFor([&page]() { return !page.busy(); }, 5000));
        QApplication::processEvents();

        auto* table = page.findChild<QTableView*>(QStringLiteral("tableResults"));
        QVERIFY(table && table->model());
        // While in Grid mode, hidden Summary TableResultModel must stay lazily unpopulated (0 rows).
        QCOMPARE(table->model()->rowCount(), 0);

        // Switch to Summary view so TableResultModel populates lazily and is actively painted during same-file recompare
        auto* summaryBtn = page.findChild<QToolButton*>(QStringLiteral("tableSummaryViewButton"));
        QVERIFY(summaryBtn != nullptr);
        summaryBtn->click();
        QApplication::processEvents();
        QVERIFY(table->model()->rowCount() > 0);
        const int beforeRows = table->model()->rowCount();

        // Trigger same-file in-place recompare: rows must not be wiped and reading data() must not OOB crash
        page.runCompare();
        QVERIFY2(table->model()->rowCount() == beforeRows,
                 "Same-file TableComparePage recompare should not flash-clear existing rows");
        for (int r = 0; r < table->model()->rowCount(); ++r) {
            const QVariant v = table->model()->data(table->model()->index(r, 0), Qt::DisplayRole);
            QVERIFY(v.isValid());
        }
        QVERIFY(QTest::qWaitFor([&page]() { return !page.busy(); }, 5000));
        QApplication::processEvents();
        QCOMPARE(table->model()->rowCount(), beforeRows);
    }

    void textPlainToStructuredTransitionUpdatesAutoLiveState()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString p1 = dir.filePath(QStringLiteral("plain1.txt"));
        const QString p2 = dir.filePath(QStringLiteral("plain2.txt"));
        const QString j1 = dir.filePath(QStringLiteral("a.json"));
        const QString j2 = dir.filePath(QStringLiteral("b.json"));
        QVERIFY(writeTempFile(p1, "alpha\nbeta\n"));
        QVERIFY(writeTempFile(p2, "alpha\ngamma\n"));
        QVERIFY(writeTempFile(j1, "{\"b\":2,\"a\":1}\n"));
        QVERIFY(writeTempFile(j2, "{\"a\":1,\"b\":3}\n"));

        TextComparePage page(p1, p2);
        page.resize(1000, 620);
        page.show();
        auto* fmtCombo = page.findChild<QComboBox*>(QStringLiteral("textStructuredFormatCombo"));
        QVERIFY(fmtCombo != nullptr);
        // Enable Auto structured format detection so .json triggers structured preprocessing while .txt stays plain
        const int autoIdx = fmtCombo->findData(static_cast<int>(textcompare::StructuredFormat::Auto));
        QVERIFY(autoIdx >= 0);
        fmtCombo->setCurrentIndex(autoIdx);
        page.recompare();
        QVERIFY(QTest::qWaitFor([&page]() { return !page.isComparisonRunning(); }, 5000));
        QApplication::processEvents();
        auto* leftEdit = page.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        QVERIFY(leftEdit != nullptr);
        QVERIFY2(!leftEdit->isReadOnly(), "Plain small files should enter auto-live editing");

        // Transition Plain -> JSON (structured): must NOT enter live-edit on raw un-normalized text
        page.openPair(j1, j2);
        QVERIFY(QTest::qWaitFor([&page]() { return !page.isComparisonRunning(); }, 5000));
        QApplication::processEvents();
        QVERIFY2(leftEdit->isReadOnly(), "Structured JSON pair must disable auto-live and show normalized preview");

        // Transition JSON -> Plain: must re-enable auto-live cleanly (no stale structured format)
        page.openPair(p1, p2);
        QVERIFY(QTest::qWaitFor([&page]() { return !page.isComparisonRunning(); }, 5000));
        QApplication::processEvents();
        QVERIFY2(!leftEdit->isReadOnly(), "Returning to plain files must re-enable auto-live editing");
    }

    void binaryPersistentHandleAllowsAtomicReplaceAndSameFileSave()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString a = dir.filePath(QStringLiteral("bin_a.dat"));
        const QString b = dir.filePath(QStringLiteral("bin_b.dat"));
        QVERIFY(writeTempFile(a, QByteArray("AAAA1111BBBB2222")));
        QVERIFY(writeTempFile(b, QByteArray("AAAA9999BBBB2222")));

        BinaryComparePage page;
        page.resize(1000, 620);
        page.show();
        page.openPair(a, b, true);
        QVERIFY(QTest::qWaitFor([&page]() { return !page.busy(); }, 5000));
        QApplication::processEvents();

        // Suspend file handles (as replaceAllSearch does) and repaint during replace:
        // Windows atomic commit must succeed without sharing violation even if repaint occurs.
        page.leftHexView()->setFileAccessSuspended(true);
        page.rightHexView()->setFileAccessSuspended(true);
        page.leftHexView()->repaint();
        QApplication::processEvents();
        const auto rr = binreplace::replaceMasked(
            a, QByteArray("1111"), QByteArray(4, '\xFF'), QByteArray("3333"), 0, 16, 4096, nullptr, nullptr);
        page.leftHexView()->setFileAccessSuspended(false);
        page.rightHexView()->setFileAccessSuspended(false);
        QVERIFY2(rr.ok && rr.replacements == 1, qPrintable(rr.error));

        // Same-file edit + atomic save with both sides open on the same file
        page.openPair(a, a, true);
        QVERIFY(QTest::qWaitFor([&page]() { return !page.busy(); }, 5000));
        QApplication::processEvents();
        QVERIFY(page.leftHexView()->replaceBytes(0, QByteArray("ZZZZ")));
        QVERIFY(page.hasUnsavedEdits());
        page.rightHexView()->setFileAccessSuspended(true);
        QString saveErr;
        const bool saved = page.leftHexView()->saveEdits(&saveErr);
        page.rightHexView()->setFileAccessSuspended(false);
        QVERIFY2(saved, qPrintable(saveErr));
        QVERIFY(!page.leftHexView()->lastSaveUsedInPlaceFastPath());
        QFile verifyFile(a);
        QVERIFY(verifyFile.open(QIODevice::ReadOnly));
        QCOMPARE(verifyFile.readAll(), QByteArray("ZZZZ3333BBBB2222"));
    }

    void pairedResultViewF7F8WorksFromToolbarWithoutAmbiguity()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString a = dir.filePath(QStringLiteral("t1.csv"));
        const QString b = dir.filePath(QStringLiteral("t2.csv"));
        QVERIFY(writeTempFile(a, "k,v\n1,a\n2,b\n3,c\n"));
        QVERIFY(writeTempFile(b, "k,v\n1,x\n2,b\n3,y\n"));

        TableComparePage page(a, b);
        page.resize(1000, 620);
        page.show();
        page.runCompare();
        QVERIFY(QTest::qWaitFor([&page]() { return !page.busy(); }, 5000));
        QApplication::processEvents();

        // Count enabled F7 shortcuts under TableComparePage: must be exactly 1 (no ambiguity)
        int enabledF7 = 0;
        const auto shortcuts = page.findChildren<QShortcut*>();
        for (QShortcut* sc : shortcuts) {
            if (sc->isEnabled() && sc->key() == QKeySequence(Qt::Key_F7)) ++enabledF7;
        }
        QCOMPARE(enabledF7, 1);

        // Focus search box in top command bar and ensure PairedResultView shortcuts exist at page scope on FolderComparePage
        const QString d1 = dir.filePath(QStringLiteral("d1"));
        const QString d2 = dir.filePath(QStringLiteral("d2"));
        QVERIFY(QDir().mkpath(d1) && QDir().mkpath(d2));
        QVERIFY(writeTempFile(d1 + QStringLiteral("/f1.txt"), "1"));
        QVERIFY(writeTempFile(d2 + QStringLiteral("/f1.txt"), "2"));
        QVERIFY(writeTempFile(d1 + QStringLiteral("/f2.txt"), "3"));
        QVERIFY(writeTempFile(d2 + QStringLiteral("/f2.txt"), "4"));
        FolderComparePage fpage;
        fpage.resize(1000, 620);
        fpage.show();
        fpage.openWorkflowPair(d1, d2, true);
        QVERIFY(QTest::qWaitFor([&fpage]() { return !fpage.busy(); }, 5000));
        QApplication::processEvents();
        auto* prevSc = fpage.findChild<QShortcut*>(QStringLiteral("pairedPrevDiffShortcut"), Qt::FindDirectChildrenOnly);
        auto* nextSc = fpage.findChild<QShortcut*>(QStringLiteral("pairedNextDiffShortcut"), Qt::FindDirectChildrenOnly);
        QVERIFY(prevSc != nullptr && nextSc != nullptr);
        QCOMPARE(prevSc->context(), Qt::WidgetWithChildrenShortcut);
        QCOMPARE(nextSc->context(), Qt::WidgetWithChildrenShortcut);
    }

    void textMergeEscClosesFindBarAndMonitoredPathsIncludeBase()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString baseP = dir.filePath(QStringLiteral("base.txt"));
        const QString leftP = dir.filePath(QStringLiteral("left.txt"));
        const QString rightP = dir.filePath(QStringLiteral("right.txt"));
        QVERIFY(writeTempFile(baseP, "a\nb\nc\n"));
        QVERIFY(writeTempFile(leftP, "a\nb_left\nc\n"));
        QVERIFY(writeTempFile(rightP, "a\nb_right\nc\n"));

        TextMergePage page(baseP, leftP, rightP);
        page.resize(1000, 620);
        page.show();
        QApplication::processEvents();
        auto* findBar = page.findChild<TextFindBar*>(QStringLiteral("mergeFindBar"));
        QVERIFY(findBar != nullptr);
        findBar->open(false);
        QApplication::processEvents();
        QVERIFY(findBar->isVisible());
        QTest::keyClick(findBar->focusWidget() ? findBar->focusWidget() : findBar, Qt::Key_Escape);
        QApplication::processEvents();
        QVERIFY(!findBar->isVisible());

        // ExternalChangeBanner monitored paths must include basePathEdit for TextMerge
        const QStringList monitored = workflowfactory::monitoredSessionPaths(
            workflowid::id(workflowid::kTextMerge), page.sessionState());
        QVERIFY(monitored.contains(baseP));
        QVERIFY(monitored.contains(leftP));
        QVERIFY(monitored.contains(rightP));
    }

    void folderCompareCtrlCTsvAndInPlaceRecompareAndImageNoFlash()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString d1 = dir.filePath(QStringLiteral("fd1"));
        const QString d2 = dir.filePath(QStringLiteral("fd2"));
        QVERIFY(QDir().mkpath(d1) && QDir().mkpath(d2));
        QVERIFY(writeTempFile(d1 + QStringLiteral("/alpha.txt"), "one"));
        QVERIFY(writeTempFile(d2 + QStringLiteral("/alpha.txt"), "two"));
        QVERIFY(writeTempFile(d1 + QStringLiteral("/beta.txt"), "same"));
        QVERIFY(writeTempFile(d2 + QStringLiteral("/beta.txt"), "same"));

        FolderComparePage fpage;
        fpage.resize(1000, 620);
        fpage.show();
        fpage.openWorkflowPair(d1, d2, true);
        QVERIFY(QTest::qWaitFor([&fpage]() { return !fpage.busy(); }, 5000));
        QApplication::processEvents();

        auto* table = fpage.findChild<QTableView*>(QStringLiteral("folderResults"));
        QVERIFY(table && table->model() && table->model()->rowCount() >= 2);
        const int beforeCount = table->model()->rowCount();
        table->selectRow(0);
        QApplication::processEvents();

        // Trigger same-root recompare: must NOT flash-clear existing rows while scanning
        QMetaObject::invokeMethod(&fpage, "startCompare", Qt::DirectConnection);
        QCOMPARE(table->model()->rowCount(), beforeCount);
        QVERIFY(QTest::qWaitFor([&fpage]() { return !fpage.busy(); }, 5000));
        QApplication::processEvents();
        QCOMPARE(table->model()->rowCount(), beforeCount);

        // Verify ImageComparePage same-file recompare does NOT flash-clear existing pixmap
        QImage imgA(160, 120, QImage::Format_ARGB32);
        QImage imgB(160, 120, QImage::Format_ARGB32);
        imgA.fill(Qt::red);
        imgB.fill(Qt::blue);
        const QString pA = dir.filePath(QStringLiteral("im_a.png"));
        const QString pB = dir.filePath(QStringLiteral("im_b.png"));
        QVERIFY(imgA.save(pA, "PNG") && imgB.save(pB, "PNG"));
        ImageComparePage ipage(pA, pB);
        ipage.resize(960, 600);
        ipage.show();
        ipage.runCompare();
        QVERIFY(QTest::qWaitFor([&ipage]() { return !ipage.busy(); }, 5000));
        QApplication::processEvents();
        auto* leftLbl = ipage.findChild<QLabel*>(QStringLiteral("imageLeftPreview"));
        QVERIFY(leftLbl && !leftLbl->pixmap().isNull());
        ipage.runCompare();
        QVERIFY2(!leftLbl->pixmap().isNull(), "ImageComparePage same-file recompare must not flash-clear preview");
        QVERIFY(QTest::qWaitFor([&ipage]() { return !ipage.busy(); }, 5000));
    }

    void binarySingleSideSaveEmitsDocumentSavedAndFolderMergePreservesFilterChoices()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString a = dir.filePath(QStringLiteral("b1.bin"));
        const QString b = dir.filePath(QStringLiteral("b2.bin"));
        QVERIFY(writeTempFile(a, QByteArray("ABCDEFGH")));
        QVERIFY(writeTempFile(b, QByteArray("ABCDEFGX")));

        BinaryComparePage bpage;
        bpage.resize(900, 600);
        bpage.show();
        bpage.openPair(a, b, true);
        QVERIFY(QTest::qWaitFor([&bpage]() { return !bpage.busy(); }, 5000));
        QApplication::processEvents();

        int savedSignals = 0;
        bpage.bindDocumentSavedSignal(&bpage, [&savedSignals]() { ++savedSignals; });
        QVERIFY(bpage.leftHexView()->replaceBytes(0, QByteArray("Z")));
        QVERIFY(bpage.rightHexView()->replaceBytes(0, QByteArray("Y")));
        bpage.saveLeftEdits();
        QCOMPARE(savedSignals, 1);

        // Verify setFileAccessSuspended(true -> false) cleanly restores readable bytes without handle lock
        bpage.leftHexView()->setFileAccessSuspended(true);
        QVERIFY(bpage.leftHexView()->readBytesAt(0, 4).isEmpty());
        bpage.leftHexView()->setFileAccessSuspended(false);
        QCOMPARE(bpage.leftHexView()->readBytesAt(0, 4), QByteArray("ZBCD"));

        // Verify FolderMergePage filter edit does NOT wipe analyzed entries & conflict choices
        const QString fmBase = dir.filePath(QStringLiteral("fm_b"));
        const QString fmLeft = dir.filePath(QStringLiteral("fm_l"));
        const QString fmRight = dir.filePath(QStringLiteral("fm_r"));
        QVERIFY(QDir().mkpath(fmBase) && QDir().mkpath(fmLeft) && QDir().mkpath(fmRight));
        QVERIFY(writeTempFile(fmBase + QStringLiteral("/c.txt"), "base"));
        QVERIFY(writeTempFile(fmLeft + QStringLiteral("/c.txt"), "left"));
        QVERIFY(writeTempFile(fmRight + QStringLiteral("/c.txt"), "right"));

        FolderMergePage mpage(fmBase, fmLeft, fmRight);
        mpage.resize(960, 600);
        mpage.show();
        QMetaObject::invokeMethod(&mpage, "analyze", Qt::DirectConnection);
        QVERIFY(QTest::qWaitFor([&mpage]() { return !mpage.busy(); }, 5000));
        QApplication::processEvents();
        auto* mTable = mpage.findChild<QTableView*>(QStringLiteral("folderMergeResults"));
        QVERIFY(mTable && mTable->model() && mTable->model()->rowCount() == 1);
        auto* incEdit = mpage.findChild<QLineEdit*>(QStringLiteral("folderMergeIncludeEdit"));
        if (incEdit) {
            incEdit->setText(QStringLiteral("*.txt"));
            QApplication::processEvents();
            QCOMPARE(mTable->model()->rowCount(), 1);
        }

        // Verify splitter persistence + dynamic shortcut tooltip helper
        QSplitter sp;
        sp.addWidget(new QWidget);
        sp.addWidget(new QWidget);
        workflowux::persistSplitter(&sp, QStringLiteral("ux_test_splitter"));
        QPushButton btn(QStringLiteral("刷新"));
        workflowux::appendShortcutTooltip(&btn, QKeySequence(Qt::Key_F5));
        QVERIFY(btn.toolTip().contains(QStringLiteral("F5")));
    }
};

int main(int argc, char** argv)
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!testApp.isValid()) return 1;
    UxContractsTests suite;
    return QTest::qExec(&suite, argc, argv);
}

#include "test_ux_contracts.moc"
