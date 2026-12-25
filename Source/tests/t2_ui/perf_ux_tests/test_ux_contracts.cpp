#include "apptheme.h"
#include "archivecomparepage.h"
#include "bfc_ui_test_support.h"
#include "comparewindow.h"
#include "foldercomparepage.h"
#include "foldermergepage.h"
#include "pairedresultview.h"
#include "smoothscroll.h"
#include "tablecomparepage.h"
#include "textcomparepage.h"
#include "textfindbar.h"
#include "textmergepage.h"
#include "workflowux.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFontMetrics>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QShortcut>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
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

        // SmoothScroll stops immediately on sliderPressed
        QPlainTextEdit editor;
        QStringList lines;
        lines.reserve(200);
        for (int i = 0; i < 200; ++i) lines.append(QStringLiteral("row %1").arg(i));
        editor.setPlainText(lines.join(QLatin1Char('\n')));
        editor.resize(400, 200);
        editor.show();
        QApplication::processEvents();
        smoothscroll::install(&editor);
        QScrollBar* sb = editor.verticalScrollBar();
        QVERIFY(sb != nullptr && sb->maximum() > 50);
        sb->setValue(0);
        emit sb->sliderPressed();
        sb->setValue(40);
        QTest::qWait(50);
        QCOMPARE(sb->value(), 40);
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
        QVERIFY(table && table->model() && table->model()->rowCount() > 0);
        const int beforeRows = table->model()->rowCount();

        // Trigger same-file in-place recompare: rows must not be wiped to 0 synchronously
        page.runCompare();
        QVERIFY2(table->model()->rowCount() == beforeRows,
                 "Same-file TableComparePage recompare should not flash-clear existing rows");
        QVERIFY(QTest::qWaitFor([&page]() { return !page.busy(); }, 5000));
        QApplication::processEvents();
        QCOMPARE(table->model()->rowCount(), beforeRows);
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
