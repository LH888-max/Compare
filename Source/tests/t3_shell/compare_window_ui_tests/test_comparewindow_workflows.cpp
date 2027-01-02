#include "test_comparewindow.h"
#include "homepagewidget.h"
#include "settingsstore.h"

#include <QDialogButtonBox>
#include <QGraphicsDropShadowEffect>
#include <QScrollArea>
#include <QTreeView>

void WindowTests::binaryProgress()
{
    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("binary"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != 0 && stack->currentWidget() != 0);
    QWidget* binPage = stack->currentWidget();

    QProgressBar* progress = binPage->findChild<QProgressBar*>(
        QStringLiteral("binaryProgressBar"));
    QLabel* status = binPage->findChild<QLabel*>(QStringLiteral("binaryStatusLabel"));
    QLabel* compared = binPage->findChild<QLabel*>(QStringLiteral("binaryComparedLabel"));
    QLabel* speed = binPage->findChild<QLabel*>(QStringLiteral("binarySpeedLabel"));
    QLabel* differences = binPage->findChild<QLabel*>(QStringLiteral("binaryDiffCountLabel"));
    QLabel* elapsed = binPage->findChild<QLabel*>(QStringLiteral("binaryElapsedLabel"));
    QVERIFY(progress != 0);
    QVERIFY(status != 0);
    QVERIFY(compared != 0);
    QVERIFY(speed != 0);
    QVERIFY(differences != 0);
    QVERIFY(elapsed != 0);
    QVERIFY(progress->parentWidget() != 0);
    auto* commonStatus = dynamic_cast<workflowux::ShellStatus*>(progress->parentWidget());
    QVERIFY(commonStatus);
    QCOMPARE(commonStatus->progressBar(), progress);
    QCOMPARE(commonStatus->messageLabel(), status);
    QVERIFY(progress->y() >= 0);
    QVERIFY(progress->isTextVisible());

    QVERIFY(QMetaObject::invokeMethod(binPage,
                                      "updateCompareProgress",
                                      Qt::DirectConnection,
                                      Q_ARG(quint64, 8ull * 1024ull * 1024ull),
                                      Q_ARG(quint64, 2ull * 1024ull * 1024ull),
                                      Q_ARG(quint64, 3)));
    QVERIFY(progress->value() > 0);
    QVERIFY(status->text().contains(QString::fromUtf8("正在比较文件，请勿关闭窗口")));
    QVERIFY(!status->text().contains(QString::fromUtf8("速度")));
    QVERIFY(progress->toolTip().contains(QString::fromUtf8("速度")));
    QVERIFY(progress->toolTip().contains(QString::fromUtf8("差异")));
    QVERIFY(progress->toolTip().contains(QString::fromUtf8("耗时")));
    QVERIFY(commonStatus->rect().contains(progress->geometry()));
    QVERIFY(progress->format().contains(QString::fromUtf8("比较中 %p%"))
            || progress->format().contains(QString::fromUtf8("已完成 %p%")));
    QVERIFY(progress->toolTip().contains(QString::fromUtf8("进度 25%")));
    QVERIFY(compared->text().contains(QStringLiteral(" / ")));
    QVERIFY(speed->text().contains(QStringLiteral("MB/s")));
    QCOMPARE(differences->text(), QStringLiteral("3"));
    QVERIFY(elapsed->text().contains(QStringLiteral("s")));
}

void WindowTests::binaryEnd_data()
{
    QTest::addColumn<int>("sizeA");
    QTest::addColumn<int>("sizeB");
    QTest::newRow("long-short") << 58720256 << 89600;
    QTest::newRow("equal") << 89600 << 89600;
    QTest::newRow("empty") << 0 << 0;
}

void WindowTests::binaryEnd()
{
    QFETCH(int, sizeA);
    QFETCH(int, sizeB);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile a(dir.filePath(QStringLiteral("A.dat"))), b(dir.filePath(QStringLiteral("B.dat")));
    QVERIFY(a.open(QIODevice::WriteOnly) && a.resize(sizeA));
    QVERIFY(b.open(QIODevice::WriteOnly) && b.resize(sizeB));
    a.close();
    b.close();
    CompareWindow window;
    window.resize(900, 560);
    window.show();
    window.launchWorkflow(QStringLiteral("binary"));
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    bool hasDpr = false;
    const double expected = qEnvironmentVariable("BFC_EXPECTED_DEVICE_PIXEL_RATIO").toDouble(&hasDpr);
    if (hasDpr) QVERIFY(qAbs(window.windowHandle()->devicePixelRatio() - expected) < 0.01);
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack && stack->currentWidget());
    QWidget* binPage = stack->currentWidget();
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    auto* bar = binPage->findChild<QProgressBar*>(QStringLiteral("binaryProgressBar"));
    auto* left = binPage->findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    auto* right = binPage->findChild<QLineEdit*>(QStringLiteral("binaryRightPath"));
    QVERIFY(tabs && bar && left && right);
    left->setText(a.fileName());
    right->setText(b.fileName());
    QVERIFY(QMetaObject::invokeMethod(binPage, "startCompare", Qt::DirectConnection));
    const int tab = tabs->currentIndex();
    const QString started = tabs->tabText(tab);
    const QString startedTip = tabs->tabToolTip(tab);
    auto* binIface = dynamic_cast<IWorkflowPage*>(binPage);
    QVERIFY(binIface != nullptr);
    QVERIFY(binIface->isBusy());
    QTRY_VERIFY_WITH_TIMEOUT(!binIface->isBusy(), 10000);
    const QString observed = tabs->tabText(tab) + QStringLiteral(" / ") + bar->text();
    QVERIFY2(!tabs->tabText(tab).contains(QStringLiteral("比较中"))
             && bar->text() == QStringLiteral("已完成 100%"), qPrintable(observed));
    QVERIFY(!tabs->tabToolTip(tab).contains(QStringLiteral("比较中")));
    QVERIFY(bar->toolTip().contains(QStringLiteral("进度 100%")));
    QVERIFY(!bar->toolTip().contains(QStringLiteral("将在完成时标记")));
    QVERIFY2(!started.contains(QStringLiteral("[比较中]")), qPrintable(started));
    QVERIFY2(startedTip.contains(QStringLiteral("比较中")), qPrintable(startedTip));
}

void WindowTests::binaryStop()
{
    CompareWindow window;
    window.launchWorkflow(QStringLiteral("binary"));
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack && stack->currentWidget());
    QWidget* binPage = stack->currentWidget();
    auto* bar = binPage->findChild<QProgressBar*>(QStringLiteral("binaryProgressBar"));
    QVERIFY(bar);
    const QVector<bincompare::DifferenceRange> ranges;
    QVERIFY(QMetaObject::invokeMethod(binPage, "compareCompleted", Qt::DirectConnection,
            Q_ARG(quint64, 100), Q_ARG(quint64, 25), Q_ARG(bool, false),
            Q_ARG(bool, false), Q_ARG(bool, true), Q_ARG(QVector<bincompare::DifferenceRange>, ranges)));
    QCOMPARE(bar->text(), QStringLiteral("已提前停止 25%"));
    QVERIFY(QMetaObject::invokeMethod(binPage, "compareCanceled", Qt::DirectConnection,
            Q_ARG(quint64, 100), Q_ARG(quint64, 25), Q_ARG(QVector<bincompare::DifferenceRange>, ranges)));
    QCOMPARE(bar->text(), QStringLiteral("已取消 25%"));
    QVERIFY(QMetaObject::invokeMethod(binPage, "compareFailed", Qt::DirectConnection,
            Q_ARG(QString, QStringLiteral("读取失败")), Q_ARG(quint64, 100), Q_ARG(quint64, 25),
            Q_ARG(QVector<bincompare::DifferenceRange>, ranges)));
    QCOMPARE(bar->text(), QStringLiteral("比较失败 25%"));
}

void WindowTests::longShortDiff()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString leftPath = directory.filePath(QStringLiteral("long-left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("short-right.bin"));
    const QByteArray leftBytes(2 * 1024 * 1024 + 123, char(0x11));
    const QByteArray rightBytes(256 * 1024 + 17, char(0x22));

    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(leftBytes), static_cast<qint64>(leftBytes.size()));
    left.close();

    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(rightBytes), static_cast<qint64>(rightBytes.size()));
    right.close();

    bincompare::CompareOptions options;
    options.bufferSize = 64 * 1024;
    options.progressIntervalBytes = 64 * 1024;
    options.maxDifferences = 0;
    options.stopAfterMaxDifferences = false;

    QVector<bincompare::CompareProgress> progressEvents;
    const QByteArray leftUtf8 = leftPath.toUtf8();
    const QByteArray rightUtf8 = rightPath.toUtf8();
    const bincompare::CompareResult result = bincompare::compareFiles(
        leftUtf8.constData(),
        rightUtf8.constData(),
        options,
        bincompare::CancelCallback(),
        [&progressEvents](const bincompare::CompareProgress& progress) {
            progressEvents.append(progress);
        });

    QVERIFY(result.ok);
    QVERIFY(result.sizeDifferent);
    const quint64 expectedMaxBytes = static_cast<quint64>(qMax(leftBytes.size(), rightBytes.size()));
    QCOMPARE(result.totalBytes, expectedMaxBytes);
    QCOMPARE(result.bytesCompared, expectedMaxBytes);
    QVERIFY(!progressEvents.isEmpty());
    QCOMPARE(progressEvents.last().totalBytes, expectedMaxBytes);
    QCOMPARE(progressEvents.last().bytesCompared, expectedMaxBytes);
    int markedTailBins = 0;
    for (std::uint8_t b : result.overviewBins) {
        if (b > 0) ++markedTailBins;
    }
    QVERIFY2(markedTailBins > 10, "unequal-size tail must span max(A, B) overview bins instead of 1 last pixel");
    QVERIFY(!result.differences.empty());
    const bincompare::DifferenceRange tail = result.differences.back();
    QCOMPARE(tail.lengthA, static_cast<quint64>(leftBytes.size() - rightBytes.size()));
    QCOMPARE(tail.lengthB, quint64(0));

    HexViewWidget leftView;
    leftView.resize(640, 160);
    leftView.setFiles(leftPath, rightPath, 0, 0, 0);
    leftView.show();
    QVERIFY(QTest::qWaitFor([&]() { return leftView.isVisible() && leftView.verticalScrollBar()->maximum() > 0; }, 2000));

    QCOMPARE(leftView.logicalFileSize(), static_cast<quint64>(leftBytes.size()));
    QVERIFY(leftView.verticalScrollBar()->maximum() > 0);
    leftView.scrollOffset(static_cast<quint64>(leftBytes.size() - 1));
    QVERIFY(leftView.firstOffset() + leftView.visibleByteCount()
            >= static_cast<quint64>(leftBytes.size()));
    QVERIFY(leftView.firstOffset()
            > static_cast<quint64>(rightBytes.size()));
}

