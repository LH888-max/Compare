#include "archivecomparepage.h"
#include "bfc_ui_test_support.h"
#include "comparewindow.h"
#include "executablecomparepage.h"
#include "foldercomparepage.h"
#include "foldermergepage.h"
#include "imagecomparepage.h"
#include "mediacomparepage.h"
#include "registrycomparepage.h"
#include "responsivecommandbar.h"
#include "tablecomparepage.h"
#include "textcomparepage.h"
#include "textmergepage.h"
#include "workflowux.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPixmap>
#include <QShortcut>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTabBar>
#include <QTest>
#include <QToolBar>
#include <QToolButton>
#include <QWidget>

namespace {

struct Workflow {
    QString name;
    QWidget* window;
    QString barName;
    QString essentialButtonName;
    QStringList pathNames;
    QStringList browseNames;
    QStringList focusNames;
    QString exportName;
    QString failureSlot;
};

bool hasKeyBinding(QWidget* window, int key)
{
    const QKeySequence sequence(key);
    for (QShortcut* shortcut : window->findChildren<QShortcut*>()) {
        if (shortcut->key() == sequence) {
            return true;
        }
    }
    for (QAction* action : window->findChildren<QAction*>()) {
        if (action->shortcut() == sequence) {
            return true;
        }
    }
    for (QAbstractButton* button : window->findChildren<QAbstractButton*>()) {
        if (button->shortcut() == sequence) {
            return true;
        }
    }
    return false;
}

QWidget* nextFocus(QWidget* widget)
{
    QWidget* next = widget->nextInFocusChain();
    QComboBox* combo = qobject_cast<QComboBox*>(widget);
    if (combo && combo->lineEdit() && next == combo->lineEdit()) {
        next = next->nextInFocusChain();
    }
    return next;
}

QString expectedResponsiveMode(ResponsiveCommandBar* bar, int logicalWidth)
{
    const int configuredWideWidth = bar->property("responsiveWideWidth").toInt();
    const int configuredCompactWidth = bar->property("responsiveCompactWidth").toInt();
    const int wideWidth = configuredWideWidth > 0 ? configuredWideWidth : 1200;
    const int compactWidth = configuredCompactWidth > 0 ? configuredCompactWidth : 960;
    return logicalWidth >= wideWidth
        ? QStringLiteral("wide")
        : logicalWidth >= compactWidth
            ? QStringLiteral("compact")
            : QStringLiteral("overflow");
}

void fitChildren(ResponsiveCommandBar* bar)
{
    const QList<QWidget*> children = bar->findChildren<QWidget*>(
        QString(), Qt::FindDirectChildrenOnly);
    QList<QWidget*> visible;
    for (QWidget* child : children) {
        if (!child->isVisible()) {
            continue;
        }
        QVERIFY2(bar->rect().contains(child->geometry()),
                 qPrintable(child->objectName() + QStringLiteral(" exceeds command bar bounds")));
        for (QWidget* earlier : visible) {
            QVERIFY2(!child->geometry().intersects(earlier->geometry()),
                     qPrintable(child->objectName() + QStringLiteral(" overlaps ")
                                + earlier->objectName()));
        }
        visible.append(child);

        QAbstractButton* button = qobject_cast<QAbstractButton*>(child);
        if (button && !button->text().isEmpty()) {
            const int textWidth = button->fontMetrics().horizontalAdvance(button->text());
            QVERIFY2(textWidth + 8 <= button->width(),
                     qPrintable(button->objectName() + QStringLiteral(" clips its label")));
        }
    }
}

QRect mappedRect(QWidget* widget, QWidget* ancestor)
{
    return QRect(widget->mapTo(ancestor, QPoint(0, 0)), widget->size());
}

void childOwnership(const Workflow& workflow)
{
    if (workflow.name == QLatin1String("binary")) {
        return;
    }
    QLayout* rootLayout = workflow.window->layout();
    QVERIFY2(rootLayout != 0,
             qPrintable(workflow.name + QStringLiteral(" root layout missing")));
    for (QWidget* child : workflow.window->findChildren<QWidget*>(
             QString(), Qt::FindDirectChildrenOnly)) {
        if (!child->isVisible()) {
            continue;
        }
        const bool managed = rootLayout->indexOf(child) >= 0
            || rootLayout->menuBar() == child;
        QVERIFY2(managed,
                 qPrintable(workflow.name + QStringLiteral(" visible direct child is unmanaged: ")
                            + child->objectName()));
    }
}

void checkHeader(const Workflow& workflow)
{
    QMenuBar* menuBar = workflow.window->findChild<QMenuBar*>(
        QStringLiteral("sessionMenuBar"));
    QTabBar* tabs = workflow.window->findChild<QTabBar*>(
        QStringLiteral("sessionTabs"));
    QWidget* header = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionHeader"));
    QWidget* pathBar = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionPathBar"));
    QWidget* commandRow = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionCommandRow"));
    QWidget* advancedRow = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionAdvancedRow"));
    QWidget* content = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionContent"));
    QWidget* statusBar = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionStatusBar"));

    QVERIFY2(menuBar != 0, qPrintable(workflow.name + QStringLiteral(" menu bar missing")));
    QVERIFY2(tabs != 0, qPrintable(workflow.name + QStringLiteral(" session title missing")));
    QVERIFY2(header != 0, qPrintable(workflow.name + QStringLiteral(" session header missing")));
    QVERIFY2(pathBar != 0, qPrintable(workflow.name + QStringLiteral(" path row missing")));
    QVERIFY2(commandRow != 0, qPrintable(workflow.name + QStringLiteral(" command row missing")));
    QVERIFY2(advancedRow != 0, qPrintable(workflow.name + QStringLiteral(" advanced row missing")));
    QVERIFY2(content != 0, qPrintable(workflow.name + QStringLiteral(" content area missing")));
    QVERIFY2(statusBar != 0, qPrintable(workflow.name + QStringLiteral(" status bar missing")));

    QCOMPARE(header->property("compareShellSection").toString(), QStringLiteral("header"));
    QCOMPARE(commandRow->property("compareShellSection").toString(), QStringLiteral("command"));
    QCOMPARE(pathBar->property("compareShellSection").toString(), QStringLiteral("path"));
    QCOMPARE(pathBar->property("compareShellContainer").toString(),
             QStringLiteral("paneHeader"));
    QCOMPARE(content->property("compareShellSection").toString(), QStringLiteral("content"));
    QCOMPARE(statusBar->property("compareShellSection").toString(), QStringLiteral("status"));
    QWidget* shellPage = workflow.window->property("compareShellPage").toBool()
        ? workflow.window
        : workflow.window->findChild<QWidget*>(workflow.name + QStringLiteral("WorkflowPage"));
    if (auto* ownedShell = dynamic_cast<workflowux::CompareShell*>(
            workflow.window->findChild<QWidget*>(QStringLiteral("compareSessionShell")))) {
        shellPage = ownedShell;
    }
    QVERIFY2(shellPage != 0,
             qPrintable(workflow.name + QStringLiteral(" shared shell page missing")));
    if (dynamic_cast<workflowux::CompareShell*>(shellPage)) {
        QVERIFY(shellPage->layout());
        QCOMPARE(header->parentWidget(), shellPage);
        QCOMPARE(content->parentWidget(), shellPage);
        QCOMPARE(statusBar->parentWidget(), shellPage);
    } else {
        QVERIFY2(shellPage->layout() != 0
                     && shellPage->layout()->property("compareShellLayout").toBool(),
                 qPrintable(workflow.name + QStringLiteral(" shared shell layout contract missing")));
    }

    const QList<QWidget*> pathFields = workflow.window->findChildren<QWidget*>();
    int taggedPathFields = 0;
    int taggedPathBrowses = 0;
    for (QWidget* field : pathFields) {
        if (field->property("compareShellRole").toString() == QLatin1String("pathField")) {
            ++taggedPathFields;
        } else if (field->property("compareShellRole").toString()
                   == QLatin1String("pathBrowse")) {
            ++taggedPathBrowses;
        }
    }
    QVERIFY2(taggedPathFields >= workflow.pathNames.size(),
             qPrintable(workflow.name + QStringLiteral(" shared path field contract missing")));
    QVERIFY2(taggedPathBrowses >= workflow.browseNames.size(),
             qPrintable(workflow.name + QStringLiteral(" shared browse contract missing")));

    const QStringList expectedMenus = {
        QString::fromUtf8("会话"), QString::fromUtf8("文件"),
        QString::fromUtf8("编辑"), QString::fromUtf8("搜索"),
        QString::fromUtf8("视图"), QString::fromUtf8("工具"),
        QString::fromUtf8("帮助")
    };
    QCOMPARE(menuBar->actions().size(), expectedMenus.size());
    for (int index = 0; index < expectedMenus.size(); ++index) {
        QVERIFY2(menuBar->actions().at(index)->text().startsWith(expectedMenus.at(index)),
                 qPrintable(workflow.name + QStringLiteral(" menu order mismatch at ")
                            + QString::number(index)));
    }

    QString expectedTitle;
    if (workflow.name == QLatin1String("binary")) expectedTitle = QString::fromUtf8("二进制比较");
    else if (workflow.name == QLatin1String("folder")) expectedTitle = QString::fromUtf8("递归文件夹比较");
    else if (workflow.name == QLatin1String("text")) expectedTitle = QString::fromUtf8("文本比较");
    else if (workflow.name == QLatin1String("merge")) expectedTitle = QString::fromUtf8("三方文本合并");
    else if (workflow.name == QLatin1String("foldermerge")) expectedTitle = QString::fromUtf8("三方文件夹合并");
    else if (workflow.name == QLatin1String("image")) expectedTitle = QString::fromUtf8("图像像素比较");
    else if (workflow.name == QLatin1String("archive")) expectedTitle = QString::fromUtf8("压缩包比较 (ZIP/TAR/GZ/7z/RAR)");
    else if (workflow.name == QLatin1String("table")) expectedTitle = QString::fromUtf8("CSV / TSV / HTML / XLSX 表格比较");
    else if (workflow.name == QLatin1String("executable")) expectedTitle = QString::fromUtf8("Windows 可执行文件版本信息比较");
    else if (workflow.name == QLatin1String("media")) expectedTitle = QString::fromUtf8("媒体标签比较");
    else if (workflow.name == QLatin1String("registry")) expectedTitle = QString::fromUtf8("注册表导出比较");
    QCOMPARE(tabs->count(), 1);
    QCOMPARE(tabs->tabText(0), expectedTitle);
    QVERIFY2(tabs->isVisible(), qPrintable(workflow.name + QStringLiteral(" session title hidden")));
    QVERIFY2(commandRow->isVisible(),
             qPrintable(workflow.name + QStringLiteral(" command row hidden")));
    QVERIFY2(pathBar->isVisible(),
             qPrintable(workflow.name + QStringLiteral(" path row hidden")));
    QVERIFY2(content->isVisible(),
             qPrintable(workflow.name + QStringLiteral(" content area hidden")));
    QVERIFY2(statusBar->isVisible(), qPrintable(workflow.name + QStringLiteral(" status bar hidden")));
    QVERIFY2(statusBar->height() <= 28,
             qPrintable(workflow.name + QStringLiteral(" status bar is not compact")));
    QVERIFY2(!advancedRow->isVisible(),
             qPrintable(workflow.name + QStringLiteral(" advanced row should default collapsed")));
    QVERIFY2(header->height() > 0,
             qPrintable(workflow.name + QStringLiteral(" header has no height")));
    QVERIFY2(content->height() > header->height(),
             qPrintable(workflow.name + QStringLiteral(" content should dominate header")));

    const int pathTop = pathBar->mapTo(header, QPoint(0, 0)).y();
    const int commandTop = commandRow->mapTo(header, QPoint(0, 0)).y();
    QVERIFY2(commandTop <= pathTop,
             qPrintable(workflow.name + QStringLiteral(" commands should stay above paths")));

    const int tabsTop = tabs->mapTo(workflow.window, QPoint(0, 0)).y();
    const int globalPathTop = pathBar->mapTo(workflow.window, QPoint(0, 0)).y();
    const int globalCommandTop = commandRow->mapTo(workflow.window, QPoint(0, 0)).y();
    const int contentTop = content->mapTo(workflow.window, QPoint(0, 0)).y();
    const int statusTop = statusBar->mapTo(workflow.window, QPoint(0, 0)).y();
    if (workflow.name == QLatin1String("binary")) {
        QWidget* titleBar = workflow.window->findChild<QWidget*>(QStringLiteral("mainTitleBar"));
        QVERIFY2(titleBar != 0 && titleBar->isVisible(),
                 "CompareWindow mainTitleBar should be visible");
        QCOMPARE(titleBar->height(), 42);
        QVERIFY2(!menuBar->isVisible(),
                 "CompareWindow classic menu bar should stay collapsed by default");
        QVERIFY2(workflow.window->findChild<QToolBar*>(QStringLiteral("mainToolBar")) == 0,
                 "CompareWindow legacy mainToolBar should be removed");
    } else {
        const int menuTop = menuBar->mapTo(workflow.window, QPoint(0, 0)).y();
        QVERIFY2(menuTop <= tabsTop,
                 qPrintable(workflow.name + QStringLiteral(" menu should stay above session title")));
    }
    QVERIFY2(tabsTop + tabs->height() <= globalCommandTop,
             qPrintable(workflow.name + QStringLiteral(" session title should stay above commands")));
    QVERIFY2(globalCommandTop + commandRow->height() <= globalPathTop,
             qPrintable(workflow.name + QStringLiteral(" commands should stay above paths at ")
                        + QString::number(workflow.window->width()) + QLatin1Char('x')
                        + QString::number(workflow.window->height())
                        + QStringLiteral(" cmdTop=") + QString::number(globalCommandTop)
                        + QStringLiteral(" cmdH=") + QString::number(commandRow->height())
                        + QStringLiteral(" pathTop=") + QString::number(globalPathTop)
                        + QStringLiteral(" cmdHint=") + QString::number(commandRow->sizeHint().height())));
    QVERIFY2(globalPathTop + pathBar->height() <= contentTop,
             qPrintable(workflow.name + QStringLiteral(" paths should stay above content")));
    QVERIFY2(contentTop + content->height() <= statusTop,
             qPrintable(workflow.name + QStringLiteral(" content should stay above status")));

    const QList<QPair<QString, QWidget*> > sections = {
        {QStringLiteral("command"), commandRow},
        {QStringLiteral("path"), pathBar},
        {QStringLiteral("content"), content},
        {QStringLiteral("status"), statusBar}
    };
    for (int index = 0; index < sections.size(); ++index) {
        const QRect current = mappedRect(sections.at(index).second, workflow.window);
        QVERIFY2(current.width() > 0 && current.height() > 0,
                 qPrintable(workflow.name + QLatin1Char(' ') + sections.at(index).first
                            + QStringLiteral(" section has no geometry")));
        for (int earlier = 0; earlier < index; ++earlier) {
            const QRect previous = mappedRect(sections.at(earlier).second, workflow.window);
            QVERIFY2(!current.intersects(previous),
                     qPrintable(workflow.name + QLatin1Char(' ') + sections.at(index).first
                                + QStringLiteral(" overlaps ") + sections.at(earlier).first));
        }
    }
    childOwnership(workflow);
}

QJsonObject rectObject(QWidget* widget)
{
    QJsonObject object;
    if (!widget) {
        return object;
    }
    const QRect geometry = widget->geometry();
    object.insert(QStringLiteral("x"), geometry.x());
    object.insert(QStringLiteral("y"), geometry.y());
    object.insert(QStringLiteral("width"), geometry.width());
    object.insert(QStringLiteral("height"), geometry.height());
    object.insert(QStringLiteral("visible"), widget->isVisible());
    return object;
}

void writeSessionEvidence(const Workflow& workflow)
{
    const QString evidencePath = qEnvironmentVariable("BFC_SESSION_EVIDENCE_DIR");
    if (evidencePath.isEmpty()) {
        return;
    }
    QDir evidenceDir(evidencePath);
    if (!evidenceDir.exists() && !evidenceDir.mkpath(QStringLiteral("."))) {
        QFAIL(qPrintable(QStringLiteral("could not create evidence directory ")
                         + evidencePath));
    }

    const qreal devicePixelRatio = workflow.window->devicePixelRatioF();
    const QString expectedRatioText = qEnvironmentVariable(
        "BFC_EXPECTED_DEVICE_PIXEL_RATIO");
    if (!expectedRatioText.isEmpty()) {
        bool ok = false;
        const qreal expectedRatio = expectedRatioText.toDouble(&ok);
        QVERIFY2(ok, "BFC_EXPECTED_DEVICE_PIXEL_RATIO is not numeric");
        QVERIFY2(qAbs(devicePixelRatio - expectedRatio) < 0.01,
                 qPrintable(QStringLiteral("unexpected device pixel ratio: actual=%1 expected=%2")
                                .arg(devicePixelRatio).arg(expectedRatio)));
    }

    const QPixmap capture = workflow.window->grab();
    const QString pngPath = evidenceDir.filePath(workflow.name + QStringLiteral(".png"));
    QVERIFY2(capture.save(pngPath),
             qPrintable(workflow.name + QStringLiteral(" screenshot save failed")));

    QWidget* header = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionHeader"));
    QWidget* pathBar = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionPathBar"));
    QWidget* commandRow = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionCommandRow"));
    QWidget* advancedRow = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionAdvancedRow"));
    QWidget* content = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionContent"));
    QWidget* menuBar = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionMenuBar"));
    QWidget* tabs = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionTabs"));
    QWidget* statusBar = workflow.window->findChild<QWidget*>(
        QStringLiteral("sessionStatusBar"));

    QJsonObject evidence;
    evidence.insert(QStringLiteral("workflow"), workflow.name);
    evidence.insert(QStringLiteral("devicePixelRatio"), devicePixelRatio);
    evidence.insert(QStringLiteral("capturePixelWidth"), capture.width());
    evidence.insert(QStringLiteral("capturePixelHeight"), capture.height());
    evidence.insert(QStringLiteral("window"), rectObject(workflow.window));
    evidence.insert(QStringLiteral("sessionHeader"), rectObject(header));
    evidence.insert(QStringLiteral("sessionPathBar"), rectObject(pathBar));
    evidence.insert(QStringLiteral("sessionCommandRow"), rectObject(commandRow));
    evidence.insert(QStringLiteral("sessionAdvancedRow"), rectObject(advancedRow));
    evidence.insert(QStringLiteral("sessionContent"), rectObject(content));
    evidence.insert(QStringLiteral("sessionMenuBar"), rectObject(menuBar));
    evidence.insert(QStringLiteral("sessionTabs"), rectObject(tabs));
    evidence.insert(QStringLiteral("sessionStatusBar"), rectObject(statusBar));
    if (header && content && workflow.window->height() > 0) {
        evidence.insert(QStringLiteral("headerWindowRatio"),
                        double(header->height()) / double(workflow.window->height()));
        evidence.insert(QStringLiteral("contentWindowRatio"),
                        double(content->height()) / double(workflow.window->height()));
    }

    QFile file(evidenceDir.filePath(workflow.name + QStringLiteral(".json")));
    QVERIFY2(file.open(QIODevice::WriteOnly),
             qPrintable(workflow.name + QStringLiteral(" evidence json open failed")));
    file.write(QJsonDocument(evidence).toJson(QJsonDocument::Indented));
}

void writeWorkflowEvidence(const QStringList& workflowIds)
{
    const QString evidencePath = qEnvironmentVariable("BFC_SESSION_EVIDENCE_DIR");
    if (evidencePath.isEmpty()) {
        return;
    }
    QDir evidenceDir(evidencePath);
    for (const QString& workflowId : workflowIds) {
        CompareWindow window;
        window.resize(1200, 720);
        window.launchWorkflow(workflowId);
        window.show();
        QVERIFY(QTest::qWaitFor([&window]() { return window.isVisible(); }, 1000));
        QApplication::processEvents();

        QVERIFY2(window.grab().save(evidenceDir.filePath(
                     QStringLiteral("embedded_shell_") + workflowId
                     + QStringLiteral(".png"))),
                 qPrintable(workflowId + QStringLiteral(" shell screenshot save failed")));

        QWidget* page = window.findChild<QWidget*>(
            workflowId + QStringLiteral("WorkflowPage"));
        QVERIFY2(page != 0,
                 qPrintable(workflowId + QStringLiteral(" embedded page missing")));
        Workflow pageWorkflow = {};
        pageWorkflow.name = QStringLiteral("embedded_page_") + workflowId;
        pageWorkflow.window = page;
        writeSessionEvidence(pageWorkflow);
        window.hide();
    }
}

}

class ResponsiveCommandsTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void shellSlots();
    void keyboardAccess();
    void embeddedShellsFitSizes();

private:
    bfctest::ScopedSettingsSandbox sandbox_;
};

void ResponsiveCommandsTests::initTestCase()
{
    QVERIFY(sandbox_.isValid());
    bfctest::BfcUiTestApp::applyProductionStyle(*qApp, false);
}

void ResponsiveCommandsTests::shellSlots()
{
    const QList<workflowux::ShellAction> actionSlots =
        workflowux::shellSlots();
    QCOMPARE(actionSlots.size(), 9);
    QStringList names;
    for (const workflowux::ShellAction& actionSlot : actionSlots) {
        QVERIFY(!actionSlot.stableName.isEmpty());
        QVERIFY(!actionSlot.displayText.isEmpty());
        QCOMPARE(actionSlot.owner, QStringLiteral("CompareShell"));
        QVERIFY(!actionSlot.pageSpecific);
        QVERIFY(!names.contains(actionSlot.stableName));
        names.append(actionSlot.stableName);
    }
    QCOMPARE(names.at(0), QStringLiteral("home"));
    QCOMPARE(names.at(1), QStringLiteral("sessions"));
    QCOMPARE(names.at(5), QStringLiteral("previousDifference"));
    QCOMPARE(names.at(6), QStringLiteral("nextDifference"));
    QCOMPARE(names.at(8), QStringLiteral("reload"));
    QCOMPARE(actionSlots.at(5).shortcut, QStringLiteral("F7"));
    QCOMPARE(actionSlots.at(6).shortcut, QStringLiteral("F8"));
    QCOMPARE(actionSlots.at(8).shortcut, QStringLiteral("F5"));

    const QStringList expectedNames = {
        QStringLiteral("all"), QStringLiteral("differences"),
        QStringLiteral("same"), QStringLiteral("previousDifference"),
        QStringLiteral("nextDifference"), QStringLiteral("swap"),
        QStringLiteral("reload")
    };
    for (const QString& name : expectedNames) {
        bool found = false;
        for (const workflowux::ShellAction& actionSlot : actionSlots) {
            found = found || actionSlot.stableName == name;
        }
        QVERIFY(found);
    }
}

