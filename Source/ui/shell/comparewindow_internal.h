#ifndef COMPAREWINDOW_INTERNAL_H
#define COMPAREWINDOW_INTERNAL_H

#include "comparewindow.h"

#include "apptheme.h"
#include "binarycomparepage.h"
#include "iworkflowpage.h"
#include "preferencesbus.h"
#include "appversion.h"
#include "cmdpalette.h"
#include "binarysession.h"
#include "comparesession.h"
#include "compareworkspace.h"
#include "foldercomparedialog.h"
#include "foldermergedialog.h"
#include "helpdialog.h"
#include "textcomparedialog.h"
#include "textmergedialog.h"
#include "imagecomparedialog.h"
#include "archivecomparedialog.h"
#include "tablecomparedialog.h"
#include "executablecomparedialog.h"
#include "formatregistry.h"
#include "mediacomparedialog.h"
#include "printbus.h"
#include "registrycomparedialog.h"
#include "sessiondefaults.h"
#include "settingsdialog.h"
#include "titlebar.h"
#include "workflowux.h"

#include <QAction>
#include <QAbstractItemView>
#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDoubleSpinBox>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QJsonArray>
#include <QKeyEvent>
#include <QKeySequence>
#include <QPlainTextEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMap>
#include <QPixmapCache>
#include <QProgressBar>
#include <QPushButton>
#include <QDropEvent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QQuickItem>
#include <QQuickWidget>
#include "settingsstore.h"
#include <QSet>
#include <QShortcut>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSplitter>
#include <QStatusBar>
#include <QStackedWidget>
#include <QSpinBox>
#include <QStyle>
#include <QStyleHints>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <QtAlgorithms>
#include <QStringList>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <limits>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <windowsx.h>
#endif


namespace comparewindow_detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

inline QSettings compareSettings()
{
    return settingsstore::open();
}

const int kHomeSessionLimit = 12;
const int kMaximumOpenSessions = 64;

inline IWorkflowPage* workflowContract(QWidget* page)
{
    return page ? dynamic_cast<IWorkflowPage*>(page) : nullptr;
}

inline IWorkflowPage* dropWorkflowPage(QWidget* target, const QWidget* owner)
{
    QWidget* current = target;
    while (current && current != owner) {
        if (auto* page = dynamic_cast<IWorkflowPage*>(current)) {
            return page;
        }
        current = current->parentWidget();
    }
    return nullptr;
}

enum WorkspaceControlType {
    WorkspaceLineEdit,
    WorkspaceComboText,
    WorkspaceCheckBox,
    WorkspaceSpinBox,
    WorkspaceDoubleSpinBox,
    WorkspaceComboIndex
};

struct WorkspaceControl {
    const char* objectName;
    WorkspaceControlType type;
    double minimum;
    double maximum;
};