void WindowTests::helpContent()
{
    CompareWindow window;
    window.show();

    QAction* helpAction = window.findChild<QAction*>(QStringLiteral("helpAction"));
    QAction* aboutAction = window.findChild<QAction*>(QStringLiteral("aboutAction"));
    QVERIFY(helpAction != 0);
    QVERIFY(aboutAction != 0);

    helpAction->trigger();
    HelpDialog* help = HelpDialog::activeInstance();
    QTRY_VERIFY(help != nullptr);
    QVERIFY(!help->isModal());
    QCOMPARE(help->windowModality(), Qt::NonModal);
    QCOMPARE(help->volumeCount(), 4);
    QCOMPARE(help->topicCount(), 22);
    QCOMPARE(help->currentTopicId(), QStringLiteral("quick_start"));
    const QString helpCapturePath = qEnvironmentVariable("COMPARE_HELP_CAPTURE");
    if (!helpCapturePath.isEmpty()) {
        QCoreApplication::processEvents();
        QVERIFY(help->grab().save(helpCapturePath));
    }

    QTextBrowser* browser = help->findChild<QTextBrowser*>(QStringLiteral("helpContentBrowser"));
    QVERIFY(browser != nullptr);
    const QString featureText = browser->toPlainText();
    QVERIFY(featureText.contains(QString::fromUtf8("二进制 / 十六进制比较")));
    QVERIFY(featureText.contains(QString::fromUtf8("文件夹比较")));
    QVERIFY(featureText.contains(QString::fromUtf8("文本比较与三方合并")));
    QVERIFY(featureText.contains(QString::fromUtf8("表格比较")));
    QVERIFY(featureText.contains(QString::fromUtf8("图像与专项格式")));
    QVERIFY(featureText.contains(QString::fromUtf8("ZIP / TAR / GZ / 7z / RAR")));
    QVERIFY(featureText.contains(QString::fromUtf8("CSV、TSV")));
    QVERIFY(featureText.contains(QString::fromUtf8("EXE/DLL")));
    QVERIFY(featureText.contains(QString::fromUtf8("音频媒体标签")));
    QVERIFY(featureText.contains(QString::fromUtf8(".reg 注册表导出")));
    QVERIFY(featureText.contains(QString::fromUtf8("F5")));
    QVERIFY(featureText.contains(QString::fromUtf8("Ctrl+K")));
    QVERIFY(!featureText.contains(QString::fromUtf8("差异上限设为 1")));

    // Real-time hierarchical search filter across 4 volumes / 22 topics + right-pane highlight
    QLineEdit* helpSearch = help->findChild<QLineEdit*>(QStringLiteral("helpSearchEdit"));
    QTreeView* helpNav = help->findChild<QTreeView*>(QStringLiteral("helpNav"));
    QVERIFY(helpSearch != nullptr);
    QVERIFY(helpNav != nullptr);
    QCOMPARE(helpNav->verticalScrollMode(), QAbstractItemView::ScrollPerPixel);
    QCOMPARE(helpNav->model()->rowCount(), 4);
    auto countVisibleTopics = [&helpNav]() {
        int total = 0;
        const QAbstractItemModel* m = helpNav->model();
        for (int v = 0; v < m->rowCount(); ++v) {
            total += m->rowCount(m->index(v, 0));
        }
        return total;
    };
    QCOMPARE(countVisibleTopics(), 22);
    helpSearch->setText(QStringLiteral("SQLite"));
    QCoreApplication::processEvents();
    const int filteredCount = countVisibleTopics();
    QVERIFY(filteredCount >= 1 && filteredCount < 22);
    QVERIFY(!browser->extraSelections().isEmpty());
    helpSearch->clear();
    QCoreApplication::processEvents();
    QCOMPARE(countVisibleTopics(), 22);
    QVERIFY(browser->extraSelections().isEmpty());

    // Process-level true single-instance reuse across multiple CompareWindows & workflow F1 jumps
    auto countOpenHelpWindows = []() {
        int n = 0;
        for (QWidget* w : QApplication::topLevelWidgets()) {
            if (qobject_cast<HelpDialog*>(w)) ++n;
        }
        return n;
    };
    window.launchWorkflow(QStringLiteral("table"));
    QCoreApplication::processEvents();
    helpAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(countOpenHelpWindows(), 1);
    QCOMPARE(HelpDialog::activeInstance(), help);
    QCOMPARE(help->currentTopicId(), QStringLiteral("table_compare"));

    // Back / Forward / Home history navigation + Batch 4 Apple toolbar / in-page find / zoom
    QVERIFY(help->findChild<QLabel*>(QStringLiteral("helpLocationLabel")) == nullptr);
    auto* historyGroup = help->findChild<QFrame*>(QStringLiteral("helpHistoryGroup"));
    auto* backBtn = help->findChild<QToolButton*>(QStringLiteral("helpBackButton"));
    auto* fwdBtn = help->findChild<QToolButton*>(QStringLiteral("helpForwardButton"));
    auto* homeBtn = help->findChild<QToolButton*>(QStringLiteral("helpHomeButton"));
    auto* zoomBtn = help->findChild<QToolButton*>(QStringLiteral("helpZoomResetButton"));
    QVERIFY(historyGroup != nullptr && historyGroup->property("navButtonGroup").toBool());
    QVERIFY(backBtn != nullptr && fwdBtn != nullptr && homeBtn != nullptr && zoomBtn != nullptr);
    QVERIFY(historyGroup->isAncestorOf(backBtn) && historyGroup->isAncestorOf(fwdBtn));
    QVERIFY(help->canGoBack());
    backBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(help->canGoForward());
    fwdBtn->click();
    QCoreApplication::processEvents();
    QCOMPARE(help->currentTopicId(), QStringLiteral("table_compare"));

    // Batch 4: In-page Ctrl+F find bar & highlight stepping + Ctrl+Wheel / zoom API
    help->openFindBar();
    QCoreApplication::processEvents();
    auto* findBar = help->findChild<QWidget*>(QStringLiteral("helpFindBar"));
    auto* findEdit = help->findChild<QLineEdit*>(QStringLiteral("helpFindEdit"));
    auto* findCount = help->findChild<QLabel*>(QStringLiteral("helpFindCountLabel"));
    QVERIFY(findBar && findBar->isVisible() && findEdit && findCount);
    findEdit->setText(QStringLiteral("CSV"));
    QCoreApplication::processEvents();
    QVERIFY(!browser->extraSelections().isEmpty());
    QVERIFY(findCount->text().contains(QLatin1Char('/')));
    help->findNext();
    help->findPrevious();
    help->closeFindBar();
    QCoreApplication::processEvents();
    QVERIFY(!findBar->isVisible());

    QCOMPARE(help->contentZoomPercent(), 100);
    QVERIFY(!zoomBtn->isVisible());
    help->zoomInContent();
    QCoreApplication::processEvents();
    QCOMPARE(help->contentZoomPercent(), 110);
    QVERIFY(zoomBtn->isVisible());
    help->resetZoom();
    QCoreApplication::processEvents();
    QCOMPARE(help->contentZoomPercent(), 100);
    QVERIFY(!zoomBtn->isVisible());

    // Second CompareWindow requesting help reuses the SAME single process-level HelpDialog
    {
        CompareWindow window2;
        window2.launchWorkflow(QStringLiteral("binary"));
        QCoreApplication::processEvents();
        QAction* helpAction2 = window2.findChild<QAction*>(QStringLiteral("helpAction"));
        QVERIFY(helpAction2 != nullptr);
        helpAction2->trigger();
        QCoreApplication::processEvents();
        QCOMPARE(countOpenHelpWindows(), 1);
        QCOMPARE(HelpDialog::activeInstance(), help);
        QCOMPARE(help->currentTopicId(), QStringLiteral("binary_compare"));
    }

    window.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();
    helpAction->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(help->currentTopicId(), QStringLiteral("text_compare"));

    // Dialog-level F1 / Help button context jump from SettingsDialog & SessionRulesDialog
    {
        SettingsDialog settingsDlg(&window);
        if (auto* nav = settingsDlg.findChild<QListWidget*>(QStringLiteral("settingsNav"))) {
            nav->setCurrentRow(3); // Format & Archive Rules
        }
        auto* settingsHelpBtn = settingsDlg.findChild<QToolButton*>(QStringLiteral("settingsHelpButton"));
        QVERIFY(settingsHelpBtn != nullptr);
        settingsHelpBtn->click();
        QCoreApplication::processEvents();
        QCOMPARE(countOpenHelpWindows(), 1);
        QCOMPARE(help->currentTopicId(), QStringLiteral("global_settings"));
    }
    {
        auto* textRules = window.findChild<QDialog*>(QStringLiteral("textRulesDialog"));
        QVERIFY(textRules != nullptr);
        auto* rulesHelpBtn = textRules->findChild<QToolButton*>(QStringLiteral("sessionRulesHelpButton"));
        QVERIFY(rulesHelpBtn != nullptr);
        rulesHelpBtn->click();
        QCoreApplication::processEvents();
        QCOMPARE(countOpenHelpWindows(), 1);
        QCOMPARE(help->currentTopicId(), QStringLiteral("session_rules"));
    }

    // Internal topic:// cross-link navigation records Back/Forward history
    QMetaObject::invokeMethod(
        browser, "anchorClicked", Qt::DirectConnection,
        Q_ARG(QUrl, QUrl(QStringLiteral("topic://cli_scripting#script_engine"))));
    QCoreApplication::processEvents();
    QCOMPARE(help->currentTopicId(), QStringLiteral("cli_scripting"));
    QVERIFY(help->canGoBack());
    backBtn->click();
    QCoreApplication::processEvents();
    QCOMPARE(help->currentTopicId(), QStringLiteral("session_rules"));

    // Status legend renders live theme diff color swatches and reacts to Light/Dark switch
    window.setThemeMode(QStringLiteral("light"));
    QCoreApplication::processEvents();
    help->navigateToTopic(QStringLiteral("status_legend"));
    QCoreApplication::processEvents();
    const QString lightLegendHtml = browser->toHtml().toLower();
    QVERIFY(lightLegendHtml.contains(apptheme::diffColor(apptheme::DiffColorRole::Conflict, false).name(QColor::HexRgb).toLower()));
    window.setThemeMode(QStringLiteral("dark"));
    QCoreApplication::processEvents();
    const QString darkLegendHtml = browser->toHtml().toLower();
    QVERIFY(darkLegendHtml.contains(apptheme::tokens(true).canvas.name(QColor::HexRgb).toLower()));
    QVERIFY(darkLegendHtml.contains(apptheme::diffColor(apptheme::DiffColorRole::Conflict, true).name(QColor::HexRgb).toLower()));
    window.setThemeMode(QStringLiteral("light"));
    QCoreApplication::processEvents();

    homeBtn->click();
    QCoreApplication::processEvents();
    QCOMPARE(help->currentTopicId(), QStringLiteral("quick_start"));

    // Verify all 22 zh_CN topics load non-empty content and pass widget audit
    for (int i = 0; i < help->topicCount(); ++i) {
        help->navigateTo(i);
        QVERIFY2(!browser->toPlainText().trimmed().isEmpty(),
                 qPrintable(QStringLiteral("Empty zh_CN topic #%1: %2").arg(i).arg(help->currentTopicId())));
    }
    const auto helpAudit = bfctest::auditWidgetTree(help);
    QVERIFY2(helpAudit.ok(), qPrintable(helpAudit.summary()));

    // Single-instance reuse when switching to About & Open Source Licenses
    aboutAction->trigger();
    QCoreApplication::processEvents();
    HelpDialog* about = HelpDialog::activeInstance();
    QCOMPARE(about, help);
    QCOMPARE(about->currentTopicId(), QStringLiteral("about_licenses"));
    const QString informationText = browser->toPlainText();
    QVERIFY(informationText.contains(QString::fromUtf8("作者")));
    QVERIFY(informationText.contains(QString::fromUtf8("李昊")));
    QVERIFY(informationText.contains(QString::fromUtf8("Windows 10 / 11（64 位）")));
    QVERIFY2(informationText.contains(QString::fromLatin1(BINARY_FILE_COMPARER_VERSION)),
             qPrintable(informationText));
    QVERIFY(informationText.contains(QString::fromUtf8("当前版本")));
    QVERIFY(informationText.contains(QString::fromUtf8("构建时间")));
    QVERIFY(informationText.contains(QString::fromUtf8("对比、合并与同步")));
    QVERIFY(informationText.contains(QString::fromUtf8("不会联网上传")));
    QVERIFY(informationText.contains(QStringLiteral("https://github.com/LH888-max/Compare")));
    QVERIFY(informationText.contains(QStringLiteral("GPLv3")));
    QVERIFY(informationText.contains(QStringLiteral("LGPLv3")));
    for (const char* lib : {"QHexEdit2", "QXlsx", "xxHash", "xdiff", "SQLite",
                            "toml++", "RapidYAML", "yyjson", "Lexbor", "TagLib",
                            "libarchive", "Zstandard", "LZ4", "libxls"}) {
        QVERIFY2(informationText.contains(QLatin1String(lib)), lib);
    }
    QVERIFY(!informationText.contains(QString::fromUtf8("构建号")));
    QVERIFY(!informationText.contains(QString::fromUtf8("技术栈")));
    QVERIFY(!informationText.contains(QString::fromUtf8("Qt 运行库")));
    QVERIFY(!informationText.contains(QString::fromUtf8("本 EXE 编译时间")));
    QVERIFY(!informationText.contains(QString::fromUtf8("主版本")));
    QVERIFY(!informationText.contains(QString::fromUtf8("次版本")));
    QVERIFY(!browser->toHtml().isEmpty());

    QPushButton* copyButton = about->findChild<QPushButton*>(
        QStringLiteral("copySoftwareInformationButton"));
    QPushButton* diagnosticButton = about->findChild<QPushButton*>(
        QStringLiteral("saveDiagnosticReportButton"));
    QVERIFY(copyButton != 0);
    QVERIFY(diagnosticButton != 0);
    copyButton->click();
    QVERIFY(QApplication::clipboard()->text().contains(QString::fromUtf8("作者：李昊")));
    QVERIFY(QApplication::clipboard()->text().contains(
        QString::fromLatin1(BINARY_FILE_COMPARER_VERSION)));
    QVERIFY(QApplication::clipboard()->text().contains(QString::fromUtf8("构建时间")));
    QVERIFY(!QApplication::clipboard()->text().contains(QString::fromUtf8("构建号")));
    QVERIFY(!QApplication::clipboard()->text().contains(QString::fromUtf8("技术栈")));
    QVERIFY(!QApplication::clipboard()->text().contains(QString::fromUtf8("Qt 运行库")));

    const QString diagnosticText = diagnostics::reportText();
    QVERIFY(diagnosticText.contains(QString::fromUtf8("Compare 诊断报告")));
    QVERIFY(diagnosticText.contains(QString::fromUtf8("逻辑处理器")));
    QVERIFY(diagnosticText.contains(QString::fromUtf8("不会自动上传")));
    QVERIFY(diagnosticText.contains(QString::fromUtf8("崩溃诊断目录")));
    QVERIFY(!diagnosticText.contains(QString::fromUtf8("冷缓存/热缓存")));
    QTemporaryDir diagnosticDirectory;
    QVERIFY(diagnosticDirectory.isValid());
    const QString diagnosticPath = diagnosticDirectory.filePath(
        QString::fromUtf8("诊断 报告.txt"));
    QString diagnosticError;
    QVERIFY2(diagnostics::saveReport(diagnosticPath, &diagnosticError),
             qPrintable(diagnosticError));
    QFile diagnosticFile(diagnosticPath);
    QVERIFY(diagnosticFile.open(QIODevice::ReadOnly));
    const QByteArray diagnosticBytes = diagnosticFile.readAll();
    QVERIFY(diagnosticBytes.startsWith(QByteArray::fromHex("EFBBBF")));
    QVERIFY(QString::fromUtf8(diagnosticBytes).contains(QString::fromUtf8("隐私边界")));

    about->close();
    QCoreApplication::sendPostedEvents(about, QEvent::DeferredDelete);
    auto* navigation = window.findChild<HomePageWidget*>(QStringLiteral("workbenchPage"));
    QVERIFY(navigation != 0);
    window.setThemeMode(QStringLiteral("light"));
    aboutAction->trigger();
    about = HelpDialog::activeInstance();
    QTRY_VERIFY(about != nullptr);
    browser = about->findChild<QTextBrowser*>(QStringLiteral("helpContentBrowser"));
    QVERIFY(browser != nullptr);
    const QString lightThemeInformationHtml = browser->toHtml().toLower();
    QVERIFY(lightThemeInformationHtml.contains(apptheme::tokens(false).surface.name(QColor::HexRgb).toLower()));
    QVERIFY(lightThemeInformationHtml.contains(apptheme::tokens(false).textPrimary.name(QColor::HexRgb).toLower()));
    QVERIFY(!lightThemeInformationHtml.contains(QStringLiteral("#20252b")));
    QVERIFY(!lightThemeInformationHtml.contains(QStringLiteral("#20242b")));
    about->close();
    QCoreApplication::sendPostedEvents(about, QEvent::DeferredDelete);
    window.setThemeMode(QStringLiteral("system"));
}