void ResponsiveCommandsTests::keyboardAccess()
{
    CompareWindow* binary = new CompareWindow;
    binary->launchWorkflow(QStringLiteral("binary"));
    QList<Workflow> workflows = {
        {QStringLiteral("binary"), binary, QStringLiteral("binaryCommandBar"),
         QStringLiteral("parameterToggle"),
         {QStringLiteral("binaryLeftPath"), QStringLiteral("binaryRightPath")},
         {QStringLiteral("binaryLeftBrowse"), QStringLiteral("binaryRightBrowse")},
          {QStringLiteral("binaryLeftPath"), QStringLiteral("binaryLeftBrowse"),
           QStringLiteral("binaryRightPath"), QStringLiteral("binaryRightBrowse"),
           QStringLiteral("parameterToggle")}, QString(), QString()},
        {QStringLiteral("folder"), new FolderComparePage, QStringLiteral("folderCommandBar"),
         QStringLiteral("folderStartButton"),
         {QStringLiteral("folderLeftPath"), QStringLiteral("folderRightPath")},
         {QStringLiteral("folderLeftBrowse"), QStringLiteral("folderRightBrowse")},
         {QStringLiteral("folderLeftPath"), QStringLiteral("folderLeftBrowse"),
          QStringLiteral("folderRightPath"), QStringLiteral("folderRightBrowse"),
          QStringLiteral("folderStartButton")}, QStringLiteral("folderExportButton"),
         QStringLiteral("comparisonFailed")},
        {QStringLiteral("text"), new TextComparePage(QString(), QString()),
         QStringLiteral("textCommandBar"), QStringLiteral("textStartButton"),
         {QStringLiteral("textLeftPath"), QStringLiteral("textRightPath")},
         {QStringLiteral("textLeftBrowse"), QStringLiteral("textRightBrowse")},
         {QStringLiteral("textLeftPath"), QStringLiteral("textLeftBrowse"),
          QStringLiteral("textRightPath"), QStringLiteral("textRightBrowse"),
          QStringLiteral("textStartButton")}, QStringLiteral("textExportButton"),
         QStringLiteral("comparisonFailed")},
        {QStringLiteral("merge"), new TextMergePage(QString(), QString(), QString()),
         QStringLiteral("mergeCommandBar"), QStringLiteral("mergeButton"),
         {QStringLiteral("leftPathEdit"), QStringLiteral("basePathEdit"),
          QStringLiteral("rightPathEdit")},
         {QStringLiteral("mergeLeftBrowse"), QStringLiteral("mergeBaseBrowse"),
          QStringLiteral("mergeRightBrowse")},
         {QStringLiteral("leftPathEdit"), QStringLiteral("mergeLeftBrowse"),
          QStringLiteral("basePathEdit"), QStringLiteral("mergeBaseBrowse"),
          QStringLiteral("rightPathEdit"), QStringLiteral("mergeRightBrowse"),
           QStringLiteral("mergeButton")}, QStringLiteral("mergeSaveButton"), QString()},
        {QStringLiteral("foldermerge"), new FolderMergePage(QString(), QString(), QString()),
         QStringLiteral("folderMergeCommandBar"), QStringLiteral("folderMergeAnalyze"),
         {QStringLiteral("folderMergeLeftPath"), QStringLiteral("folderMergeBasePath"),
          QStringLiteral("folderMergeRightPath"), QStringLiteral("folderMergeOutputPath")},
         {QStringLiteral("folderMergeLeftBrowse"), QStringLiteral("folderMergeBaseBrowse"),
          QStringLiteral("folderMergeRightBrowse"), QStringLiteral("folderMergeOutputBrowse")},
         {QStringLiteral("folderMergeLeftPath"), QStringLiteral("folderMergeLeftBrowse"),
          QStringLiteral("folderMergeBasePath"), QStringLiteral("folderMergeBaseBrowse"),
          QStringLiteral("folderMergeRightPath"), QStringLiteral("folderMergeRightBrowse"),
          QStringLiteral("folderMergeOutputPath"), QStringLiteral("folderMergeOutputBrowse"),
          QStringLiteral("folderMergeAnalyze")}, QString(), QString()},
        {QStringLiteral("image"), new ImageComparePage(QString(), QString()),
         QStringLiteral("imageCommandBar"), QStringLiteral("imageStartButton"),
         {QStringLiteral("imageLeftPath"), QStringLiteral("imageRightPath")},
         {QStringLiteral("imageLeftBrowse"), QStringLiteral("imageRightBrowse")},
          {QStringLiteral("imageLeftPath"), QStringLiteral("imageLeftBrowse"),
           QStringLiteral("imageRightPath"), QStringLiteral("imageRightBrowse"),
           QStringLiteral("imageDifferenceMode"), QStringLiteral("imageAdvancedToggle"),
           QStringLiteral("imageSwap"), QStringLiteral("imageStartButton")},
          QStringLiteral("imageSaveDifference"),
          QStringLiteral("comparisonFailed")},
        {QStringLiteral("archive"), new ArchiveComparePage(QString(), QString()),
         QStringLiteral("archiveCommandBar"), QStringLiteral("archiveStartButton"),
         {QStringLiteral("archiveLeftPath"), QStringLiteral("archiveRightPath")},
         {QStringLiteral("archiveLeftBrowse"), QStringLiteral("archiveRightBrowse")},
         {QStringLiteral("archiveLeftPath"), QStringLiteral("archiveLeftBrowse"),
          QStringLiteral("archiveRightPath"), QStringLiteral("archiveRightBrowse"),
          QStringLiteral("archiveAll"), QStringLiteral("archiveDiffs"),
          QStringLiteral("archiveSame"), QStringLiteral("archiveSwap"),
          QStringLiteral("archiveAdvancedToggle"), QStringLiteral("archiveStartButton")},
         QStringLiteral("archiveExportButton"),
         QStringLiteral("comparisonFailed")},
        {QStringLiteral("table"), new TableComparePage(QString(), QString()),
         QStringLiteral("tableCommandBar"), QStringLiteral("tableStartButton"),
         {QStringLiteral("tableLeftPath"), QStringLiteral("tableRightPath")},
         {QStringLiteral("tableLeftBrowse"), QStringLiteral("tableRightBrowse")},
         {QStringLiteral("tableLeftPath"), QStringLiteral("tableLeftBrowse"),
          QStringLiteral("tableRightPath"), QStringLiteral("tableRightBrowse"),
          QStringLiteral("tableXlsxSheet"), QStringLiteral("tableRightSheet"),
          QStringLiteral("tableStartButton")},
         QStringLiteral("tableExportButton"),
         QStringLiteral("comparisonFailed")},
         {QStringLiteral("executable"), new ExecutableComparePage(QString(), QString()),
         QStringLiteral("executableCommandBar"), QStringLiteral("executableStartButton"),
         {QStringLiteral("executableLeftPath"), QStringLiteral("executableRightPath")},
         {QStringLiteral("executableLeftBrowse"), QStringLiteral("executableRightBrowse")},
         {QStringLiteral("executableLeftPath"), QStringLiteral("executableLeftBrowse"),
          QStringLiteral("executableRightPath"), QStringLiteral("executableRightBrowse"),
          QStringLiteral("executableAll"), QStringLiteral("executableDiffs"),
          QStringLiteral("executableSwap"), QStringLiteral("executableStartButton")},
         QStringLiteral("executableExportButton"),
         QStringLiteral("comparisonFailed")},
        {QStringLiteral("media"), new MediaComparePage(QString(), QString()),
         QStringLiteral("mediaCommandBar"), QStringLiteral("mediaStartButton"),
         {QStringLiteral("mediaLeftPath"), QStringLiteral("mediaRightPath")},
         {QStringLiteral("mediaLeftBrowse"), QStringLiteral("mediaRightBrowse")},
         {QStringLiteral("mediaLeftPath"), QStringLiteral("mediaLeftBrowse"),
          QStringLiteral("mediaRightPath"), QStringLiteral("mediaRightBrowse"),
          QStringLiteral("mediaAll"), QStringLiteral("mediaDiffs"),
          QStringLiteral("mediaSwap"), QStringLiteral("mediaStartButton")},
         QStringLiteral("mediaExportButton"),
         QStringLiteral("comparisonFailed")},
        {QStringLiteral("registry"), new RegistryComparePage,
         QStringLiteral("registryCommandBar"), QStringLiteral("registryStartButton"),
         {QStringLiteral("registryLeftPath"), QStringLiteral("registryRightPath")},
         {QStringLiteral("registryLeftBrowse"), QStringLiteral("registryRightBrowse")},
         {QStringLiteral("registryLeftPath"), QStringLiteral("registryLeftBrowse"),
          QStringLiteral("registryRightPath"), QStringLiteral("registryRightBrowse"),
          QStringLiteral("registryDifferences"), QStringLiteral("registrySwap"),
          QStringLiteral("registryAdvancedToggle"), QStringLiteral("registryStartButton")},
         QStringLiteral("registryExportButton"),
         QStringLiteral("comparisonFailed")}
    };

    const QList<QSize> sizes = {
        QSize(1200, 520), QSize(1199, 520), QSize(1120, 520), QSize(1040, 520),
        QSize(1000, 520), QSize(961, 520), QSize(960, 520), QSize(959, 520),
        QSize(920, 520), QSize(901, 520), QSize(900, 520), QSize(899, 520),
        QSize(880, 520), QSize(840, 520), QSize(820, 520), QSize(801, 520),
        QSize(800, 520), QSize(799, 520), QSize(760, 520),
        QSize(799, 520), QSize(800, 520), QSize(840, 520), QSize(899, 520),
        QSize(900, 520), QSize(920, 520), QSize(959, 520), QSize(960, 520),
        QSize(1000, 520), QSize(1040, 520), QSize(1120, 520), QSize(1199, 520),
        QSize(1200, 520)
    };
    for (const Workflow& workflow : workflows) {
        workflow.window->resize(1200, 720);
        workflow.window->show();
        QVERIFY(QTest::qWaitFor([&workflow]() { return workflow.window->isVisible(); }, 1000));
        QApplication::processEvents();
        checkHeader(workflow);
        writeSessionEvidence(workflow);
        QMenuBar* menuBar = workflow.window->findChild<QMenuBar*>(
            QStringLiteral("sessionMenuBar"));
        QVERIFY(menuBar != 0);
        for (QAction* menuAction : menuBar->findChildren<QAction*>()) {
            const QString actionName = menuAction->objectName();
            const QString suffix = QStringLiteral("MenuAction");
            if (!actionName.endsWith(suffix) || actionName == suffix) {
                continue;
            }
            const QString buttonName = actionName.left(actionName.size() - suffix.size());
            QAbstractButton* sourceButton =
                workflow.window->findChild<QAbstractButton*>(buttonName);
            QVERIFY2(sourceButton != 0,
                     qPrintable(workflow.name + QStringLiteral(" menu action source missing: ")
                                + buttonName));
            const QString description = !sourceButton->toolTip().isEmpty()
                ? sourceButton->toolTip()
                : sourceButton->accessibleDescription();
            if (description.isEmpty()) {
                continue;
            }
            QVERIFY2(menuAction->toolTip() == description,
                     qPrintable(workflow.name + QStringLiteral(" tooltip mismatch: ")
                                + actionName + QStringLiteral(" expected ")
                                + description + QStringLiteral(" actual ")
                                + menuAction->toolTip()));
            QVERIFY2(menuAction->statusTip() == description,
                     qPrintable(workflow.name + QStringLiteral(" status mismatch: ")
                                + actionName + QStringLiteral(" expected ")
                                + description + QStringLiteral(" actual ")
                                + menuAction->statusTip()));
            QVERIFY2(menuAction->whatsThis() == description,
                     qPrintable(workflow.name + QStringLiteral(" help mismatch: ")
                                + actionName + QStringLiteral(" expected ")
                                + description + QStringLiteral(" actual ")
                                + menuAction->whatsThis()));
        }
        ResponsiveCommandBar* bar = workflow.window->findChild<ResponsiveCommandBar*>(
            workflow.barName);
        QVERIFY2(bar != 0, qPrintable(workflow.name + QStringLiteral(" command bar missing")));
        QAbstractButton* essential = workflow.window->findChild<QAbstractButton*>(
            workflow.essentialButtonName);
        QVERIFY2(essential != 0,
                 qPrintable(workflow.name + QStringLiteral(" essential command missing")));
        QVERIFY2(hasKeyBinding(workflow.window, Qt::Key_F5),
                 qPrintable(workflow.name + QStringLiteral(" F5 binding missing")));
        if (workflow.name != QLatin1String("foldermerge")) {
            QVERIFY2(hasKeyBinding(workflow.window, Qt::Key_Escape),
                     qPrintable(workflow.name + QStringLiteral(" Escape binding missing")));
            QVERIFY2(hasKeyBinding(workflow.window, Qt::Key_F7),
                     qPrintable(workflow.name + QStringLiteral(" F7 binding missing")));
            QVERIFY2(hasKeyBinding(workflow.window, Qt::Key_F8),
                     qPrintable(workflow.name + QStringLiteral(" F8 binding missing")));
        }
        for (const QString& pathName : workflow.pathNames) {
            QWidget* pathField = workflow.window->findChild<QWidget*>(pathName);
            QVERIFY2(pathField != 0, qPrintable(pathName + QStringLiteral(" missing")));
            QVERIFY2(!pathField->accessibleName().trimmed().isEmpty(),
                     qPrintable(pathName + QStringLiteral(" accessible name missing")));
            QComboBox* combo = qobject_cast<QComboBox*>(pathField);
            if (combo && combo->lineEdit()) {
                QVERIFY2(!combo->lineEdit()->accessibleName().trimmed().isEmpty(),
                         qPrintable(pathName + QStringLiteral(" line edit accessible name missing")));
            }
            bool hasBuddy = false;
            for (QLabel* label : workflow.window->findChildren<QLabel*>()) {
                hasBuddy = hasBuddy || label->buddy() == pathField;
            }
            QVERIFY2(hasBuddy, qPrintable(pathName + QStringLiteral(" label buddy missing")));
        }
        for (const QString& browseName : workflow.browseNames) {
            QAbstractButton* browse = workflow.window->findChild<QAbstractButton*>(browseName);
            QVERIFY2(browse != 0, qPrintable(browseName + QStringLiteral(" missing")));
            QVERIFY2(!browse->accessibleName().trimmed().isEmpty(),
                     qPrintable(browseName + QStringLiteral(" accessible name missing")));
        }
        for (int focusIndex = 1; focusIndex < workflow.focusNames.size(); ++focusIndex) {
            QWidget* previous = workflow.window->findChild<QWidget*>(
                workflow.focusNames.at(focusIndex - 1));
            QWidget* next = workflow.window->findChild<QWidget*>(
                workflow.focusNames.at(focusIndex));
            QVERIFY(previous != 0 && next != 0);
            QCOMPARE(nextFocus(previous), next);
        }
        if (!workflow.exportName.isEmpty()) {
            QAbstractButton* exportButton = workflow.window->findChild<QAbstractButton*>(
                workflow.exportName);
            QVERIFY2(exportButton != 0,
                     qPrintable(workflow.exportName + QStringLiteral(" missing")));
            QVERIFY2(exportButton->accessibleDescription().startsWith(
                         QString::fromUtf8("导出范围：")),
                     qPrintable(workflow.exportName + QStringLiteral(" scope missing")));
        }
        QStringList visualNames;
        if (workflow.name == QStringLiteral("binary")) {
            visualNames = {QStringLiteral("leftHexView"), QStringLiteral("rightHexView"),
                           QStringLiteral("binaryDifferenceOverview")};
            QAction* exportAction = workflow.window->findChild<QAction*>(
                QStringLiteral("binaryExportAction"));
            QVERIFY(exportAction != 0);
            QVERIFY(exportAction->toolTip().startsWith(QString::fromUtf8("导出范围：")));
        } else if (workflow.name == QStringLiteral("image")) {
            visualNames = {QStringLiteral("imageLeftPreview"),
                           QStringLiteral("imageRightPreview"),
                           QStringLiteral("imageDifferencePreview")};
        } else {
            QWidget* overview = workflow.window->findChild<QWidget*>(
                QStringLiteral("pairedDifferenceOverview"));
            if (overview) {
                QVERIFY(!overview->accessibleName().trimmed().isEmpty());
            }
        }
        for (const QString& visualName : visualNames) {
            QWidget* visual = workflow.window->findChild<QWidget*>(visualName);
            QVERIFY2(visual != 0, qPrintable(visualName + QStringLiteral(" missing")));
            QVERIFY2(!visual->accessibleName().trimmed().isEmpty(),
                     qPrintable(visualName + QStringLiteral(" accessible name missing")));
        }

        QString nextName;
        QString previousName;
        if (workflow.name == QStringLiteral("text")) {
            nextName = QStringLiteral("textNextDifference");
            previousName = QStringLiteral("textPreviousDifference");
        } else if (workflow.name == QStringLiteral("image")) {
            nextName = QStringLiteral("imageNextRegion");
            previousName = QStringLiteral("imagePreviousRegion");
        } else if (workflow.window->findChild<QAbstractButton*>(
                       QStringLiteral("pairedNextDifference"))) {
            nextName = QStringLiteral("pairedNextDifference");
            previousName = QStringLiteral("pairedPreviousDifference");
        }
        if (!nextName.isEmpty()) {
            QAbstractButton* next = workflow.window->findChild<QAbstractButton*>(nextName);
            QAbstractButton* previous = workflow.window->findChild<QAbstractButton*>(previousName);
            QVERIFY(next != 0 && previous != 0);
            QVERIFY2(previous->isVisible() && next->isVisible()
                         && previous->mapTo(workflow.window, QPoint(0, 0)).x()
                                < next->mapTo(workflow.window, QPoint(0, 0)).x(),
                     qPrintable(workflow.name
                                + QStringLiteral(" should place previous before next")));
            QVERIFY2(!next->isEnabled() && !previous->isEnabled(),
                     qPrintable(workflow.name
                                + QStringLiteral(" empty navigation should be disabled")));
        }

        for (const QSize& size : sizes) {
            workflow.window->resize(size);
            QVERIFY(QTest::qWaitFor([&]() {
                return workflow.window->size() == size
                    && bar->property("responsiveMode").toString()
                           == expectedResponsiveMode(bar, size.width());
            }, 1000));
            QApplication::processEvents();
            QCOMPARE(workflow.window->size(), size);
            QCOMPARE(bar->property("responsiveMode").toString(),
                     expectedResponsiveMode(bar, size.width()));
            QVERIFY(essential->isVisible());
            QVERIFY(essential->focusPolicy() != Qt::NoFocus);
            fitChildren(bar);
            checkHeader(workflow);

            QToolButton* overflow = bar->findChild<QToolButton*>(
                workflow.barName + QStringLiteral("Overflow"));
            QVERIFY(overflow != 0);
            if (bar->property("responsiveMode").toString() == QLatin1String("overflow")) {
                if (workflow.name != QLatin1String("binary")) {
                    QVERIFY(overflow->isVisible());
                }
                QVERIFY(overflow->focusPolicy() != Qt::NoFocus);
                QCOMPARE(overflow->accessibleName(), QString::fromUtf8("更多命令"));
                if (overflow->isVisible()) {
                    QVERIFY(QMetaObject::invokeMethod(bar, "syncOverflowActions",
                                                      Qt::DirectConnection));
                    bool hasVisibleAction = false;
                    for (QAction* action : overflow->menu()->actions()) {
                        if (action->isVisible()) {
                            hasVisibleAction = true;
                            QVERIFY(!action->text().trimmed().isEmpty());
                        }
                    }
                    QVERIFY(hasVisibleAction);
                }
            }
        }
        if (workflow.name != QLatin1String("foldermerge")) {
            auto* input = workflow.window->findChild<QWidget*>(workflow.pathNames.first());
            QVERIFY(input);
            workflow.window->activateWindow();
            QVERIFY2(QTest::qWaitForWindowActive(workflow.window), qPrintable(workflow.name));
            input->setFocus(Qt::OtherFocusReason);
            QTRY_VERIFY(input->hasFocus() || input->isAncestorOf(QApplication::focusWidget()));
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
            QVERIFY2(workflow.window->isVisible(),
                     qPrintable(workflow.name + QStringLiteral(" closed on idle Escape")));
        }
        if (!workflow.failureSlot.isEmpty()) {
            QVERIFY(QMetaObject::invokeMethod(workflow.window,
                                              workflow.failureSlot.toLatin1().constData(),
                                              Qt::DirectConnection,
                                              Q_ARG(QString, QStringLiteral("test failure"))));
        } else {
            workflowux::setRetryState(essential, essential->text(), true);
        }
        QCOMPARE(essential->text(), QString::fromUtf8("重试"));
        QVERIFY(essential->accessibleDescription().contains(QStringLiteral("F5")));
        workflow.window->resize(760, 720);
        QApplication::processEvents();
        QCOMPARE(essential->text(), QString::fromUtf8("重试"));
        workflow.window->hide();
        QApplication::processEvents();
    }

    ResponsiveCommandBar* imagePreview = workflows.at(5).window
        ->findChild<ResponsiveCommandBar*>(QStringLiteral("imagePreviewCommandBar"));
    QVERIFY(imagePreview != 0);
    workflows.at(5).window->resize(760, 520);
    workflows.at(5).window->show();
    QApplication::processEvents();
    QCOMPARE(imagePreview->property("responsiveMode").toString(), QStringLiteral("overflow"));
    fitChildren(imagePreview);

    QApplication::processEvents();
    for (const Workflow& workflow : workflows) {
        workflow.window->close();
        QApplication::processEvents();
    }
    writeWorkflowEvidence({
        QStringLiteral("binary"), QStringLiteral("folder"), QStringLiteral("text"),
        QStringLiteral("merge"), QStringLiteral("foldermerge"), QStringLiteral("image"), QStringLiteral("archive"),
        QStringLiteral("table"), QStringLiteral("executable"), QStringLiteral("media"),
        QStringLiteral("registry")
    });
}

