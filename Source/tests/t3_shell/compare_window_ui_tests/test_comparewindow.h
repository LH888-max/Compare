#ifndef TEST_COMPAREWINDOW_H
#define TEST_COMPAREWINDOW_H

#include "comparewindow.h"
#include "apptheme.h"
#include "bfc_ui_test_support.h"
#include "preferencesbus.h"
#include "configbundle.h"
#include "externalconverter.h"
#include "sessiondefaults.h"
#include "settingsdialog.h"
#include "appversion.h"
#include "binaryreportdialog.h"
#include "comparesession.h"
#include "diffoverviewwidget.h"
#include "diagnosticreport.h"
#include "helpdialog.h"
#include "hexviewwidget.h"
#include "formatregistry.h"
#include "settingsdialog.h"
#include "titlebar.h"
#include "responsivecommandbar.h"
#include "textcomparedialog.h"
#include "foldercomparedialog.h"
#include "tablecomparedialog.h"
#include "imagecomparedialog.h"
#include "archivecomparedialog.h"
#include "executablecomparedialog.h"
#include "mediacomparedialog.h"
#include "registrycomparedialog.h"
#include "textmergedialog.h"
#include "foldermergedialog.h"
#include "workflowux.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QScopeGuard>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QImage>
#include <QJsonArray>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <windowsx.h>
#endif
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressBar>
#include <QPointer>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStatusBar>
#include <QSpinBox>
#include <QSplitter>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSlider>
#include <QStackedWidget>
#include <QTabBar>
#include <QTest>
#include <QTemporaryDir>
#include <QTabWidget>
#include <QTableView>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTextBrowser>
#include <QTextBlock>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QProcess>
#include <QScopeGuard>
#include <QScreen>
#include <QWindow>
#include <QQuickItem>
#include <QQuickWidget>
#include <QRegularExpression>
#include <QSettings>
#include <QShortcut>
#include <QTextCursor>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace windowtest {

inline QQuickItem* findQuickItem(QQuickItem* root, const QString& objectName)
{
    if (!root) {
        return 0;
    }
    if (root->objectName() == objectName) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* match = findQuickItem(child, objectName)) {
            return match;
        }
    }
    return 0;
}

inline void nextMessageBox(QMessageBox::StandardButton button,
                             QString* title = 0,
                             QString* message = 0)
{
    QTimer::singleShot(0, [button, title, message]() {
        for (QWidget* widget : QApplication::topLevelWidgets()) {
            QMessageBox* messageBox = qobject_cast<QMessageBox*>(widget);
            if (!messageBox) {
                continue;
            }
            if (title) {
                *title = messageBox->windowTitle();
            }
            if (message) {
                *message = messageBox->text();
            }
            if (QAbstractButton* target = messageBox->button(button)) {
                target->click();
                return;
            }
        }
    });
}

inline bool writeTestFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

inline bool sendDrop(QObject* target, const QStringList& paths,
                       const QPoint& dropPoint = QPoint(4, 4))
{
    if (!target) {
        return false;
    }
    QList<QUrl> urls;
    for (const QString& path : paths) {
        urls.append(QUrl::fromLocalFile(path));
    }
    QMimeData mimeData;
    mimeData.setUrls(urls);
    QDragEnterEvent enterEvent(dropPoint, Qt::CopyAction, &mimeData,
                               Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &enterEvent);
    if (!enterEvent.isAccepted()) {
        return false;
    }
    QDropEvent dropEvent(QPointF(dropPoint), Qt::CopyAction, &mimeData,
                         Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &dropEvent);
    return dropEvent.isAccepted();
}

inline bool sendUrlDrop(QWidget* target, const QList<QUrl>& urls)
{
    if (!target) {
        return false;
    }
    QMimeData mimeData;
    mimeData.setUrls(urls);
    QDragEnterEvent enterEvent(QPoint(4, 4), Qt::CopyAction, &mimeData,
                               Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &enterEvent);
    if (!enterEvent.isAccepted()) {
        return false;
    }
    QDropEvent dropEvent(QPointF(4, 4), Qt::CopyAction, &mimeData,
                         Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &dropEvent);
    return dropEvent.isAccepted();
}

} // namespace windowtest

using windowtest::findQuickItem;
using windowtest::nextMessageBox;
using windowtest::writeTestFile;
using windowtest::sendDrop;
using windowtest::sendUrlDrop;

class WindowTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void exposesComparisonWorkspace();
    void startupRestore();
    void startupPage();
    void workspaceRoundTrip();
    void sessionCrudLock();
    void tabRestore();
    void inlineSave();
    void binaryTabs();
    void binaryClose();
    void sessionLimit();
    void dirtyReplace();
    void lightTheme();
    void pagesFit();
    void recompareWorkflow();
    void messageBar();
    void shellActions();
    void queuedSession();
    void closeQueuedFolder();
    void shellHabits();
    void binaryAutoCompare();
    void dropLoad();
    void binaryDropEvents();
    void binaryRightDrop();
    void tableRightDrop();
    void hexDropEvents();
    void dropRejects();
    void textDropEvents();
    void textDropSides();
    void originDefaults();
    void runningDrop();
    void switchCancel();
    void closeCancelsText();
    void closeInactive();
    void queuedRecompare();
    void closeQueued();
    void recompareState();
    void cancelTask();
    void sessionIsolation();
    void textTaskHistory();
    void textReadErrors();
    void textViewport_data();
    void textViewport();
    void folderDropEvents();
    void folderShell_data();
    void folderShell();
    void folderLifecycle();
    void folderListDrop_data();
    void folderListDrop();
    void tableShell_data();
    void tableShell();
    void tableLifecycle();
    void readonlyShell_data();
    void readonlyShell();
    void readonlyLifecycle();
    void mergeShell_data();
    void mergeShell();
    void mergeLifecycle();
    void structuredDropEvents();
    void dropStatus();
    void dropConfirm();
    void binaryProgress();
    void binaryEnd_data();
    void binaryEnd();
    void binaryStop();
    void longShortDiff();
    void helpContent();
    void settingsScope();
    void commandPalette();
    void binaryReport();
    void hexViewport();
    void diffOnly();
    void binaryEdit();
    void binaryLimit();
    void hexEdit();
    void hexStructure();
    void hexInsert();
    void hexReplace();
    void hexSaveGuard();
    void mergeDirtyGuard();
    void overviewDrag();
    void clipboardCompare();
    void allWorkflowSideDrops();
    void u1VisualPolishRegression();
    void u2ShellSkeletonRegression();
    void folderChildLifecycle();
    void folderChildStepNavigation();
    void folderChildOrphanCopyAndNext();
    void schemaAndContractRestore();
    void preferencesBusAndShortcuts();
    void configBundleAndScriptExport();
    void fluentExperience();
    void sessionTreeGroupingAndPinning();
    void visualShowcase();

private:
};

#endif // TEST_COMPAREWINDOW_H