void WindowTests::settingsScope()
{
    const auto restoreSettings = qScopeGuard([]() {
        apptheme::setMode(apptheme::Mode::System);
        apptheme::setAccentMode(apptheme::AccentMode::Brand);
        apptheme::setStartupPage(QStringLiteral("home"));
        apptheme::setClassicMenu(false);
        apptheme::setMonoFontFamily(QString());
        apptheme::setMonoFontSize(10);
        formatregistry::reset();
    });

    CompareWindow window;
    window.setThemeMode(QStringLiteral("light"));
    window.show();

    QAction* settingsAction = window.findChild<QAction*>(QStringLiteral("settingsAction"));
    QVERIFY(settingsAction != 0);
    settingsAction->trigger();
    SettingsDialog* dialog = window.findChild<SettingsDialog*>(QStringLiteral("settingsDialog"));
    QTRY_VERIFY(dialog != 0);

    QListWidget* nav = dialog->findChild<QListWidget*>(QStringLiteral("settingsNav"));
    QStackedWidget* pages = dialog->findChild<QStackedWidget*>(QStringLiteral("settingsPages"));
    QComboBox* themeCombo = dialog->findChild<QComboBox*>(QStringLiteral("settingsThemeMode"));
    QComboBox* accentCombo = dialog->findChild<QComboBox*>(QStringLiteral("settingsAccentMode"));
    QComboBox* startupCombo = dialog->findChild<QComboBox*>(QStringLiteral("settingsStartupPage"));
    QComboBox* monoFamily = dialog->findChild<QComboBox*>(QStringLiteral("settingsMonoFamily"));
    QSlider* monoSize = dialog->findChild<QSlider*>(QStringLiteral("settingsMonoSize"));
    QPlainTextEdit* fontPreview = dialog->findChild<QPlainTextEdit*>(QStringLiteral("settingsFontPreview"));
    QVERIFY(nav != 0 && pages != 0);
    QCOMPARE(nav->count(), 6);
    QCOMPARE(pages->count(), 6);
    QVERIFY(themeCombo != 0 && accentCombo != 0 && startupCombo != 0);
    QVERIFY(monoFamily != 0 && monoSize != 0 && fontPreview != 0);
    QCOMPARE(themeCombo->count(), 3);
    for (int i = 0; i < themeCombo->count(); ++i) {
        QVERIFY(!themeCombo->itemText(i).contains(QStringLiteral("Fluent"), Qt::CaseInsensitive));
    }
    for (int i = 0; i < pages->count(); ++i) {
        auto* scroll = qobject_cast<QScrollArea*>(pages->widget(i));
        QVERIFY2(scroll != nullptr, qPrintable(QStringLiteral("settings page %1 must be wrapped in QScrollArea").arg(i)));
        QVERIFY(scroll->property("borderlessScroll").toBool());
        QCOMPARE(scroll->horizontalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
    }
    auto* buttonBox = dialog->findChild<QDialogButtonBox*>(QStringLiteral("settingsButtons"));
    QVERIFY(buttonBox != nullptr);
    QPushButton* saveBtn = buttonBox->button(QDialogButtonBox::Save);
    QVERIFY(saveBtn != nullptr && saveBtn->property("primaryAction").toBool());
    {
        QCoreApplication::processEvents();
        const QImage saveImg = saveBtn->grab().toImage();
        const QColor px = saveImg.pixelColor(6, saveImg.height() / 2);
        const QColor accentFill = apptheme::tokens(window.isDarkTheme()).accentFill;
        QVERIFY2(qAbs(px.red() - accentFill.red()) < 35
                     && qAbs(px.green() - accentFill.green()) < 35
                     && qAbs(px.blue() - accentFill.blue()) < 35,
                 qPrintable(QStringLiteral("Expected primaryAction save button fill near %1, got %2")
                                .arg(accentFill.name(), px.name())));
    }
    auto* conflictLabel = dialog->findChild<QLabel*>(QStringLiteral("settingsShortcutConflictLabel"));
    QVERIFY(conflictLabel != nullptr && conflictLabel->styleSheet().isEmpty());
    QCOMPARE(conflictLabel->property("role").toString(), QStringLiteral("dangerText"));
    QVERIFY(fontPreview->styleSheet().isEmpty());
    QVERIFY(dialog->findChild<QWidget*>(QStringLiteral("settingsDiffColorPreview_0")) != nullptr);
    for (int i = 0; i < 7; ++i) {
        auto* swBtn = dialog->findChild<QPushButton*>(QStringLiteral("settingsDiffColor_%1").arg(i));
        QVERIFY(swBtn != nullptr && swBtn->styleSheet().isEmpty());
        QVERIFY(swBtn->property("hexSwatch").toBool());
        QVERIFY2(swBtn->width() >= 96,
                 qPrintable(QStringLiteral("Expected swatch button width >= 96, got %1").arg(swBtn->width())));
    }
    QTableWidget* formatTable = dialog->findChild<QTableWidget*>(
        QStringLiteral("settingsFormatTable"));
    QCheckBox* archiveFormat = dialog->findChild<QCheckBox*>(
        QStringLiteral("formatEnabled_archive"));
    QPushButton* resetFormats = dialog->findChild<QPushButton*>(
        QStringLiteral("settingsFormatReset"));
    QAction* archiveAction = window.findChild<QAction*>(
        QStringLiteral("archiveCompareAction"));
    QVERIFY(formatTable != 0);
    QCOMPARE(formatTable->rowCount(), 8);
    QVERIFY(archiveFormat != 0);
    QVERIFY(archiveFormat->isChecked());
    QVERIFY(resetFormats != 0);
    QVERIFY(archiveAction != 0);
    const QString settingsCapturePath = qEnvironmentVariable("COMPARE_SETTINGS_CAPTURE");
    if (!settingsCapturePath.isEmpty()) {
        QCoreApplication::processEvents();
        QVERIFY(dialog->grab().save(settingsCapturePath));
    }

    themeCombo->setCurrentIndex(themeCombo->findData(QStringLiteral("dark")));
    accentCombo->setCurrentIndex(accentCombo->findData(QStringLiteral("system")));
    startupCombo->setCurrentIndex(startupCombo->findData(QStringLiteral("text")));
    monoSize->setValue(12);
    QCOMPARE(fontPreview->font().pointSize(), 12);
    archiveFormat->setChecked(false);
    resetFormats->click();
    QVERIFY(archiveFormat->isChecked());
    archiveFormat->setChecked(false);
    dialog->accept();
    QTRY_VERIFY(window.isDarkTheme());
    const QVariantMap darkTokens = apptheme::themeTokensMap(window.isDarkTheme());
    QCOMPARE(darkTokens.value(QStringLiteral("isDark")).toBool(), true);
    QVERIFY(darkTokens.contains(QStringLiteral("canvas")));
    QVERIFY(darkTokens.contains(QStringLiteral("surface")));
    QVERIFY(darkTokens.contains(QStringLiteral("accent")));
    QVERIFY(darkTokens.contains(QStringLiteral("danger")));
    QVERIFY(darkTokens.contains(QStringLiteral("warning")));
    QVERIFY(darkTokens.contains(QStringLiteral("success")));
    if (auto* nav = window.findChild<HomePageWidget*>(QStringLiteral("workbenchPage"))) {
        QCOMPARE(nav->bgCanvas(), apptheme::tokens(true).canvas);
        QVERIFY(nav->isDarkMode());
    }
    QVERIFY(window.styleSheet().isEmpty());
    QTRY_VERIFY(qApp->styleSheet().contains(
        apptheme::tokens(true).canvas.name(), Qt::CaseInsensitive));
    QSettings settings = settingsstore::open();
    settings.sync();
    QCOMPARE(settings.value(QStringLiteral("appearance/themeMode")).toString(),
             QStringLiteral("dark"));
    QCOMPARE(settings.value(QStringLiteral("appearance/accentMode")).toString(),
             QStringLiteral("system"));
    QCOMPARE(settings.value(QStringLiteral("appearance/startupPage")).toString(),
             QStringLiteral("text"));
    QCOMPARE(settings.value(QStringLiteral("appearance/monoFontSize")).toInt(), 12);
    QVERIFY(!settings.contains(QStringLiteral("appearance/darkTheme")));
    QVERIFY(!archiveAction->isEnabled());
    QVERIFY(archiveAction->toolTip().contains(QString::fromUtf8("设置中禁用")));
    window.setThemeMode(QStringLiteral("system"));
    QCoreApplication::processEvents();
    if (auto* nav = window.findChild<HomePageWidget*>(QStringLiteral("workbenchPage"))) {
        QCOMPARE(nav->bgCanvas(), apptheme::tokens(apptheme::isDark()).canvas);
    }
}

void WindowTests::commandPalette()
{
    CompareWindow window;
    window.resize(1024, 680);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QAction* cmdAction = window.findChild<QAction*>(QStringLiteral("cmdPaletteAction"));
    QVERIFY(cmdAction != nullptr);
    QCOMPARE(cmdAction->shortcut(), QKeySequence(QStringLiteral("Ctrl+K")));

    // 1. Trigger and dismiss via Esc
    cmdAction->trigger();
    QDialog* palette = window.findChild<QDialog*>(QStringLiteral("cmdPaletteDialog"));
    QTRY_VERIFY(palette != nullptr && palette->isVisible());
    QLineEdit* search = palette->findChild<QLineEdit*>(QStringLiteral("cmdPaletteSearch"));
    QListWidget* list = palette->findChild<QListWidget*>(QStringLiteral("cmdPaletteList"));
    QVERIFY(search != nullptr && list != nullptr);
    QVERIFY(list->count() >= 12);
    auto* card = palette->findChild<QFrame*>(QStringLiteral("cmdPaletteCard"));
    QVERIFY(card != nullptr && card->styleSheet().isEmpty());
    QVERIFY(qobject_cast<QGraphicsDropShadowEffect*>(card->graphicsEffect()) != nullptr);
    QVERIFY(palette->layout() != nullptr && palette->layout()->contentsMargins().bottom() >= 12);
    QCOMPARE(palette->windowOpacity(), 1.0);
    bool foundHintRole = false;
    for (QLabel* lbl : card->findChildren<QLabel*>()) {
        if (lbl->property("role").toString() == QStringLiteral("mutedHint")) {
            QVERIFY(lbl->styleSheet().isEmpty());
            foundHintRole = true;
        }
    }
    QVERIFY(foundHintRole);
    QTest::keyClick(search, Qt::Key_Escape);
    QTRY_VERIFY(window.findChild<QDialog*>(QStringLiteral("cmdPaletteDialog")) == nullptr);

    // 2. Trigger, filter "文本比较" and execute with Enter
    cmdAction->trigger();
    palette = window.findChild<QDialog*>(QStringLiteral("cmdPaletteDialog"));
    QTRY_VERIFY(palette != nullptr && palette->isVisible());
    search = palette->findChild<QLineEdit*>(QStringLiteral("cmdPaletteSearch"));
    list = palette->findChild<QListWidget*>(QStringLiteral("cmdPaletteList"));
    QVERIFY(search != nullptr && list != nullptr);
    search->setText(QStringLiteral("wb"));
    QCoreApplication::processEvents();
    QVERIFY(list->count() >= 1);
    QTest::keyClick(search, Qt::Key_Return);
    QTRY_VERIFY(window.findChild<QDialog*>(QStringLiteral("cmdPaletteDialog")) == nullptr);
    QStackedWidget* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QTRY_VERIFY(stack != nullptr && stack->currentWidget() != nullptr
                && stack->currentWidget()->objectName() != QStringLiteral("workbenchPage"));
}

void WindowTests::binaryReport()
{
    binaryreport::Data data;
    data.status = binaryreport::CompletedDifferent;
    data.leftPath = QStringLiteral("D:/data/left.bin");
    data.rightPath = QStringLiteral("D:/data/right.bin");
    data.sizeA = 300ULL * 1024ULL * 1024ULL * 1024ULL;
    data.sizeB = data.sizeA + 4;
    data.bytesCompared = data.sizeA;
    data.totalBytes = data.sizeA;
    data.elapsedMs = 450000;

    bincompare::DifferenceRange replacement;
    replacement.offsetA = 16;
    replacement.offsetB = 16;
    replacement.lengthA = 2;
    replacement.lengthB = 2;
    replacement.sampleA = {0x10, 0x11};
    replacement.sampleB = {0x20, 0x21};
    data.differences.append(replacement);

    bincompare::DifferenceRange insertion;
    insertion.offsetA = 32;
    insertion.offsetB = 32;
    insertion.lengthA = 0;
    insertion.lengthB = 4;
    insertion.sampleB = {0x30, 0x31, 0x32, 0x33};
    data.differences.append(insertion);

    CompareWindow window;
    BinaryReportDialog dialog(data, &window);
    QTableView* table = dialog.findChild<QTableView*>(
        QStringLiteral("reportDifferenceTable"));
    QComboBox* filter = dialog.findChild<QComboBox*>(QStringLiteral("reportFilter"));
    QVERIFY(table != 0);
    QVERIFY(filter != 0);
    QCOMPARE(table->model()->rowCount(), 2);
    QCOMPARE(table->model()->index(0, 1).data().toString(), QString::fromUtf8("替换"));
    QCOMPARE(table->model()->index(1, 1).data().toString(), QString::fromUtf8("仅右侧/插入"));
    QVERIFY(dialog.findChild<QLabel*>(QStringLiteral("reportSpeedValue"))
                ->text().contains(QStringLiteral("MiB/s")));
    QLabel* scope = dialog.findChild<QLabel*>(QStringLiteral("reportExportScope"));
    QVERIFY(scope != 0);
    QVERIFY(scope->text().contains(QString::fromUtf8("当前保留的二进制差异")));
    QVERIFY(scope->text().contains(QString::fromUtf8("HTML、JSON、CSV、PDF")));
    QCOMPARE(dialog.findChild<QPushButton*>(QStringLiteral("printReportButton")), nullptr);

    filter->setCurrentText(QString::fromUtf8("替换"));
    QCOMPARE(table->model()->rowCount(), 1);

    QSignalSpy activated(&dialog, &BinaryReportDialog::differenceActivated);
    QVERIFY(QMetaObject::invokeMethod(&dialog, "activateCurrentDifference",
                                      Q_ARG(QModelIndex, table->model()->index(0, 0))));
    QCOMPARE(activated.count(), 1);
    QCOMPARE(activated.first().first().toInt(), 0);

    const QString capturePath = qEnvironmentVariable("COMPARE_REPORT_CAPTURE");
    if (!capturePath.isEmpty()) {
        filter->setCurrentIndex(0);
        dialog.show();
        QVERIFY(QTest::qWaitFor([&]() { return dialog.isVisible(); }, 2000));
        QCoreApplication::processEvents();
        QVERIFY(dialog.grab().save(capturePath));
    }
}

void WindowTests::diffOnly()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("right.bin"));
    QByteArray leftBytes(1024 * 1024, '\0');
    QByteArray rightBytes = leftBytes;
    rightBytes[4096] = '\x11';
    rightBytes[900000] = '\x22';
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(leftBytes), static_cast<qint64>(leftBytes.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(rightBytes), static_cast<qint64>(rightBytes.size()));
    right.close();

    HexViewWidget view;
    view.resize(640, 64);
    view.setFiles(leftPath, rightPath, 0, 0, 0);
    view.show();
    QVERIFY(QTest::qWaitFor([&]() { return view.isVisible() && view.verticalScrollBar()->maximum() > 0; }, 2000));
    const int completeMaximum = view.verticalScrollBar()->maximum();

    QVector<QPair<quint64, quint64> > ranges;
    ranges.append(qMakePair(static_cast<quint64>(4096), static_cast<quint64>(1)));
    ranges.append(qMakePair(static_cast<quint64>(900000), static_cast<quint64>(1)));
    view.setDifferenceRanges(ranges);
    view.setDifferencesOnly(true);

    QVERIFY(view.differencesOnly());
    QVERIFY(view.verticalScrollBar()->maximum() > 0);
    QVERIFY(view.verticalScrollBar()->maximum() < completeMaximum);
    view.verticalScrollBar()->setValue(view.verticalScrollBar()->maximum());
    QVERIFY(view.firstOffset() + view.visibleByteCount() > 800000);
    view.setDifferencesOnly(false);
    QVERIFY(!view.differencesOnly());
    QCOMPARE(view.verticalScrollBar()->maximum(), completeMaximum);
}

void WindowTests::binaryEdit()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("right.bin"));
    const QByteArray original = QByteArray::fromHex("0011223344556677");
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(original), static_cast<qint64>(original.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(original), static_cast<qint64>(original.size()));
    right.close();

    CompareWindow window;
    window.resize(1100, 700);
    window.show();
    window.launchWorkflow(QStringLiteral("binary"));
    QLineEdit* leftPathEdit = window.findChild<QLineEdit*>(
        QStringLiteral("binaryLeftPath"));
    QLineEdit* rightPathEdit = window.findChild<QLineEdit*>(
        QStringLiteral("binaryRightPath"));
    QPushButton* startButton = window.findChild<QPushButton*>(
        QStringLiteral("primaryButton"));
    QLabel* status = window.findChild<QLabel*>(QStringLiteral("binaryStatusLabel"));
    HexViewWidget* leftHex = window.findChild<HexViewWidget*>(
        QStringLiteral("leftHexView"));
    QAction* differencesOnly = window.findChild<QAction*>(
        QStringLiteral("differencesOnlyAction"));
    QAction* rulesAction = window.findChild<QAction*>(
        QStringLiteral("binaryRulesAction"));
    QAction* formatAction = window.findChild<QAction*>(
        QStringLiteral("binaryFormatAction"));
    QToolButton* parameterToggle = window.findChild<QToolButton*>(
        QStringLiteral("parameterToggle"));
    QLineEdit* lineBytes = window.findChild<QLineEdit*>(
        QStringLiteral("binaryLineBytes"));
    QVERIFY(leftPathEdit != 0);
    QVERIFY(rightPathEdit != 0);
    QVERIFY(startButton != 0);
    QVERIFY(status != 0);
    QVERIFY(leftHex != 0);
    QVERIFY(differencesOnly != 0);
    QVERIFY(rulesAction != 0);
    QVERIFY(formatAction != 0);
    QVERIFY(parameterToggle != 0);
    QVERIFY(lineBytes != 0);

    leftPathEdit->setText(leftPath);
    rightPathEdit->setText(rightPath);
    startButton->click();
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("完全相同")));

    QVERIFY(leftHex->replaceByte(1, 0xFE));
    QVERIFY(status->text().contains(QString::fromUtf8("旧差异已失效")));
    QVERIFY(!differencesOnly->isEnabled());
    QVERIFY2(QTest::qWaitFor([&]() {
                 return status->text().contains(QString::fromUtf8("动态重比完成（当前未保存内容）"));
             }, 10000),
             qPrintable(status->text()));
    QVERIFY(status->text().contains(QString::fromUtf8("内容不同")));
    QVERIFY(differencesOnly->isEnabled());
    QFile unchangedAfterReplace(leftPath);
    QVERIFY(unchangedAfterReplace.open(QIODevice::ReadOnly));
    QCOMPARE(unchangedAfterReplace.readAll(), original);

    QVERIFY(leftHex->undoEdit());
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("动态重比完成")));
    QVERIFY(status->text().contains(QString::fromUtf8("完全相同")));
    QVERIFY(!leftHex->hasEdits());

    QVERIFY(leftHex->insertBytes(2, QByteArray::fromHex("A5")));
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("动态重比完成（当前未保存内容）")));
    QVERIFY(status->text().contains(QString::fromUtf8("内容或长度不同")));
    QVERIFY(leftHex->undoEdit());
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("完全相同")));

    QVERIFY(leftHex->removeBytes(2));
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("动态重比完成（当前未保存内容）")));
    QVERIFY(status->text().contains(QString::fromUtf8("内容或长度不同")));
    QVERIFY(leftHex->undoEdit());
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("完全相同")));

    QVERIFY2(rulesAction->toolTip().contains(QString::fromUtf8("每行字节数")),
             qPrintable(rulesAction->toolTip()));
    rulesAction->trigger();
    QVERIFY(parameterToggle->isChecked());
    QVERIFY(formatAction->toolTip().contains(QString::fromUtf8("1–256")));
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    formatAction->trigger();
    QTRY_COMPARE(QApplication::focusWidget(), lineBytes);

    QFile unchangedAtEnd(leftPath);
    QVERIFY(unchangedAtEnd.open(QIODevice::ReadOnly));
    QCOMPARE(unchangedAtEnd.readAll(), original);
    // 退出当前作用域也是回归项：带编辑历史的视图必须安全析构。
}