inline QVector<WorkspaceControl> workspaceControls(const QString& workflowId)
{
    if (workflowId == QLatin1String("binary")) {
        return {
            {"binaryLeftPath", WorkspaceLineEdit, 0, 0},
            {"binaryRightPath", WorkspaceLineEdit, 0, 0},
            {"binaryStartOffsetA", WorkspaceLineEdit, 0, 0},
            {"binaryStartOffsetB", WorkspaceLineEdit, 0, 0},
            {"binaryCompareLength", WorkspaceLineEdit, 0, 0},
            {"binaryLineBytes", WorkspaceLineEdit, 0, 0},
            {"binaryBlockSizeMb", WorkspaceLineEdit, 0, 0},
            {"maxDifferences", WorkspaceLineEdit, 0, 0},
            {"showAllDifferences", WorkspaceCheckBox, 0, 0},
            {"stopAtMaxDifferences", WorkspaceCheckBox, 0, 0}
        };
    }
    if (workflowId == QLatin1String("folder") || workflowId == QLatin1String("foldersync")) {
        return {
            {"folderLeftPath", WorkspaceLineEdit, 0, 0},
            {"folderRightPath", WorkspaceLineEdit, 0, 0},
            {"folderIncludePatterns", WorkspaceLineEdit, 0, 0},
            {"folderExcludePatterns", WorkspaceLineEdit, 0, 0},
            {"folderExactContent", WorkspaceCheckBox, 0, 0},
            {"folderCompareModifiedTime", WorkspaceCheckBox, 0, 0},
            {"folderModifiedTimeTolerance", WorkspaceSpinBox, 0, 315360000}
        };
    }
    if (workflowId == QLatin1String("text")) {
        return {
            {"textLeftPath", WorkspaceComboText, 0, 0},
            {"textRightPath", WorkspaceComboText, 0, 0},
            {"textIgnoreWhitespace", WorkspaceCheckBox, 0, 0},
            {"textIgnoreCase", WorkspaceCheckBox, 0, 0},
            {"textMaxDifferences", WorkspaceSpinBox, 1, 1000000},
            {"textStopAtMaxDifferences", WorkspaceCheckBox, 0, 0}
        };
    }
    if (workflowId == QLatin1String("merge")) {
        return {
            {"basePathEdit", WorkspaceLineEdit, 0, 0},
            {"leftPathEdit", WorkspaceLineEdit, 0, 0},
            {"rightPathEdit", WorkspaceLineEdit, 0, 0},
            {"mergeIgnoreWhitespace", WorkspaceCheckBox, 0, 0},
            {"mergeIgnoreCase", WorkspaceCheckBox, 0, 0},
            {"mergeLookahead", WorkspaceSpinBox, 1, 4096}
        };
    }
    if (workflowId == QLatin1String("foldermerge")) {
        return {
            {"folderMergeLeftPath", WorkspaceLineEdit, 0, 0},
            {"folderMergeBasePath", WorkspaceLineEdit, 0, 0},
            {"folderMergeRightPath", WorkspaceLineEdit, 0, 0},
            {"folderMergeOutputPath", WorkspaceLineEdit, 0, 0}
        };
    }
    if (workflowId == QLatin1String("image")) {
        return {
            {"imageLeftPath", WorkspaceLineEdit, 0, 0},
            {"imageRightPath", WorkspaceLineEdit, 0, 0},
            {"imageTolerance", WorkspaceSpinBox, 0, 255},
            {"imageCompareAlpha", WorkspaceCheckBox, 0, 0}
        };
    }
    if (workflowId == QLatin1String("archive")) {
        return {
            {"archiveLeftPath", WorkspaceLineEdit, 0, 0},
            {"archiveRightPath", WorkspaceLineEdit, 0, 0},
            {"archiveCompareTimestamps", WorkspaceCheckBox, 0, 0}
        };
    }
    if (workflowId == QLatin1String("table")) {
        return {
            {"tableLeftPath", WorkspaceLineEdit, 0, 0},
            {"tableRightPath", WorkspaceLineEdit, 0, 0},
            {"tableDelimiter", WorkspaceComboIndex, 0, 3},
            {"tableHasHeader", WorkspaceCheckBox, 0, 0},
            {"tableAlignColumns", WorkspaceCheckBox, 0, 0},
            {"tableKeyColumn", WorkspaceSpinBox, -1, 4095},
            {"tableAdditionalKeyColumns", WorkspaceLineEdit, 0, 0},
            {"tableIgnoreWhitespace", WorkspaceCheckBox, 0, 0},
            {"tableIgnoreCase", WorkspaceCheckBox, 0, 0},
            {"tableIgnoredColumns", WorkspaceLineEdit, 0, 0},
            {"tableNumericTolerance", WorkspaceDoubleSpinBox, 0, 1.0e12},
            {"tableDateTimeTolerance", WorkspaceSpinBox, 0, 315360000},
            {"tableExternalSort", WorkspaceCheckBox, 0, 0},
            {"tableSortMemoryMb", WorkspaceSpinBox, 1, 512},
            {"tableSortTemporaryDirectory", WorkspaceLineEdit, 0, 0},
            {"tableLookahead", WorkspaceSpinBox, 1, 1024},
            {"tableRecordSizeMb", WorkspaceSpinBox, 1, 64},
            {"tableMaxDifferences", WorkspaceSpinBox, 1, 1000000},
            {"tableStopAtMaxDifferences", WorkspaceCheckBox, 0, 0}
        };
    }
    if (workflowId == QLatin1String("executable")) {
        return {
            {"executableLeftPath", WorkspaceLineEdit, 0, 0},
            {"executableRightPath", WorkspaceLineEdit, 0, 0},
            {"executableDifferencesOnly", WorkspaceCheckBox, 0, 0}
        };
    }
    if (workflowId == QLatin1String("media")) {
        return {
            {"mediaLeftPath", WorkspaceLineEdit, 0, 0},
            {"mediaRightPath", WorkspaceLineEdit, 0, 0},
            {"mediaDifferencesOnly", WorkspaceCheckBox, 0, 0}
        };
    }
    if (workflowId == QLatin1String("registry")) {
        return {
            {"registryLeftPath", WorkspaceLineEdit, 0, 0},
            {"registryRightPath", WorkspaceLineEdit, 0, 0},
            {"registryTemporaryPath", WorkspaceLineEdit, 0, 0},
            {"registrySortMemory", WorkspaceSpinBox, 1, 512}
        };
    }
    return {};
}

