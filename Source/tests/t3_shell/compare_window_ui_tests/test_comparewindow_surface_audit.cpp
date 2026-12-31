#include "test_comparewindow.h"

#include "applecolordialog.h"
#include "appleprintpreviewdialog.h"
#include "archivepassworddialog.h"
#include "archivewriter.h"
#include "binarycomparepage.h"
#include "binaryreportdialog.h"
#include "cmdpalette.h"
#include "dropoverlay.h"
#include "externalchangebanner.h"
#include "externalconverterdialog.h"
#include "folderadvancedfilterdialog.h"
#include "folderalignoverridedialog.h"
#include "folderbatchrenamedialog.h"
#include "folderfilterbar.h"
#include "foldersyncpanel.h"
#include "foldertouchdialog.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "homepagewidget.h"
#include "printbus.h"
#include "sessionrulesdialog.h"
#include "sessionscriptexportdialog.h"
#include "settingsstore.h"
#include "textfindbar.h"
#include "textpatchdialog.h"
#include "textrulepresetsdialog.h"
#include "toastwidget.h"

#include <QDir>
#include <QImage>
#include <QInputDialog>
#include <QMessageBox>
#include <QPainter>
#include <QPrinter>
#include <QPrinterInfo>
#include <QPrintPreviewWidget>
#include <QRadioButton>
#include <QTreeWidget>

namespace {

bool writeRawFile(const QString& path, const QByteArray& bytes)
{
    QFileInfo fi(path);
    QDir().mkpath(fi.absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(bytes) == bytes.size();
}

void appendBe32(QByteArray* out, quint32 v)
{
    out->append(static_cast<char>((v >> 24) & 0xffu));
    out->append(static_cast<char>((v >> 16) & 0xffu));
    out->append(static_cast<char>((v >> 8) & 0xffu));
    out->append(static_cast<char>(v & 0xffu));
}

QByteArray makeMinimalMp3(const QString& title, const QString& artist)
{
    auto makeFrame = [](const char id[4], const QString& val) {
        const QByteArray payload = QByteArray(1, '\3') + val.toUtf8();
        QByteArray frame(id, 4);
        appendBe32(&frame, static_cast<quint32>(payload.size()));
        frame += QByteArray(2, '\0');
        frame += payload;
        return frame;
    };
    const QByteArray frames = makeFrame("TIT2", title) + makeFrame("TPE1", artist);
    QByteArray data("ID3\3\0\0", 6);
    data.append(static_cast<char>((frames.size() >> 21) & 0x7f));
    data.append(static_cast<char>((frames.size() >> 14) & 0x7f));
    data.append(static_cast<char>((frames.size() >> 7) & 0x7f));
    data.append(static_cast<char>(frames.size() & 0x7f));
    data += frames;
    return data;
}

bool makeSamplePng(const QString& path, bool variantRight)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QImage img(320, 220, QImage::Format_ARGB32);
    img.fill(QColor(28, 36, 48));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(QRect(24, 24, 120, 90), QColor(52, 130, 246));
    p.fillRect(QRect(170, 24, 120, 90), variantRight ? QColor(235, 92, 68) : QColor(48, 178, 122));
    p.fillRect(QRect(24, 132, 266, 62), variantRight ? QColor(245, 194, 66) : QColor(124, 102, 232));
    p.end();
    return img.save(path, "PNG");
}

struct ExhaustiveSampleFixtures {
    QTemporaryDir dir;
    QString textLeft;
    QString textRight;
    QString mergeBase;
    QString mergeLeft;
    QString mergeRight;
    QString mergeOut;
    QString folderLeft;
    QString folderRight;
    QString fmBase;
    QString fmLeft;
    QString fmRight;
    QString fmOut;
    QString binLeft;
    QString binRight;
    QString tableLeft;
    QString tableRight;
    QString imgLeft;
    QString imgRight;
    QString zipLeft;
    QString zipRight;
    QString peLeft;
    QString peRight;
    QString mediaLeft;
    QString mediaRight;
    QString regLeft;
    QString regRight;