void WindowTests::binaryLimit()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("large-left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("large-right.bin"));
    const QByteArray original(2 * 1024 * 1024 + 1, '\0');
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(original), static_cast<qint64>(original.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(original), static_cast<qint64>(original.size()));
    right.close();

    CompareWindow window;
    window.resize(1000, 680);
    window.show();
    window.launchWorkflow(QStringLiteral("binary"));
    window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->setText(leftPath);
    window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))->setText(rightPath);
    QPushButton* startButton = window.findChild<QPushButton*>(
        QStringLiteral("primaryButton"));
    QLabel* status = window.findChild<QLabel*>(QStringLiteral("binaryStatusLabel"));
    HexViewWidget* leftHex = window.findChild<HexViewWidget*>(
        QStringLiteral("leftHexView"));
    QAction* differencesOnly = window.findChild<QAction*>(
        QStringLiteral("differencesOnlyAction"));
    QVERIFY(startButton != 0);
    QVERIFY(status != 0);
    QVERIFY(leftHex != 0);
    QVERIFY(differencesOnly != 0);

    startButton->click();
    QTRY_VERIFY(status->text().contains(QString::fromUtf8("完全相同")));
    QVERIFY(leftHex->replaceByte(0, 0x7F));
    QVERIFY(status->text().contains(QString::fromUtf8("超过 4 MiB")));
    QVERIFY(status->text().contains(QString::fromUtf8("请先保存修改，再按 F5")));
    QVERIFY(!differencesOnly->isEnabled());
    QCoreApplication::processEvents();
    if (QWidget* binPage = window.findChild<QWidget*>(QStringLiteral("binaryWorkflowPage"))) {
        for (QTimer* timer : binPage->findChildren<QTimer*>()) {
            if (timer->isSingleShot() && timer->interval() == 350) {
                QVERIFY2(!timer->isActive(), "recompareTimer must stay inactive above 4 MiB");
            }
        }
    }
    QVERIFY(status->text().contains(QString::fromUtf8("不自动重比")));

    QFile unchanged(leftPath);
    QVERIFY(unchanged.open(QIODevice::ReadOnly));
    QCOMPARE(unchanged.read(1), QByteArray(1, '\0'));
}

void WindowTests::hexEdit()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("editable.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("reference.bin"));
    QByteArray bytes(8192, '\0');
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(bytes), static_cast<qint64>(bytes.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(bytes), static_cast<qint64>(bytes.size()));
    right.close();

    HexViewWidget view;
    view.resize(640, 160);
    view.setFiles(leftPath, rightPath, 100, 100, 0);
    view.show();
    view.selectLogicalOffset(4096);
    QTest::keyClicks(&view, QStringLiteral("AB"));
    QCOMPARE(view.editedByteCount(), 1);
    QVERIFY(view.hasEdits());
    QVERIFY(view.undoEdit());
    QCOMPARE(view.editedByteCount(), 0);
    QVERIFY(view.redoEdit());
    QCOMPARE(view.editedByteCount(), 1);
    QVERIFY(view.replaceByte(8091, 0xCD));
    QCOMPARE(view.editedByteCount(), 2);

    QString error;
    QVERIFY2(view.saveEdits(&error), qPrintable(error));
    QVERIFY(!view.hasEdits());
    QFile saved(leftPath);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QVERIFY(saved.seek(4196));
    QCOMPARE(static_cast<unsigned char>(saved.read(1).at(0)), static_cast<unsigned char>(0xAB));
    QVERIFY(saved.seek(8191));
    QCOMPARE(static_cast<unsigned char>(saved.read(1).at(0)), static_cast<unsigned char>(0xCD));
}

void WindowTests::hexStructure()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("editable.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("reference.bin"));
    const QByteArray bytes = QByteArray::fromHex("1020304050607080");
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(bytes), static_cast<qint64>(bytes.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(bytes), static_cast<qint64>(bytes.size()));
    right.close();

    HexViewWidget view;
    view.setFiles(leftPath, rightPath, 2, 1, 0);
    view.selectLogicalOffset(2);
    QVERIFY(view.insertBytes(2, QByteArray(1, char(0))));
    QVERIFY(view.hasEdits());
    QVERIFY(view.canUndoEdit());
    QVERIFY(view.removeBytes(4));
    QVERIFY(view.undoEdit());
    QVERIFY(view.undoEdit());
    QVERIFY(!view.hasEdits());
    QVERIFY(view.canRedoEdit());
    QVERIFY(view.redoEdit());
    QVERIFY(view.redoEdit());

    QString error;
    QVERIFY2(view.saveEdits(&error), qPrintable(error));
    QFile saved(leftPath);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QCOMPARE(saved.readAll(), QByteArray::fromHex("1020304000507080"));
}

void WindowTests::hexInsert()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString emptyPath = directory.filePath(QStringLiteral("empty.bin"));
    const QString referencePath = directory.filePath(QStringLiteral("reference.bin"));
    QFile empty(emptyPath);
    QVERIFY(empty.open(QIODevice::WriteOnly));
    empty.close();
    QFile reference(referencePath);
    QVERIFY(reference.open(QIODevice::WriteOnly));
    reference.close();

    HexViewWidget view;
    view.setFiles(emptyPath, referencePath, 0, 0, 0);
    QVERIFY(view.insertBytes(0, QByteArray::fromHex("A55A")));
    QVERIFY(view.hasEdits());
    QCOMPARE(view.editedByteCount(), 2);
    QString error;
    QVERIFY2(view.saveEdits(&error), qPrintable(error));
    QFile saved(emptyPath);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QCOMPARE(saved.readAll(), QByteArray::fromHex("A55A"));
}

void WindowTests::hexReplace()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("editable.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("reference.bin"));
    const QByteArray bytes = QByteArray::fromHex("0011223344556677");
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(bytes), static_cast<qint64>(bytes.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(bytes), static_cast<qint64>(bytes.size()));
    right.close();

    HexViewWidget view;
    view.setFiles(leftPath, rightPath, 2, 2, 0);
    QVERIFY(view.replaceBytes(1, QByteArray::fromHex("A1B2C3")));
    QCOMPARE(view.editedByteCount(), 3);
    QVERIFY(view.undoEdit());
    QVERIFY(!view.hasEdits());
    QCOMPARE(view.editedByteCount(), 0);
    QVERIFY(view.redoEdit());
    QCOMPARE(view.editedByteCount(), 3);
    QString error;
    QVERIFY2(view.saveEdits(&error), qPrintable(error));
    QFile saved(leftPath);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QCOMPARE(saved.readAll(), QByteArray::fromHex("001122A1B2C36677"));
}

void WindowTests::hexSaveGuard()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString truncPath = directory.filePath(QStringLiteral("trunc.bin"));
    const QString refPath = directory.filePath(QStringLiteral("ref.bin"));
    QByteArray original(8192, 'A');
    QVERIFY(writeTestFile(truncPath, original));
    QVERIFY(writeTestFile(refPath, original));

    HexViewWidget shortReadView;
    shortReadView.setFiles(truncPath, refPath, 0, 0, 0);
    QVERIFY(shortReadView.replaceByte(0, 'B'));
    QVERIFY(shortReadView.hasEdits());
    QByteArray externalTail(100, 'Z');
    QVERIFY(writeTestFile(truncPath, externalTail));
    QString error;
    QVERIFY(!shortReadView.saveEdits(&error));
    QVERIFY2(error.contains(QStringLiteral("源文件读取不完整")), qPrintable(error));
    QFile afterFail(truncPath);
    QVERIFY(afterFail.open(QIODevice::ReadOnly));
    QCOMPARE(afterFail.readAll(), externalTail);
    afterFail.close();

    const QString limitPath = directory.filePath(QStringLiteral("undo-limit.bin"));
    const QByteArray baseBytes(16, '\x00');
    QVERIFY(writeTestFile(limitPath, baseBytes));
    HexViewWidget limitView;
    limitView.setFiles(limitPath, refPath, 0, 0, 0);
    QSignalSpy editSpy(&limitView, &HexViewWidget::editStateChanged);
    QVERIFY(limitView.replaceByte(0, 0x5A));
    for (int i = 0; i < 1005; ++i) {
        const quint64 offset = (i % 2 == 0) ? 1 : 2;
        QVERIFY(limitView.replaceByte(offset, static_cast<unsigned char>((i & 0x7F) + 1)));
    }
    while (limitView.canUndoEdit()) {
        QVERIFY(limitView.undoEdit());
    }
    QVERIFY(limitView.hasEdits());
    error.clear();
    QVERIFY2(limitView.saveEdits(&error), qPrintable(error));
    QVERIFY(!limitView.hasEdits());
    QVERIFY(editSpy.count() > 0);
    QCOMPARE(editSpy.last().at(0).toBool(), false);
    QFile savedLimit(limitPath);
    QVERIFY(savedLimit.open(QIODevice::ReadOnly));
    const QByteArray persisted = savedLimit.readAll();
    QCOMPARE(persisted.size(), 16);
    QCOMPARE(static_cast<unsigned char>(persisted.at(0)), static_cast<unsigned char>(0x5A));
}

void WindowTests::mergeDirtyGuard()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString base = directory.filePath(QStringLiteral("base.txt"));
    const QString left = directory.filePath(QStringLiteral("left.txt"));
    const QString right = directory.filePath(QStringLiteral("right.txt"));
    QVERIFY(writeTestFile(base, "a\nbase\nz\n"));
    QVERIFY(writeTestFile(left, "a\nleft\nz\n"));
    QVERIFY(writeTestFile(right, "a\nright\nz\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("merge"));
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(tabs != 0 && stack != 0);
    QWidget* mergePage = stack->currentWidget();
    QVERIFY(mergePage != 0);
    const int mergeIndex = tabs->currentIndex();
    mergePage->findChild<QLineEdit*>(QStringLiteral("basePathEdit"))->setText(base);
    mergePage->findChild<QLineEdit*>(QStringLiteral("leftPathEdit"))->setText(left);
    mergePage->findChild<QLineEdit*>(QStringLiteral("rightPathEdit"))->setText(right);

    const QString workspacePath = directory.filePath(QStringLiteral("clean-merge.bfcworkspace"));
    QString error;
    QVERIFY2(window.saveWorkspaceFile(workspacePath, &error), qPrintable(error));
    QVERIFY(!tabs->tabText(mergeIndex).endsWith(QString::fromUtf8(" \xE2\x97\x8F")));

    QPushButton* mergeButton = mergePage->findChild<QPushButton*>(QStringLiteral("mergeButton"));
    QPushButton* useLeft = mergePage->findChild<QPushButton*>(QStringLiteral("useLeftConflictButton"));
    QVERIFY(mergeButton != 0 && useLeft != 0);
    mergeButton->click();
    QTRY_VERIFY_WITH_TIMEOUT(useLeft->isEnabled(), 5000);
    useLeft->click();
    QTRY_VERIFY_WITH_TIMEOUT(tabs->tabText(mergeIndex).endsWith(QString::fromUtf8(" \xE2\x97\x8F")), 2000);

    const int tabCount = tabs->count();
    nextMessageBox(QMessageBox::No);
    tabs->tabCloseRequested(mergeIndex);
    QCOMPARE(tabs->count(), tabCount);

    nextMessageBox(QMessageBox::No);
    QVERIFY(!window.loadWorkspaceFile(workspacePath, &error));
    QCOMPARE(tabs->count(), tabCount);

    nextMessageBox(QMessageBox::No);
    QVERIFY(!window.close());
    QVERIFY(window.isVisible());

    nextMessageBox(QMessageBox::Yes);
    tabs->tabCloseRequested(mergeIndex);
    QCOMPARE(tabs->count(), tabCount - 1);
}

void WindowTests::hexViewport()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString leftPath = directory.filePath(QStringLiteral("left.bin"));
    const QString rightPath = directory.filePath(QStringLiteral("right.bin"));
    QByteArray leftBytes(4096, '\0');
    QByteArray rightBytes = leftBytes;
    rightBytes[2048] = '\x7f';
    QFile left(leftPath);
    QVERIFY(left.open(QIODevice::WriteOnly));
    QCOMPARE(left.write(leftBytes), static_cast<qint64>(leftBytes.size()));
    left.close();
    QFile right(rightPath);
    QVERIFY(right.open(QIODevice::WriteOnly));
    QCOMPARE(right.write(rightBytes), static_cast<qint64>(rightBytes.size()));
    right.close();

    HexViewWidget view;
    view.resize(640, 200);
    view.setFiles(leftPath, rightPath, 0, 0, 0);
    view.show();
    QVERIFY(QTest::qWaitFor([&]() { return view.isVisible() && view.verticalScrollBar()->maximum() > 0; }, 2000));

    QCOMPARE(view.bytesPerLine(), 16);
    QCOMPARE(view.offsetText(0x68debull), QStringLiteral("00068DEB"));
    QCOMPARE(view.offsetText(0x174876e800ull), QStringLiteral("174876E800"));
    QVERIFY(view.visibleByteCount() < static_cast<quint64>(leftBytes.size()));
    QVERIFY(view.verticalScrollBar()->maximum() > 0);

    QSignalSpy spy(&view, &HexViewWidget::firstOffsetChanged);
    view.verticalScrollBar()->setValue(view.verticalScrollBar()->maximum());
    QVERIFY(spy.count() > 0);
    QVERIFY(view.firstOffset() > 0);
}

void WindowTests::overviewDrag()
{
    DiffOverviewWidget overview;
    overview.resize(40, 400);
    bincompare::CompareOptions options;
    QVector<bincompare::DifferenceRange> differences;
    bincompare::DifferenceRange difference;
    difference.offsetA = 500000;
    difference.offsetB = 500000;
    difference.length = 16;
    differences.append(difference);
    overview.setDifferences(differences, options, 1000000);
    overview.setViewport(0, 100000);
    QPalette darkPalette = overview.palette();
    darkPalette.setColor(QPalette::Base, QColor(15, 23, 42));
    darkPalette.setColor(QPalette::AlternateBase, QColor(30, 41, 59));
    darkPalette.setColor(QPalette::Mid, QColor(71, 85, 105));
    darkPalette.setColor(QPalette::Highlight, QColor(56, 189, 248));
    overview.setPalette(darkPalette);
    overview.show();
    QVERIFY(QTest::qWaitFor([&]() { return overview.isVisible(); }, 2000));
    QCoreApplication::processEvents();

    QImage overviewImage(overview.size(), QImage::Format_RGB32);
    overview.render(&overviewImage);
    QCOMPARE(overviewImage.pixelColor(0, 0), QColor(15, 23, 42));
    // DiffOverviewWidget derives dark mode from its own Base palette color (darkPalette above).
    QCOMPARE(overviewImage.pixelColor(12, 60), apptheme::tokens(true).sunken);

    QSignalSpy spy(&overview, &DiffOverviewWidget::logicalOffsetActivated);
    QTest::mousePress(&overview, Qt::LeftButton, Qt::NoModifier, QPoint(20, 20));
    QTest::mouseMove(&overview, QPoint(20, 300), 10);
    QTest::mouseRelease(&overview, Qt::LeftButton, Qt::NoModifier, QPoint(20, 300));
    QVERIFY(spy.count() > 0);
    QVERIFY(spy.last().at(0).toULongLong() > 0);
}