void ResponsiveCommandsTests::embeddedShellsFitSizes()
{
    struct CaseSpec {
        QString kind;
        QString barName;
    };
    const QList<CaseSpec> specs = {
        {QStringLiteral("binary"), QStringLiteral("binaryCommandBar")},
        {QStringLiteral("folder"), QStringLiteral("folderCommandBar")},
        {QStringLiteral("text"), QStringLiteral("textCommandBar")},
        {QStringLiteral("table"), QStringLiteral("tableCommandBar")},
        {QStringLiteral("image"), QStringLiteral("imageCommandBar")},
        {QStringLiteral("archive"), QStringLiteral("archiveCommandBar")},
        {QStringLiteral("executable"), QStringLiteral("executableCommandBar")},
        {QStringLiteral("media"), QStringLiteral("mediaCommandBar")},
        {QStringLiteral("registry"), QStringLiteral("registryCommandBar")}
    };
    for (const CaseSpec& spec : specs) {
        CompareWindow window;
        window.launchWorkflow(spec.kind);
        auto* stack = window.findChild<QStackedWidget*>(QStringLiteral("workflowStack"));
        QVERIFY(stack != 0);
        QWidget* page = stack->currentWidget();
        QVERIFY(page != 0);
        for (const QSize& size : {QSize(760, 520), QSize(1200, 720)}) {
            window.resize(size);
            window.show();
            QVERIFY(QTest::qWaitFor([&]() { return window.isVisible() && window.size() == size; }, 1000));
            QApplication::processEvents();
            QWidget* mainTitle = window.findChild<QWidget*>(QStringLiteral("mainTitleBar"));
            QVERIFY2(mainTitle && mainTitle->isVisible() && mainTitle->height() == 42,
                     qPrintable(spec.kind + QStringLiteral(" mainTitleBar check failed")));
            QMenuBar* classicMenus = window.findChild<QMenuBar*>(QStringLiteral("sessionMenuBar"));
            QVERIFY(classicMenus != 0 && !classicMenus->isVisible());
            if (spec.kind != QLatin1String("binary")) {
                for (QTabBar* nestedTabs : page->findChildren<QTabBar*>(QStringLiteral("sessionTabs"))) {
                    QVERIFY(!nestedTabs->isVisible());
                }
                for (QMenuBar* nestedMenus : page->findChildren<QMenuBar*>(QStringLiteral("sessionMenuBar"))) {
                    QVERIFY(!nestedMenus->isVisible());
                }
                if (QWidget* nestedTitle = page->findChild<QWidget*>(QStringLiteral("textCustomTitleBar"))) {
                    QVERIFY(!nestedTitle->isVisible());
                }
            }
            ResponsiveCommandBar* bar = page->findChild<ResponsiveCommandBar*>(spec.barName);
            QVERIFY2(bar != 0 && bar->isVisible(),
                     qPrintable(spec.kind + QStringLiteral(" embedded command bar missing")));
            fitChildren(bar);
            QWidget* statusBar = page->findChild<QWidget*>(QStringLiteral("sessionStatusBar"));
            QVERIFY2(statusBar && statusBar->isVisible() && statusBar->height() <= 28,
                     qPrintable(spec.kind + QStringLiteral(" embedded status bar height mismatch")));
            QVERIFY(!window.statusBar()->isVisible());
            const QRect statusRect = mappedRect(statusBar, &window);
            QVERIFY2(statusRect.bottom() <= window.height(),
                     qPrintable(spec.kind + QStringLiteral(" status overflows window bottom")));
        }
        window.close();
        QApplication::processEvents();
    }
}

int main(int argc, char** argv)
{
    bfctest::BfcUiTestApp uiApp(argc, argv);
    if (!uiApp.isValid()) {
        return 1;
    }
    ResponsiveCommandsTests tc;
    return QTest::qExec(&tc, argc, argv);
}
#include "test_responsivecommands.moc"