    bool init()
    {
        if (!dir.isValid()) return false;
        const auto p = [&](const QString& rel) { return dir.filePath(rel); };

        // 1. Text & TextMerge samples
        textLeft = p(QStringLiteral("text/engine_v1.cpp"));
        textRight = p(QStringLiteral("text/engine_v2.cpp"));
        const QByteArray cppL =
            "#include <vector>\n"
            "#include <string>\n\n"
            "// Compute checksum for payload block\n"
            "int computeScore(const std::vector<int>& values) {\n"
            "    int total = 0;\n"
            "    for (int v : values) {\n"
            "        total += v * 2;\n"
            "    }\n"
            "    return total;\n"
            "}\n\n"
            "std::string formatLabel(int count) {\n"
            "    return \"items=\" + std::to_string(count);\n"
            "}\n";
        const QByteArray cppR =
            "#include <vector>\n"
            "#include <string>\n"
            "#include <numeric>\n\n"
            "// Compute weighted checksum for payload block\n"
            "int computeScore(const std::vector<int>& values, int weight = 3) {\n"
            "    int total = 0;\n"
            "    for (int v : values) {\n"
            "        total += v * weight;\n"
            "    }\n"
            "    return total;\n"
            "}\n\n"
            "std::string formatLabel(int count) {\n"
            "    return \"records=\" + std::to_string(count);\n"
            "}\n\n"
            "bool isReady() { return true; }\n";
        if (!writeRawFile(textLeft, cppL) || !writeRawFile(textRight, cppR)) return false;

        mergeBase = p(QStringLiteral("merge/base.txt"));
        mergeLeft = p(QStringLiteral("merge/left.txt"));
        mergeRight = p(QStringLiteral("merge/right.txt"));
        mergeOut = p(QStringLiteral("merge/out.txt"));
        if (!writeRawFile(mergeBase, "line1\nshared_config = 10\nline3\nstatus = init\nline5\n")
            || !writeRawFile(mergeLeft, "line1\nshared_config = 20\nline3\nstatus = left_branch\nline5\n")
            || !writeRawFile(mergeRight, "line1\nshared_config = 10\nline3\nstatus = right_branch\nline5\n")) {
            return false;
        }

        // 2. Folder & FolderMerge samples
        folderLeft = p(QStringLiteral("folder_l"));
        folderRight = p(QStringLiteral("folder_r"));
        if (!writeRawFile(folderLeft + QStringLiteral("/same.txt"), "equal content\n")
            || !writeRawFile(folderRight + QStringLiteral("/same.txt"), "equal content\n")
            || !writeRawFile(folderLeft + QStringLiteral("/sub/changed.cpp"), "int x = 1;\n")
            || !writeRawFile(folderRight + QStringLiteral("/sub/changed.cpp"), "int x = 2;\n")
            || !writeRawFile(folderLeft + QStringLiteral("/left_only.md"), "# Left Only\n")
            || !writeRawFile(folderRight + QStringLiteral("/nested/right_only.json"), "{\"ok\":true}\n")) {
            return false;
        }

        fmBase = p(QStringLiteral("fm_base"));
        fmLeft = p(QStringLiteral("fm_left"));
        fmRight = p(QStringLiteral("fm_right"));
        fmOut = p(QStringLiteral("fm_out"));
        QDir().mkpath(fmOut);
        if (!writeRawFile(fmBase + QStringLiteral("/cfg.ini"), "mode=base\n")
            || !writeRawFile(fmLeft + QStringLiteral("/cfg.ini"), "mode=left\n")
            || !writeRawFile(fmRight + QStringLiteral("/cfg.ini"), "mode=right\n")
            || !writeRawFile(fmLeft + QStringLiteral("/added_left.txt"), "L\n")
            || !writeRawFile(fmRight + QStringLiteral("/added_right.txt"), "R\n")) {
            return false;
        }

        // 3. Binary samples
        binLeft = p(QStringLiteral("bin/left.bin"));
        binRight = p(QStringLiteral("bin/right.bin"));
        QByteArray bL(1024, '\0');
        for (int i = 0; i < bL.size(); ++i) bL[i] = static_cast<char>((i * 7 + 33) & 0x7f);
        QByteArray bR = bL;
        bR[16] = 'X';
        bR[17] = 'Y';
        bR[18] = 'Z';
        bR[128] = static_cast<char>(0xAB);
        bR[129] = static_cast<char>(0xCD);
        bR[256] = static_cast<char>(0xFE);
        if (!writeRawFile(binLeft, bL) || !writeRawFile(binRight, bR)) return false;

        // 4. Table CSV samples
        tableLeft = p(QStringLiteral("table/orders_l.csv"));
        tableRight = p(QStringLiteral("table/orders_r.csv"));
        if (!writeRawFile(tableLeft,
                          "ID,Name,Region,Amount,Status\n"
                          "1001,Alpha,CN-East,1280.50,Paid\n"
                          "1002,Beta,CN-North,640.00,Pending\n"
                          "1003,Gamma,US-West,2990.00,Paid\n"
                          "1004,Delta,EU-Central,410.25,Draft\n")
            || !writeRawFile(tableRight,
                             "ID,Name,Region,Amount,Status\n"
                             "1001,Alpha,CN-East,1280.50,Paid\n"
                             "1002,Beta,CN-North,720.00,Paid\n"
                             "1003,Gamma,US-West,2990.00,Shipped\n"
                             "1005,Epsilon,JP-Tokyo,880.00,New\n")) {
            return false;
        }

        // 5. Image samples
        imgLeft = p(QStringLiteral("img/left.png"));
        imgRight = p(QStringLiteral("img/right.png"));
        if (!makeSamplePng(imgLeft, false) || !makeSamplePng(imgRight, true)) return false;

        // 6. Archive ZIP samples (seed valid 22-byte empty ZIP EOCD first)
        zipLeft = p(QStringLiteral("zip/pkg_v1.zip"));
        zipRight = p(QStringLiteral("zip/pkg_v2.zip"));
        QByteArray emptyZip(22, '\0');
        emptyZip[0] = 'P'; emptyZip[1] = 'K'; emptyZip[2] = 0x05; emptyZip[3] = 0x06;
        if (!writeRawFile(zipLeft, emptyZip) || !writeRawFile(zipRight, emptyZip)) return false;
        QString zipErr;
        const QVector<archivewriter::WriteOperation> zOpsL = {
            {archivewriter::WriteOperation::PutBytes, QStringLiteral("readme.txt"), "version 1\n", QString(), false, {}},
            {archivewriter::WriteOperation::PutBytes, QStringLiteral("src/app.cpp"), "int v = 1;\n", QString(), false, {}},
            {archivewriter::WriteOperation::PutBytes, QStringLiteral("old.log"), "legacy\n", QString(), false, {}}
        };
        const QVector<archivewriter::WriteOperation> zOpsR = {
            {archivewriter::WriteOperation::PutBytes, QStringLiteral("readme.txt"), "version 2\n", QString(), false, {}},
            {archivewriter::WriteOperation::PutBytes, QStringLiteral("src/app.cpp"), "int v = 1;\n", QString(), false, {}},
            {archivewriter::WriteOperation::PutBytes, QStringLiteral("new.json"), "{\"v\":2}\n", QString(), false, {}}
        };
        if (!archivewriter::modifyArchive(zipLeft, zOpsL, &zipErr)
            || !archivewriter::modifyArchive(zipRight, zOpsR, &zipErr)) {
            return false;
        }

        // 7. Executable PE samples (use current test executable)
        peLeft = QCoreApplication::applicationFilePath();
        peRight = p(QStringLiteral("pe/copy.exe"));
        QDir().mkpath(QFileInfo(peRight).absolutePath());
        if (!QFile::copy(peLeft, peRight)) return false;

        // 8. Media MP3 samples
        mediaLeft = p(QStringLiteral("media/track_v1.mp3"));
        mediaRight = p(QStringLiteral("media/track_v2.mp3"));
        if (!writeRawFile(mediaLeft, makeMinimalMp3(QStringLiteral("Theme v1"), QStringLiteral("Studio A")))
            || !writeRawFile(mediaRight, makeMinimalMp3(QStringLiteral("Theme v2"), QStringLiteral("Studio B")))) {
            return false;
        }

        // 9. Registry .reg samples
        regLeft = p(QStringLiteral("reg/before.reg"));
        regRight = p(QStringLiteral("reg/after.reg"));
        if (!writeRawFile(regLeft,
                          "Windows Registry Editor Version 5.00\r\n\r\n"
                          "[HKEY_CURRENT_USER\\Software\\CompareAudit]\r\n"
                          "\"Theme\"=\"light\"\r\n"
                          "\"FontSize\"=dword:0000000a\r\n"
                          "\"LegacyFlag\"=\"old\"\r\n")
            || !writeRawFile(regRight,
                             "Windows Registry Editor Version 5.00\r\n\r\n"
                             "[HKEY_CURRENT_USER\\Software\\CompareAudit]\r\n"
                             "\"Theme\"=\"dark\"\r\n"
                             "\"FontSize\"=dword:0000000c\r\n"
                             "\"NewFeature\"=dword:00000001\r\n")) {
            return false;
        }

        return true;
    }
};

} // namespace