void WindowTests::visualShowcase()
{
    const QString outDir = qEnvironmentVariable("COMPARE_VISUAL_SHOWCASE_DIR");
    if (outDir.isEmpty()) {
        return;
    }
    QVERIFY(QDir().mkpath(outDir));
    QTemporaryDir samples;
    QVERIFY(samples.isValid());

    const QString binA = samples.filePath(QStringLiteral("firmware_v51.bin"));
    const QString binB = samples.filePath(QStringLiteral("firmware_v52.bin"));
    QByteArray bytesA(1024, '\0');
    for (int i = 0; i < bytesA.size(); ++i) bytesA[i] = static_cast<char>(i & 0xFF);
    QByteArray bytesB = bytesA;
    bytesB[16] = static_cast<char>(0xFF);
    bytesB[17] = static_cast<char>(0xEE);
    bytesB[64] = static_cast<char>(0x7E);
    bytesB[65] = static_cast<char>(0xA5);
    bytesB[128] = static_cast<char>(0x42);
    QVERIFY(writeTestFile(binA, bytesA));
    QVERIFY(writeTestFile(binB, bytesB));

    const QString txtA = samples.filePath(QStringLiteral("theme_old.pas"));
    const QString txtB = samples.filePath(QStringLiteral("theme_new.pas"));
    QVERIFY(writeTestFile(txtA, QByteArray(
        "unit CompareTheme;\n"
        "interface\n"
        "// Legacy V5.1 light theme\n"
        "function ThemeName: string;\n"
        "implementation\n"
        "function ThemeName: string;\n"
        "begin\n"
        "  Result := 'ClassicLight';\n"
        "end;\n"
        "end.\n")));
    QVERIFY(writeTestFile(txtB, QByteArray(
        "unit CompareTheme;\n"
        "interface\n"
        "// Modern V5.2 Win11 Fluent theme\n"
        "function ThemeName: string;\n"
        "implementation\n"
        "function ThemeName: string;\n"
        "begin\n"
        "  Result := 'FluentAdaptive';\n"
        "end;\n"
        "end.\n")));

    const QString dirA = samples.filePath(QStringLiteral("release_v51"));
    const QString dirB = samples.filePath(QStringLiteral("release_v52"));
    QVERIFY(QDir().mkpath(dirA));
    QVERIFY(QDir().mkpath(dirB));
    QVERIFY(writeTestFile(QDir(dirA).filePath(QStringLiteral("README.md")), QByteArray("same content\n")));
    QVERIFY(writeTestFile(QDir(dirB).filePath(QStringLiteral("README.md")), QByteArray("same content\n")));
    QVERIFY(writeTestFile(QDir(dirA).filePath(QStringLiteral("config.json")), QByteArray("{\"theme\":\"light\"}\n")));
    QVERIFY(writeTestFile(QDir(dirB).filePath(QStringLiteral("config.json")), QByteArray("{\"theme\":\"system\"}\n")));
    QVERIFY(writeTestFile(QDir(dirA).filePath(QStringLiteral("legacy.txt")), QByteArray("old file\n")));
    QVERIFY(writeTestFile(QDir(dirB).filePath(QStringLiteral("fluent_icons.svg")), QByteArray("<svg/>\n")));

    CompareWindow window;
    window.resize(1240, 760);
    window.show();
    QTRY_VERIFY_WITH_TIMEOUT(window.isVisible(), 2000);

    const auto capture = [&](const QString& fileName) {
        QCoreApplication::processEvents();
        QVERIFY(window.grab().save(QDir(outDir).filePath(fileName)));
    };

    // 1. Home Light & Dark
    window.showWorkbench();
    window.setThemeMode(QStringLiteral("light"));
    capture(QStringLiteral("01_home_light.png"));
    window.setThemeMode(QStringLiteral("dark"));
    capture(QStringLiteral("02_home_dark.png"));

    // 2. Binary Light & Dark
    window.launchWorkflow(QStringLiteral("binary"));
    window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"))->setText(binA);
    window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"))->setText(binB);
    QAction* startAction = window.findChild<QAction*>(QStringLiteral("binaryStartAction"));
    QVERIFY(startAction != 0);
    startAction->trigger();
    auto* binStatus = window.findChild<QLabel*>(QStringLiteral("binaryStatusLabel"));
    QTRY_VERIFY_WITH_TIMEOUT(binStatus == nullptr || !binStatus->text().contains(QStringLiteral("正在")), 5000);
    window.setThemeMode(QStringLiteral("light"));
    capture(QStringLiteral("03_binary_light.png"));
    window.setThemeMode(QStringLiteral("dark"));
    capture(QStringLiteral("04_binary_dark.png"));

    // 3. Text Compare Light & Dark
    window.setThemeMode(QStringLiteral("light"));
    window.launchWorkflow(QStringLiteral("text"));
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* textPage = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(textPage != 0);
    textPage->findChild<QComboBox*>(QStringLiteral("textLeftPath"))->setCurrentText(txtA);
    textPage->findChild<QComboBox*>(QStringLiteral("textRightPath"))->setCurrentText(txtB);
    textPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isComparisonRunning(), 5000);
    capture(QStringLiteral("05_text_light.png"));

    window.setThemeMode(QStringLiteral("dark"));
    window.launchWorkflow(QStringLiteral("text"));
    auto* textPageDark = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(textPageDark != 0);
    textPageDark->findChild<QComboBox*>(QStringLiteral("textLeftPath"))->setCurrentText(txtA);
    textPageDark->findChild<QComboBox*>(QStringLiteral("textRightPath"))->setCurrentText(txtB);
    textPageDark->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!textPageDark->isComparisonRunning(), 5000);
    capture(QStringLiteral("06_text_dark.png"));

    // 4. Folder Compare Light & Dark
    window.setThemeMode(QStringLiteral("light"));
    window.launchWorkflow(QStringLiteral("folder"));
    auto* folderPage = qobject_cast<FolderComparePage*>(stack->currentWidget());
    QVERIFY(folderPage != 0);
    folderPage->findChild<QLineEdit*>(QStringLiteral("folderLeftPath"))->setText(dirA);
    folderPage->findChild<QLineEdit*>(QStringLiteral("folderRightPath"))->setText(dirB);
    folderPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!folderPage->busy(), 5000);
    capture(QStringLiteral("07_folder_light.png"));
    window.setThemeMode(QStringLiteral("dark"));
    capture(QStringLiteral("08_folder_dark.png"));

    // 5. Settings Dialog Dark
    QAction* settingsAction = window.findChild<QAction*>(QStringLiteral("settingsAction"));
    QVERIFY(settingsAction != 0);
    settingsAction->trigger();
    SettingsDialog* settingsDlg = window.findChild<SettingsDialog*>(QStringLiteral("settingsDialog"));
    QTRY_VERIFY(settingsDlg != 0);
    QCoreApplication::processEvents();
    QVERIFY(settingsDlg->grab().save(QDir(outDir).filePath(QStringLiteral("09_settings_dark.png"))));
    settingsDlg->reject();

    window.setThemeMode(QStringLiteral("system"));
}

void WindowTests::clipboardCompare()
{
    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.showWorkbench();
    QCoreApplication::processEvents();

    auto* navigation = window.findChild<HomePageWidget*>(QStringLiteral("workbenchPage"));
    QVERIFY(navigation != 0);
    QCOMPARE(navigation->property("workflowCount").toInt(), 12);
    QObject* homeClipBtn = navigation->findChild<QObject*>(
        QStringLiteral("homeClipboardCompareButton"));
    QVERIFY(homeClipBtn != 0);

    QAction* menuClipAction = window.findChild<QAction*>(
        QStringLiteral("clipboardCompareAction"));
    QVERIFY(menuClipAction != 0);

    QClipboard* clipboard = QApplication::clipboard();
    const QString previousClip = clipboard ? clipboard->text() : QString();
    const auto restoreClipboard = qScopeGuard([clipboard, previousClip]() {
        if (clipboard) clipboard->setText(previousClip);
    });
    if (clipboard) {
        clipboard->setText(QStringLiteral("line-1\nline-2\n"));
    }

    window.launchWorkflow(QStringLiteral("clipboard"));
    QCoreApplication::processEvents();
    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack != 0);
    auto* textPage = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(textPage != 0);
    QVERIFY(textPage->property("textClipboardMode").toBool());
    QVERIFY(textPage->property("textInlineEditing").toBool());
    auto* leftPreview = textPage->findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    auto* rightPreview = textPage->findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
    QVERIFY(leftPreview != 0 && rightPreview != 0);
    QCOMPARE(leftPreview->toPlainText(), QStringLiteral("line-1\nline-2\n"));
    QVERIFY(rightPreview->toPlainText().isEmpty());

    if (clipboard) {
        clipboard->setText(QStringLiteral("line-1\nline-2-changed\n"));
    }
    textPage->compareClipboard();
    QCoreApplication::processEvents();
    QCOMPARE(rightPreview->toPlainText(), QStringLiteral("line-1\nline-2-changed\n"));
    auto* stateLabel = textPage->findChild<QLabel*>(QStringLiteral("textComparisonState"));
    QVERIFY(stateLabel != 0);
    QVERIFY(stateLabel->text().contains(QString::fromUtf8("差异")));
}

void WindowTests::allWorkflowSideDrops()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftFile = dir.filePath(QStringLiteral("left.txt"));
    const QString rightFile = dir.filePath(QStringLiteral("right.txt"));
    QVERIFY(writeTestFile(leftFile, "left-line\n"));
    QVERIFY(writeTestFile(rightFile, "right-line\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    QCoreApplication::processEvents();

    const QPoint leftHalf(window.width() / 4, (window.height() * 3) / 4);
    const QPoint rightHalf((window.width() * 3) / 4, (window.height() * 3) / 4);

    struct Case {
        const char* workflow;
        const char* leftObj;
        const char* rightObj;
    };
    const Case cases[] = {
        {"text", "textLeftPath", "textRightPath"},
        {"table", "tableLeftPath", "tableRightPath"},
        {"image", "imageLeftPath", "imageRightPath"},
        {"archive", "archiveLeftPath", "archiveRightPath"},
        {"executable", "executableLeftPath", "executableRightPath"},
        {"media", "mediaLeftPath", "mediaRightPath"},
        {"registry", "registryLeftPath", "registryRightPath"},
        {"binary", "binaryLeftPath", "binaryRightPath"}
    };

    auto readInput = [](QWidget* root, const char* name) {
        if (auto* edit = root->findChild<QLineEdit*>(QString::fromLatin1(name))) {
            return edit->text();
        }
        if (auto* combo = root->findChild<QComboBox*>(QString::fromLatin1(name))) {
            return combo->currentText();
        }
        return QString();
    };

    for (const Case& c : cases) {
        window.launchWorkflow(QString::fromLatin1(c.workflow));
        QCoreApplication::processEvents();
        QWidget* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
        QVERIFY(stack != nullptr);
        QWidget* page = qobject_cast<QStackedWidget*>(stack)->currentWidget();
        QVERIFY(page != nullptr);

        QVERIFY2(sendDrop(&window, {rightFile}, rightHalf), c.workflow);
        QTRY_COMPARE(readInput(page, c.rightObj), QDir::toNativeSeparators(rightFile));
        QVERIFY2(readInput(page, c.leftObj).isEmpty(), c.workflow);

        QVERIFY2(sendDrop(&window, {leftFile}, leftHalf), c.workflow);
        QTRY_COMPARE(readInput(page, c.leftObj), QDir::toNativeSeparators(leftFile));
        QCOMPARE(readInput(page, c.rightObj), QDir::toNativeSeparators(rightFile));

        if (auto* wf = dynamic_cast<IWorkflowPage*>(page)) {
            QTRY_VERIFY_WITH_TIMEOUT(!wf->isBusy(), 10000);
        }
    }
}

void WindowTests::u1VisualPolishRegression()
{
    const apptheme::AccentMode previousAccent = apptheme::currentAccentMode();
    auto restoreAccent = qScopeGuard([previousAccent]() {
        apptheme::setAccentMode(previousAccent);
    });

    QVERIFY(apptheme::monoFont().fixedPitch());
    apptheme::setAccentMode(apptheme::AccentMode::System);
    QCOMPARE(apptheme::currentAccentMode(), apptheme::AccentMode::System);
    QVERIFY(apptheme::tokens(false).accent.isValid());
    QVERIFY(apptheme::tokens(true).accent.isValid());
    apptheme::setAccentMode(apptheme::AccentMode::Brand);
    QCOMPARE(apptheme::currentAccentMode(), apptheme::AccentMode::Brand);

    CompareWindow window;
    window.launchWorkflow(QStringLiteral("folder"));
    QCOMPARE(window.windowTitle(), QString::fromUtf8("文件夹比较"));
    QVERIFY(!window.windowTitle().contains(QStringLiteral("Compare")));

    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(tabs != nullptr);
    QVERIFY(tabs->count() >= 1);
    auto* tabClose = qobject_cast<QToolButton*>(tabs->tabButton(0, QTabBar::RightSide));
    QVERIFY(tabClose != nullptr);
    QCOMPARE(tabClose->objectName(), QStringLiteral("sessionTabCloseButton"));

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString leftFile = tempDir.filePath(QStringLiteral("left.bin"));
    const QString rightFile = tempDir.filePath(QStringLiteral("right.bin"));
    {
        QFile f(leftFile);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(16, 'A'));
    }
    {
        QFile f(rightFile);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(4, 'A'));
    }
    HexViewWidget hexView;
    QPalette pal = hexView.palette();
    pal.setColor(QPalette::Base, Qt::white);
    hexView.setPalette(pal);
    hexView.resize(680, 180);
    hexView.setFiles(rightFile, leftFile, 0, 0, 0);
    hexView.setCurrentRange(0, 16);
    const QImage rendered = hexView.grab().toImage();
    for (int y = 0; y < rendered.height(); ++y) {
        for (int x = 0; x < rendered.width(); ++x) {
            const QColor px = rendered.pixelColor(x, y);
            QVERIFY2(px != QColor(255, 210, 115) && px != QColor(98, 62, 18),
                     "HexViewWidget must not flood missing tail cells with legacy yellow");
        }
    }
}

void WindowTests::u2ShellSkeletonRegression()
{
    const bool prevClassic = apptheme::classicMenu();
    const QString prevStartup = apptheme::startupPage();
    auto restore = qScopeGuard([prevClassic, prevStartup]() {
        apptheme::setClassicMenu(prevClassic);
        apptheme::setStartupPage(prevStartup);
    });
    apptheme::setClassicMenu(false);
    apptheme::setStartupPage(QStringLiteral("home"));

    CompareWindow window;
    window.resize(1120, 700);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    TitleBar* titleBar = window.findChild<TitleBar*>(QStringLiteral("mainTitleBar"));
    QVERIFY(titleBar != 0 && titleBar->isVisible() && titleBar->height() == 42);
    QCOMPARE(window.findChild<QToolBar*>(QStringLiteral("mainToolBar")), nullptr);
    QMenuBar* classicMenus = window.centralWidget()->findChild<QMenuBar*>(
        QStringLiteral("sessionMenuBar"), Qt::FindDirectChildrenOnly);
    QVERIFY(classicMenus != 0 && !classicMenus->isVisible());

    QToolButton* maxBtn = titleBar->maxButton();
    QVERIFY(maxBtn != 0 && maxBtn->isVisible());
    const QPoint maxCenter = maxBtn->geometry().center();
    QCOMPARE(titleBar->hitTestLocal(maxCenter), TitleBar::HitZone::MaxButton);
    QCOMPARE(titleBar->hitTestLocal(titleBar->homeButton()->geometry().center()),
             TitleBar::HitZone::Client);
    const QPoint blankCaption(
        (titleBar->addButton()->geometry().right() + titleBar->searchButton()->geometry().left()) / 2,
        titleBar->height() / 2);
    if (titleBar->searchButton()->geometry().left() - titleBar->addButton()->geometry().right() > 12) {
        QCOMPARE(titleBar->hitTestLocal(blankCaption), TitleBar::HitZone::Caption);
    }

#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == QLatin1String("windows")) {
        const qreal dpr = window.devicePixelRatioF();
        const QPoint globalLogical = maxBtn->mapToGlobal(maxBtn->rect().center());
        const int physX = qRound(globalLogical.x() * dpr);
        const int physY = qRound(globalLogical.y() * dpr);
        const LRESULT hit = ::SendMessageW(
            reinterpret_cast<HWND>(window.winId()),
            WM_NCHITTEST,
            0,
            MAKELPARAM(physX, physY));
        QCOMPARE(hit, static_cast<LRESULT>(HTMAXBUTTON));
    }