inline bool readWorkspace64(const QJsonObject& state,
                         const QString& key,
                         quint64* value)
{
    const QJsonValue jsonValue = state.value(key);
    if (!jsonValue.isString()) {
        return false;
    }
    const QString raw = jsonValue.toString();
    bool ok = false;
    const quint64 parsed = raw.toULongLong(&ok, 10);
    if (!ok || raw.startsWith(QLatin1Char('-'))) {
        return false;
    }
    *value = parsed;
    return true;
}

inline bool parseTextInputOrigin(const QJsonValue& value,
                         texttask::TextInputOrigin* origin)
{
    if (!origin || !value.isString()) {
        return false;
    }
    const QString raw = value.toString();
    if (raw == QLatin1String("unknown")) {
        *origin = texttask::TextInputOrigin::Unknown;
        return true;
    }
    if (raw == QLatin1String("direct-page")) {
        *origin = texttask::TextInputOrigin::DirectPage;
        return true;
    }
    if (raw == QLatin1String("file-drop")) {
        *origin = texttask::TextInputOrigin::FileDrop;
        return true;
    }
    return false;
}

inline QString compactPathName(const QString& path)
{
    const QFileInfo info(path);
    const QString name = info.fileName();
    return name.isEmpty() ? QDir::toNativeSeparators(path) : name;
}

inline QJsonObject legacyBinaryState(const bincompare::CompareSession& session)
{
    QJsonObject state;
    state.insert(QStringLiteral("binaryLeftPath"), session.leftPath);
    state.insert(QStringLiteral("binaryRightPath"), session.rightPath);
    state.insert(QStringLiteral("binaryStartOffsetA"),
                 QString::number(session.startOffsetA));
    state.insert(QStringLiteral("binaryStartOffsetB"),
                 QString::number(session.startOffsetB));
    state.insert(QStringLiteral("binaryCompareLength"),
                 QString::number(session.compareLength));
    state.insert(QStringLiteral("binaryLineBytes"),
                 QString::number(session.lineBytes));
    state.insert(QStringLiteral("binaryBlockSizeMb"),
                 QString::number(session.blockSizeMb));
    state.insert(QStringLiteral("maxDifferences"),
                 QString::number(session.maxDifferences));
    state.insert(QStringLiteral("showAllDifferences"),
                 session.showAllDifferences);
    state.insert(QStringLiteral("stopAtMaxDifferences"),
                 session.stopAtMaxDifferences);
    QJsonArray bookmarks;
    for (quint64 bookmark : session.bookmarks) {
        bookmarks.append(QString::number(bookmark));
    }
    state.insert(QStringLiteral("binaryBookmarks"), bookmarks);
    return state;
}

