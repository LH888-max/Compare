#include "applecolordialog.h"
#include "apptheme.h"
#include "archivecomparepage.h"
#include "bfc_ui_test_support.h"
#include "binarycomparepage.h"
#include "filereplacer.h"
#include "comparewindow.h"
#include "foldercomparepage.h"
#include "foldermergepage.h"
#include "helpdialog.h"
#include "hexviewwidget.h"
#include "imagecomparepage.h"
#include "pairedresultview.h"
#include "sessionscriptexportdialog.h"
#include "settingsstore.h"
#include "smoothscroll.h"
#include "tablecomparepage.h"
#include "textcomparepage.h"
#include "textfindbar.h"
#include "textmergepage.h"
#include "workflowfactory.h"
#include "workflowux.h"

#include <QAction>
#include <QApplication>
#include <QTimer>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFontMetrics>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QShortcut>
#include <QSpinBox>
#include <QSplitter>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBrowser>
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
        QTimer* delayTimer = ctrl.findChild<QTimer*>();
        QVERIFY(ctrl.isActive() && !ctrl.isBusyVisible());
        QVERIFY(delayTimer && delayTimer->isActive() && delayTimer->interval() == 150);
        QCoreApplication::processEvents();
        ctrl.stop();
        QVERIFY(!ctrl.isActive() && !delayTimer->isActive());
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
        QCoreApplication::processEvents();
        QVERIFY(!smoothscroll::isAnimating(sb));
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

    void staleCopyZeroReadOnlyArchiveAndRegistryLiveSupport()
    {
        CompareWindow window;
        auto* archiveAct = window.findChild<QAction*>(QStringLiteral("archiveCompareAction"));
        auto* tableAct = window.findChild<QAction*>(QStringLiteral("tableCompareAction"));
        auto* registryAct = window.findChild<QAction*>(QStringLiteral("registryCompareAction"));
        QVERIFY(archiveAct != nullptr && tableAct != nullptr && registryAct != nullptr);
        QVERIFY2(!archiveAct->toolTip().contains(QString::fromUtf8("只读")),
                 qPrintable(archiveAct->toolTip()));
        QVERIFY2(archiveAct->toolTip().contains(QString::fromUtf8("写入")),
                 qPrintable(archiveAct->toolTip()));
        QVERIFY2(tableAct->toolTip().contains(QStringLiteral("SQLite")),
                 qPrintable(tableAct->toolTip()));
        QVERIFY2(!registryAct->toolTip().contains(QString::fromUtf8("不读取")),
                 qPrintable(registryAct->toolTip()));
        QVERIFY2(registryAct->toolTip().contains(QString::fromUtf8("本机注册表")),
                 qPrintable(registryAct->toolTip()));
    }

    void folderBc5QuickExcludeExpandDiffOnlySnapshotAndContextMenu()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString d1 = dir.filePath(QStringLiteral("bc5_l"));
        const QString d2 = dir.filePath(QStringLiteral("bc5_r"));
        QVERIFY(QDir().mkpath(d1 + QStringLiteral("/same_dir")));
        QVERIFY(QDir().mkpath(d2 + QStringLiteral("/same_dir")));
        QVERIFY(QDir().mkpath(d1 + QStringLiteral("/diff_dir/sub")));
        QVERIFY(QDir().mkpath(d2 + QStringLiteral("/diff_dir/sub")));
        QVERIFY(writeTempFile(d1 + QStringLiteral("/same_dir/ok.txt"), "identical"));
        QVERIFY(writeTempFile(d2 + QStringLiteral("/same_dir/ok.txt"), "identical"));
        QVERIFY(writeTempFile(d1 + QStringLiteral("/diff_dir/sub/changed.log"), "v1"));
        QVERIFY(writeTempFile(d2 + QStringLiteral("/diff_dir/sub/changed.log"), "v2_longer"));
        QVERIFY(writeTempFile(d1 + QStringLiteral("/diff_dir/sub/extra.tmp"), "left_only"));
        QVERIFY(writeTempFile(d1 + QStringLiteral("/diff_dir/keep.txt"), "aaa"));
        QVERIFY(writeTempFile(d2 + QStringLiteral("/diff_dir/keep.txt"), "bbbb"));

        FolderComparePage fpage;
        fpage.resize(1100, 660);
        fpage.show();
        fpage.openWorkflowPair(d1, d2, true);
        QVERIFY(QTest::qWaitFor([&fpage]() { return !fpage.busy(); }, 5000));
        QApplication::processEvents();

        // 1. Explicit snapshot toolbar button & 4 actions
        auto* snapBtn = fpage.findChild<QToolButton*>(QStringLiteral("folderSnapshotButton"));
        QVERIFY(snapBtn != nullptr && snapBtn->menu() != nullptr);
        QVERIFY(snapBtn->menu()->findChild<QAction*>(QStringLiteral("folderToolbarSaveLeftSnapshotAction")) != nullptr);
        QVERIFY(snapBtn->menu()->findChild<QAction*>(QStringLiteral("folderToolbarLoadRightSnapshotAction")) != nullptr);

        // 2. Expand diff directories only: same_dir collapsed (ok.txt hidden), diff_dir/sub expanded
        const int expandedDiffDirs = fpage.expandDiffDirectoriesOnly();
        QVERIFY(expandedDiffDirs >= 2);
        auto* table = fpage.findChild<QTableView*>(QStringLiteral("folderResults"));
        QVERIFY(table && table->model());
        auto modelContainsName = [table](const QString& needle) {
            for (int r = 0; r < table->model()->rowCount(); ++r) {
                const QString txt = table->model()->data(table->model()->index(r, 1), Qt::DisplayRole).toString();
                if (txt.contains(needle)) return true;
            }
            return false;
        };
        QVERIFY2(!modelContainsName(QStringLiteral("ok.txt")), "Identical dir child must be collapsed");
        QVERIFY2(modelContainsName(QStringLiteral("changed.log")), "Diff dir child must stay expanded");

        // 3. Context menu on a nested file row exposes file/ext/parent-dir quick exclude + expand-diff-dirs
        int logRow = -1;
        for (int r = 0; r < table->model()->rowCount(); ++r) {
            if (table->model()->data(table->model()->index(r, 1), Qt::DisplayRole).toString().contains(QStringLiteral("changed.log"))) {
                logRow = r;
                break;
            }
        }
        QVERIFY(logRow >= 0);
        QMenu ctxMenu;
        fpage.populateContextMenu(ctxMenu, logRow, 1);
        QVERIFY(ctxMenu.findChild<QAction*>(QStringLiteral("folderExcludeFileAction")) != nullptr);
        QVERIFY(ctxMenu.findChild<QAction*>(QStringLiteral("folderExcludeExtAction")) != nullptr);
        QVERIFY(ctxMenu.findChild<QAction*>(QStringLiteral("folderExcludeParentDirAction")) != nullptr);
        QVERIFY(ctxMenu.findChild<QAction*>(QStringLiteral("folderExpandDiffDirsAction")) != nullptr);

        // 4. Quick exclude extension & folder immediately filters visible results
        QVERIFY(fpage.applyQuickExclude(QStringLiteral("*.log")));
        QVERIFY(!modelContainsName(QStringLiteral("changed.log")));
        QVERIFY(modelContainsName(QStringLiteral("extra.tmp")));
        QVERIFY(fpage.applyQuickExclude(QStringLiteral("diff_dir/sub/")));
        QVERIFY(!modelContainsName(QStringLiteral("extra.tmp")));
        QVERIFY(modelContainsName(QStringLiteral("keep.txt")));

        // 5. Snapshot comparison disables mutating actions cleanly
        const QString snapPath = dir.filePath(QStringLiteral("left.bfcsnap"));
        QString snapErr;
        QVERIFY2(foldercompare::saveFolderSnapshot(d1, snapPath, foldercompare::FolderCompareOptions{}, &snapErr),
                 qPrintable(snapErr));
        fpage.openWorkflowPair(snapPath, d2, true);
        QVERIFY(QTest::qWaitFor([&fpage]() { return !fpage.busy(); }, 5000));
        QApplication::processEvents();
        if (table->model()->rowCount() > 0) table->selectRow(0);
        QApplication::processEvents();
        auto* syncBtn = fpage.findChild<QPushButton*>(QStringLiteral("folderSyncButton"));
        auto* copyRBtn = fpage.findChild<QPushButton*>(QStringLiteral("folderCopyToRightButton"));
        auto* delLBtn = fpage.findChild<QPushButton*>(QStringLiteral("folderDeleteLeftButton"));
        QVERIFY(syncBtn && !syncBtn->isEnabled());
        QVERIFY(copyRBtn && !copyRBtn->isEnabled());
        QVERIFY(delLBtn && !delLBtn->isEnabled());
    }

    void tableBc5ColumnHeaderKeyToggleToleranceAndReset()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString a = dir.filePath(QStringLiteral("tol_a.csv"));
        const QString b = dir.filePath(QStringLiteral("tol_b.csv"));
        QVERIFY(writeTempFile(a, "id,price,note\n1,10.00,same\n2,20.00,alpha\n"));
        QVERIFY(writeTempFile(b, "id,price,note\n1,10.04,same\n2,20.00,beta\n"));

        TableComparePage page(a, b);
        page.resize(1000, 620);
        page.show();
        page.runCompare();
        QVERIFY(QTest::qWaitFor([&page]() { return !page.busy(); }, 5000));
        QApplication::processEvents();

        // Key column set & clear roundtrip
        QVERIFY(page.setPrimaryKeyColumn(0, false));
        auto* keySpin = page.findChild<QSpinBox*>(QStringLiteral("tableKeyColumn"));
        QVERIFY(keySpin != nullptr);
        QCOMPARE(keySpin->value(), 1);
        QVERIFY(page.clearPrimaryKeyColumn(false));
        QCOMPARE(keySpin->value(), 0);

        // Per-column numeric tolerance absorbs 10.00 vs 10.04 on column 1
        QVERIFY(page.setColumnNumericTolerance(1, 0.05, true));
        QVERIFY(QTest::qWaitFor([&page]() { return !page.busy(); }, 5000));
        QApplication::processEvents();
        auto* rulesEdit = page.findChild<QLineEdit*>(QStringLiteral("tableColumnRules"));
        QVERIFY(rulesEdit && rulesEdit->text().contains(QStringLiteral("2:number:0.05")));
        const QJsonObject stAfterTol = page.sessionState();
        QVERIFY(stAfterTol.value(QStringLiteral("tableColumnRules")).toString().contains(QStringLiteral("2:number:0.05")));

        // Mark column 2 as unimportant, then reset column 1 rules cleanly
        QVERIFY(page.setDataColumnUnimportant(2, true, false));
        QVERIFY(page.resetColumnRules(1, true));
        QVERIFY(QTest::qWaitFor([&page]() { return !page.busy(); }, 5000));
        QVERIFY(!rulesEdit->text().contains(QStringLiteral("2:number")));
    }

    void textBc5MarkSelectionUnimportantAndFindReplaceDiffLinesOnly()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString a = dir.filePath(QStringLiteral("tx_a.txt"));
        const QString b = dir.filePath(QStringLiteral("tx_b.txt"));
        QVERIFY(writeTempFile(a, "keep token line1\nold token v1.2\nsame token line3\n"));
        QVERIFY(writeTempFile(b, "keep token line1\nnew token v1.3\nsame token line3\n"));

        TextComparePage page(a, b);
        page.resize(1050, 660);
        page.show();
        page.recompare();
        QVERIFY(QTest::qWaitFor([&page]() { return !page.isComparisonRunning(); }, 5000));
        QApplication::processEvents();

        auto* leftEdit = page.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* findBar = page.findChild<TextFindBar*>(QStringLiteral("textFindBar"));
        QVERIFY(leftEdit != nullptr && findBar != nullptr);
        auto* diffOnlyBtn = findBar->findChild<QToolButton*>(QStringLiteral("textFindDiffOnly"));
        QVERIFY(diffOnlyBtn != nullptr);

        // 1. Find & Replace ONLY in diff lines: line1 and line3 must NOT be touched!
        findBar->open(true);
        findBar->setScope(TextFindBar::Scope::LeftOnly);
        findBar->setNeedle(QStringLiteral("token"));
        auto* replaceEdit = findBar->findChild<QLineEdit*>(QStringLiteral("textReplaceEdit"));
        QVERIFY(replaceEdit != nullptr);
        replaceEdit->setText(QStringLiteral("FIXED"));
        findBar->setDiffLinesOnly(true);
        auto* findStatus = findBar->findChild<QLabel*>(QStringLiteral("textFindStatus"));
        QVERIFY(findStatus != nullptr);
        QVERIFY2(QTest::qWaitFor([findStatus]() { return findStatus->text().contains(QStringLiteral("1")); }, 2000),
                 qPrintable(QStringLiteral("Expected 1 diff-line match, got: ") + findStatus->text()));

        auto* replaceAllBtn = findBar->findChild<QPushButton*>(QStringLiteral("textReplaceAllButton"));
        QVERIFY(replaceAllBtn != nullptr);
        replaceAllBtn->click();
        QApplication::processEvents();
        const QString afterText = leftEdit->toPlainText();
        QVERIFY2(afterText.contains(QStringLiteral("keep token line1")), qPrintable(afterText));
        QVERIFY2(afterText.contains(QStringLiteral("old FIXED v1.2")), qPrintable(afterText));
        QVERIFY2(afterText.contains(QStringLiteral("same token line3")), qPrintable(afterText));
        findBar->closeBar();

        // 2. Mark selected text as unimportant difference (escapes regex metachar '.' properly)
        const int vPos = afterText.indexOf(QStringLiteral("v1.2"));
        QVERIFY(vPos >= 0);
        QTextCursor selCur(leftEdit->document());
        selCur.setPosition(vPos);
        selCur.setPosition(vPos + 4, QTextCursor::KeepAnchor);
        leftEdit->setTextCursor(selCur);
        QVERIFY(page.markSelectionAsUnimportant(false));
        QVERIFY(QTest::qWaitFor([&page]() { return !page.isComparisonRunning(); }, 5000));
        const QStringList ignorePatterns = page.sessionState().options.ignorePatterns;
        QVERIFY2(ignorePatterns.contains(QStringLiteral("v1\\.2")),
                 qPrintable(ignorePatterns.join(QLatin1Char(';'))));
    }

    void batch2ColumnsThemeExternalArgsAndRecovery()
    {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString fBase = dir.filePath(QStringLiteral("base.txt"));
        const QString fLeft = dir.filePath(QStringLiteral("left.txt"));
        const QString fRight = dir.filePath(QStringLiteral("right.txt"));
        const QString fOut = dir.filePath(QStringLiteral("merged.txt"));
        QVERIFY(writeTempFile(fBase, "line1\nline2\n"));
        QVERIFY(writeTempFile(fLeft, "line1\nleft2\n"));
        QVERIFY(writeTempFile(fRight, "line1\nright2\n"));

        // 1. Folder compare size & modified-time columns must fit full formatted samples with zero ellipsis
        {
            FolderComparePage folderPage;
            folderPage.resize(1360, 820);
            folderPage.show();
            QCoreApplication::processEvents();
            auto* paired = folderPage.findChild<PairedResultView*>();
            QVERIFY(paired != nullptr);
            const QFontMetrics monoFm(apptheme::monoFont(9));
            const int needSizeW = monoFm.horizontalAdvance(QStringLiteral("999.99 MB")) + 16;
            const int needTimeW = monoFm.horizontalAdvance(QStringLiteral("2026-12-31 23:59:59")) + 16;
            QVERIFY2(paired->leftView()->columnWidth(2) >= needSizeW,
                     qPrintable(QStringLiteral("Folder size col %1 < %2").arg(paired->leftView()->columnWidth(2)).arg(needSizeW)));
            QVERIFY2(paired->leftView()->columnWidth(4) >= needTimeW,
                     qPrintable(QStringLiteral("Folder time col %1 < %2").arg(paired->leftView()->columnWidth(4)).arg(needTimeW)));
            QCOMPARE(paired->leftView()->verticalScrollMode(), QAbstractItemView::ScrollPerPixel);
        }
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        // 2. CompareWindow: Home theme switch budget (<15ms same-lightness, <120ms cross-lightness)
        CompareWindow window;
        window.resize(1280, 800);
        window.show();
        QCoreApplication::processEvents();

        window.setThemeMode(QStringLiteral("light"));
        QCoreApplication::processEvents();
        const int beforeHomeSame = qApp->property("bfcStyleSheetApplyCount").toInt();
        QElapsedTimer homeSameTimer;
        homeSameTimer.start();
        window.setThemeMode(QStringLiteral("light"));
        const qint64 homeSameMs = homeSameTimer.elapsed();
        QCOMPARE(qApp->property("bfcStyleSheetApplyCount").toInt(), beforeHomeSame);
        QVERIFY2(homeSameMs < 15, qPrintable(QStringLiteral("Home same-lightness switch took %1 ms").arg(homeSameMs)));

        const int beforeHomeCross = qApp->property("bfcStyleSheetApplyCount").toInt();
        QElapsedTimer homeCrossTimer;
        homeCrossTimer.start();
        window.setThemeMode(QStringLiteral("dark"));
        const qint64 homeCrossMs = homeCrossTimer.elapsed();
        QCOMPARE(qApp->property("bfcStyleSheetApplyCount").toInt(), beforeHomeCross + 1);
        QVERIFY2(homeCrossMs < 120, qPrintable(QStringLiteral("Home cross-lightness switch took %1 ms").arg(homeCrossMs)));
        window.setThemeMode(QStringLiteral("light"));

        // 3. External tool args: VS Code single file, SVN 7-arg diff, SVN 5-arg merge
        QVERIFY(window.openStartupArguments({fLeft}));
        QVERIFY(window.openStartupArguments({
            QStringLiteral("-u"), QStringLiteral("-L"), QStringLiteral("left_label"),
            QStringLiteral("-L"), QStringLiteral("right_label"), fLeft, fRight
        }));
        QVERIFY(window.openStartupArguments({fBase, fRight, fLeft, fOut, fOut}));

        // Multi-tab loaded: same lightness still 0 setStyleSheet & <15ms; cross lightness strictly 1 setStyleSheet
        window.setThemeMode(QStringLiteral("light"));
        QCoreApplication::processEvents();
        const int beforeMultiSame = qApp->property("bfcStyleSheetApplyCount").toInt();
        QElapsedTimer multiSameTimer;
        multiSameTimer.start();
        window.setThemeMode(QStringLiteral("light"));
        const qint64 multiSameMs = multiSameTimer.elapsed();
        QCOMPARE(qApp->property("bfcStyleSheetApplyCount").toInt(), beforeMultiSame);
        QVERIFY2(multiSameMs < 15, qPrintable(QStringLiteral("Multi-tab same-lightness switch took %1 ms").arg(multiSameMs)));

        const int beforeMultiCross = qApp->property("bfcStyleSheetApplyCount").toInt();
        window.setThemeMode(QStringLiteral("dark"));
        QCOMPARE(qApp->property("bfcStyleSheetApplyCount").toInt(), beforeMultiCross + 1);
        window.setThemeMode(QStringLiteral("light"));

        // 3. Read-only portable config detection
        const QString prevPortable = settingsstore::portableConfigPath();
        const QString roIni = dir.filePath(QStringLiteral("readonly_compare.ini"));
        QVERIFY(writeTempFile(roIni, "[General]\n"));
        QVERIFY(QFile::setPermissions(roIni, QFileDevice::ReadOwner | QFileDevice::ReadUser));
        settingsstore::setPortableConfigPath(roIni);
        QString roReason;
        QVERIFY(settingsstore::isPortableConfigReadOnly(&roReason));
        QVERIFY(!roReason.isEmpty());
        QFile::setPermissions(roIni, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                         | QFileDevice::ReadUser | QFileDevice::WriteUser);
        QVERIFY(!settingsstore::isPortableConfigReadOnly());
        settingsstore::setPortableConfigPath(prevPortable);
    }

    void v91AppleSurfaceAndAntiRegressionLocks()
    {
        // 1. Source-tree permanent guard across Source/ui/**/*.{h,cpp}:
        //    - Zero raw QPrintPreviewDialog / QColorDialog (must use ApplePrintPreviewDialog / AppleColorDialog)
        //    - Zero duplicate " - Compare" window title suffix (Qt appends applicationDisplayName automatically)
        auto locateUiSourceDir = []() -> QString {
            const QString envDir = qEnvironmentVariable("BFC_UI_SOURCE_DIR");
            if (!envDir.isEmpty() && QFile::exists(envDir + QStringLiteral("/kit/apptheme_qss.cpp"))) {
                return envDir;
            }
            const QStringList roots = {QCoreApplication::applicationDirPath(), QDir::currentPath()};
            for (const QString& start : roots) {
                QDir dir(start);
                for (int depth = 0; depth < 8; ++depth) {
                    if (dir.exists(QStringLiteral("Source/ui/kit/apptheme_qss.cpp"))) {
                        return dir.filePath(QStringLiteral("Source/ui"));
                    }
                    if (dir.exists(QStringLiteral("ui/kit/apptheme_qss.cpp"))) {
                        return dir.filePath(QStringLiteral("ui"));
                    }
                    if (!dir.cdUp()) break;
                }
            }
            return {};
        };
        const QString uiRoot = locateUiSourceDir();
        QVERIFY2(!uiRoot.isEmpty(), "Failed to locate Source/ui directory for anti-regression scan");

        const QRegularExpression blockCommentRe(QStringLiteral("/\\*.*?\\*/"),
                                                QRegularExpression::DotMatchesEverythingOption);
        const QRegularExpression lineCommentRe(QStringLiteral("//[^\\n]*"));
        const QRegularExpression forbiddenNativeDlgRe(QStringLiteral("\\b(QPrintPreviewDialog|QColorDialog)\\b"));
        int scannedFiles = 0;
        QStringList violations;
        QDirIterator it(uiRoot, {QStringLiteral("*.h"), QStringLiteral("*.cpp")},
                        QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            QFile f(path);
            QVERIFY(f.open(QIODevice::ReadOnly));
            ++scannedFiles;
            QString code = QString::fromUtf8(f.readAll());
            code.remove(blockCommentRe);
            code.remove(lineCommentRe);
            const QString rel = QDir(uiRoot).relativeFilePath(path);
            if (forbiddenNativeDlgRe.match(code).hasMatch()) {
                violations.append(QStringLiteral("raw native dialog in ") + rel);
            }
            if (code.contains(QStringLiteral(" - Compare"))) {
                violations.append(QStringLiteral("duplicate ' - Compare' title suffix in ") + rel);
            }
        }
        QVERIFY2(scannedFiles >= 80, qPrintable(QStringLiteral("Unexpectedly few UI files scanned: %1").arg(scannedFiles)));
        QVERIFY2(violations.isEmpty(), qPrintable(violations.join(QStringLiteral("\n"))));

        // 2. QSS permanent locks (Light & Dark):
        //    - QTreeView::branch active/inactive selection stays consistent with ::item, hover is transparent,
        //      and #helpNav::branch is strictly transparent across all states
        //    - QFrame::NoFrame (frameShape="0") QTextEdit/QPlainTextEdit/QTextBrowser viewports have zero outer border
        for (const bool dark : {false, true}) {
            const QString qss = apptheme::buildStyleSheet(dark);
            const QRegularExpression branchActiveRe(QStringLiteral("QTreeView::branch:selected:active\\s*\\{\\s*background:\\s*([^;]+);"));
            const QRegularExpression itemActiveRe(QStringLiteral("QTreeView::item:selected:active\\s*\\{\\s*background:\\s*([^;]+);"));
            const QRegularExpression branchInactiveRe(QStringLiteral("QTreeView::branch:selected:!active\\s*\\{\\s*background:\\s*([^;]+);"));
            const QRegularExpression itemInactiveRe(QStringLiteral("QTreeView::item:selected:!active\\s*\\{\\s*background:\\s*([^;]+);"));
            const auto ba = branchActiveRe.match(qss);
            const auto ia = itemActiveRe.match(qss);
            const auto bi = branchInactiveRe.match(qss);
            const auto ii = itemInactiveRe.match(qss);
            QVERIFY(ba.hasMatch() && ia.hasMatch() && bi.hasMatch() && ii.hasMatch());
            QCOMPARE(ba.captured(1).trimmed(), ia.captured(1).trimmed());
            QCOMPARE(bi.captured(1).trimmed(), ii.captured(1).trimmed());
            QVERIFY(qss.contains(QStringLiteral("QTreeView::branch:hover:!selected { background: transparent; }")));
            QVERIFY(qss.contains(QStringLiteral("QTreeView#helpNav::branch, QTreeView#helpNav::branch:hover, "
                                                "QTreeView#helpNav::branch:selected, QTreeView#helpNav::branch:selected:active, "
                                                "QTreeView#helpNav::branch:selected:!active { background: transparent; border: 0; }")));
            QVERIFY(qss.contains(QStringLiteral("QTextEdit[frameShape=\"0\"], QPlainTextEdit[frameShape=\"0\"], "
                                                "QTextBrowser[frameShape=\"0\"] { border: 0; border-radius: 0px; padding: 0px; }")));
            QVERIFY(qss.contains(QStringLiteral("QTextEdit[frameShape=\"0\"]:focus, QPlainTextEdit[frameShape=\"0\"]:focus, "
                                                "QTextBrowser[frameShape=\"0\"]:focus { border: 0; }")));
        }

        // 3. Runtime dialog contracts: SessionScriptExportDialog, HelpDialog, AppleColorDialog
        QJsonObject state;
        state.insert(QStringLiteral("leftPath"), QStringLiteral("D:/alpha"));
        state.insert(QStringLiteral("rightPath"), QStringLiteral("D:/beta"));
        SessionScriptExportDialog scriptDlg(QStringLiteral("folder"), QStringLiteral("Alpha vs Beta"), state);
        scriptDlg.show();
        QCoreApplication::processEvents();
        QVERIFY(!scriptDlg.windowTitle().contains(QStringLiteral(" - Compare")));
        QVERIFY(scriptDlg.styleSheet().isEmpty());
        QVERIFY(scriptDlg.generatedScript().contains(QStringLiteral("load")));
        QVERIFY(scriptDlg.generatedScript().contains(QStringLiteral("folder-report")));
        auto* paramCheck = scriptDlg.findChild<QCheckBox*>(QStringLiteral("scriptParamPathsCheck"));
        auto* dryRunCheck = scriptDlg.findChild<QCheckBox*>(QStringLiteral("scriptDryRunCheck"));
        QVERIFY(paramCheck && dryRunCheck);
        paramCheck->setChecked(true);
        dryRunCheck->setChecked(true);
        QCoreApplication::processEvents();
        QVERIFY(scriptDlg.generatedScript().contains(QStringLiteral("%1")));
        QVERIFY(scriptDlg.generatedCliCommand().contains(QStringLiteral("--dry-run")));
        const bfctest::UiAuditReport scriptRep = bfctest::auditWidgetTree(&scriptDlg);
        QVERIFY2(scriptRep.ok(), qPrintable(scriptRep.summary()));

        HelpDialog helpDlg;
        helpDlg.show();
        QCoreApplication::processEvents();
        QVERIFY(!helpDlg.windowTitle().contains(QStringLiteral(" - Compare")));
        auto* browser = helpDlg.findChild<QTextBrowser*>();
        QVERIFY(browser && browser->frameShape() == QFrame::NoFrame);
        const bfctest::UiAuditReport helpRep = bfctest::auditWidgetTree(&helpDlg);
        QVERIFY2(helpRep.ok(), qPrintable(helpRep.summary()));

        AppleColorDialog colorDlg(QColor(0x22, 0x66, 0xCC), false);
        colorDlg.show();
        QCoreApplication::processEvents();
        QVERIFY(!colorDlg.windowTitle().contains(QStringLiteral(" - Compare")));
        const bfctest::UiAuditReport colorRep = bfctest::auditWidgetTree(&colorDlg);
        QVERIFY2(colorRep.ok(), qPrintable(colorRep.summary()));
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