#endif

    QCOMPARE(window.findChild<QAction*>(QStringLiteral("classicMenuToggleAction")), nullptr);
    QMenu* mainPopup = window.findChild<QMenu*>(QStringLiteral("mainMenuPopup"));
    QVERIFY(mainPopup != 0);
    QMetaObject::invokeMethod(mainPopup, "aboutToShow");
    QVERIFY(!mainPopup->actions().isEmpty());
    for (QAction* topAct : mainPopup->actions()) {
        QVERIFY(topAct && topAct->isVisible());
        if (QMenu* sub = topAct->menu()) {
            bool anyVisible = false;
            for (QAction* subAct : sub->actions()) {
                if (subAct && !subAct->isSeparator() && subAct->isVisible()) {
                    anyVisible = true;
                    break;
                }
            }
            QVERIFY2(anyVisible, qPrintable(QStringLiteral("Empty menu exposed: %1").arg(topAct->text())));
        }
    }
    QVERIFY(!classicMenus->isVisible());

    SettingsDialog settingsDialog;
    auto* startupCombo = settingsDialog.findChild<QComboBox*>(QStringLiteral("settingsStartupPage"));
    QVERIFY(startupCombo != 0);
    auto* classicMenuCheck = settingsDialog.findChild<QCheckBox*>(QStringLiteral("settingsClassicMenu"));
    QVERIFY(classicMenuCheck != nullptr && !classicMenuCheck->isChecked());
    QCOMPARE(startupCombo->count(), 4);

    // v9.0.0 Batch 2: toggling classic menu bar shows sessionMenuBar live with Alt+S/F/E/V mnemonics
    apptheme::setClassicMenu(true);
    PreferencesBus::instance().notifyAllChanged();
    QCoreApplication::processEvents();
    QVERIFY(classicMenus->isVisible() && classicMenus->height() > 0);
    window.launchWorkflow(QStringLiteral("text"));
    QCoreApplication::processEvents();
    QVERIFY(classicMenus->isVisible());
    bool hasAltS = false, hasAltF = false, hasAltE = false, hasAltV = false;
    for (QAction* act : classicMenus->actions()) {
        if (!act) continue;
        if (act->text().contains(QStringLiteral("&S"))) hasAltS = true;
        if (act->text().contains(QStringLiteral("&F"))) hasAltF = true;
        if (act->text().contains(QStringLiteral("&E"))) hasAltE = true;
        if (act->text().contains(QStringLiteral("&V"))) hasAltV = true;
    }
    QVERIFY(hasAltS && hasAltF && hasAltE && hasAltV);
    apptheme::setClassicMenu(false);
    PreferencesBus::instance().notifyAllChanged();
    QCoreApplication::processEvents();
    QVERIFY(!classicMenus->isVisible());

    // v9.0.0 Batch 2: unmodified temporary read-only tabs close silently without confirmation dialog
    QTemporaryDir silentDir;
    QVERIFY(silentDir.isValid());
    const QString wsFile = silentDir.filePath(QStringLiteral("temp_ro.compare-workspace"));
    window.launchWorkflow(QStringLiteral("image"));
    QCoreApplication::processEvents();
    QString wsErr;
    QVERIFY2(window.saveWorkspaceFile(wsFile, &wsErr), qPrintable(wsErr));
    QVERIFY2(window.loadWorkspaceFile(wsFile, &wsErr), qPrintable(wsErr));
    QTabBar* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(tabs && tabs->count() >= 2);
    // Modify an input field on temporary tab (no file edits) and close it -> must close silently!
    if (auto* imgLeft = window.findChild<QLineEdit*>(QStringLiteral("imageLeftPath"))) {
        imgLeft->setText(silentDir.filePath(QStringLiteral("fake.png")));
        QCoreApplication::processEvents();
    }
    const int beforeCloseCount = tabs->count();
    emit tabs->tabCloseRequested(tabs->currentIndex());
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), beforeCloseCount - 1);

    const QStringList zombies = {
        QStringLiteral("binarySameAction"),
        QStringLiteral("binaryCopySectionAction"),
        QStringLiteral("folderSyncSessionAction"),
        QStringLiteral("textToolbarFormat"),
        QStringLiteral("imageRangeMode"),
        QStringLiteral("imageBlendMode"),
        QStringLiteral("imageMinor"),
        QStringLiteral("imageMetadata"),
        QStringLiteral("tableMinorButton"),
        QStringLiteral("tableCopyButton"),
        QStringLiteral("archiveCopy"),
        QStringLiteral("executableSame"),
        QStringLiteral("executableCopy"),
        QStringLiteral("mediaSame"),
        QStringLiteral("mediaCopy"),
        QStringLiteral("registryCopy"),
        QStringLiteral("printReportButton")
    };
    const QStringList workflows = {
        QStringLiteral("binary"), QStringLiteral("text"), QStringLiteral("folder"),
        QStringLiteral("table"), QStringLiteral("image"), QStringLiteral("archive"),
        QStringLiteral("executable"), QStringLiteral("media"), QStringLiteral("registry")
    };
    for (const QString& wf : workflows) {
        window.launchWorkflow(wf);
        QCoreApplication::processEvents();
        for (const QString& z : zombies) {
            QVERIFY2(window.findChild<QObject*>(z) == nullptr,
                     qPrintable(wf + QStringLiteral(" still exposes zombie ") + z));
        }
    }
}

void WindowTests::folderChildLifecycle()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftDir = dir.filePath(QStringLiteral("left"));
    const QString rightDir = dir.filePath(QStringLiteral("right"));
    QVERIFY(QDir().mkpath(leftDir));
    QVERIFY(QDir().mkpath(rightDir));
    QVERIFY(writeTestFile(QDir(leftDir).filePath(QStringLiteral("a.txt")), "alpha-left\n"));
    QVERIFY(writeTestFile(QDir(rightDir).filePath(QStringLiteral("a.txt")), "alpha-right\n"));
    QVERIFY(writeTestFile(QDir(rightDir).filePath(QStringLiteral("only_right.txt")), "orphan-body\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("folder"));
    QCoreApplication::processEvents();

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    QVERIFY(stack != 0 && tabs != 0);
    auto* folderPage = qobject_cast<FolderComparePage*>(stack->currentWidget());
    QVERIFY(folderPage != 0);
    folderPage->setInputPath(false, leftDir);
    folderPage->setInputPath(true, rightDir);
    folderPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!folderPage->busy(), 5000);

    const int folderTabIdx = tabs->currentIndex();
    auto* results = folderPage->findChild<QTableView*>(QStringLiteral("folderResults"));
    QVERIFY(results != 0 && results->model() != 0);

    auto findRow = [&](const QString& name) {
        for (int r = 0; r < results->model()->rowCount(); ++r) {
            if (results->model()->index(r, 1).data(Qt::DisplayRole).toString().contains(name)) {
                return r;
            }
        }
        return -1;
    };
    const int rowA = findRow(QStringLiteral("a.txt"));
    const int rowOrphan = findRow(QStringLiteral("only_right.txt"));
    QVERIFY(rowA >= 0 && rowOrphan >= 0);

    const int baseTabs = tabs->count();
    emit results->doubleClicked(results->model()->index(rowA, 1));
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    const int childAIdx = tabs->currentIndex();
    auto* textA = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(textA != 0);
    QTRY_VERIFY_WITH_TIMEOUT(!textA->isComparisonRunning(), 5000);
    QTRY_COMPARE(tabs->tabText(childAIdx), QStringLiteral("a.txt"));
    QVERIFY(tabs->tabToolTip(childAIdx).contains(QString::fromUtf8("来自")));
    QVERIFY(tabs->tabToolTip(childAIdx).contains(QStringLiteral("a.txt")));

    // Re-activating same file from parent folder reuses existing child tab.
    tabs->setCurrentIndex(folderTabIdx);
    QCoreApplication::processEvents();
    emit results->doubleClicked(results->model()->index(rowA, 1));
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    QCOMPARE(tabs->currentIndex(), childAIdx);

    // Activating single-side orphan file opens semantic child tab with right content.
    tabs->setCurrentIndex(folderTabIdx);
    QCoreApplication::processEvents();
    emit results->doubleClicked(results->model()->index(rowOrphan, 1));
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 2);
    const int childOrphanIdx = tabs->currentIndex();
    QCOMPARE(tabs->tabText(childOrphanIdx), QStringLiteral("only_right.txt"));
    QVERIFY(tabs->tabToolTip(childOrphanIdx).contains(QString::fromUtf8("来自")));
    auto* textOrphan = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(textOrphan != 0);
    auto* rightPreview = textOrphan->findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
    auto* leftPreview = textOrphan->findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    QVERIFY(leftPreview != 0 && rightPreview != 0);
    QVERIFY(leftPreview->toPlainText().isEmpty());
    QVERIFY(rightPreview->toPlainText().contains(QStringLiteral("orphan-body")));

    // Closing parent folder detaches child tabs safely.
    nextMessageBox(QMessageBox::Yes);
    emit tabs->tabCloseRequested(folderTabIdx);
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    for (int i = 0; i < tabs->count(); ++i) {
        QVERIFY(!tabs->tabToolTip(i).contains(QString::fromUtf8("来自")));
    }
}

void WindowTests::folderChildStepNavigation()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftDir = dir.filePath(QStringLiteral("left"));
    const QString rightDir = dir.filePath(QStringLiteral("right"));
    QVERIFY(QDir().mkpath(leftDir));
    QVERIFY(QDir().mkpath(rightDir));
    QVERIFY(writeTestFile(QDir(leftDir).filePath(QStringLiteral("00_same.txt")), "same\n"));
    QVERIFY(writeTestFile(QDir(rightDir).filePath(QStringLiteral("00_same.txt")), "same\n"));
    QVERIFY(writeTestFile(QDir(leftDir).filePath(QStringLiteral("01_a.txt")), "a-left\n"));
    QVERIFY(writeTestFile(QDir(rightDir).filePath(QStringLiteral("01_a.txt")), "a-right\n"));
    QImage png(16, 16, QImage::Format_ARGB32);
    png.fill(Qt::red);
    QVERIFY(png.save(QDir(rightDir).filePath(QStringLiteral("02_only.png"))));
    QVERIFY(writeTestFile(QDir(leftDir).filePath(QStringLiteral("03_b.txt")), "b-left\n"));
    QVERIFY(writeTestFile(QDir(rightDir).filePath(QStringLiteral("03_b.txt")), "b-right\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("folder"));
    QCoreApplication::processEvents();

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    auto* nextAct = window.findChild<QAction*>(QStringLiteral("nextDiffFileAction"));
    auto* prevAct = window.findChild<QAction*>(QStringLiteral("prevDiffFileAction"));
    auto* parentAct = window.findChild<QAction*>(QStringLiteral("parentFolderAction"));
    QVERIFY(stack != 0 && tabs != 0 && nextAct != 0 && prevAct != 0 && parentAct != 0);
    QVERIFY(!nextAct->isEnabled() && !prevAct->isEnabled() && !parentAct->isEnabled());

    auto* folderPage = qobject_cast<FolderComparePage*>(stack->currentWidget());
    QVERIFY(folderPage != 0);
    folderPage->setInputPath(false, leftDir);
    folderPage->setInputPath(true, rightDir);
    folderPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!folderPage->busy(), 5000);

    auto* results = folderPage->findChild<QTableView*>(QStringLiteral("folderResults"));
    QVERIFY(results != 0 && results->model() != 0);
    results->sortByColumn(1, Qt::AscendingOrder);
    QCoreApplication::processEvents();

    int rowA = -1;
    for (int r = 0; r < results->model()->rowCount(); ++r) {
        if (results->model()->index(r, 1).data(Qt::DisplayRole).toString().contains(QStringLiteral("01_a.txt"))) {
            rowA = r;
            break;
        }
    }
    QVERIFY(rowA >= 0);

    const int folderTabIdx = tabs->currentIndex();
    const int baseTabs = tabs->count();
    emit results->doubleClicked(results->model()->index(rowA, 1));
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    QVERIFY(nextAct->isEnabled() && prevAct->isEnabled() && parentAct->isEnabled());
    auto* textPage = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(textPage != 0);
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isComparisonRunning(), 5000);
    QTRY_COMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("01_a.txt"));

    // Ctrl+M steps in-place across types: Text -> Image (same tab count!).
    nextAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    auto* imgPage = qobject_cast<ImageComparePage*>(stack->currentWidget());
    QVERIFY(imgPage != 0);
    QTRY_VERIFY_WITH_TIMEOUT(!imgPage->busy(), 5000);
    QTRY_COMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("02_only.png"));

    // Ctrl+M steps in-place Image -> Text.
    nextAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    auto* textB = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(textB != 0);
    QTRY_VERIFY_WITH_TIMEOUT(!textB->isComparisonRunning(), 5000);
    QTRY_COMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("03_b.txt"));

    // Dirty edit guard: edit textB, Cancel keeps 03_b.txt, Discard steps back to 02_only.png.
    auto* editBtn = textB->findChild<QPushButton*>(QStringLiteral("textEditButton"));
    auto* leftPreview = textB->findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    QVERIFY(editBtn != 0 && leftPreview != 0);
    editBtn->click();
    QCoreApplication::processEvents();
    leftPreview->insertPlainText(QStringLiteral("unsaved-"));
    QCoreApplication::processEvents();
    QVERIFY(textB->hasUnsavedChanges());

    nextMessageBox(QMessageBox::No);
    prevAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(qobject_cast<TextComparePage*>(stack->currentWidget()), textB);
    QVERIFY(tabs->tabText(tabs->currentIndex()).contains(QStringLiteral("03_b.txt")));

    nextMessageBox(QMessageBox::Yes);
    prevAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabs->count(), baseTabs + 1);
    imgPage = qobject_cast<ImageComparePage*>(stack->currentWidget());
    QVERIFY(imgPage != 0);
    QTRY_VERIFY_WITH_TIMEOUT(!imgPage->busy(), 5000);
    QTRY_COMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("02_only.png"));

    // Alt+Up returns to parent folder tab with 02_only.png selected.
    parentAct->trigger();
    QCoreApplication::processEvents();
    QCOMPARE(tabs->currentIndex(), folderTabIdx);
    const QModelIndex cur = results->currentIndex();
    QVERIFY(cur.isValid());
    QVERIFY(results->model()->index(cur.row(), 1).data(Qt::DisplayRole).toString().contains(QStringLiteral("02_only.png")));
}

void WindowTests::folderChildOrphanCopyAndNext()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString leftDir = dir.filePath(QStringLiteral("left"));
    const QString rightDir = dir.filePath(QStringLiteral("right"));
    QVERIFY(QDir().mkpath(leftDir));
    QVERIFY(QDir().mkpath(rightDir));
    const QByteArray regBody = "Windows Registry Editor Version 5.00\r\n[HKEY_CURRENT_USER\\Software\\CompareTest]\r\n\"K\"=\"V\"\r\n";
    QVERIFY(writeTestFile(QDir(rightDir).filePath(QStringLiteral("01_only_right.reg")), regBody));
    QVERIFY(writeTestFile(QDir(leftDir).filePath(QStringLiteral("02_only_left.txt")), "left-orphan-text\n"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    window.launchWorkflow(QStringLiteral("folder"));
    QCoreApplication::processEvents();

    auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    auto* tabs = window.findChild<QTabBar*>(QStringLiteral("sessionTabs"));
    auto* copyRightNext = window.findChild<QAction*>(QStringLiteral("copyToRightNextAction"));
    auto* copyLeftNext = window.findChild<QAction*>(QStringLiteral("copyToLeftNextAction"));
    QVERIFY(stack != 0 && tabs != 0 && copyRightNext != 0 && copyLeftNext != 0);

    auto* folderPage = qobject_cast<FolderComparePage*>(stack->currentWidget());
    QVERIFY(folderPage != 0);
    folderPage->setInputPath(false, leftDir);
    folderPage->setInputPath(true, rightDir);
    folderPage->recompare();
    QTRY_VERIFY_WITH_TIMEOUT(!folderPage->busy(), 5000);

    auto* results = folderPage->findChild<QTableView*>(QStringLiteral("folderResults"));
    QVERIFY(results != 0 && results->model() != 0);
    results->sortByColumn(1, Qt::AscendingOrder);
    QCoreApplication::processEvents();

    int rowReg = -1;
    for (int r = 0; r < results->model()->rowCount(); ++r) {
        if (results->model()->index(r, 1).data(Qt::DisplayRole).toString().contains(QStringLiteral("01_only_right.reg"))) {
            rowReg = r;
            break;
        }
    }
    QVERIFY(rowReg >= 0);

    // Single-side .reg routes to readable TextComparePage with hatched empty left side.
    emit results->doubleClicked(results->model()->index(rowReg, 1));
    QCoreApplication::processEvents();
    auto* textPage = qobject_cast<TextComparePage*>(stack->currentWidget());
    QVERIFY(textPage != 0);
    QCOMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("01_only_right.reg"));
    auto* leftPreview = textPage->findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    auto* rightPreview = textPage->findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
    QVERIFY(leftPreview != 0 && rightPreview != 0);
    QVERIFY(leftPreview->property("emptySide").toBool());
    QVERIFY(!rightPreview->property("emptySide").toBool());
    QVERIFY(rightPreview->toPlainText().contains(QStringLiteral("CompareTest")));
    QVERIFY(copyLeftNext->isEnabled());
    QVERIFY(!copyRightNext->isEnabled());

    // Copy to left and open next difference file (02_only_left.txt).
    copyLeftNext->trigger();
    QCoreApplication::processEvents();
    QVERIFY(QFileInfo::exists(QDir(leftDir).filePath(QStringLiteral("01_only_right.reg"))));
    QCOMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("02_only_left.txt"));
    QVERIFY(!leftPreview->property("emptySide").toBool());
    QVERIFY(rightPreview->property("emptySide").toBool());
    QVERIFY(leftPreview->toPlainText().contains(QStringLiteral("left-orphan-text")));
    QVERIFY(copyRightNext->isEnabled());
    QVERIFY(!copyLeftNext->isEnabled());

    // Copy to right on last diff file creates right file and reloads paired comparison.
    copyRightNext->trigger();
    QCoreApplication::processEvents();
    QVERIFY(QFileInfo::exists(QDir(rightDir).filePath(QStringLiteral("02_only_left.txt"))));
    QTRY_VERIFY_WITH_TIMEOUT(!textPage->isComparisonRunning(), 5000);
    QVERIFY(!leftPreview->property("emptySide").toBool());
    QVERIFY(!rightPreview->property("emptySide").toBool());
}