void WindowTests::exhaustiveClickableUiAudit()
{
    const auto restoreTheme = qScopeGuard([]() {
        apptheme::setMode(apptheme::Mode::System);
    });

    ExhaustiveSampleFixtures fx;
    QVERIFY(fx.init());

    const QString captureRoot = qEnvironmentVariable("BFC_EXHAUSTIVE_UI_DIR");
    const bool capture = !captureRoot.isEmpty();
    if (capture) {
        QVERIFY(QDir().mkpath(captureRoot));
    }

    QStringList auditFailures;
    const auto auditAndShot = [&](const QString& tag, QWidget* root, QWidget* shotTarget = nullptr) {
        QCoreApplication::processEvents();
        if (!root) {
            auditFailures.append(tag + QStringLiteral(": null widget"));
            return;
        }
        const auto rep = bfctest::auditWidgetTree(root);
        if (!rep.ok()) {
            auditFailures.append(tag + QStringLiteral(":\n") + rep.summary());
        }
        if (capture) {
            QWidget* target = shotTarget ? shotTarget : root;
            const QString outPath = QDir(captureRoot).filePath(tag + QStringLiteral(".png"));
            if (!target->grab().save(outPath)) {
                auditFailures.append(tag + QStringLiteral(": failed to save screenshot"));
            }
        }
    };

    // Seed realistic saved & grouped sessions so Home rail + detail card are populated
    {
        CompareWindow seeder;
        QString err;
        auto seed = [&](const QString& fname, const QString& wf, const QString& l, const QString& r) -> QString {
            seeder.launchWorkflow(wf);
            QCoreApplication::processEvents();
            auto* stack = seeder.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
            if (stack && stack->currentWidget()) {
                if (auto* page = dynamic_cast<IWorkflowPage*>(stack->currentWidget())) {
                    page->openWorkflowPair(l, r, false);
                    QCoreApplication::processEvents();
                }
            }
            const QString out = QDir::toNativeSeparators(fx.dir.filePath(fname));
            const bool ok = seeder.saveCurrentSessionFile(out, true, &err);
            Q_ASSERT(ok);
            return out;
        };
        const QString s1 = seed(QStringLiteral("home_text.bfcsession"), QStringLiteral("text"), fx.textLeft, fx.textRight);
        const QString s2 = seed(QStringLiteral("home_folder.bfcsession"), QStringLiteral("folder"), fx.folderLeft, fx.folderRight);
        const QString s3 = seed(QStringLiteral("home_table.bfcsession"), QStringLiteral("table"), fx.tableLeft, fx.tableRight);
        settingsstore::writeSavedSessionPaths({s1, s2, s3});
        settingsstore::writeSavedSessionFolder(s1, QStringLiteral("核心项目/代码审查"));
        settingsstore::writeSavedSessionFolder(s2, QStringLiteral("核心项目/发布核对"));
        settingsstore::writeSavedSessionPinned(s1, true);
    }

    CompareWindow window;
    window.resize(1360, 820);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QStackedWidget* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack != nullptr && tabs != nullptr);

    auto waitPageIdle = [](QWidget* pageWidget) -> bool {
        auto* wf = dynamic_cast<IWorkflowPage*>(pageWidget);
        if (!wf) return true;
        return QTest::qWaitFor([wf]() { return !wf->isBusy(); }, 15000);
    };

    const QStringList themes = {QStringLiteral("light"), QStringLiteral("dark")};

    for (const QString& theme : themes) {
        window.setThemeMode(theme);
        window.showWorkbench();
        QCoreApplication::processEvents();

        // --- Phase 1: Populated Home + Menus + CmdPalette ---
        if (auto* home = window.findChild<HomePageWidget*>(QStringLiteral("workbenchPage"))) {
            home->refreshSessions();
            home->selectHomeSession(QStringLiteral("saved"), 0);
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_00_home_populated"), home, &window);
        }

        // TitleBar menus (open briefly, audit + capture)
        if (auto* menuBtn = window.findChild<QToolButton*>(QStringLiteral("mainMenuButton"))) {
            if (QMenu* m = menuBtn->menu()) {
                m->popup(menuBtn->mapToGlobal(QPoint(0, menuBtn->height())));
                QCoreApplication::processEvents();
                auditAndShot(theme + QStringLiteral("_menu_main"), m, m);
                m->hide();
            }
        }
        if (auto* addBtn = window.findChild<QToolButton*>(QStringLiteral("newTabButton"))) {
            if (QMenu* m = addBtn->menu()) {
                m->popup(addBtn->mapToGlobal(QPoint(0, addBtn->height())));
                QCoreApplication::processEvents();
                auditAndShot(theme + QStringLiteral("_menu_new_session"), m, m);
                m->hide();
            }
        }

        // CmdPalette (default + filtered)
        {
            CmdPalette palette(&window);
            palette.setItems({
                {QStringLiteral("new.text"), QStringLiteral("新建文本比较"), QStringLiteral("新建会话"),
                 QStringLiteral("text diff"), QStringLiteral("Ctrl+1"), apptheme::IconId::TextCompare, {}},
                {QStringLiteral("new.folder"), QStringLiteral("新建文件夹比较"), QStringLiteral("新建会话"),
                 QStringLiteral("folder sync"), QStringLiteral("Ctrl+2"), apptheme::IconId::FolderCompare, {}},
                {QStringLiteral("view.split"), QStringLiteral("分屏并排查看"), QStringLiteral("窗口视图"),
                 QStringLiteral("split side"), QStringLiteral("Ctrl+\\"), apptheme::IconId::Swap, {}},
                {QStringLiteral("open.settings"), QStringLiteral("打开设置"), QStringLiteral("应用设置"),
                 QStringLiteral("preferences theme"), QStringLiteral("Ctrl+,"), apptheme::IconId::Settings, {}}
            });
            palette.openCentered(&window);
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_cmdpalette"), &palette, &palette);
            palette.hide();
        }

        // --- Phase 2: All 12 workflows loaded with real data (open once in light, reuse tabs in dark) ---
        if (theme == QLatin1String("light")) {
            auto openLoadedPair = [&](const QString& wfId, const QString& l, const QString& r) -> QWidget* {
                window.launchWorkflow(wfId);
                QCoreApplication::processEvents();
                QWidget* pageWidget = stack->currentWidget();
                if (!pageWidget) return nullptr;
                if (auto* wf = dynamic_cast<IWorkflowPage*>(pageWidget)) {
                    wf->openWorkflowPair(l, r, true);
                    QCoreApplication::processEvents();
                    const bool ok = waitPageIdle(pageWidget);
                    if (!ok) {
                        auditFailures.append(wfId + QStringLiteral(": timed out waiting for idle"));
                    }
                    QCoreApplication::processEvents();
                }
                return pageWidget;
            };

            // 1. Text Compare (loaded + minimap + findbar + meta chip + ALL SessionRulesDialog tabs)
            if (QWidget* page = openLoadedPair(QStringLiteral("text"), fx.textLeft, fx.textRight)) {
                if (auto* minimapAct = page->findChild<QAction*>(QStringLiteral("textMinimapAction"))) {
                    minimapAct->setChecked(true);
                }
                QWidget* detailArea = nullptr;
                bool detailWasVisible = false;
                if (auto* detailBar = page->findChild<QWidget*>(QStringLiteral("textDetailBar"))) {
                    detailArea = detailBar->parentWidget();
                    if (detailArea) {
                        detailWasVisible = detailArea->isVisible();
                        detailArea->setVisible(true);
                    }
                }
                if (auto* findBar = page->findChild<TextFindBar*>()) {
                    findBar->show();
                }
                QCoreApplication::processEvents();
                auditAndShot(QStringLiteral("light_01_text_loaded"), page, &window);
                if (detailArea && !detailWasVisible) {
                    detailArea->setVisible(false);
                }

                // Click meta chip menu if present
                for (QToolButton* tb : page->findChildren<QToolButton*>()) {
                    if (tb->property("metaChip").toBool() && tb->menu()) {
                        tb->menu()->popup(tb->mapToGlobal(QPoint(0, -tb->menu()->sizeHint().height())));
                        QCoreApplication::processEvents();
                        auditAndShot(QStringLiteral("light_menu_text_metachip"), tb->menu(), tb->menu());
                        tb->menu()->hide();
                        break;
                    }
                }
            }

            // 2. Folder Compare (loaded + flatten + filter + context menu)
            if (QWidget* page = openLoadedPair(QStringLiteral("folder"), fx.folderLeft, fx.folderRight)) {
                auditAndShot(QStringLiteral("light_02_folder_loaded"), page, &window);
                if (auto* fp = qobject_cast<FolderComparePage*>(page)) {
                    QMenu ctx(page);
                    fp->populateContextMenu(ctx, 0, 0);
                    if (!ctx.isEmpty()) {
                        ctx.popup(page->mapToGlobal(QPoint(120, 220)));
                        QCoreApplication::processEvents();
                        auditAndShot(QStringLiteral("light_menu_folder_ctx"), &ctx, &ctx);
                        ctx.hide();
                    }
                }
                if (auto* flatAct = page->findChild<QAction*>(QStringLiteral("folderIgnoreStructureAction"))) {
                    flatAct->trigger();
                    QVERIFY(waitPageIdle(page));
                    QCoreApplication::processEvents();
                    auditAndShot(QStringLiteral("light_02b_folder_flattened"), page, &window);
                }
            }

            // 3. Folder Sync (loaded + sync preview panel visible)
            if (QWidget* page = openLoadedPair(QStringLiteral("foldersync"), fx.folderLeft, fx.folderRight)) {
                if (auto* syncBtn = page->findChild<QPushButton*>(QStringLiteral("folderSyncButton"))) {
                    if (syncBtn->isEnabled()) {
                        syncBtn->click();
                        QCoreApplication::processEvents();
                    }
                }
                auditAndShot(QStringLiteral("light_03_foldersync_loaded"), page, &window);
            }

            // 4. Binary Compare (loaded + HexSearchBar + HexInspectorBar)
            if (QWidget* page = openLoadedPair(QStringLiteral("binary"), fx.binLeft, fx.binRight)) {
                if (auto* bp = qobject_cast<BinaryComparePage*>(page)) {
                    bp->openFindBar(true);
                    QCoreApplication::processEvents();
                }
                auditAndShot(QStringLiteral("light_04_binary_loaded"), page, &window);
            }

            // 5. Table Compare (loaded + detail pane)
            if (QWidget* page = openLoadedPair(QStringLiteral("table"), fx.tableLeft, fx.tableRight)) {
                if (auto* detailBtn = page->findChild<QToolButton*>(QStringLiteral("tableDetailToggle"))) {
                    if (!detailBtn->isChecked()) detailBtn->click();
                    QCoreApplication::processEvents();
                }
                auditAndShot(QStringLiteral("light_05_table_loaded"), page, &window);
            }

            // 6. Image Compare (loaded + sidebars expanded & collapsed)
            if (QWidget* page = openLoadedPair(QStringLiteral("image"), fx.imgLeft, fx.imgRight)) {
                auditAndShot(QStringLiteral("light_06_image_loaded"), page, &window);
                if (auto* leftToggle = page->findChild<QPushButton*>(QStringLiteral("imageLeftSidebarToggle"))) {
                    leftToggle->click();
                }
                if (auto* rightToggle = page->findChild<QPushButton*>(QStringLiteral("imageRightSidebarToggle"))) {
                    rightToggle->click();
                }
                QCoreApplication::processEvents();
                auditAndShot(QStringLiteral("light_06b_image_sidebars_collapsed"), page, &window);
                if (auto* leftToggle = page->findChild<QPushButton*>(QStringLiteral("imageLeftSidebarToggle"))) {
                    leftToggle->click();
                }
                if (auto* rightToggle = page->findChild<QPushButton*>(QStringLiteral("imageRightSidebarToggle"))) {
                    rightToggle->click();
                }
                QTest::qWait(30);
                QCoreApplication::processEvents();
            }

            // 7. Text Merge (3-way conflict loaded)
            {
                window.launchWorkflow(QStringLiteral("merge"));
                QCoreApplication::processEvents();
                if (QWidget* page = stack->currentWidget()) {
                    if (auto* mp = dynamic_cast<IMergeWorkflowPage*>(page)) {
                        mp->startWorkflowThreeWayMerge(fx.mergeBase, fx.mergeLeft, fx.mergeRight, fx.mergeOut, nullptr, {});
                        QVERIFY(waitPageIdle(page));
                        QCoreApplication::processEvents();
                    }
                    auditAndShot(QStringLiteral("light_07_textmerge_loaded"), page, &window);
                }
            }

            // 8. Folder Merge (3-way conflict loaded)
            {
                window.launchWorkflow(QStringLiteral("foldermerge"));
                QCoreApplication::processEvents();
                if (QWidget* page = stack->currentWidget()) {
                    if (auto* mp = dynamic_cast<IMergeWorkflowPage*>(page)) {
                        mp->startWorkflowThreeWayMerge(fx.fmBase, fx.fmLeft, fx.fmRight, fx.fmOut, nullptr, {});
                        QVERIFY(waitPageIdle(page));
                        QCoreApplication::processEvents();
                    }
                    auditAndShot(QStringLiteral("light_08_foldermerge_loaded"), page, &window);
                }
            }

            // 9. Archive Compare
            if (QWidget* page = openLoadedPair(QStringLiteral("archive"), fx.zipLeft, fx.zipRight)) {
                auditAndShot(QStringLiteral("light_09_archive_loaded"), page, &window);
            }

            // 10. Executable PE Compare (regression: no U+2304 missing-glyph tofu box)
            if (QWidget* page = openLoadedPair(QStringLiteral("executable"), fx.peLeft, fx.peRight)) {
                if (auto* tv = page->findChild<QTableView*>()) {
                    if (tv->model() && tv->model()->rowCount() > 0) {
                        const QString hdr = tv->model()->data(tv->model()->index(0, 0)).toString();
                        QVERIFY2(!hdr.contains(QChar(0x2304)), qPrintable(QStringLiteral("Found U+2304 tofu glyph: ") + hdr));
                    }
                }
                auditAndShot(QStringLiteral("light_10_executable_loaded"), page, &window);
            }

            // 11. Media Compare
            if (QWidget* page = openLoadedPair(QStringLiteral("media"), fx.mediaLeft, fx.mediaRight)) {
                auditAndShot(QStringLiteral("light_11_media_loaded"), page, &window);
            }

            // 12. Registry Compare + inline live key picker dialog
            if (QWidget* page = openLoadedPair(QStringLiteral("registry"), fx.regLeft, fx.regRight)) {
                auditAndShot(QStringLiteral("light_12_registry_loaded"), page, &window);
            }
        } else {
            // Dark mode: click tab 0 directly from Home (regression: tabBarClicked returns from Home to active tab 0!)
            if (tabs->count() > 0) {
                QTest::mouseClick(tabs, Qt::LeftButton, Qt::NoModifier, tabs->tabRect(0).center());
                QCoreApplication::processEvents();
                QVERIFY2(dynamic_cast<IWorkflowPage*>(stack->currentWidget()) != nullptr,
                         "Clicking already-selected tab 0 from Home must return to workflow page");
            }
            // Visit ALL 12 loaded tabs (zero skipped!)
            for (int ti = 0; ti < tabs->count(); ++ti) {
                tabs->setCurrentIndex(ti);
                QCoreApplication::processEvents();
                QWidget* page = stack->currentWidget();
                QString wfName = QString::number(ti);
                if (auto* wf = dynamic_cast<IWorkflowPage*>(page)) {
                    wfName = wf->workflowId();
                }
                // Regression: Dark mode FolderMerge table rows must have dark-themed backgrounds (not stale light pastel)
                if (wfName == QLatin1String("foldermerge")) {
                    if (auto* tbl = page->findChild<QTableView*>(QStringLiteral("folderMergeResults"))) {
                        if (tbl->model() && tbl->model()->rowCount() > 0) {
                            const QBrush bgBrush = tbl->model()->index(0, 0).data(Qt::BackgroundRole).value<QBrush>();
                            const QColor bg = bgBrush.color();
                            QVERIFY2(!bg.isValid() || bg.lightness() < 110,
                                     qPrintable(QStringLiteral("Dark FolderMerge row has light pastel bg: ") + bg.name()));
                        }
                    }
                }
                auditAndShot(QStringLiteral("dark_%1_%2_loaded").arg(ti + 1, 2, 10, QLatin1Char('0')).arg(wfName),
                             page, &window);
            }
        }

        // Split view with populated Text + Folder tabs
        if (tabs->count() >= 2) {
            tabs->setCurrentIndex(0);
            QCoreApplication::processEvents();
            if (!window.isSplitViewActive()) {
                QVERIFY(window.toggleSplitSession(1));
                QCoreApplication::processEvents();
            }
            auditAndShot(theme + QStringLiteral("_split_loaded"),
                         window.findChild<QWidget*>(QStringLiteral("sessionSplitView")), &window);
            if (window.isSplitViewActive()) {
                window.toggleSplitSession();
                QCoreApplication::processEvents();
            }
        }

        // --- ALL 9 SessionRulesDialog instances x ALL sub-tabs (AFTER comparison completed!) ---
        for (int ti = 0; ti < tabs->count(); ++ti) {
            tabs->setCurrentIndex(ti);
            QCoreApplication::processEvents();
            QWidget* page = stack->currentWidget();
            if (!page) continue;
            auto* wf = dynamic_cast<IWorkflowPage*>(page);
            const QString wfId = wf ? wf->workflowId() : QString::number(ti);
            if (auto* rulesDlg = page->findChild<SessionRulesDialog*>()) {
                rulesDlg->openRules();
                QCoreApplication::processEvents();
                if (auto* dlgStack = rulesDlg->findChild<QStackedWidget*>()) {
                    for (int sub = 0; sub < dlgStack->count(); ++sub) {
                        rulesDlg->setCurrentTab(sub);
                        QCoreApplication::processEvents();
                        QWidget* subPage = dlgStack->widget(sub);
                        // Verify sub-tab is non-empty and actually visible (catches v7.9.0 P0 regression)
                        if (subPage && subPage->findChildren<QWidget*>().isEmpty()) {
                            auditFailures.append(QStringLiteral("%1_rules_%2_tab%3: empty sub-tab")
                                                     .arg(theme, wfId).arg(sub));
                        }
                        auditAndShot(QStringLiteral("%1_rules_%2_tab%3").arg(theme, wfId).arg(sub),
                                     rulesDlg, rulesDlg);
                    }
                }
                rulesDlg->reject();
                QCoreApplication::processEvents();
            }
        }

        // --- Phase 3: ALL Standalone QDialogs x Light & Dark ---
        // 3.1 SettingsDialog (ALL 6 tabs)
        {
            SettingsDialog settingsDlg(&window);
            settingsDlg.show();
            QCoreApplication::processEvents();
            if (auto* nav = settingsDlg.findChild<QListWidget*>(QStringLiteral("settingsNav"))) {
                for (int row = 0; row < nav->count(); ++row) {
                    nav->setCurrentRow(row);
                    QCoreApplication::processEvents();
                    auditAndShot(QStringLiteral("%1_dlg_settings_tab%2").arg(theme).arg(row),
                                 &settingsDlg, &settingsDlg);
                }
            }
            settingsDlg.close();
        }

        // 3.2 HelpDialog (key topics across 4 volumes)
        {
            HelpDialog helpDlg(HelpDialog::QuickStartPage, &window);
            helpDlg.show();
            QCoreApplication::processEvents();
            const QStringList sampleTopics = {
                QStringLiteral("quick_start"),
                QStringLiteral("folder_compare"),
                QStringLiteral("status_legend"),
                QStringLiteral("cli_scripting"),
                QStringLiteral("about_licenses")
            };
            for (int hi = 0; hi < sampleTopics.size(); ++hi) {
                helpDlg.navigateToTopic(sampleTopics.at(hi), QString(), false);
                QCoreApplication::processEvents();
                auditAndShot(QStringLiteral("%1_dlg_help_tab%2").arg(theme).arg(hi),
                             &helpDlg, &helpDlg);
            }
            helpDlg.close();
        }

        // 3.3 BinaryReportDialog (populated with sample differences)
        {
            binaryreport::Data reportData;
            reportData.leftPath = fx.binLeft;
            reportData.rightPath = fx.binRight;
            reportData.status = binaryreport::CompletedDifferent;
            reportData.sizeA = 1024;
            reportData.sizeB = 1024;
            reportData.totalBytes = 1024;
            reportData.bytesCompared = 1024;
            bincompare::DifferenceRange d1;
            d1.offsetA = 16; d1.offsetB = 16; d1.length = 3; d1.lengthA = 3; d1.lengthB = 3;
            d1.sampleA = {'1', '2', '3'}; d1.sampleB = {'X', 'Y', 'Z'};
            bincompare::DifferenceRange d2;
            d2.offsetA = 128; d2.offsetB = 128; d2.length = 2; d2.lengthA = 2; d2.lengthB = 2;
            d2.sampleA = {0x10, 0x20}; d2.sampleB = {0xAB, 0xCD};
            bincompare::DifferenceRange d3;
            d3.offsetA = 256; d3.offsetB = 256; d3.length = 1; d3.lengthA = 1; d3.lengthB = 1;
            d3.sampleA = {0x01}; d3.sampleB = {0xFE};
            reportData.differences = {d1, d2, d3};
            BinaryReportDialog dlg(reportData, &window);
            dlg.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_binary_report"), &dlg, &dlg);
            dlg.close();
        }

        // 3.4 FolderAdvancedFilterDialog
        {
            FolderAdvancedFilterConfig cfg;
            cfg.minFileSizeBytes = 1024;
            cfg.maxFileSizeBytes = 10 * 1024 * 1024;
            FolderAdvancedFilterDialog dlg(cfg, &window);
            dlg.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_folder_adv_filter"), &dlg, &dlg);
            dlg.close();
        }

        // 3.5 FolderAlignOverrideDialog
        {
            QVector<foldercompare::AlignmentOverrideRule> rules;
            foldercompare::AlignmentOverrideRule r1;
            r1.leftPattern = QStringLiteral("(.*)\\.cpp$");
            r1.rightTemplate = QStringLiteral("\\1.cxx");
            r1.enabled = true;
            rules.append(r1);
            FolderAlignOverrideDialog dlg(rules, &window);
            dlg.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_folder_align_override"), &dlg, &dlg);
            dlg.close();
        }

        // 3.6 BatchRenameDialog
        {
            QVector<foldercompare::FolderEntry> entries;
            for (const QString& rel : {QStringLiteral("report_01.txt"),
                                       QStringLiteral("report_02.txt"),
                                       QStringLiteral("sub/report_03.txt")}) {
                foldercompare::FolderEntry e;
                e.relativePath = rel;
                e.leftPath = fx.folderLeft + QLatin1Char('/') + rel;
                e.rightPath = fx.folderRight + QLatin1Char('/') + rel;
                e.status = foldercompare::Different;
                entries.append(e);
            }
            BatchRenameDialog dlg(entries, false, fx.folderLeft, fx.folderRight, &window);
            dlg.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_batch_rename"), &dlg, &dlg);
            dlg.close();
        }

        // 3.7 FolderTouchDialog
        {
            FolderTouchDialog dlg(5, &window);
            dlg.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_folder_touch"), &dlg, &dlg);
            dlg.close();
        }

        // 3.8 ExternalConverterDialog
        {
            ExternalConverterDialog dlg(&window);
            dlg.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_external_converter"), &dlg, &dlg);
            dlg.close();
        }

        // 3.9 TextPatchDialog (ExportPatch + ApplyPatch)
        {
            TextPatchDialog exportDlg(TextPatchDialog::Mode::ExportPatch,
                                      fx.textLeft, fx.textRight,
                                      QStringLiteral("line1\nold_val = 1;\nline3\n"),
                                      QStringLiteral("line1\nnew_val = 2;\nline3\n"),
                                      &window);
            exportDlg.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_text_patch_export"), &exportDlg, &exportDlg);
            exportDlg.close();

            TextPatchDialog applyDlg(TextPatchDialog::Mode::ApplyPatch,
                                     fx.textLeft, fx.textRight,
                                     QStringLiteral("line1\nold_val = 1;\nline3\n"),
                                     QStringLiteral("line1\nnew_val = 2;\nline3\n"),
                                     &window);
            applyDlg.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_text_patch_apply"), &applyDlg, &applyDlg);
            applyDlg.close();
        }

        // 3.10 TextRulePresetsDialog
        {
            TextRulePresetsDialog::GrammarImportanceConfig g;
            g.ignoreComments = true;
            TextRulePresetsDialog dlg(QStringLiteral("^\\s*//.*$"), &window, g, textlexer::Language::Cpp);
            dlg.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_text_rule_presets"), &dlg, &dlg);
            dlg.close();
        }

        // 3.11 ArchivePasswordDialog (with error banner visible)
        {
            ArchivePasswordDialog dlg(fx.zipLeft, QStringLiteral("密码不正确，请重新输入。"), &window);
            dlg.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_archive_password"), &dlg, &dlg);
            dlg.close();
        }

        // 3.12 Inline Dialog: Registry Live Key Picker
        for (int ti = 0; ti < tabs->count(); ++ti) {
            tabs->setCurrentIndex(ti);
            QCoreApplication::processEvents();
            if (auto* regPage = qobject_cast<RegistryComparePage*>(stack->currentWidget())) {
                if (auto* liveBtn = regPage->findChild<QPushButton*>(QStringLiteral("registryLeftLiveButton"))) {
                    QTimer::singleShot(40, [&]() {
                        for (QWidget* top : QApplication::topLevelWidgets()) {
                            if (auto* picker = qobject_cast<QDialog*>(top)) {
                                if (picker->objectName() == QLatin1String("registryLiveKeyPickerDialog")) {
                                    auditAndShot(theme + QStringLiteral("_dlg_registry_live_picker"), picker, picker);
                                    picker->reject();
                                    break;
                                }
                            }
                        }
                    });
                    liveBtn->click();
                    QCoreApplication::processEvents();
                }
                break;
            }
        }

        // 3.13 ApplePrintPreviewDialog
        {
            auto printer = printbus::createPreviewPrinter(false);
            printer->setPageLayout(QPageLayout(
                QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(12.0, 12.0, 12.0, 12.0), QPageLayout::Millimeter));
            ApplePrintPreviewDialog dlg(printer.get(), &window);
            dlg.setExportPdfHandler([]() {});
            QObject::connect(&dlg, &ApplePrintPreviewDialog::paintRequested, [](QPrinter* p) {
                QPainter painter(p);
                const QRect page = p->pageRect(QPrinter::DevicePixel).toRect();
                painter.fillRect(page, Qt::white);
                painter.setPen(QColor(29, 29, 31));
                painter.fillRect(QRect(page.left() + 24, page.top() + 24, page.width() - 48, 72), QColor(10, 132, 255, 28));
                painter.drawText(QRect(page.left() + 40, page.top() + 36, page.width() - 80, 48),
                                 Qt::AlignLeft | Qt::AlignVCenter,
                                 QStringLiteral("Compare v9.1.0 — 差异对比打印预览样张"));
                painter.drawRect(page.adjusted(24, 112, -24, -48));
                painter.drawText(page.adjusted(40, 128, -40, -64), Qt::AlignTop | Qt::AlignLeft,
                                 QStringLiteral("左侧：engine_v1.cpp\n右侧：engine_v2.cpp\n\n差异段 1：int computeScore(..., int weight = 3)\n差异段 2：bool isReady() { return true; }"));
            });
            dlg.show();
            if (auto* pw = dlg.previewWidget()) {
                pw->updatePreview();
                pw->fitInView();
            }
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_apple_print_preview"), &dlg, &dlg);
            dlg.close();
        }

        // 3.14 AppleColorDialog
        {
            AppleColorDialog dlg(QColor(0x0A, 0x84, 0xFF), true, &window);
            dlg.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_apple_color"), &dlg, &dlg);
            dlg.close();
        }

        // 3.15 Apple-styled QMessageBox (Information + Warning)
        {
            QMessageBox infoBox(&window);
            infoBox.setIcon(QMessageBox::Information);
            infoBox.setWindowTitle(QStringLiteral("会话保存成功"));
            infoBox.setText(QStringLiteral("已保存当前文件夹比较会话。"));
            infoBox.setInformativeText(QStringLiteral("下次启动可从主页快速恢复所有筛选与对齐规则。"));
            infoBox.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
            infoBox.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_messagebox_info"), &infoBox, &infoBox);
            infoBox.close();

            QMessageBox warnBox(&window);
            warnBox.setIcon(QMessageBox::Warning);
            warnBox.setWindowTitle(QStringLiteral("确认覆盖目标文件"));
            warnBox.setText(QStringLiteral("右侧存在 3 个较新的文件，确定要继续覆盖吗？"));
            warnBox.setInformativeText(QStringLiteral("此操作支持通过文件夹操作日志撤销回滚。"));
            warnBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
            warnBox.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_messagebox_warn"), &warnBox, &warnBox);
            warnBox.close();
        }

        // 3.16 Apple-styled QInputDialog
        {
            QInputDialog inputDlg(&window);
            inputDlg.setWindowTitle(QStringLiteral("重命名已保存会话"));
            inputDlg.setLabelText(QStringLiteral("请输入新的会话名称："));
            inputDlg.setTextValue(QStringLiteral("核心发布核对会话"));
            inputDlg.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_input"), &inputDlg, &inputDlg);
            inputDlg.close();
        }

        // 3.17 SessionScriptExportDialog
        {
            QJsonObject state;
            state.insert(QStringLiteral("leftPath"), fx.folderLeft);
            state.insert(QStringLiteral("rightPath"), fx.folderRight);
            SessionScriptExportDialog dlg(QStringLiteral("folder"), QStringLiteral("核心发布核对"), state, &window);
            dlg.show();
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_dlg_script_export"), &dlg, &dlg);
            dlg.close();
        }

        // --- Phase 4: Runtime Overlays (ExternalChangeBanner, ToastWidget, DropOverlay 2/3-zone) ---
        tabs->setCurrentIndex(0);
        QCoreApplication::processEvents();

        if (auto* banner = window.findChild<ExternalChangeBanner*>()) {
            const QString tmpBannerFile = fx.dir.filePath(QStringLiteral("banner_watch_") + theme + QStringLiteral(".txt"));
            QVERIFY(writeRawFile(tmpBannerFile, "v1\n"));
            banner->recordSnapshot(QStringLiteral("audit_banner"), {tmpBannerFile});
            QVERIFY(writeRawFile(tmpBannerFile, "v2 modified externally\n"));
            QVERIFY(banner->checkSession(QStringLiteral("audit_banner"), {tmpBannerFile}, false));
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_overlay_external_banner"), banner, &window);
            banner->clearAll();
        }

        if (auto* toast = window.findChild<ToastWidget*>()) {
            toast->showMessage(QStringLiteral("已成功同步 12 个差异项到右侧目录"), QStringLiteral("撤销"), {}, 60000);
            QCoreApplication::processEvents();
            auditAndShot(theme + QStringLiteral("_overlay_toast"), toast, &window);
            toast->dismiss();
        }

        if (auto* dropOverlay = window.findChild<DropOverlay*>()) {
            QWidget* splitW = window.findChild<QWidget*>(QStringLiteral("sessionSplitView"));
            const QRect targetRect = splitW ? splitW->geometry() : QRect();
            dropOverlay->showForPosition(QPoint(220, 300), 1, 2, targetRect);
            QCoreApplication::processEvents();
            QVERIFY2(dropOverlay->isVisible() && dropOverlay->width() > 200 && dropOverlay->height() > 200,
                     "DropOverlay must render visibly over workspace rather than being swallowed by QSplitter");
            if (capture) {
                QVERIFY(window.grab().save(QDir(captureRoot).filePath(theme + QStringLiteral("_overlay_drop_2zone.png"))));
            }
            dropOverlay->showForPosition(QPoint(580, 300), 1, 3, targetRect);
            QCoreApplication::processEvents();
            if (capture) {
                QVERIFY(window.grab().save(QDir(captureRoot).filePath(theme + QStringLiteral("_overlay_drop_3zone.png"))));
            }
            dropOverlay->hideOverlay();
        }
    }

    QVERIFY2(auditFailures.isEmpty(),
             qPrintable(QStringLiteral("Exhaustive clickable UI audit found %1 failure(s):\n%2")
                            .arg(auditFailures.size())
                            .arg(auditFailures.join(QStringLiteral("\n---\n")))));
}
