#ifndef COMPAREWINDOW_INTERNAL_H
#define COMPAREWINDOW_INTERNAL_H

#include "comparewindow.h"

#include "apptheme.h"
#include "iworkflowpage.h"
#include "preferencesbus.h"
#include "appversion.h"
#include "cmdpalette.h"
#include "binarysession.h"
#include "comparesession.h"
#include "compareworkspace.h"
#include "helpdialog.h"
#include "formatregistry.h"
#include "printbus.h"
#include "sessiondefaults.h"
#include "settingsdialog.h"
#include "titlebar.h"
#include "workflowfactory.h"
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

const int kHomeSessionLimit = 12;
const int kMaximumOpenSessions = 64;

inline IWorkflowPage* workflowContract(QWidget* page)
{
    return page ? dynamic_cast<IWorkflowPage*>(page) : nullptr;
}

inline const IWorkflowPage* workflowContract(const QWidget* page)
{
    return page ? dynamic_cast<const IWorkflowPage*>(page) : nullptr;
}

inline IWorkflowPage* folderParentContract(QWidget* page)
{
    auto* wf = workflowContract(page);
    return (wf && wf->supportsFolderChildren()) ? wf : nullptr;
}

inline const IWorkflowPage* folderParentContract(const QWidget* page)
{
    const auto* wf = workflowContract(page);
    return (wf && wf->supportsFolderChildren()) ? wf : nullptr;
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

inline QString compactPathName(const QString& path)
{
    const QFileInfo info(path);
    const QString name = info.fileName();
    return name.isEmpty() ? QDir::toNativeSeparators(path) : name;
}

} // namespace comparewindow_detail

#endif // COMPAREWINDOW_INTERNAL_H