void WindowTests::schemaAndContractRestore()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString binA = dir.filePath(QStringLiteral("pure_a.bin"));
    const QString binB = dir.filePath(QStringLiteral("pure_b.bin"));
    const QString txtA = dir.filePath(QStringLiteral("pure_a.txt"));
    const QString txtB = dir.filePath(QStringLiteral("pure_b.txt"));
    QVERIFY(writeTestFile(binA, "ABCD1234"));
    QVERIFY(writeTestFile(binB, "ABXD1234"));
    QVERIFY(writeTestFile(txtA, "line1\nline2\n"));
    QVERIFY(writeTestFile(txtB, "line1\nLINE2\n"));

    QJsonObject binState;
    binState.insert(QStringLiteral("binaryLeftPath"), binA);
    binState.insert(QStringLiteral("binaryRightPath"), binB);
    binState.insert(QStringLiteral("binaryStartOffsetA"), QStringLiteral("0"));
    binState.insert(QStringLiteral("binaryStartOffsetB"), QStringLiteral("0"));
    binState.insert(QStringLiteral("binaryCompareLength"), QStringLiteral("0"));
    binState.insert(QStringLiteral("binaryLineBytes"), QStringLiteral("16"));
    binState.insert(QStringLiteral("binaryBlockSizeMb"), QStringLiteral("64"));
    binState.insert(QStringLiteral("maxDifferences"), QStringLiteral("2000"));
    binState.insert(QStringLiteral("showAllDifferences"), true);
    binState.insert(QStringLiteral("stopAtMaxDifferences"), false);
    binState.insert(QStringLiteral("binaryBookmarks"), QJsonArray{QStringLiteral("64"), QStringLiteral("16")});

    QJsonObject txtState;
    txtState.insert(QStringLiteral("textLeftPath"), txtA);
    txtState.insert(QStringLiteral("textRightPath"), txtB);
    txtState.insert(QStringLiteral("textIgnoreWhitespace"), false);
    txtState.insert(QStringLiteral("textIgnoreCase"), true);
    txtState.insert(QStringLiteral("textMaxDifferences"), 10000);
    txtState.insert(QStringLiteral("textStopAtMaxDifferences"), false);

    QJsonObject winObj;
    winObj.insert(QStringLiteral("x"), 60);
    winObj.insert(QStringLiteral("y"), 60);
    winObj.insert(QStringLiteral("width"), 1180);
    winObj.insert(QStringLiteral("height"), 740);
    winObj.insert(QStringLiteral("maximized"), false);

    QJsonObject binEntry;
    binEntry.insert(QStringLiteral("sessionId"), QStringLiteral("binary-v3"));
    binEntry.insert(QStringLiteral("workflowId"), QStringLiteral("binary"));
    binEntry.insert(QStringLiteral("title"), QString::fromUtf8("二进制核对"));
    binEntry.insert(QStringLiteral("state"), binState);
    binEntry.insert(QStringLiteral("locked"), false);

    QJsonObject txtEntry;
    txtEntry.insert(QStringLiteral("sessionId"), QStringLiteral("text-v3"));
    txtEntry.insert(QStringLiteral("workflowId"), QStringLiteral("text"));
    txtEntry.insert(QStringLiteral("title"), QString::fromUtf8("文本核对"));
    txtEntry.insert(QStringLiteral("state"), txtState);
    txtEntry.insert(QStringLiteral("locked"), false);

    QJsonObject wsRoot;
    wsRoot.insert(QStringLiteral("format"), QStringLiteral("BinaryFileComparerWorkspace"));
    wsRoot.insert(QStringLiteral("version"), 3);
    wsRoot.insert(QStringLiteral("window"), winObj);
    wsRoot.insert(QStringLiteral("activeSessionId"), QStringLiteral("binary-v3"));
    wsRoot.insert(QStringLiteral("workflows"), QJsonArray{binEntry, txtEntry});

    // 1. Removed v2 workspace & removed v1 binary session formats must be rejected cleanly.
    QJsonObject v2Root = wsRoot;
    v2Root.insert(QStringLiteral("version"), 2);
    const QString v2Path = dir.filePath(QStringLiteral("rejected-v2.bfcworkspace"));
    QVERIFY(writeTestFile(v2Path, QJsonDocument(v2Root).toJson()));
    const QString v1SessPath = dir.filePath(QStringLiteral("rejected-v1.bfcsession"));
    QVERIFY(writeTestFile(v1SessPath, "{\"format\":\"BinaryFileComparerSession\",\"version\":1}"));

    CompareWindow window;
    window.resize(1200, 760);
    window.show();
    QString error;
    QVERIFY(!window.loadWorkspaceFile(v2Path, &error));
    QVERIFY(error.contains(QString::fromUtf8("不支持")));
    error.clear();
    QVERIFY(!window.loadSessionFile(v1SessPath, &error));
    QVERIFY(error.contains(QString::fromUtf8("不支持")));

    // 2. Pure v3 workspace with Binary + Text restores directly.
    const QString wsPath = dir.filePath(QStringLiteral("pure-v3.bfcworkspace"));
    QVERIFY(writeTestFile(wsPath, QJsonDocument(wsRoot).toJson()));
    error.clear();
    QVERIFY2(window.loadWorkspaceFile(wsPath, &error), qPrintable(error));
    auto* leftEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    auto* rightEdit = window.findChild<QLineEdit*>(QStringLiteral("binaryRightPath"));
    auto* showAll = window.findChild<QCheckBox*>(QStringLiteral("showAllDifferences"));
    QVERIFY(leftEdit != 0 && rightEdit != 0 && showAll == nullptr);
    QCOMPARE(leftEdit->text(), binA);
    QCOMPARE(rightEdit->text(), binB);

    // 3. Pure WorkflowSession binary .bfcsession restores directly.
    bincompare::WorkflowSession wfSession;
    wfSession.sessionId = QStringLiteral("binary-wf-1");
    wfSession.workflowId = QStringLiteral("binary");
    wfSession.title = QString::fromUtf8("独立二进制会话");
    wfSession.state = binState;
    wfSession.state.insert(QStringLiteral("binaryLeftPath"), binB);
    wfSession.state.insert(QStringLiteral("binaryRightPath"), binA);
    wfSession.state.insert(QStringLiteral("binaryLineBytes"), QStringLiteral("32"));
    wfSession.state.insert(QStringLiteral("binaryBlockSizeMb"), QStringLiteral("128"));
    wfSession.state.insert(QStringLiteral("maxDifferences"), QStringLiteral("1234"));
    wfSession.state.insert(QStringLiteral("showAllDifferences"), false);
    wfSession.state.insert(QStringLiteral("stopAtMaxDifferences"), true);
    const QString sessPath = dir.filePath(QStringLiteral("pure-bin.bfcsession"));
    QVERIFY2(bincompare::saveWorkflowSession(sessPath, wfSession, &error), qPrintable(error));
    QVERIFY2(window.loadSessionFile(sessPath, &error), qPrintable(error));
    QStackedWidget* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
    QVERIFY(stack && stack->currentWidget());
    QWidget* sessPage = stack->currentWidget();
    auto* sessLeftEdit = sessPage->findChild<QLineEdit*>(QStringLiteral("binaryLeftPath"));
    auto* sessRightEdit = sessPage->findChild<QLineEdit*>(QStringLiteral("binaryRightPath"));
    QVERIFY(sessLeftEdit != 0 && sessRightEdit != 0);
    QCOMPARE(sessLeftEdit->text(), binB);
    QCOMPARE(sessRightEdit->text(), binA);
    auto* lineBytesEdit = sessPage->findChild<QLineEdit*>(QStringLiteral("binaryLineBytes"));
    auto* stopCheck = sessPage->findChild<QCheckBox*>(QStringLiteral("stopAtMaxDifferences"));
    QVERIFY(lineBytesEdit != 0 && stopCheck == nullptr);
    QCOMPARE(lineBytesEdit->text(), QStringLiteral("32"));

    // 4. All 2-sided workflows support direct IWorkflowPage::openWorkflowPair without findChild.
    const QStringList pairWorkflows = {
        QStringLiteral("folder"), QStringLiteral("image"), QStringLiteral("table"),
        QStringLiteral("archive"), QStringLiteral("executable"),
        QStringLiteral("media"), QStringLiteral("registry")
    };
    for (const QString& wfId : pairWorkflows) {
        window.launchWorkflow(wfId);
        auto* wf = dynamic_cast<IWorkflowPage*>(stack->currentWidget());
        QVERIFY(wf != nullptr);
        QVERIFY(wf->openWorkflowPair(txtA, txtB, false));
    }
}

void WindowTests::preferencesBusAndShortcuts()
{
    apptheme::resetCustomShortcuts();
    apptheme::resetDiffColors();
    apptheme::setMode(apptheme::Mode::Light);
    apptheme::setMonoFontSize(10);

    // 1. SettingsDialog theme switch must not cross-contaminate Dark diff palette with Light colors.
    const QColor expectedDarkDiff = apptheme::defaultDiffColor(apptheme::DiffColorRole::Different, true);
    const QColor expectedLightDiff = apptheme::defaultDiffColor(apptheme::DiffColorRole::Different, false);
    QVERIFY(expectedDarkDiff != expectedLightDiff);
    {
        SettingsDialog dlg;
        auto* themeCombo = dlg.findChild<QComboBox*>(QStringLiteral("settingsThemeMode"));
        QVERIFY(themeCombo != nullptr);
        const int darkIdx = themeCombo->findData(QStringLiteral("dark"));
        QVERIFY(darkIdx >= 0);
        themeCombo->setCurrentIndex(darkIdx);
        dlg.accept();
    }
    QCOMPARE(apptheme::diffColor(apptheme::DiffColorRole::Different, true), expectedDarkDiff);
    QCOMPARE(apptheme::diffColor(apptheme::DiffColorRole::Different, false), expectedLightDiff);

    // 2. Multi-window PreferencesBus broadcast + live mono font + all 39/39 custom shortcuts.
    CompareWindow win1;
    CompareWindow win2;
    win2.launchWorkflow(QStringLiteral("text"));

    const QVector<apptheme::ShortcutEntry> defs = apptheme::shortcutDefinitions();
    QVERIFY(defs.size() >= 35);
    QSet<QString> defaultSeqs;
    for (const auto& d : defs) {
        QVERIFY2(!defaultSeqs.contains(d.defaultSequence),
                 qPrintable(QStringLiteral("Duplicate default shortcut: ") + d.defaultSequence));
        defaultSeqs.insert(d.defaultSequence);
    }
    const QStringList keyPool = {
        QStringLiteral("Ctrl+Alt+A"), QStringLiteral("Ctrl+Alt+B"), QStringLiteral("Ctrl+Alt+C"),
        QStringLiteral("Ctrl+Alt+D"), QStringLiteral("Ctrl+Alt+E"), QStringLiteral("Ctrl+Alt+F"),
        QStringLiteral("Ctrl+Alt+G"), QStringLiteral("Ctrl+Alt+H"), QStringLiteral("Ctrl+Alt+I"),
        QStringLiteral("Ctrl+Alt+J"), QStringLiteral("Ctrl+Alt+K"), QStringLiteral("Ctrl+Alt+L"),
        QStringLiteral("Ctrl+Alt+M"), QStringLiteral("Ctrl+Alt+N"), QStringLiteral("Ctrl+Alt+O"),
        QStringLiteral("Ctrl+Alt+P"), QStringLiteral("Ctrl+Alt+Q"), QStringLiteral("Ctrl+Alt+R"),
        QStringLiteral("Ctrl+Alt+S"), QStringLiteral("Ctrl+Alt+T"), QStringLiteral("Ctrl+Alt+U"),
        QStringLiteral("Ctrl+Alt+V"), QStringLiteral("Ctrl+Alt+W"), QStringLiteral("Ctrl+Alt+X"),
        QStringLiteral("Ctrl+Alt+Y"), QStringLiteral("Ctrl+Alt+Z"),
        QStringLiteral("Ctrl+Alt+0"), QStringLiteral("Ctrl+Alt+1"), QStringLiteral("Ctrl+Alt+2"),
        QStringLiteral("Ctrl+Alt+3"), QStringLiteral("Ctrl+Alt+4"), QStringLiteral("Ctrl+Alt+5"),
        QStringLiteral("Ctrl+Alt+6"), QStringLiteral("Ctrl+Alt+7"), QStringLiteral("Ctrl+Alt+8"),
        QStringLiteral("Ctrl+Alt+9"), QStringLiteral("Ctrl+F5"), QStringLiteral("Ctrl+F7"),
        QStringLiteral("Ctrl+F8"), QStringLiteral("Ctrl+F9"), QStringLiteral("Ctrl+F10")
    };
    QVERIFY(keyPool.size() >= defs.size());
    for (int i = 0; i < defs.size(); ++i) {
        apptheme::setCustomShortcut(defs.at(i).id, keyPool.at(i));
    }
    apptheme::setMonoFontSize(14);
    PreferencesBus::instance().notifyAllChanged();
    QCoreApplication::processEvents();

    // Verify all 13/13 shortcut IDs are bound and updated across windows + Text tab.
    QSet<QString> boundIds;
    for (CompareWindow* w : {&win1, &win2}) {
        for (QShortcut* sc : w->findChildren<QShortcut*>()) {
            const QString id = sc->property("customShortcutId").toString();
            if (!id.isEmpty()) {
                QCOMPARE(sc->key(), QKeySequence(apptheme::customShortcut(id)));
                boundIds.insert(id);
            }
        }
        for (QAction* act : w->findChildren<QAction*>()) {
            const QString id = act->property("customShortcutId").toString();
            if (!id.isEmpty()) {
                QCOMPARE(act->shortcut(), QKeySequence(apptheme::customShortcut(id)));
                boundIds.insert(id);
            }
        }
    }
    for (const apptheme::ShortcutEntry& def : defs) {
        QVERIFY2(boundIds.contains(def.id), qPrintable(QStringLiteral("Unbound shortcut id: ") + def.id));
    }

    // Verify mono font hot-refreshed on TextComparePage editor in win2.
    auto* textLeft = win2.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
    QVERIFY(textLeft != nullptr);
    QCOMPARE(textLeft->font().pointSize(), 14);

    // Restore clean defaults for subsequent tests.
    apptheme::resetCustomShortcuts();
    apptheme::resetDiffColors();
    apptheme::setMode(apptheme::Mode::Light);
    apptheme::setMonoFontSize(10);
    PreferencesBus::instance().notifyAllChanged();
}