inline bool parseBinarySessionFromState(const QJsonObject& state,
                                        bincompare::CompareSession* out)
{
    if (!out) return false;
    const QString leftPath = state.value(QStringLiteral("binaryLeftPath")).toString().trimmed();
    const QString rightPath = state.value(QStringLiteral("binaryRightPath")).toString().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) return false;
    auto parseU64Field = [&](const QString& key, quint64* val) {
        bool ok = false;
        const QString raw = state.value(key).toString().trimmed();
        const quint64 parsed = raw.toULongLong(&ok, 10);
        if (!ok || raw.startsWith(QLatin1Char('-'))) return false;
        *val = parsed;
        return true;
    };
    bincompare::CompareSession cur;
    quint64 lineBytes = 0;
    quint64 blockSizeMb = 0;
    if (!parseU64Field(QStringLiteral("binaryStartOffsetA"), &cur.startOffsetA)
        || !parseU64Field(QStringLiteral("binaryStartOffsetB"), &cur.startOffsetB)
        || !parseU64Field(QStringLiteral("binaryCompareLength"), &cur.compareLength)
        || !parseU64Field(QStringLiteral("binaryLineBytes"), &lineBytes)
        || !parseU64Field(QStringLiteral("binaryBlockSizeMb"), &blockSizeMb)
        || !parseU64Field(QStringLiteral("maxDifferences"), &cur.maxDifferences)
        || lineBytes < 1 || lineBytes > 256 || blockSizeMb < 1 || blockSizeMb > 1024
        || cur.maxDifferences == 0) {
        return false;
    }
    cur.leftPath = leftPath;
    cur.rightPath = rightPath;
    cur.lineBytes = static_cast<int>(lineBytes);
    cur.blockSizeMb = static_cast<int>(blockSizeMb);
    cur.showAllDifferences = state.value(QStringLiteral("showAllDifferences")).toBool();
    cur.stopAtMaxDifferences = state.value(QStringLiteral("stopAtMaxDifferences")).toBool();
    for (const QJsonValue& bm : state.value(QStringLiteral("binaryBookmarks")).toArray()) {
        bool ok = false;
        const QString raw = bm.toString().trimmed();
        const quint64 v = raw.toULongLong(&ok, 10);
        if (ok && !raw.startsWith(QLatin1Char('-'))) cur.bookmarks.append(v);
    }
    std::sort(cur.bookmarks.begin(), cur.bookmarks.end());
    cur.bookmarks.erase(std::unique(cur.bookmarks.begin(), cur.bookmarks.end()), cur.bookmarks.end());
    *out = cur;
    return true;
}

inline QStringList visibleSessionPaths(const QString& workflowId,
                                const QJsonObject& state)
{
    QString leftKey;
    QString rightKey;
    if (workflowId == QLatin1String("binary")) {
        leftKey = QStringLiteral("binaryLeftPath");
        rightKey = QStringLiteral("binaryRightPath");
    } else if (workflowId == QLatin1String("merge")) {
        leftKey = QStringLiteral("leftPathEdit");
        rightKey = QStringLiteral("rightPathEdit");
    } else {
        const QVector<WorkspaceControl> controls = workspaceControls(workflowId);
        for (const WorkspaceControl& control : controls) {
            const QString key = QString::fromLatin1(control.objectName);
            if (leftKey.isEmpty() && key.contains(QStringLiteral("LeftPath"))) {
                leftKey = key;
            } else if (rightKey.isEmpty()
                       && key.contains(QStringLiteral("RightPath"))) {
                rightKey = key;
            }
        }
    }
    return {state.value(leftKey).toString(), state.value(rightKey).toString()};
}

inline bool readSetting64(QSettings* settings, const QString& key, quint64* value)
{
    bool ok = false;
    const QString raw = settings->value(key).toString();
    const quint64 parsed = raw.toULongLong(&ok, 10);
    if (!ok || raw.startsWith(QLatin1Char('-'))) {
        return false;
    }
    *value = parsed;
    return true;
}


bool validateTextManualAlignments(const QJsonObject& state,
                                  QSet<QString>* expectedKeys,
                                  QString* error);
bool validateFolderV63State(const QJsonObject& state,
                            QSet<QString>* expectedKeys,
                            QString* error);

} // namespace comparewindow_detail

#endif // COMPAREWINDOW_INTERNAL_H