void WindowTests::configBundleAndScriptExport()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());

    // 1. Portable .bfcconfig round-trip across theme, palette, shortcuts, formats, converters, defaults
    apptheme::setMode(apptheme::Mode::Dark);
    apptheme::setMonoFontSize(13);
    apptheme::setDiffColor(apptheme::DiffColorRole::Different, QColor(QStringLiteral("#AB1234")), true);
    apptheme::setCustomShortcut(QStringLiteral("nextDiff"), QStringLiteral("Ctrl+Alt+N"));
    formatregistry::setMasks(QStringLiteral("table"), {QStringLiteral("*.csv"), QStringLiteral("*.mycsv")});

    externalconverter::Rule conv;
    conv.id = QStringLiteral("test_conv_1");
    conv.name = QStringLiteral("Test Converter");
    conv.masks = {QStringLiteral("*.mybin")};
    conv.command = QStringLiteral("cmd /c echo ok");
    conv.enabled = true;
    externalconverter::setRules({conv});

    QJsonObject defState;
    defState.insert(QStringLiteral("ignoreCase"), true);
    QVERIFY(sessiondefaults::saveDefaultState(QStringLiteral("text"), defState));

    const QString bundlePath = temp.filePath(QStringLiteral("export.bfcconfig"));
    QString err;
    QVERIFY2(configbundle::saveBundleFile(bundlePath, &err), qPrintable(err));
    QVERIFY(QFileInfo::exists(bundlePath));

    // Reset everything to defaults
    apptheme::setMode(apptheme::Mode::Light);
    apptheme::setMonoFontSize(10);
    apptheme::resetDiffColors();
    apptheme::resetCustomShortcuts();
    formatregistry::reset();
    externalconverter::reset();
    sessiondefaults::clearAllDefaults();

    // Import back and assert exact restoration
    configbundle::ImportSummary summary;
    QVERIFY2(configbundle::loadBundleFile(bundlePath, &summary, &err), qPrintable(err));
    QVERIFY(summary.appliedAppearance);
    QCOMPARE(apptheme::currentMode(), apptheme::Mode::Dark);
    QCOMPARE(apptheme::monoFontSize(), 13);
    QCOMPARE(apptheme::diffColor(apptheme::DiffColorRole::Different, true).name(QColor::HexRgb).toUpper(),
             QStringLiteral("#AB1234"));
    QCOMPARE(apptheme::customShortcut(QStringLiteral("nextDiff")), QStringLiteral("Ctrl+Alt+N"));
    QVERIFY(formatregistry::rules().size() > 0);
    bool foundMyCsv = false;
    for (const auto& r : formatregistry::rules()) {
        if (r.id == QLatin1String("table") && r.masks.contains(QStringLiteral("*.mycsv"))) {
            foundMyCsv = true;
        }
    }
    QVERIFY(foundMyCsv);
    QCOMPARE(externalconverter::rules().size(), 1);
    QCOMPARE(externalconverter::rules().at(0).name, QStringLiteral("Test Converter"));
    QCOMPARE(externalconverter::rules().at(0).enabled, false);
    QCOMPARE(summary.appliedConverters, 1);
    QCOMPARE(summary.disabledConverters, 1);
    QVERIFY(sessiondefaults::hasDefaultState(QStringLiteral("text")));
    QCOMPARE(sessiondefaults::loadDefaultState(QStringLiteral("text")).value(QStringLiteral("ignoreCase")).toBool(), true);

    // Reject invalid schema & unsupported future version
    QJsonObject badSchema;
    badSchema.insert(QStringLiteral("schema"), QStringLiteral("wrong"));
    QVERIFY(!configbundle::applyBundleJson(badSchema, nullptr, &err));
    QJsonObject futureVer;
    futureVer.insert(QStringLiteral("schema"), QStringLiteral("compare.config.bundle"));
    futureVer.insert(QStringLiteral("schemaVersion"), 99);
    QVERIFY(!configbundle::applyBundleJson(futureVer, nullptr, &err));

    // 2. SettingsDialog integration page renders, updates snippets, and reflects portable mode status
    {
        struct PortableResetGuard {
            QString prev;
            ~PortableResetGuard() { settingsstore::setPortableConfigPath(prev); }
        } guard{settingsstore::portableConfigPath()};

        settingsstore::setPortableConfigPath(QString());
        SettingsDialog dlg;
        auto* combo = dlg.findChild<QComboBox*>(QStringLiteral("settingsSnippetCombo"));
        auto* preview = dlg.findChild<QPlainTextEdit*>(QStringLiteral("settingsSnippetPreview"));
        auto* portableStatus = dlg.findChild<QLabel*>(QStringLiteral("settingsPortableModeStatusLabel"));
        auto* portableDetail = dlg.findChild<QLabel*>(QStringLiteral("settingsPortableModeDetailLabel"));
        auto* openPortableBtn = dlg.findChild<QPushButton*>(QStringLiteral("settingsOpenPortableDirBtn"));
        QVERIFY(combo != nullptr && preview != nullptr);
        QVERIFY(portableStatus != nullptr && portableDetail != nullptr && openPortableBtn != nullptr);
        QVERIFY(portableStatus->text().contains(QStringLiteral("标准安装模式")));
        QVERIFY(openPortableBtn->isHidden());

        const QString portableIni = temp.filePath(QStringLiteral("portable_ui_test/Compare.ini"));
        QVERIFY(QDir().mkpath(QFileInfo(portableIni).absolutePath()));
        settingsstore::setPortableConfigPath(portableIni);
        SettingsDialog portableDlg;
        auto* pStatus = portableDlg.findChild<QLabel*>(QStringLiteral("settingsPortableModeStatusLabel"));
        auto* pDetail = portableDlg.findChild<QLabel*>(QStringLiteral("settingsPortableModeDetailLabel"));
        auto* pOpenBtn = portableDlg.findChild<QPushButton*>(QStringLiteral("settingsOpenPortableDirBtn"));
        QVERIFY(pStatus != nullptr && pDetail != nullptr && pOpenBtn != nullptr);
        QVERIFY(pStatus->text().contains(QStringLiteral("绿色便携模式")));
        QVERIFY(pDetail->text().contains(QStringLiteral("Compare.ini")));
        QVERIFY(!pOpenBtn->isHidden());
        QVERIFY(pOpenBtn->isEnabled());

        combo->setCurrentIndex(combo->findData(QStringLiteral("tortoisegit")));
        QVERIFY(preview->toPlainText().contains(QStringLiteral("%merged")));
        combo->setCurrentIndex(combo->findData(QStringLiteral("vscode")));
        QVERIFY(preview->toPlainText().contains(QStringLiteral("tasks.json")));
    }

    // 3. CompareWindow main entry: export active text session as @script.txt
    {
        const QString leftFile = temp.filePath(QStringLiteral("win_l.txt"));
        const QString rightFile = temp.filePath(QStringLiteral("win_r.txt"));
        QVERIFY(writeTestFile(leftFile, "alpha\n"));
        QVERIFY(writeTestFile(rightFile, "beta\n"));

        CompareWindow win;
        win.launchWorkflow(QStringLiteral("text"));
        auto* leftEdit = win.findChild<QComboBox*>(QStringLiteral("textLeftPath"));
        auto* rightEdit = win.findChild<QComboBox*>(QStringLiteral("textRightPath"));
        QVERIFY(leftEdit != nullptr && rightEdit != nullptr);
        leftEdit->setEditText(leftFile);
        rightEdit->setEditText(rightFile);

        const QString scriptOut = temp.filePath(QStringLiteral("exported_session.txt"));
        QVERIFY2(win.exportCurrentSessionScript(scriptOut, &err), qPrintable(err));
        QFile f(scriptOut);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString content = QString::fromUtf8(f.readAll());
        QVERIFY(content.contains(QStringLiteral("text-report")));
        QVERIFY(content.contains(QFileInfo(leftFile).fileName()));
    }

    // Clean up sandbox preferences
    apptheme::resetCustomShortcuts();
    apptheme::resetDiffColors();
    apptheme::setMode(apptheme::Mode::Light);
    apptheme::setMonoFontSize(10);
    formatregistry::reset();
    externalconverter::reset();
    sessiondefaults::clearAllDefaults();
    PreferencesBus::instance().notifyAllChanged();
}

void WindowTests::englishUiZeroCjkAndSurfaceAudit()
{
    QTemporaryDir isoDir;
    QVERIFY(isoDir.isValid());
    const QString prevPortable = settingsstore::portableConfigPath();
    settingsstore::setPortableConfigPath(isoDir.filePath(QStringLiteral("en_audit.ini")));

    i18n::ensureResourcesInitialized();
    QTranslator enTranslator;
    QVERIFY2(enTranslator.load(QStringLiteral(":/i18n/compare_en_US.qm")),
             "Embedded :/i18n/compare_en_US.qm failed to load");
    qApp->installTranslator(&enTranslator);
    i18n::setActiveLanguage(QStringLiteral("en_US"));
    apptheme::applyApplicationStyle(*qApp);

    auto restoreZh = qScopeGuard([&enTranslator, prevPortable]() {
        qApp->removeTranslator(&enTranslator);
        i18n::setActiveLanguage(QStringLiteral("zh_CN"));
        settingsstore::setPortableConfigPath(prevPortable);
        settingsstore::writeLanguage(QStringLiteral("zh_CN"));
        apptheme::applyApplicationStyle(*qApp);
    });

    const QRegularExpression cjkRe(QStringLiteral("[\\x{4E00}-\\x{9FFF}]"));
    auto collectCjkLeaks = [&cjkRe](QWidget* root) -> QStringList {
        QStringList leaks;
        if (!root) return leaks;
        auto checkText = [&](const QString& where, const QString& val) {
            const QString t = val.trimmed();
            if (t.isEmpty() || t == QStringLiteral("简体中文")) return;
            if (cjkRe.match(t).hasMatch()) {
                leaks.append(where + QStringLiteral(": ") + t.left(60));
            }
        };
        checkText(QStringLiteral("windowTitle"), root->windowTitle());
        for (QLabel* lbl : root->findChildren<QLabel*>()) {
            if (lbl->isVisible()) checkText(QStringLiteral("QLabel#") + lbl->objectName(), lbl->text());
        }
        for (QAbstractButton* btn : root->findChildren<QAbstractButton*>()) {
            if (btn->isVisible()) checkText(QStringLiteral("Button#") + btn->objectName(), btn->text());
        }
        for (QTabBar* tb : root->findChildren<QTabBar*>()) {
            if (!tb->isVisible()) continue;
            for (int i = 0; i < tb->count(); ++i) {
                checkText(QStringLiteral("Tab#") + tb->objectName(), tb->tabText(i));
            }
        }
        for (QComboBox* cb : root->findChildren<QComboBox*>()) {
            if (!cb->isVisible()) continue;
            for (int i = 0; i < cb->count(); ++i) {
                checkText(QStringLiteral("Combo#") + cb->objectName(), cb->itemText(i));
            }
        }
        for (QListWidget* lw : root->findChildren<QListWidget*>()) {
            if (!lw->isVisible()) continue;
            for (int i = 0; i < lw->count(); ++i) {
                if (QListWidgetItem* it = lw->item(i)) {
                    checkText(QStringLiteral("List#") + lw->objectName(), it->text());
                }
            }
        }
        return leaks;
    };

    // 1. CompareWindow Home + core workflows in en_US
    CompareWindow win;
    win.resize(1360, 840);
    win.show();
    QCoreApplication::processEvents();
    const QStringList homeLeaks = collectCjkLeaks(&win);
    QVERIFY2(homeLeaks.isEmpty(), qPrintable(QStringLiteral("CJK leaks in en_US Home:\n") + homeLeaks.join(QLatin1Char('\n'))));
    const auto homeAudit = bfctest::auditWidgetTree(&win);
    QVERIFY2(homeAudit.ok(), qPrintable(homeAudit.summary()));

    for (const QString& wf : {QStringLiteral("text"), QStringLiteral("folder"), QStringLiteral("table"), QStringLiteral("binary")}) {
        win.launchWorkflow(wf);
        QCoreApplication::processEvents();
        const QStringList wfLeaks = collectCjkLeaks(&win);
        QVERIFY2(wfLeaks.isEmpty(), qPrintable(QStringLiteral("CJK leaks in en_US ") + wf + QStringLiteral(":\n") + wfLeaks.join(QLatin1Char('\n'))));
    }

    // 2. SettingsDialog (ALL tabs) + language selector check in en_US
    SettingsDialog dlg(&win);
    dlg.resize(1040, 620);
    dlg.show();
    QCoreApplication::processEvents();
    auto* langCombo = dlg.findChild<QComboBox*>(QStringLiteral("settingsLanguageMode"));
    QVERIFY(langCombo != nullptr);
    QCOMPARE(langCombo->count(), 3);
    QCOMPARE(langCombo->itemData(0).toString(), QStringLiteral("auto"));
    QCOMPARE(langCombo->itemData(1).toString(), QStringLiteral("zh_CN"));
    QCOMPARE(langCombo->itemData(2).toString(), QStringLiteral("en_US"));
    QCOMPARE(langCombo->itemText(1), QStringLiteral("简体中文"));
    QCOMPARE(langCombo->itemText(2), QStringLiteral("English"));

    auto* navList = dlg.findChild<QListWidget*>(QStringLiteral("settingsNav"));
    QVERIFY(navList != nullptr && navList->count() >= 6);
    for (int i = 0; i < navList->count(); ++i) {
        navList->setCurrentRow(i);
        QCoreApplication::processEvents();
        const QStringList tabLeaks = collectCjkLeaks(&dlg);
        QVERIFY2(tabLeaks.isEmpty(),
                 qPrintable(QStringLiteral("CJK leaks in en_US Settings tab %1:\n").arg(i)
                            + tabLeaks.join(QLatin1Char('\n'))));
        const auto tabAudit = bfctest::auditWidgetTree(&dlg);
        QVERIFY2(tabAudit.ok(),
                 qPrintable(QStringLiteral("en_US Settings tab %1 audit:\n").arg(i)
                            + tabAudit.summary()));
    }

    // 3. HelpDialog (ALL 4 volumes / 22 topics) in en_US — zero CJK & clean audit
    HelpDialog helpDlg(QStringLiteral("quick_start"), nullptr);
    helpDlg.show();
    QCoreApplication::processEvents();
    QCOMPARE(helpDlg.volumeCount(), 4);
    QCOMPARE(helpDlg.topicCount(), 22);
    const QStringList helpChromeLeaks = collectCjkLeaks(&helpDlg);
    QVERIFY2(helpChromeLeaks.isEmpty(),
             qPrintable(QStringLiteral("CJK leaks in en_US HelpDialog chrome:\n")
                        + helpChromeLeaks.join(QLatin1Char('\n'))));
    auto* helpBrowser = helpDlg.findChild<QTextBrowser*>(QStringLiteral("helpContentBrowser"));
    QVERIFY(helpBrowser != nullptr);
    for (int i = 0; i < helpDlg.topicCount(); ++i) {
        helpDlg.navigateTo(i);
        const QString plain = helpBrowser->toPlainText();
        QVERIFY2(!plain.trimmed().isEmpty(),
                 qPrintable(QStringLiteral("Empty en_US topic #%1: %2").arg(i).arg(helpDlg.currentTopicId())));
        QVERIFY2(!cjkRe.match(plain).hasMatch(),
                 qPrintable(QStringLiteral("CJK leak in en_US help topic %1").arg(helpDlg.currentTopicId())));
    }
    const QString enInfo = HelpDialog::softwareInformationText();
    QVERIFY2(!cjkRe.match(enInfo).hasMatch(), qPrintable(enInfo));
    QVERIFY(enInfo.contains(QStringLiteral("Li Hao")));
    QVERIFY(enInfo.contains(QStringLiteral("https://github.com/LH888-max/Compare")));
    const auto enHelpAudit = bfctest::auditWidgetTree(&helpDlg);
    QVERIFY2(enHelpAudit.ok(), qPrintable(enHelpAudit.summary()));
    helpDlg.close();
}
